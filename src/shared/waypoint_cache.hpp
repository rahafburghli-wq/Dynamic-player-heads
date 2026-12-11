#pragma once

#include "locator_math.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>

namespace dph {

struct MarkerColor {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    friend constexpr bool operator==(const MarkerColor& lhs,
                                     const MarkerColor& rhs) noexcept {
        return lhs.r == rhs.r && lhs.g == rhs.g &&
               lhs.b == rhs.b && lhs.a == rhs.a;
    }
};

struct WaypointUpdate {
    std::int64_t actorId = 0;
    std::optional<Vec3> position;
    std::optional<MarkerColor> color;
    std::optional<bool> visible;
    std::uint64_t frame = 0;
};

struct CachedWaypoint {
    Vec3 position{};
    MarkerColor color{};
    bool hasPosition = false;
    bool hasColor = false;
    bool visible = true;
    std::uint64_t lastSeenFrame = 0;
};

/// Stores server-provided locator-bar metadata. Partial packet updates keep
/// prior fields so color-only or visibility-only updates do not erase state.
/// Markers without a server-supplied color are never drawable.
class WaypointCache {
public:
    bool apply(const WaypointUpdate& update) {
        auto [it, inserted] = mEntries.try_emplace(update.actorId);
        auto& entry = it->second;
        if (update.position) {
            entry.position = *update.position;
            entry.hasPosition = true;
        }
        if (update.color) {
            entry.color = *update.color;
            entry.hasColor = true;
        }
        if (update.visible) {
            entry.visible = *update.visible;
        }
        entry.lastSeenFrame = update.frame;
        return inserted;
    }

    const CachedWaypoint* find(std::int64_t actorId) const noexcept {
        const auto it = mEntries.find(actorId);
        return it == mEntries.end() ? nullptr : &it->second;
    }

    bool drawable(std::int64_t actorId) const noexcept {
        const auto* entry = find(actorId);
        return entry && entry->visible && entry->hasPosition && entry->hasColor;
    }

    void prune(std::uint64_t currentFrame, std::uint64_t keepFrames) {
        for (auto it = mEntries.begin(); it != mEntries.end();) {
            const bool expired = currentFrame >= it->second.lastSeenFrame &&
                currentFrame - it->second.lastSeenFrame > keepFrames;
            if (expired) {
                it = mEntries.erase(it);
            } else {
                ++it;
            }
        }
    }

    /// Visits cached server waypoints without exposing the container itself.
    template <typename Visitor>
    void forEach(Visitor&& visitor) const {
        for (const auto& item : mEntries) {
            visitor(item.first, item.second);
        }
    }

    bool erase(std::int64_t actorId) noexcept {
        return mEntries.erase(actorId) != 0;
    }

    std::size_t size() const noexcept { return mEntries.size(); }

    void clear() noexcept { mEntries.clear(); }
    std::size_t size() const noexcept { return mEntries.size(); }

private:
    std::unordered_map<std::int64_t, CachedWaypoint> mEntries;
};

} // namespace dph
