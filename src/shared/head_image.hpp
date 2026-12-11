#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace dph {

inline constexpr std::size_t kSkinFacePixels = 8;
inline constexpr std::size_t kHeadTextureSize = 64;
inline constexpr std::size_t kHeadTextureBytes =
    kHeadTextureSize * kHeadTextureSize * 4;

using HeadPixels = std::array<std::uint8_t, kHeadTextureBytes>;

struct SkinImageView {
    const std::uint8_t* rgba = nullptr;
    std::size_t byteCount = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

/// Extracts the front 8x8 head face and alpha-composites the outer hat layer.
/// The output is enlarged to a 64x64 RGBA image for crisp HUD rendering.
inline bool extractHead(const SkinImageView& skin, HeadPixels& output) noexcept {
    if (skin.rgba == nullptr || skin.width < 64 || skin.width > 512 ||
        skin.width % 64 != 0) {
        return false;
    }

    const std::uint32_t scale = skin.width / 64;
    if (scale == 0 || skin.height < 32 * scale || skin.height > 1024) {
        return false;
    }

    const std::uint64_t requiredBytes =
        static_cast<std::uint64_t>(skin.width) *
        static_cast<std::uint64_t>(skin.height) * 4u;
    if (requiredBytes > skin.byteCount ||
        requiredBytes > static_cast<std::uint64_t>(
            std::numeric_limits<std::size_t>::max())) {
        return false;
    }

    output.fill(0);

    constexpr std::size_t upscale = kHeadTextureSize / kSkinFacePixels;
    const auto sampleLayer = [&](std::uint32_t atlasX,
                                 std::uint32_t atlasY,
                                 std::uint32_t faceX,
                                 std::uint32_t faceY,
                                 std::uint8_t* destination,
                                 bool composite) {
        const std::uint32_t sourceX =
            (atlasX + faceX) * scale + scale / 2;
        const std::uint32_t sourceY =
            (atlasY + faceY) * scale + scale / 2;
        const std::size_t sourceOffset =
            (static_cast<std::size_t>(sourceY) * skin.width + sourceX) * 4;
        const std::uint8_t* source = skin.rgba + sourceOffset;

        if (!composite) {
            std::copy_n(source, 4, destination);
            return;
        }

        const std::uint32_t alpha = source[3];
        if (alpha == 0) {
            return;
        }
        if (alpha == 255) {
            std::copy_n(source, 4, destination);
            return;
        }

        const std::uint32_t inverse = 255u - alpha;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const std::uint32_t blended =
                static_cast<std::uint32_t>(source[channel]) * alpha +
                static_cast<std::uint32_t>(destination[channel]) * inverse;
            destination[channel] =
                static_cast<std::uint8_t>((blended + 127u) / 255u);
        }
        const std::uint32_t outAlpha =
            alpha * 255u +
            static_cast<std::uint32_t>(destination[3]) * inverse;
        destination[3] =
            static_cast<std::uint8_t>((outAlpha + 127u) / 255u);
    };

    for (std::uint32_t y = 0; y < 8; ++y) {
        for (std::uint32_t x = 0; x < 8; ++x) {
            const std::size_t outputOffset =
                (static_cast<std::size_t>(y) * upscale * kHeadTextureSize +
                 static_cast<std::size_t>(x) * upscale) * 4;

            std::array<std::uint8_t, 4> pixel{};
            sampleLayer(8, 8, x, y, pixel.data(), false);
            // Legacy 64x32 skins do not contain the outer head layer; the
            // same atlas coordinates belong to the body/leg area there.
            if (skin.height >= 64u * scale) {
                sampleLayer(40, 8, x, y, pixel.data(), true);
            }

            for (std::size_t dy = 0; dy < upscale; ++dy) {
                for (std::size_t dx = 0; dx < upscale; ++dx) {
                    const std::size_t offset =
                        outputOffset + (dy * kHeadTextureSize + dx) * 4;
                    std::copy(pixel.begin(), pixel.end(), output.begin() +
                              static_cast<std::ptrdiff_t>(offset));
                }
            }
        }
    }

    return true;
}

} // namespace dph
