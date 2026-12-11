#pragma once

#include "head_image.hpp"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <utility>

namespace dph {

inline std::uint64_t hashHead(const HeadPixels& pixels) noexcept {
    // FNV-1a: only changed head pixels cause a texture refresh.
    std::uint64_t hash = 14695981039346656037ull;
    for (const std::uint8_t byte : pixels) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}

template <typename PlayerKey, typename Hash = std::hash<PlayerKey>,
          typename Equal = std::equal_to<PlayerKey>>
class HeadCache {
public:
    struct Entry {
        HeadPixels pixels{};
        std::uint64_t hash = 0;
        std::uint64_t lastSeenFrame = 0;
        std::uint64_t textureRevision = 0;
    };

    /// Updates a player's head when active skin-head pixels change.
    /// Returns true for a newly-created or changed cache entry.
    bool update(const PlayerKey& key, const SkinImageView& skin,
                std::uint64_t frame) {
        HeadPixels next{};
        if (!extractHead(skin, next)) {
            return false;
        }

        const std::uint64_t nextHash = hashHead(next);
        auto it = mEntries.find(key);
        if (it == mEntries.end()) {
            Entry entry;
            entry.pixels = std::move(next);
            entry.hash = nextHash;
            entry.lastSeenFrame = frame;
            entry.textureRevision = 1;
            mEntries.emplace(key, std::move(entry));
            return true;
        }

        Entry& entry = it->second;
        entry.lastSeenFrame = frame;
        if (entry.hash == nextHash) {
            return false;
        }

        entry.pixels = std::move(next);
        entry.hash = nextHash;
        ++entry.textureRevision;
        return true;
    }

    const Entry* find(const PlayerKey& key) const {
        const auto it = mEntries.find(key);
        return it == mEntries.end() ? nullptr : &it->second;
    }

    /// Removes players not observed within the supplied frame window.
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

    bool erase(const PlayerKey& key) noexcept {
        return mEntries.erase(key) != 0;
    }

    void clear() noexcept { mEntries.clear(); }
    std::size_t size() const noexcept { return mEntries.size(); }

private:
    std::unordered_map<PlayerKey, Entry, Hash, Equal> mEntries;
};

} // namespace dph
