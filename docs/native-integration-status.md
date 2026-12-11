# Native integration status

## Shared C++ core

Implemented and CI-tested:

- Extracts the front 8x8 skin face and composites the outer hat layer.
- Supports classic 64x32 skins without treating body pixels as the hat.
- Caches head pixels by ActorUniqueID and refreshes the texture revision only when pixels change.
- Retains partial waypoint position/color/visibility updates.
- Projects locator markers into the horizontal view arc and scales heads uniformly with distance.
- Produces renderer-neutral marker commands with the authoritative marker ring color.

[Shared core CI run #7](https://github.com/rahafburghli-wq/Dynamic-player-heads/actions/runs/48793596162) passed both Ubuntu and Windows configure, compile, and tests.

## Windows: LeviLamina 26.60.14 client

The Windows adapter uses the published LeviLamina client APIs:

- `AfterUIRenderEvent` and `MinecraftUIRenderContext` for drawing after the HUD UI.
- `ScreenView::mVisualTree` and `VisualTree::mRootControl` to find the actual `locator_bar` UI control and its live bounds.
- `Level::getPlayerLocationReceiver()` for server-fed player locations keyed by ActorUniqueID.
- `Level::mPlayerListManager` and `PlayerListEntry::mColor` for each player's color.
- `Player::mSkin`, `SerializedSkinRef`, and `SerializedSkinImpl::mSkinImage` for the active skin pixel data.

The Windows workflow pins the LeviLamina dependency to 26.60.14 and builds a client-only x64 native mod. Runtime testing in a real 26.60.14 client is still required before calling the Windows package game-tested.

## Android: Bedrock 1.26.70 ARM64

Android is a separate Preloader-native build. The intended package targets Bedrock 1.26.70 only. Skin extraction follows the current Bedrock skin atlas layout: front face at (8, 8) with the outer head/hat layer at (40, 8).

Android runtime signature/layout verification against the exact 1.26.70 `libminecraftpe.so` is still required. The project must not silently reuse the Windows LeviLamina DLL or claim Android runtime testing based solely on CI compilation.

## Release gates

1. Both native workflows pass.
2. Test with at least two remote players who have different skins and outer hat layers.
3. Verify exact ring color, visibility, off-screen culling, distance scaling, and skin changes.
4. Test both mobile touch and Windows UI scaling.
5. Publish platform-specific packages only after those tests.
