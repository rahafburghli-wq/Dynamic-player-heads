# Native integration status

This file records verified integration points and why the current core-only commit is not packaged as an installable mod.

## Verified implementation references

### Dynamic skin pixels

The open-source [BedrockTools](https://github.com/QYCottage/BedrockTools) project contains an Android skin reader and a chat-head extractor. Its skin reader follows the active player's in-memory Player::mSkin reference to the SerializedSkinImpl image. Its head extractor samples the front face at atlas coordinates (8, 8) and composites the outer head/hat face at (40, 8). The shared implementation in this repository was written independently around that documented atlas layout; BedrockTools is a reference, not a copied module.

### Windows HUD integration

The [LeviLamina](https://github.com/LiteLDev/LeviLamina) client SDK exposes:

- AfterUIRenderEvent / MinecraftUIRenderContext for a post-UI overlay.
- ScreenView::mCustomRendererControls and UIControl::mCachedPosition / mSize for identifying and bounding custom HUD controls.
- Level::getPlayerLocationReceiver() and PlayerLocationReceiver::mCurrentPlayerLocationData, which store server-provided player locations keyed by ActorUniqueID.
- Player::mSkin and SerializedSkinRef for reading active skin data.

The Mojang bedrock-samples HUD definition identifies the custom control as `locator_bar` (`locator_bar@locator_bar`). The vanilla HudLocatorBarRenderer::render method is marked non-linkable in Lamium's research notes. The Windows implementation should therefore use the outer UI-render event and the locator control's live bounds rather than assume a direct hook into that renderer.

The client marker list should be derived from the server-provided location data and matched to actors by ActorUniqueID. This avoids drawing markers for arbitrary client-visible actors that the server has not supplied to the locator system. The `LocatorBarWaypointPayload` also carries a `ServerWaypoint::Payload`; its optional `mActorID`, `mColor`, `mWorldPosition`, and `mIsVisible` fields provide the authoritative actor-to-color mapping. The adapter should cache partial updates by actor ID and retain the ring color supplied by the server rather than inventing a local color.

### Platform and version gates

- Android: LeviLauncher loads ARM64 native .levipack packages through Preloader Android. The target build needs a version-validated libminecraftpe.so for signature and layout validation. No matching target binary was present in the available uploads when this status was written.
- Windows: LeviLauncher Windows client mods use the LeviLamina client SDK and an x64 native DLL. The official LeviLamina xmake package feed checked for this project currently lists 26.60.x SDK packages through 26.60.14; it does not list 26.70.x. The requested Bedrock 1.26.70.3 client must not be paired with a 26.60.x DLL.

## Remaining native work

1. Validate Android libminecraftpe.so signatures and in-memory offsets against the exact game build.
2. Add the Android HUD-frame integration and obtain the locator control bounds without relying on guessed screen coordinates.
3. Implement the Windows AfterUIRenderEvent adapter using the server's player-location receiver and active player skin data.
4. Verify the source of each vanilla locator marker's ring color and preserve it around the generated head.
5. Add the optional cardinal labels to both native renderers.
6. Build and test both native packages against matching client versions before creating a release.

Until those checks pass, the repository intentionally contains no fake .levipack, no placeholder DLL, and no release claiming support for 1.26.70.3.
