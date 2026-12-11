#include "shared/locator_overlay.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"

#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/multiplayer/ClientLevel.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/input/RectangleArea.h"
#include "mc/deps/core/image/ImageFormat.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/PlayerLocationReceiver.h"
#include "mc/world/level/PlayerListManager.h"
#include "mc/world/level/PlayerListManager.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/SerializedSkinRef.h"
#include "mc/world/actor/player/SerializedSkinImpl.h"
#include "mc/world/actor/player/SkinImage.h"
#include "mc/util/ThreadOwner.h"

namespace dynamic_player_heads {
namespace {

constexpr std::size_t kMaxUiNodes = 4096;
constexpr std::size_t kMaxUiDepth = 32;
constexpr float kDegreesToRadians = 0.01745329251994329577f;

std::uint8_t colorChannel(float value) noexcept {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    return static_cast<std::uint8_t>(clamped * 255.0f + 0.5f);
}

dph::MarkerColor toMarkerColor(const mce::Color& color) noexcept {
    return {
        colorChannel(color.r),
        colorChannel(color.g),
        colorChannel(color.b),
        colorChannel(color.a)
    };
}

RectangleArea makeRectangle(float x, float y, float width, float height) {
    RectangleArea result{};
    result._x0 = x;
    result._x1 = x + width;
    result._y0 = y;
    result._y1 = y + height;
    return result;
}

std::shared_ptr<UIControl> findLocatorControl(
    const std::shared_ptr<UIControl>& node,
    std::size_t& visited,
    std::size_t depth
) {
    if (!node || depth > kMaxUiDepth || visited++ >= kMaxUiNodes) {
        return {};
    }

    const std::string& name = node->mName.get();
    if (name.find("locator_bar") != std::string::npos &&
        node->mIsVisibleInTree) {
        const auto& size = node->mSize.get();
        if (size.x > 24.0f && size.y > 0.0f) {
            return node;
        }
    }

    const auto& children = node->mChildren.get();
    for (const auto& child : children) {
        if (auto found = findLocatorControl(child, visited, depth + 1)) {
            return found;
        }
    }
    return {};
}

bool getLocatorBounds(ScreenView& screenView, dph::Rect& output) {
    if (!screenView.mVisualTree) {
        return false;
    }

    const auto& root = screenView.mVisualTree->mRootControl;
    if (!root) {
        return false;
    }

    std::size_t visited = 0;
    const auto locator = findLocatorControl(root, visited, 0);
    if (!locator) {
        return false;
    }

    const auto& position = locator->mCachedPosition.get();
    const auto& size = locator->mSize.get();
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(size.x) || !std::isfinite(size.y) ||
        size.x <= 24.0f || size.y <= 0.0f) {
        return false;
    }

    output = dph::Rect{position.x, position.y, size.x, size.y};
    return true;
}

bool updateSkinCache(
    dph::DynamicPlayerHeadOverlay& overlay,
    Player& player,
    std::int64_t actorId,
    std::uint64_t frame
) {
    auto& skinPointer = player.mSkin.get();
    if (!skinPointer) {
        return false;
    }

    SerializedSkinRef* skinRef = skinPointer.get();
    auto skinOwner = skinRef->mSkinImpl.get();
    if (!skinOwner) {
        return false;
    }

    SerializedSkinImpl& implementation = skinOwner->mObject;
    SkinImage& image = implementation.mSkinImage.get();
    if (image.imageFormat != mce::ImageFormat::RGBA8Unorm) {
        return false;
    }

    const dph::SkinImageView view{
        image.mImageBytes.data(),
        image.mImageBytes.size(),
        image.mWidth,
        image.mHeight
    };
    return overlay.updatePlayerSkin(actorId, view, frame);
}

void drawHeadMarker(
    MinecraftUIRenderContext& renderer,
    const dph::HeadMarkerDrawCommand& marker
) {
    if (marker.headPixels == nullptr || !marker.placement.visible) {
        return;
    }

    const float faceSize = marker.placement.faceSize;
    const float border = std::max(1.0f, marker.placement.ringThickness);
    const float outerSize = faceSize + border * 2.0f;
    const float left = marker.placement.centerX - faceSize * 0.5f;
    const float top = marker.placement.centerY - faceSize * 0.5f;

    const auto& ring = marker.ringColor;
    const mce::Color ringColor(ring.r, ring.g, ring.b, ring.a);
    const auto ringRect = makeRectangle(
        marker.placement.centerX - outerSize * 0.5f,
        marker.placement.centerY - outerSize * 0.5f,
        outerSize,
        outerSize
    );
    renderer.drawRectangle(
        ringRect,
        ringColor,
        1.0f,
        std::max(1, static_cast<int>(std::round(marker.placement.ringThickness)))
    );

    // The shared extractor expands every original 8x8 face pixel to an 8x8
    // block in its 64x64 RGBA buffer. Sampling each block's center preserves
    // crisp pixel-art skin details without a temporary texture allocation.
    constexpr std::size_t kTextureSize = 64;
    constexpr std::size_t kUpscale = 8;
    constexpr float kPixelScale = 1.0f / 8.0f;
    const float pixelSize = faceSize * kPixelScale;

    for (std::size_t y = 0; y < 8; ++y) {
        for (std::size_t x = 0; x < 8; ++x) {
            const std::size_t sourceX = x * kUpscale + kUpscale / 2;
            const std::size_t sourceY = y * kUpscale + kUpscale / 2;
            const std::size_t sourceOffset =
                (sourceY * kTextureSize + sourceX) * 4;
            const auto& pixels = *marker.headPixels;
            const std::uint8_t alpha = pixels[sourceOffset + 3];
            if (alpha == 0) {
                continue;
            }

            const mce::Color pixelColor(
                pixels[sourceOffset + 0],
                pixels[sourceOffset + 1],
                pixels[sourceOffset + 2],
                255
            );
            const float pixelX = left + static_cast<float>(x) * pixelSize;
            const float pixelY = top + static_cast<float>(y) * pixelSize;
            renderer.fillRectangle(
                makeRectangle(pixelX, pixelY, pixelSize + 0.15f, pixelSize + 0.15f),
                pixelColor,
                static_cast<float>(alpha) / 255.0f
            );
        }
    }
}

} // namespace

