## Included settings fix

This ZIP includes Large Profile Config Fix 1.0.2. A separate profile-fix package is not required, including for manual installation. It handles local settings/profile files from 16,383 bytes through 1 MiB, using the original game parser and an exact supported-engine check.

The same guarded DLL ships in the other mods in this set. When multiple copies are installed, one process-wide claim permits a single active config hook. Other copies stay idle. Existing standalone copies are also safe: the engine entry signature prevents a second hook. The older standalone package can be removed after installing these bundled versions and restarting.

Fully restart Ion after installing or removing a package with native plugins. Ion discovers package plugins independently of cosmetic-module toggles, so disabling a skin alone does not unload this fix. The fix does not choose authentication/P2P consent for you; it preserves saved choices. Source, build instructions and tests: [Large Profile Config Fix 1.0.2](https://github.com/GabanKillasta/Large-Profile-Config-Fix/tree/v1.0.2).
