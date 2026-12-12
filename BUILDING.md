# Building the shared renderer

Use MSVC x64 C++ Build Tools and a Windows SDK, then run `build.cmd`. The build compiles `UnifiedUnlocksRender.dll` and runs the included native self-tests. The source includes all generated `.inc` files required to compile; no Blender installation or source-game asset extraction is required.

The shared renderer handles hidden Elite skins by itself and enables the Apex paths when the optional add-on's cvars and verified assets are available. Only the base package owns this DLL.

Complete RPak/Starpak assets are in the matching release ZIP, with SHA-256 values in `ASSET_INDEX.json`. They are omitted from Git commits because of their size. Native tests and static contracts do not establish full live gameplay correctness; see `NATIVE-README.md` for the runtime limits.
