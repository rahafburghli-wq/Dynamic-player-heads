# Dynamic Player Heads

A native Minecraft Bedrock client mod concept: replace the vanilla player locator-bar dot with the matching player's live skin head, including the outer hat layer, while retaining the dot's team/player color as a ring.

## Planned behavior

- Read player skins from the active client session (no external skin website or manual texture edits).
- Cache head textures by actor identity and update them when skin pixels change.
- Composite the outer head/hat layer over the base face.
- Keep the vanilla marker's color as an outline around the head.
- Scale the head uniformly by distance without changing its aspect ratio.
- Optional N / E / S / W compass labels.
- Separate Android ARM64 LeviLauncher and Windows x64 LeviLamina client builds.

## Current project status

The shared, platform-independent head extraction, skin cache, authoritative waypoint cache, marker projection, renderer-neutral overlay pipeline, and tests are in the repository. The shared overlay pipeline now joins each server-provided actor ID to that actor's active skin, preserves the server marker color, emits distance-scaled draw commands, and optionally projects compass labels. The native client adapters are **not yet release-ready**. No .levipack or Windows DLL is published from this commit.

The Android adapter still needs the exact target libminecraftpe.so to validate version-specific HUD hooks for the target client. The Windows adapter needs a LeviLamina client SDK package for the same Bedrock runtime as the target game. The official LeviLamina package feed checked for this project currently exposes 26.60.x releases (latest checked: 26.60.14), not a 26.70.x client package. A 26.60.x DLL will not be advertised as compatible with a 1.26.70.x game.

## Build the shared core tests

~~~sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
~~~

See docs/native-integration-status.md for the engine-side work and compatibility gates.
