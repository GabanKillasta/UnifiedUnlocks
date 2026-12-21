# Unified Unlocks

Restores hidden Elite weapon skins, missing materials, unlocks and preview icons. Skin selections are saved per pilot loadout.

Built and checked with **Ion 1.31.15 Patch 1**. The Thunderstore Ion dependency is an older packaged build; install the tested [Ion GitHub release](https://github.com/r2ion/Ion/releases/tag/v1.31.15_1) if needed.

Install through a mod manager. For manual installation, extract this ZIP into its own folder under `Titanfall2/R2Northstar/packages/`, then fully restart Ion. Do not use live mod reloads for these native packages.

## Performance update

Version 1.6.3 includes [renderer 1.2.2 and its source](https://github.com/GabanKillasta/UnifiedUnlocks/tree/v1.6.3). It reduces duplicate texture checks and adds timing measurements to the Ion log. Look for UU_RENDER after playing a match. Actual FPS gains will vary by setup and have not been measured in game.

## Compatibility

Keep one UnifiedUnlocks installation. Remove the old combined `Gaban-UnifiedUnlocks-ApexTest` package before installing this split release. Install `Apex_Camos` separately to add its patterns. The base owns the single rendering DLL and shared preview atlas; the add-on supplies the Apex menus and textures.

Hidden skins are local cosmetics on Respawn servers; other players see the server-accepted skin. Weapon replacements and other camo/menu overhauls may conflict. Some unused artwork is unfinished.

## Credits

Restored materials: [Creamy_jpg / WARPAINTS_MINUS](https://thunderstore.io/c/northstar/p/Creamy_jpg/WARPAINTS_MINUS/). Script foundations: R2Northstar / Ion. Renderer and integration: GabanKillasta. The shared preview atlas includes optional add-on thumbnails, which do not enable Apex textures by themselves. See `licenses/` and `sources/` for notices.
This project is AI-assisted. Third-party artwork and code retain their original ownership and notices.

## Repository and downloads

Text scripts and metadata are in `package/`. Complete install/upload ZIPs are attached to this repository's GitHub releases, including binary textures/models that are too large for ordinary Git commits. `ASSET_INDEX.json` records every payload file and SHA-256. Do not install the source tree as a complete mod without the matching release assets.

## Included settings fix

This ZIP includes Large Profile Config Fix 1.0.2. A separate profile-fix package is not required, including for manual installation. It handles local settings/profile files from 16,383 bytes through 1 MiB, using the original game parser and an exact supported-engine check.

The same guarded DLL ships in the other mods in this set. When multiple copies are installed, one process-wide claim permits a single active config hook. Other copies stay idle. Existing standalone copies are also safe: the engine entry signature prevents a second hook. The older standalone package can be removed after installing these bundled versions and restarting.

Fully restart Ion after installing or removing a package with native plugins. Ion discovers package plugins independently of cosmetic-module toggles, so disabling a skin alone does not unload this fix. The fix does not choose authentication/P2P consent for you; it preserves saved choices. Source, build instructions and tests: [Large Profile Config Fix 1.0.2](https://github.com/GabanKillasta/Large-Profile-Config-Fix/tree/v1.0.2).
