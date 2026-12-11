#include "shared/locator_overlay.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "pl/Mod.hpp"
#include "pl/ModMenu.hpp"
#include "pl/memory/Hook.hpp"
#include "pl/memory/Signature.hpp"

namespace dynamic_player_heads::android {
namespace {

constexpr char kModuleId[] = "dynamic-player-heads";
constexpr char kGameLibrary[] = "libminecraftpe.so";
constexpr std::size_t kPlayerSkinOffset = 0xA30;
constexpr std::size_t kActorRotationComponentOffset = 0x240;
constexpr std::size_t kActorLevelOffset = 0x1F0;
constexpr std::size_t kActorStateVectorOffset = 0x230;
constexpr std::size_t kSkinImplementationOffset = 0x00;
constexpr std::size_t kSkinImageOffset = 0x60;
constexpr std::size_t kSkinImageWidthOffset = 0x04;
constexpr std::size_t kSkinImageHeightOffset = 0x08;
constexpr std::size_t kImageBytesOffset = 0x18;
constexpr std::size_t kImageBytesSizeOffset = 0x28;
constexpr std::size_t kMinecraftUiRenderClientOffset = 0x08;
constexpr float kDegreesToRadians = 0.01745329251994329577f;
constexpr float kDefaultBarWidth = 180.0f;
constexpr float kDefaultBarBottomOffset = 34.0f;
constexpr float kRingThickness = 1.5f;

using GetLocalPlayerFn = void* (*)(void*);
using ActorIsPlayerFn = bool (*)(void*);
using RuntimeActorListFn = std::vector<void*> (*)(const void*);
using FinishFn = void (*)(void*);

std::atomic_bool gEnabled{true};
std::atomic_bool gInsideRender{false};
GetLocalPlayerFn gGetLocalPlayer = nullptr;
ActorIsPlayerFn gActorIsPlayer = nullptr;
RuntimeActorListFn gGetRuntimeActorList = nullptr;
FinishFn gFinishOriginal = nullptr;
std::uintptr_t gFinishAddress = 0;
std::uintptr_t gLocalPlayerAddress = 0;
std::uintptr_t gIsPlayerAddress = 0;
std::uintptr_t gRuntimeActorListAddress = 0;
pl::memory::HookHandle gFinishHook;

dph::DynamicPlayerHeadOverlay gOverlay;
std::uint64_t gFrame = 0;
std::unordered_map<std::int64_t, std::uint64_t> gRegisteredTextures;
std::unordered_map<std::int64_t, std::string> gTextureIds;

template <typename T>
T readField(const void* object, std::size_t offset) {
    if (object == nullptr) {
        return T{};
    }
    return *reinterpret_cast<const T*>(
        reinterpret_cast<std::uintptr_t>(object) + offset
    );
}

dph::Vec3 actorPosition(const void* actor) {
    const void* component = readField<void*>(actor, kActorStateVectorOffset);
    if (component == nullptr) {
        return {};
    }
    const auto value = readField<dph::Vec3>(component, 0);
    return value;
}

dph::Vec2 actorRotation(const void* actor) {
    const void* component = readField<void*>(actor, kActorRotationComponentOffset);
    if (component == nullptr) {
        return {};
    }
    return readField<dph::Vec2>(component, 0);
}

dph::SkinImageView activeSkinImage(const void* player) {
    if (player == nullptr) {
        return {};
    }

    const void* skinRef = readField<void*>(player, kPlayerSkinOffset);
    if (skinRef == nullptr) {
        return {};
    }

    // SerializedSkinRef owns a shared ThreadOwner<SerializedSkinImpl>.
    const void* skinOwner = readField<void*>(skinRef, kSkinImplementationOffset);
    if (skinOwner == nullptr) {
        return {};
    }

    // ThreadOwner stores SerializedSkinImpl at offset zero. Its SkinImage
    // inherits mce::Image, whose RGBA byte pointer and byte count are below.
    const auto* implementation = static_cast<const std::byte*>(skinOwner);
    const void* image = implementation + kSkinImageOffset;
    const std::uint32_t width = readField<std::uint32_t>(image, kSkinImageWidthOffset);
    const std::uint32_t height = readField<std::uint32_t>(image, kSkinImageHeightOffset);
    const auto* pixels = readField<const std::uint8_t*>(image, kImageBytesOffset);
    const std::size_t byteCount = readField<std::size_t>(image, kImageBytesSizeOffset);

    if (pixels == nullptr || width < 64 || height < 32 ||
        width > 512 || height > 1024 || width % 64 != 0) {
        return {};
    }

    const std::uint64_t required =
        static_cast<std::uint64_t>(width) *
        static_cast<std::uint64_t>(height) * 4u;
    if (required > byteCount) {
        return {};
    }

    return dph::SkinImageView{pixels, byteCount, width, height};
}

dph::MarkerColor ringColorForActor(std::int64_t actorId) noexcept {
    // Android's public Preloader API does not currently expose the server
    // locator waypoint payload's color. Keep a visible neutral ring rather
    // than pretending this is the vanilla server color.
    (void)actorId;
    return dph::MarkerColor{255, 255, 255, 255};
}

std::uint32_t packColor(const dph::MarkerColor& color) noexcept {
    return (static_cast<std::uint32_t>(color.a) << 24) |
           (static_cast<std::uint32_t>(color.b) << 16) |
           (static_cast<std::uint32_t>(color.g) << 8) |
           static_cast<std::uint32_t>(color.r);
}

bool resolveGameFunctions() {
    const auto localPlayer = pl::memory::resolveSignature(
        "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? ? E0 03 1F AA ? ? ? F9 ? ? ? F8 1F 01 09 EB ? ? ? 54 ? ? ? A9 ? ? ? F9 ? ? ? 91 C0 03 5F D6 ? ? ? ? C0 03 5F D6 C0 03 5F D6 ? ? ? A9 ? ? ? F9",
        kGameLibrary
    );
    const auto isPlayer = pl::memory::resolveSignature(
        "? ? ? F9 ? ? ? 52 ? ? ? 72 ? ? ? A9 08 01 0B CB ? ? ? D3 ? ? ? 51 0C 01 0A 8A ? ? ? B9 6B 0D 0C 8B ? ? ? F9 ? ? ? F9 ? ? ? B1 ? ? ? 54 8B 15 0B 8B ? ? ? B9 BF 01 0A 6B ? ? ? 54 ? ? ? F9 7F 01 09 EB ? ? ? 54 ? ? ? F9 ? ? ? B4 ? ? ? A9 ? ? ? D3 6B 01 09 CB 5F 0D 8B EB ? ? ? 54 ? ? ? F8 ? ? ? B4 ? ? ? 92 ? ? ? 12 ? ? ? 92 ? ? ? B8 28 01 08 4A ? ? ? 12 1F 01 09 6B E0 27 9F 1A C0 03 5F D6 E0 03 1F 2A C0 03 5F D6 ? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5",
        kGameLibrary
    );
    const auto actorList = pl::memory::resolveSignature(
        "? ? ? F9 ? ? ? ? ? ? ? F9 ? ? ? B4 ? ? ? 39 ? ? ? 36 ? ? ? F9 C0 03 5F D6 ? ? ? ? ? ? ? 52 ? ? ? F9 ? ? ? 72 ? ? ? B9 ? ? ? F9",
        kGameLibrary
    );
    const auto finish = pl::memory::resolveSignature(
        "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? F9 ? ? ? 1E",
        kGameLibrary
    );

    if (!localPlayer || !isPlayer || !actorList || !finish) {
        return false;
    }

    gLocalPlayerAddress = localPlayer;
    gIsPlayerAddress = isPlayer;
    gRuntimeActorListAddress = actorList;
    gFinishAddress = finish;
    gGetLocalPlayer = reinterpret_cast<GetLocalPlayerFn>(localPlayer);
    gActorIsPlayer = reinterpret_cast<ActorIsPlayerFn>(isPlayer);
    gGetRuntimeActorList = reinterpret_cast<RuntimeActorListFn>(actorList);
    return true;
}

void appendRing(std::vector<pl::modmenu::DrawCommand>& commands,
                float x, float y, float size, const dph::MarkerColor& color) {
    const float t = std::max(1.0f, kRingThickness);
    const std::uint32_t packed = packColor(color);
    const auto add = [&](float left, float top, float width, float height) {
        pl::modmenu::DrawCommand command{};
        command.type = pl::modmenu::DrawCommandType::RectFilled;
        command.x = left;
        command.y = top;
        command.w = width;
        command.h = height;
        command.color = packed;
        commands.push_back(std::move(command));
    };
    add(x - t, y - t, size + 2.0f * t, t);
    add(x - t, y + size, size + 2.0f * t, t);
    add(x - t, y, t, size);
    add(x + size, y, t, size);
}

std::string textureIdFor(std::int64_t actorId) {
    return "dph-head-" + std::to_string(actorId);
}

void refreshOverlay(void* renderContext) {
    if (renderContext == nullptr || gGetLocalPlayer == nullptr ||
        gGetRuntimeActorList == nullptr || gActorIsPlayer == nullptr) {
        return;
    }

    const void* client = readField<void*>(
        renderContext, kMinecraftUiRenderClientOffset
    );
    if (client == nullptr) {
        return;
    }

    void* localPlayer = gGetLocalPlayer(const_cast<void*>(client));
    if (localPlayer == nullptr) {
        return;
    }

    const void* level = readField<void*>(localPlayer, kActorLevelOffset);
    if (level == nullptr) {
        return;
    }

    const dph::Vec3 localPosition = actorPosition(localPlayer);
    const dph::Vec2 localRotation = actorRotation(localPlayer);
    const auto actors = gGetRuntimeActorList(level);

    ++gFrame;
    std::vector<pl::modmenu::DrawCommand> commands;
    commands.reserve(actors.size() * 5);

    const auto surface = pl::modmenu::getHudSurfaceSize();
    if (surface.width <= 0.0f || surface.height <= 0.0f) {
        return;
    }

    // Vanilla's locator bar is a short, bottom-middle HUD control. Bedrock's
    // public Preloader API does not expose its UIControl tree, so the Android
    // adapter positions the overlay within that vanilla layout region.
    const float barWidth = std::clamp(
        std::min(kDefaultBarWidth, surface.width * 0.65f), 80.0f, 360.0f
    );
    const dph::Rect bar{
        (surface.width - barWidth) * 0.5f,
        std::max(0.0f, surface.height - kDefaultBarBottomOffset),
        barWidth,
        5.0f
    };

    for (void* actor : actors) {
        if (actor == nullptr || actor == localPlayer || !gActorIsPlayer(actor)) {
            continue;
        }

        const auto position = actorPosition(actor);
        const std::int64_t actorId =
            static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(actor));

        dph::WaypointUpdate update;
        update.actorId = actorId;
        update.position = position;
        update.color = ringColorForActor(actorId);
        update.visible = true;
        update.frame = gFrame;
        gOverlay.applyWaypointUpdate(update);

        const auto skin = activeSkinImage(actor);
        if (skin.rgba != nullptr) {
            gOverlay.updatePlayerSkin(actorId, skin, gFrame);
        }
    }

