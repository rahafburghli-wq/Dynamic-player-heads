#include "shared/head_cache.hpp"
#include "shared/locator_math.hpp"
#include "shared/waypoint_cache.hpp"
#include "shared/locator_overlay.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

std::array<std::uint8_t, 64 * 64 * 4> makeSkin() {
    std::array<std::uint8_t, 64 * 64 * 4> skin{};
    for (std::uint32_t y = 8; y < 16; ++y) {
        for (std::uint32_t x = 8; x < 16; ++x) {
            const std::size_t offset = (y * 64u + x) * 4u;
            skin[offset + 0] = 255;
            skin[offset + 1] = 0;
            skin[offset + 2] = 0;
            skin[offset + 3] = 255;
        }
        for (std::uint32_t x = 40; x < 48; ++x) {
            const std::size_t offset = (y * 64u + x) * 4u;
            skin[offset + 0] = 0;
            skin[offset + 1] = 0;
            skin[offset + 2] = 255;
            skin[offset + 3] = 128;
        }
    }
    return skin;
}

void testSkinExtractionAndHatComposite() {
    auto skin = makeSkin();
    dph::HeadPixels head{};
    const dph::SkinImageView view{skin.data(), skin.size(), 64, 64};
    require(dph::extractHead(view, head), "valid 64x64 skin should extract");

    // Red base blended with a 50%-alpha blue hat pixel.
    require(head[0] >= 126 && head[0] <= 128, "hat composite red channel");
    require(head[1] == 0, "hat composite green channel");
    require(head[2] >= 127 && head[2] <= 129, "hat composite blue channel");
    require(head[3] == 255, "opaque base face stays opaque");

    dph::SkinImageView invalid{skin.data(), 64, 64, 64};
    require(!dph::extractHead(invalid, head), "truncated skin must be rejected");
}

void testLegacySkinHasNoHatLayer() {
    std::array<std::uint8_t, 64 * 32 * 4> skin{};
    for (std::uint32_t y = 8; y < 16; ++y) {
        for (std::uint32_t x = 8; x < 16; ++x) {
            const std::size_t offset = (y * 64u + x) * 4u;
            skin[offset + 0] = 220;
            skin[offset + 1] = 30;
            skin[offset + 2] = 30;
            skin[offset + 3] = 255;
        }
        // This atlas region is not a hat on a 64x32 skin.
        for (std::uint32_t x = 40; x < 48; ++x) {
            const std::size_t offset = (y * 64u + x) * 4u;
            skin[offset + 0] = 0;
            skin[offset + 1] = 0;
            skin[offset + 2] = 255;
            skin[offset + 3] = 255;
        }
    }

    dph::HeadPixels head{};
    const dph::SkinImageView view{skin.data(), skin.size(), 64, 32};
    require(dph::extractHead(view, head), "valid legacy 64x32 skin should extract");
    require(head[0] == 220 && head[1] == 30 && head[2] == 30,
            "legacy skin must not read body atlas pixels as a hat");
}

void testDynamicSkinCache() {
    auto skin = makeSkin();
    dph::HeadCache<std::string> cache;
    const dph::SkinImageView view{skin.data(), skin.size(), 64, 64};

    require(cache.update("player-A", view, 1), "first skin creates cache entry");
    const auto* first = cache.find("player-A");
    require(first != nullptr && first->textureRevision == 1, "initial revision");

    require(!cache.update("player-A", view, 2), "unchanged head should not re-upload");
    require(cache.find("player-A")->textureRevision == 1, "revision stable on unchanged pixels");

    // Mutate one pixel in the front-face atlas to simulate a skin change.
    const std::size_t changed = (8u * 64u + 8u) * 4u;
    skin[changed + 0] = 20;
    skin[changed + 1] = 220;
    skin[changed + 2] = 20;
    const dph::SkinImageView changedView{skin.data(), skin.size(), 64, 64};
    require(cache.update("player-A", changedView, 3), "changed skin updates cache");
    require(cache.find("player-A")->textureRevision == 2, "skin revision increments");

    cache.prune(20, 4);
    require(cache.size() == 0, "stale player cache entry is pruned");
}