class DynamicPlayerHeadsMod {
public:
    static DynamicPlayerHeadsMod& getInstance() {
        static DynamicPlayerHeadsMod instance;
        return instance;
    }

    DynamicPlayerHeadsMod()
    : mSelf(*ll::mod::NativeMod::current()) {}

    bool load() {
        getSelf().getLogger().info(
            "Dynamic Player Heads: Windows client adapter for LeviLamina 26.60.14"
        );
        mListener = ll::event::EventBus::getInstance()
            .emplaceListener<ll::event::AfterUIRenderEvent>(
                [this](ll::event::AfterUIRenderEvent& event) {
                    if (mEnabled.load(std::memory_order_relaxed)) {
                        render(event);
                    }
                }
            );
        return static_cast<bool>(mListener);
    }

    bool enable() {
        mEnabled.store(true, std::memory_order_relaxed);
        return true;
    }

    bool disable() {
        mEnabled.store(false, std::memory_order_relaxed);
        mOverlay.clear();
        return true;
    }

    bool unload() {
        mEnabled.store(false, std::memory_order_relaxed);
        if (mListener) {
            ll::event::EventBus::getInstance().removeListener(mListener);
            mListener.reset();
        }
        mOverlay.clear();
        return true;
    }

private:
    ll::mod::NativeMod& getSelf() const { return mSelf; }

    void render(ll::event::AfterUIRenderEvent& event) {
        auto& renderer = event.uiRenderContext();
        IClientInstance& client = renderer.mClient;
        if (!client.hasLevel()) {
            return;
        }

        ClientLevel* clientLevel = client.getLevel();
        LocalPlayer* localPlayer = client.getLocalPlayer();
        if (clientLevel == nullptr || localPlayer == nullptr) {
            return;
        }

        Level& level = *clientLevel;
        dph::Rect locatorBounds{};
        if (!getLocatorBounds(event.screenView(), locatorBounds)) {
            return;
        }

        auto listManager = level.getPlayerListManager();
        auto* receiver = listManager->mPlayerLocationReceiver.get().get();
        if (receiver == nullptr) {
            return;
        }

        std::unordered_map<std::int64_t, dph::MarkerColor> serverColors;
        const auto& playerEntries = listManager->mPlayerList.get();
        serverColors.reserve(playerEntries.size());
        for (const auto& [uuid, entry] : playerEntries) {
            (void)uuid;
            const auto& actorId = entry.mId.get();
            serverColors[actorId.rawID] = toMarkerColor(entry.mColor.get());
        }

        ++mFrame;
        const auto& positions = receiver->mCurrentPlayerLocationData.get();
        for (const auto& [actorId, optionalPosition] : positions) {
            const std::int64_t key = actorId.rawID;
            const auto color = serverColors.find(key);

            dph::WaypointUpdate update;
            update.actorId = key;
            update.frame = mFrame;

            if (!optionalPosition || color == serverColors.end()) {
                update.visible = false;
                mOverlay.applyWaypointUpdate(update);
                continue;
            }

            const auto& position = *optionalPosition;
            update.position = dph::Vec3{position.x, position.y, position.z};
            update.color = color->second;
            update.visible = true;
            mOverlay.applyWaypointUpdate(update);

            if (Player* player = level.getPlayer(actorId)) {
                updateSkinCache(mOverlay, *player, key, mFrame);
            }
        }

        const auto& localPosition = localPlayer->getPosition();
        const auto& localRotation = localPlayer->getRotation();
        constexpr float horizontalFov = dph::kDefaultHorizontalFov;
        const float cameraYaw = localRotation.y * kDegreesToRadians;

        dph::LocatorOverlaySettings settings;
        settings.horizontalFovRadians = horizontalFov;
        settings.showCardinals = false;
        const dph::LocatorOverlayFrame frame = mOverlay.buildFrame(
            locatorBounds,
            dph::Vec3{localPosition.x, localPosition.y, localPosition.z},
            cameraYaw,
            settings
        );

        for (const auto& marker : frame.markers) {
            drawHeadMarker(renderer, marker);
        }

        mOverlay.prune(mFrame, 6);
    }

    ll::mod::NativeMod& mSelf;
    std::atomic_bool mEnabled{false};
    std::uint64_t mFrame{0};
    ll::event::ListenerPtr mListener;
    dph::DynamicPlayerHeadOverlay mOverlay;
};

} // namespace dynamic_player_heads

LL_REGISTER_MOD(
    dynamic_player_heads::DynamicPlayerHeadsMod,
    dynamic_player_heads::DynamicPlayerHeadsMod::getInstance()
);