    dph::LocatorOverlaySettings settings;
    settings.horizontalFovRadians = dph::kDefaultHorizontalFov;
    settings.nearHeadSize = 14.0f;
    settings.farHeadSize = 9.0f;
    settings.sizeFadeDistance = 128.0f;
    settings.ringThickness = kRingThickness;
    settings.showCardinals = false;

    const auto frame = gOverlay.buildFrame(
        bar,
        localPosition,
        localRotation.y * kDegreesToRadians,
        settings
    );

    for (const auto& marker : frame.markers) {
        if (marker.headPixels == nullptr) {
            continue;
        }

        const std::string imageId = textureIdFor(marker.actorId);
        const auto revision = gRegisteredTextures.find(marker.actorId);
        if (revision == gRegisteredTextures.end() ||
            revision->second != marker.textureRevision) {
            const auto bytes = std::span<const unsigned char>(
                marker.headPixels->data(), marker.headPixels->size()
            );
            if (pl::modmenu::registerImage(imageId, bytes, 64, 64)) {
                gRegisteredTextures[marker.actorId] = marker.textureRevision;
                gTextureIds[marker.actorId] = imageId;
            }
        }

        const auto registered = gRegisteredTextures.find(marker.actorId);
        if (registered == gRegisteredTextures.end()) {
            continue;
        }

        const float size = marker.placement.faceSize;
        const float x = marker.placement.centerX - size * 0.5f;
        const float y = marker.placement.centerY - size * 0.5f;
        appendRing(commands, x, y, size, marker.ringColor);

        pl::modmenu::DrawCommand image{};
        image.type = pl::modmenu::DrawCommandType::Image;
        image.x = x;
        image.y = y;
        image.w = size;
        image.h = size;
        image.imageId = imageId;
        commands.push_back(std::move(image));
    }