void testLocatorProjection() {
    const dph::Rect bar{100.0f, 20.0f, 400.0f, 16.0f};
    const dph::Vec3 local{0.0f, 64.0f, 0.0f};
    // +Z is south, so yaw zero faces this target.
    const dph::Vec3 ahead{0.0f, 64.0f, 30.0f};
    const auto center = dph::projectMarker(bar, local, ahead, 0.0f);

    require(center.visible, "player straight ahead should appear");
    require(std::abs(center.centerX - 300.0f) < 0.01f, "straight ahead is centered");
    require(std::abs(center.centerY - 28.0f) < 0.01f, "marker vertically centered");

    const float sixtyDegrees = dph::kPi / 3.0f;
    const dph::Vec3 eastEdge{
        std::sin(sixtyDegrees) * 20.0f,
        64.0f,
        std::cos(sixtyDegrees) * 20.0f
    };
    const auto atEastEdge = dph::projectMarker(bar, local, eastEdge, 0.0f);
    require(atEastEdge.visible, "player at east horizontal FOV edge should appear");
    require(std::abs(atEastEdge.centerX - 100.0f) < 0.1f,
            "east FOV edge maps to left side of the bar");

    const dph::Vec3 westEdge{
        -std::sin(sixtyDegrees) * 20.0f,
        64.0f,
        std::cos(sixtyDegrees) * 20.0f
    };
    const auto atWestEdge = dph::projectMarker(bar, local, westEdge, 0.0f);
    require(atWestEdge.visible, "player at west horizontal FOV edge should appear");
    require(std::abs(atWestEdge.centerX - 500.0f) < 0.1f,
            "west FOV edge maps to right side of the bar");

    const dph::Vec3 outside{
        std::sin(sixtyDegrees + 0.1f) * 20.0f,
        64.0f,
        std::cos(sixtyDegrees + 0.1f) * 20.0f
    };
    require(!dph::projectMarker(bar, local, outside, 0.0f).visible,
            "player outside horizontal FOV should not appear");

    const auto nearHead = dph::projectMarker(bar, local, ahead, 0.0f,
                                              dph::kDefaultHorizontalFov, 14.0f, 9.0f, 100.0f);
    const dph::Vec3 farAhead{0.0f, 64.0f, 120.0f};
    const auto farHead = dph::projectMarker(bar, local, farAhead, 0.0f,
                                             dph::kDefaultHorizontalFov, 14.0f, 9.0f, 100.0f);
    require(nearHead.faceSize > farHead.faceSize,
            "farther player heads should scale down uniformly");
    require(std::abs(farHead.faceSize - 9.0f) < 0.01f,
            "far head reaches configured minimum size");
}

void testWaypointCachePreservesServerColor() {
    dph::WaypointCache cache;
    const dph::MarkerColor serverColor{20, 80, 230, 255};
    dph::WaypointUpdate initial;
    initial.actorId = 42;
    initial.position = dph::Vec3{10.0f, 64.0f, 20.0f};
    initial.color = serverColor;
    initial.visible = true;
    initial.frame = 1;

    require(cache.apply(initial), "first server waypoint creates cache entry");
    require(cache.drawable(42), "complete visible waypoint is drawable");
    require(cache.find(42)->color == serverColor, "exact server marker color is retained");

    dph::WaypointUpdate positionOnly;
    positionOnly.actorId = 42;
    positionOnly.position = dph::Vec3{11.0f, 64.0f, 21.0f};
    positionOnly.frame = 2;
    cache.apply(positionOnly);
    require(cache.find(42)->color == serverColor,
            "position-only update must preserve the server ring color");

    dph::WaypointUpdate hide;
    hide.actorId = 42;
    hide.visible = false;
    hide.frame = 3;
    cache.apply(hide);
    require(!cache.drawable(42), "invisible server waypoint must not be drawn");

    dph::WaypointUpdate colorOnly;
    colorOnly.actorId = 77;
    colorOnly.color = dph::MarkerColor{200, 40, 50, 255};
    colorOnly.frame = 4;
    cache.apply(colorOnly);
    require(!cache.drawable(77), "color without an authoritative position is not drawable");

    cache.prune(20, 4);
    require(cache.size() == 0, "expired server waypoints are removed");
}

void testCardinalPositions() {
    const dph::Rect bar{0.0f, 0.0f, 600.0f, 18.0f};
    const auto southFacing = dph::projectCardinals(bar, 0.0f);
    require(southFacing[static_cast<std::size_t>(dph::Cardinal::South)].visible,
            "south label visible when facing south");
    require(!southFacing[static_cast<std::size_t>(dph::Cardinal::East)].visible,
            "east label outside a 120-degree view when facing south");

    const auto eastFacing = dph::projectCardinals(bar, -dph::kPi * 0.5f);
    require(eastFacing[static_cast<std::size_t>(dph::Cardinal::East)].visible,
            "east label visible when facing east");
    require(std::abs(eastFacing[static_cast<std::size_t>(dph::Cardinal::East)].x - 300.0f) < 0.01f,
            "facing cardinal label centers on bar");
}


