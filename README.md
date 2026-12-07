# UnifiedUnlocks renderer source

Source for the native skin renderer shipped with **UnifiedUnlocks 1.4.0**. This renderer was vibe coded with AI assistance. The full mod, game assets, and compiled DLL are not included here.

The renderer temporarily applies a selected skin to the local first-person weapon and viewmodel at render start, reapplies it after the engine's frame-stage work, and restores the original values at render end. It validates the game DLL hashes, model identity, skin bounds, and observed state before writing. It does not change server persistence or make hidden skins visible to other players.

## Build and test

Requires Windows x64, Visual Studio C++ Build Tools, and the Windows 10 or 11 SDK. Run:

```bat
build.cmd
```

The script accepts an existing MSVC x64 developer environment or finds Visual Studio through `vswhere`. It builds `build\UnifiedUnlocksRender.dll` and runs 40 isolated self-tests covering request parsing, memory guards, model validation, apply/restore behavior, convar dispatch, and hook ownership. The tests do not require the game or establish compatibility with every Ion version.

For a separate read-only check of the pinned retail engine ABI, use Python 3:

```bat
py -3 verify_retail_abi.py "path\to\Titanfall2\bin\x64_retail\engine.dll"
```

This checker parses the file as data; it does not load the game DLL. An optional `--report report.json` saves its result.

## Shipped build

The C++ source is the exact source used for the installed renderer. Its interfaces were checked against Ion commit `ae960ecc405b81e2eae307e9c0e318388daa39ea`.

- `unified_render.cpp` SHA-256: `abad94c7dc36c58b4c0ce471f0f4d2c53d2c0307b0f3fa3f068ef368c72c6056`
- Shipped `UnifiedUnlocksRender.dll` SHA-256: `08e446e850ea467b0763ee2fd454812f20c0cd21928a95363ea03f9b89ea9ebf`

Rebuild hashes can differ with compiler versions and PE timestamps. Menu selection, weapon switching, respawns, and map changes still require in-game testing with the full mod.

Code in this repository is provided under the MIT license in `LICENSE`.