    gOverlay.prune(gFrame, 8);
    pl::modmenu::submitDrawCommands(kModuleId, commands);
}

void finishDetour(void* renderContext) {
    if (gEnabled.load(std::memory_order_acquire) &&
        !gInsideRender.exchange(true, std::memory_order_acq_rel)) {
        refreshOverlay(renderContext);
        gInsideRender.store(false, std::memory_order_release);
    }
    if (gFinishOriginal != nullptr) {
        gFinishOriginal(renderContext);
    }
}

} // namespace

class AndroidPlayerHeads {
public:
    static AndroidPlayerHeads& getInstance() {
        static AndroidPlayerHeads instance;
        return instance;
    }

    bool load(pl::mod::ModContext& context) {
        mContext = &context;
        const bool registered = pl::modmenu::ModuleBuilder(
            kModuleId, "Dynamic Player Heads"
        )
            .description("Replaces locator-bar dots with live player skin heads.")
            .modId(context.id())
            .defaultEnabled(true)
            .hideInHudEditor(true)
            .onToggle([](std::string_view, bool enabled) {
                gEnabled.store(enabled, std::memory_order_release);
                if (!enabled) {
                    std::vector<pl::modmenu::DrawCommand> empty;
                    pl::modmenu::submitDrawCommands(kModuleId, empty);
                }
            })
            .registerModule();

        if (!registered) {
            context.logger().error("Could not register Dynamic Player Heads in Preloader Mod Menu.");
            return false;
        }

        if (!resolveGameFunctions()) {
            context.logger().error(
                "Required 1.26.70 game signatures were not found. The HUD hook was not installed."
            );
            return false;
        }

        context.logger().info("Dynamic Player Heads Android adapter loaded for Bedrock 1.26.70 ARM64.");
        return true;
    }

