# Dynamic Player Heads

A native Minecraft Bedrock client mod that replaces each vanilla player locator-bar dot with that player's active skin head, including the outer hat layer, while retaining the server-provided marker color as a ring.

## Intended behavior

- Read player skins from the active client session, not an external skin website.
- Match heads to authoritative server locator waypoints by ActorUniqueID.
- Cache head textures and refresh them only when skin-head pixels change.
- Preserve each server marker's ring color and visibility state.
- Scale heads uniformly by distance.
- Optionally display N / E / S / W compass labels.
- Ship separate Android ARM64 LeviLauncher and Windows x64 LeviLamina builds when matching engine inputs are available.

## Current status

The platform-independent C++ core and renderer-neutral overlay pipeline are implemented. The complete test suite passes on both Ubuntu and Windows in [GitHub Actions run #7](https://github.com/rahafburghli-wq/Dynamic-player-heads/actions/runs/48793596162).

**This is not yet an installable mod.** Native HUD rendering, active-skin extraction, and texture upload adapters remain to be implemented and tested in the game. The intended target is Bedrock 1.26.70.3; the matching Windows LeviLamina runtime data/generated bindings and Android libminecraftpe.so are still required. Do not use a 26.60.x client DLL for 1.26.70.3.

See [docs/native-integration-status.md](docs/native-integration-status.md) for verified engine integration references, compatibility gates, and remaining work.

## Build the shared core tests

Run these commands from the repository root:

- cmake -S . -B build
- cmake --build build
- ctest --test-dir build --output-on-failure
