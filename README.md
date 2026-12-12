# Dynamic Player Heads

A native Minecraft Bedrock client mod that replaces vanilla player locator-bar dots with the matching player's active skin head, including the outer hat layer, while preserving the server/player-list marker color as a ring.

## Platform targets

- **Android:** Bedrock 1.26.70 / LeviLauncher profile 1.26.70.03, ARM64, packaged for LeviLauncher/Preloader Android.
- **Windows:** LeviLamina client 26.60.14 (Bedrock 1.26.60), x64.

The Android manifest explicitly accepts both version strings, since LeviLauncher compares the complete profile version.

The platform-independent head extraction, skin cache, server waypoint cache, marker projection, and automated tests live in `src/shared`.

## Shared core status

The complete CMake test suite passed on both Ubuntu and Windows in [GitHub Actions run #7](https://github.com/rahafburghli-wq/Dynamic-player-heads/actions/runs/48793596162).

## Windows status

The Windows adapter is wired to LeviLamina's `AfterUIRenderEvent`. It finds the live `locator_bar` control in the current UI control tree, reads player positions from the client level's server-fed `PlayerLocationReceiver`, gets the player color from `PlayerListManager`, reads the active `Player::mSkin` image, and draws the generated head plus color ring with `MinecraftUIRenderContext`.

A GitHub Actions workflow builds it against the pinned LeviLamina 26.60.14 client SDK and packages the native mod directory.

## Android status

Android is built separately for Bedrock 1.26.70 / profile 1.26.70.03. The Android adapter and package workflow are maintained under `android/`; the Windows DLL must never be loaded by the Android client.

## Native integration notes

See [docs/native-integration-status.md](docs/native-integration-status.md) for the engine-version gates and remaining validation steps.