    bool enable(pl::mod::ModContext& context) {
        gEnabled.store(true, std::memory_order_release);
        if (!gFinishHook.installed()) {
            gFinishHook = pl::memory::HookHandle(
                reinterpret_cast<void*>(gFinishAddress),
                reinterpret_cast<void*>(finishDetour),
                reinterpret_cast<void**>(&gFinishOriginal),
                pl::memory::HookPriority::Lowest
            );
        }

        if (!gFinishHook.installed()) {
            context.logger().error("Could not install the Android HUD finish hook.");
            return false;
        }
        return true;
    }

    bool disable(pl::mod::ModContext&) {
        gEnabled.store(false, std::memory_order_release);
        if (gFinishHook.installed()) {
            gFinishHook.reset();
        }
        gFinishOriginal = nullptr;
        gOverlay.clear();
        gRegisteredTextures.clear();
        gTextureIds.clear();
        std::vector<pl::modmenu::DrawCommand> empty;
        pl::modmenu::submitDrawCommands(kModuleId, empty);
        return true;
    }

    bool unload(pl::mod::ModContext&) {
        disable(*mContext);
        pl::modmenu::unregisterModule(kModuleId);
        mContext = nullptr;
        return true;
    }

private:
    pl::mod::ModContext* mContext{};
};

} // namespace dynamic_player_heads::android

PL_REGISTER_MOD(
    dynamic_player_heads::android::AndroidPlayerHeads,
    dynamic_player_heads::android::AndroidPlayerHeads::getInstance()
);