void testDynamicOverlayBuildsServerColoredHeadMarkers() {
    auto skin = makeSkin();
    const dph::SkinImageView skinView{skin.data(), skin.size(), 64, 64};
    dph::DynamicPlayerHeadOverlay overlay;

    dph::WaypointUpdate waypoint;
    waypoint.actorId = 42;
    waypoint.position = dph::Vec3{0.0f, 64.0f, 30.0f};
    waypoint.color = dph::MarkerColor{20, 80, 230, 255};
    waypoint.visible = true;
    waypoint.frame = 1;
    require(overlay.applyWaypointUpdate(waypoint),
            "first authoritative waypoint is inserted");
    require(overlay.updatePlayerSkin(42, skinView, 1),
            "first active player skin creates a head texture");

    const dph::Rect bar{100.0f, 20.0f, 400.0f, 16.0f};
    const dph::Vec3 local{0.0f, 64.0f, 0.0f};
    dph::LocatorOverlaySettings settings;
    settings.showCardinals = true;

    auto frame = overlay.buildFrame(bar, local, 0.0f, settings);
    require(frame.markers.size() == 1,
            "a waypoint with a matching active skin produces one marker");
    const auto& marker = frame.markers.front();
    require(marker.actorId == 42, "marker is matched by ActorUniqueID");
    require(marker.headPixels != nullptr, "marker carries cached head pixels");
    require(marker.textureRevision == 1, "initial texture revision is exposed");
    require(marker.ringColor == dph::MarkerColor{20, 80, 230, 255},
            "marker preserves the exact server-supplied ring color");
    require(marker.placement.visible, "marker is projected into the locator bar");
    require(std::abs(marker.placement.centerX - 300.0f) < 0.01f,
            "straight-ahead player is centered in the bar");
    require(frame.hasCardinals, "optional compass labels are included when enabled");
    require(frame.cardinals[static_cast<std::size_t>(dph::Cardinal::South)].visible,
            "south compass label is visible when facing south");

    dph::WaypointUpdate positionOnly;
    positionOnly.actorId = 42;
    positionOnly.position = dph::Vec3{0.0f, 64.0f, 40.0f};
    positionOnly.frame = 2;
    overlay.applyWaypointUpdate(positionOnly);
    frame = overlay.buildFrame(bar, local, 0.0f, settings);
    require(frame.markers.size() == 1, "partial waypoint updates retain the marker");
    require(frame.markers.front().ringColor == waypoint.color.value(),
            "position-only packet retains the original server ring color");

    const std::size_t changed = (8u * 64u + 8u) * 4u;
    skin[changed + 0] = 20;
    skin[changed + 1] = 220;
    skin[changed + 2] = 20;
    const dph::SkinImageView changedSkin{skin.data(), skin.size(), 64, 64};
    require(overlay.updatePlayerSkin(42, changedSkin, 3),
            "changed active skin triggers a texture update");
    frame = overlay.buildFrame(bar, local, 0.0f, settings);
    require(frame.markers.front().textureRevision == 2,
            "renderer can detect the new skin texture revision");
}

void testDynamicOverlayDoesNotInventOrKeepStaleMarkers() {
    auto skin = makeSkin();
    const dph::SkinImageView skinView{skin.data(), skin.size(), 64, 64};
    dph::DynamicPlayerHeadOverlay overlay;

    dph::WaypointUpdate waypoint;
    waypoint.actorId = 100;
    waypoint.position = dph::Vec3{0.0f, 64.0f, 25.0f};
    waypoint.color = dph::MarkerColor{220, 40, 50, 255};
    waypoint.visible = true;
    waypoint.frame = 1;
    overlay.applyWaypointUpdate(waypoint);

    const dph::Rect bar{0.0f, 0.0f, 300.0f, 18.0f};
    const dph::Vec3 local{0.0f, 64.0f, 0.0f};
    require(overlay.buildFrame(bar, local, 0.0f).markers.empty(),
            "a waypoint without its player's skin is not drawn as a fake head");

    require(overlay.updatePlayerSkin(100, skinView, 2),
            "skin can arrive after the locator waypoint");
    require(overlay.buildFrame(bar, local, 0.0f).markers.size() == 1,
            "late skin arrival makes the existing server marker drawable");

    dph::WaypointUpdate hide;
    hide.actorId = 100;
    hide.visible = false;
    hide.frame = 3;
    overlay.applyWaypointUpdate(hide);
    require(overlay.buildFrame(bar, local, 0.0f).markers.empty(),
            "server-hidden marker is not drawn");

    dph::WaypointUpdate show;
    show.actorId = 100;
    show.visible = true;
    show.position = dph::Vec3{50.0f, 64.0f, 0.0f};
    show.frame = 4;
    overlay.applyWaypointUpdate(show);
    require(overlay.buildFrame(bar, local, 0.0f).markers.empty(),
            "players outside the horizontal field of view are not drawn");

    require(overlay.removePlayer(100), "player removal clears its waypoint and skin");
    require(overlay.buildFrame(bar, local, 0.0f).markers.empty(),
            "removed player cannot leave a stale locator head");
}

} // namespace

int main() {
    testSkinExtractionAndHatComposite();
    testLegacySkinHasNoHatLayer();
    testDynamicSkinCache();
    testLocatorProjection();
    testWaypointCachePreservesServerColor();
    testCardinalPositions();
    testDynamicOverlayBuildsServerColoredHeadMarkers();
    testDynamicOverlayDoesNotInventOrKeepStaleMarkers();
    std::cout << "All Dynamic Player Heads core tests passed.\n";
    return 0;
}
