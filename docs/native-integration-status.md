# Native integration status

This document separates the tested shared implementation from the still-unfinished, game-version-specific native adapters.

## Shared implementation: complete and CI-tested

The platform-independent layer now includes:

- **head_image.hpp:** extracts the front face from the active skin atlas and composites the outer hat layer; classic 64x32 skins do not misread body pixels as a hat.
- **head_cache.hpp:** caches per-actor head pixels and increments a texture revision only when the extracted pixels change.
- **waypoint_cache.hpp:** stores partial server waypoint updates without losing the authoritative server color, position, or visibility state.
- **locator_math.hpp:** projects markers into the locator bar, scales heads uniformly by distance, and optionally calculates N/E/S/W positions.
- **locator_overlay.hpp:** joins server waypoint records to active skin snapshots by ActorUniqueID and produces renderer-neutral draw commands.

The overlay intentionally does not invent markers: a marker is emitted only when the server has supplied its visible state, position, and color and a matching active-player skin is available. The renderer receives the original server color for the ring. The adapter should consume frame pixel pointers synchronously; they remain valid until the overlay cache is mutated.

**CI status:** GitHub Actions run [#7](https://github.com/rahafburghli-wq/Dynamic-player-heads/actions/runs/48793596162) passed both the Ubuntu and Windows jobs, including configure, compile, and the complete core test suite. This verifies the shared C++ core, not an injected game client or an installable mod.

## Verified engine integration references

### Skin pixels

The open-source [BedrockTools](https://github.com/QYCottage/BedrockTools) project documents a client-side skin reader and head extractor. The shared implementation here was written independently around the documented Bedrock skin atlas layout: front face at (8, 8), outer head/hat face at (40, 8).

### Windows HUD integration

The upstream [LeviLamina source](https://github.com/LiteLDev/LeviLamina) currently exposes these relevant integration points in its 26.60.14-era headers:

- [AfterUIRenderEvent](https://github.com/LiteLDev/LeviLamina/blob/497c0cb1d21bfadb6d13aeff3028ed828fbea0f5/src/client/common/ll/api/event/render/UIRenderEvent.h) exposes the active ScreenView and MinecraftUIRenderContext after the UI render pass.
- [ScreenView](https://github.com/LiteLDev/LeviLamina/blob/497c0cb1d21bfadb6d13aeff3028ed828fbea0f5/src/client/common/mc/client/gui/screens/ScreenView.h) contains mCustomRendererControls; [MinecraftUIRenderContext](https://github.com/LiteLDev/LeviLamina/blob/497c0cb1d21bfadb6d13aeff3028ed828fbea0f5/src/client/common/mc/client/renderer/screen/MinecraftUIRenderContext.h) exposes drawImage, drawRectangle, and fillRectangle.
- [PlayerLocationReceiver](https://github.com/LiteLDev/LeviLamina/blob/497c0cb1d21bfadb6d13aeff3028ed828fbea0f5/src/common/common/mc/world/level/PlayerLocationReceiver.h) stores server-provided player locations keyed by ActorUniqueID.
- [ServerWaypoint::Payload](https://github.com/LiteLDev/LeviLamina/blob/497c0cb1d21bfadb6d13aeff3028ed828fbea0f5/src/common/common/mc/world/ServerWaypoint.h) carries optional actor ID, world position, visibility, and color values.
- [Player](https://github.com/LiteLDev/LeviLamina/blob/497c0cb1d21bfadb6d13aeff3028ed828fbea0f5/src/common/common/mc/world/actor/player/Player.h) has an owned SerializedSkinRef; [SerializedSkinImpl](https://github.com/LiteLDev/LeviLamina/blob/497c0cb1d21bfadb6d13aeff3028ed828fbea0f5/src/common/common/mc/world/actor/player/SerializedSkinImpl.h) exposes its SkinImage data.

The Windows adapter should use the post-UI event and the live locator control bounds, not a guessed screen rectangle or a direct hook to a non-linkable vanilla locator renderer. It must translate the server waypoint payloads and active-player skin image data into the shared overlay's inputs, then upload/draw the generated heads. Texture creation/upload and runtime control discovery have not yet been validated in-game.

## Target-version gates

The intended game target is Bedrock **1.26.70.3**. Do not ship a DLL or .levipack built against different engine layouts and label it compatible.

- **Windows:** the latest official LeviLamina release currently available is [v26.60.14](https://github.com/LiteLDev/LeviLamina/releases/tag/v26.60.14), published December 7, 2026. The separate [LeviLamina 1.26.70 port status](https://github.com/rahafburghli-wq/Levilamina-update-/blob/main/PORTING_STATUS.md) reports that matching stable 1.26.70 client/server runtime data and generated bindings are not yet available. A 26.60.x DLL must not be paired with 1.26.70.3.
- **Android:** a version-validated 1.26.70.3 libminecraftpe.so is needed to validate signatures, offsets, and the HUD render integration. Without it, an ARM64 .levipack would be an unverified binary.

## Remaining native work

1. Complete the LeviLamina 1.26.70 port and obtain generated client bindings/runtime data for the exact Windows client build.
2. Implement and compile the Windows AfterUIRenderEvent adapter, locator control discovery, active skin extraction, texture upload, and draw path against those matching bindings.
3. Obtain the exact Android 1.26.70.3 client binary, validate the HUD and skin access points, and implement the ARM64 adapter.
4. Test in a real multiplayer session: different player skins, outer hat layers, partial waypoint updates, visibility changes, distance scaling, and server-provided marker colors.
5. Package and publish only after both platform builds and in-game tests pass.

Until those gates pass, this repository contains the tested shared core only: no placeholder DLL, no fake .levipack, and no release claiming 1.26.70.3 support.
