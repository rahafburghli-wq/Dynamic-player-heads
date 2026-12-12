# Android 1.26.70 native adapter

This target is separate from the Windows LeviLamina client build.

## Target

- Bedrock 1.26.70 and the full LeviLauncher profile version 1.26.70.03
- ARM64 Android
- Preloader Android native mod package
- Outputs: .mcmod and .levipack ZIP aliases containing the same native library and manifest

The package manifest lists both `1.26.70` and `1.26.70.03`. LeviLauncher compares the version strings from the selected profile, so both forms must be accepted explicitly.

## Runtime integration

The Android adapter uses Preloader's signature resolver and hook API against libminecraftpe.so. It checks the version-family signatures before installing the post-UI render hook. It reads the active player skin from the runtime Player::mSkin -> SerializedSkinRef -> SerializedSkinImpl -> SkinImage path and uses the shared face/hat extraction and locator projection code.

Preloader's public API does not expose the client's locator UIControl tree or server waypoint color map. The Android adapter therefore places heads over the vanilla bottom-center locator region using the current HUD surface size, and uses a neutral ring color. It filters players to active player actors within the locator projection view. This is not yet a byte-for-byte replacement of every vanilla locator dot or a claim that the vanilla server ring color is available on Android.

The runtime signature and skin structure references are adapted independently from the published BedrockTools v1.5.16 SDK metadata, which covers the 1.26.7x.x Bedrock family. Exact device runtime validation on 1.26.70.03 is still required before declaring the package game-tested.

## Build

GitHub Actions workflow: .github/workflows/android-1.26.70.yml

The workflow checks out the pinned Preloader Android API headers, compiles the native mod directly with the Android NDK 28.2.13676358 for arm64-v8a, verifies the exported Preloader registration symbol, then packages both .mcmod and .levipack artifacts. Preloader itself is part of the LeviLauncher runtime; the mod's imported Preloader API symbols are resolved by the loader when the mod is loaded.
