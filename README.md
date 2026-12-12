# Unified Unlocks

Restores hidden Elite weapon skins, missing materials, unlocks and preview icons. Skin selections are saved per pilot loadout.

Built and checked with **Ion 1.31.15 Patch 1**. The Thunderstore Ion dependency is an older packaged build; install the tested [Ion GitHub release](https://github.com/r2ion/Ion/releases/tag/v1.31.15_1) if needed.

Install through a mod manager. For manual installation, extract this ZIP into its own folder under `Titanfall2/R2Northstar/packages/`, then fully restart Ion. Do not use live mod reloads for these native packages.

## Compatibility

Keep one UnifiedUnlocks installation. Remove the old combined `Gaban-UnifiedUnlocks-ApexTest` package before installing this split release. Install `Apex_Camos` separately to add its patterns. The base owns the single rendering DLL and shared preview atlas; the add-on supplies the Apex menus and textures.

Hidden skins are local cosmetics on Respawn servers; other players see the server-accepted skin. Weapon replacements and other camo/menu overhauls may conflict. Some unused artwork is unfinished.

## Credits

Restored materials: [Creamy_jpg / WARPAINTS_MINUS](https://thunderstore.io/c/northstar/p/Creamy_jpg/WARPAINTS_MINUS/). Script foundations: R2Northstar / Ion. Renderer and integration: GabanKillasta. The shared preview atlas includes optional add-on thumbnails, which do not enable Apex textures by themselves. See `licenses/` and `sources/` for notices.
This project is AI-assisted. Third-party artwork and code retain their original ownership and notices.

## Repository and downloads

Text scripts and metadata are in `package/`. Complete install/upload ZIPs are attached to this repository's GitHub releases, including binary textures/models that are too large for ordinary Git commits. `ASSET_INDEX.json` records every payload file and SHA-256. Do not install the source tree as a complete mod without the matching release assets.
