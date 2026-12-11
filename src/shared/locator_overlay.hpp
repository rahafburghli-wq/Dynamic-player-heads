#pragma once

#include "head_cache.hpp"
#include "locator_math.hpp"
#include "waypoint_cache.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace dph {

/// Renderer-independent settings for the player-head locator overlay.
struct LocatorOverlaySettings {
    float horizontalFovRadians = kDefaultHorizontalFov;
    float nearHeadSize = 14.0f;
    float farHeadSize = 9.0f;
    float sizeFadeDistance = 128.0f;
    float ringThickness = 1.5f;
    bool showCardinals = false;
};

/// One ready-to-render marker. The ring color is copied from the server's
/// waypoint data; the texture is the cached, composited active player skin.
struct HeadMarkerDrawCommand {
    std::int64_t actorId = 0;
    MarkerColor ringColor{};
    MarkerPlacement placement{};
    const HeadPixels* headPixels = nullptr;
    std::uint64_t textureRevision = 0;
};

struct LocatorOverlayFrame {
    std::vector<HeadMarkerDrawCommand> markers;
    std::array<CardinalPosition, 4> cardinals{};
    bool hasCardinals = false;
};

/// Joins authoritative locator waypoints to active player skins and produces
/// stable, renderer-ready draw commands. Platform adapters only need to feed
/// waypoint updates, skin snapshots, bar bounds, local position, and camera yaw.
///
/// The headPixels pointers in a returned frame remain valid until the overlay
/// cache is mutated (skin update, removePlayer, prune, or clear). Consume the
/// frame synchronously during the current render pass.
class DynamicPlayerHeadOverlay {
public:
    bool applyWaypointUpdate(const WaypointUpdate& update) {
        return mWaypoints.apply(update);
    }

    /// Returns true only when a new or changed skin head needs a texture upload.
    bool updatePlayerSkin(std::int64_t actorId, const SkinImageView& skin,
                          std::uint64_t frame) {
        return mHeads.update(actorId, skin, frame);
    }

    LocatorOverlayFrame buildFrame(
        const Rect& bar,
        const Vec3& localPosition,
        float cameraYawRadians,
        const LocatorOverlaySettings& settings = {}) const {

        LocatorOverlayFrame frame;
        if (settings.showCardinals) {
            frame.cardinals = projectCardinals(
                bar, cameraYawRadians, settings.horizontalFovRadians);
            frame.hasCardinals = true;
        }

        mWaypoints.forEach([&](std::int64_t actorId,
                               const CachedWaypoint& waypoint) {
            if (!waypoint.visible || !waypoint.hasPosition ||
                !waypoint.hasColor) {
                return;
            }

            const auto* head = mHeads.find(actorId);
            if (head == nullptr) {
                return;
            }

            const MarkerPlacement placement = projectMarker(
                bar, localPosition, waypoint.position, cameraYawRadians,
                settings.horizontalFovRadians, settings.nearHeadSize,
                settings.farHeadSize, settings.sizeFadeDistance,
                settings.ringThickness);
            if (!placement.visible) {
                return;
            }

            frame.markers.push_back(HeadMarkerDrawCommand{
                actorId, waypoint.color, placement, &head->pixels,
                head->textureRevision
            });
        });

        // Unordered-map iteration order must not make draw order flicker.
        std::sort(frame.markers.begin(), frame.markers.end(),
                  [](const HeadMarkerDrawCommand& lhs,
                     const HeadMarkerDrawCommand& rhs) {
                      return lhs.actorId < rhs.actorId;
                  });
        return frame;
    }

    void prune(std::uint64_t currentFrame, std::uint64_t keepFrames) {
        mWaypoints.prune(currentFrame, keepFrames);
        mHeads.prune(currentFrame, keepFrames);
    }

    bool removePlayer(std::int64_t actorId) {
        const bool removedWaypoint = mWaypoints.erase(actorId);
        const bool removedHead = mHeads.erase(actorId);
        return removedWaypoint || removedHead;
    }

    void clear() noexcept {
        mWaypoints.clear();
        mHeads.clear();
    }

private:
    WaypointCache mWaypoints;
    HeadCache<std::int64_t> mHeads;
};

} // namespace dph
