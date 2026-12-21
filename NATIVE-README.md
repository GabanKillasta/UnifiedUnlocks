# Full catalog render prototype

This shared renderer preserves UnifiedUnlocks hidden skins and presents all 452
patterns in the audited local collection. It uses one frame-stage hook. Install
one renderer DLL together with the matching full-catalog assets and scripts.

Saved selections and requests use logical IDs **200–651**. The first 64 retain
their direct engine rows **200–263**. The remaining 388 use private rows;
logical IDs are translated before any entity or preview receives a camo index.
The engine config contains **276 rows**, retaining every stock row and staying
within the existing engine limit.

| Private row | Scope |
| --- | --- |
| 264–266 | Lobby pilot primary, secondary, third weapon |
| 267 | Lobby pilot body |
| 268–269 | Lobby Titan body and weapon |
| 270 | Match weapon and viewmodel pair |
| 271–273 | Local body, first-person proxy, owned Titan |
| 274–275 | Reserved |

Only these twelve named private rows can be temporarily remapped. A mapping
requires the exact cached RSON, ordered stock/direct/private row identities,
engine array identity, and resident texture owners. The resident check verifies
typed storage, capacity, tracker, full owner handle and loaded status 7. These
are consistent-state observations, **not atomic RPak lifetime reference pins**.
A non-null engine asset lookup alone does not prove residency.

At render start, compare-exchange replaces a verified private placeholder with
the selected loaded texture. At render end, it restores the original only if
the table token still matches, that original remains resident, and the row still
belongs to this frame. Each mapping stores immutable original and selected
asset identities. The renderer never replaces or resizes the array, changes
its count, or modifies stock/direct rows.

The unchanged seven-field hidden-skin request remains supported. Texture requests:

```text
camo;viewmodelPath;logicalCamo;observedViewSkin;observedViewCamo;weaponPath;observedWeaponSkin;observedWeaponCamo
body;pilot|titan;modelPath;logicalCamo;observedSkin;observedCamo
```

The body format is used independently by `uu_native_render_body_request`,
`uu_native_render_proxy_request` and `uu_native_render_titan_request`. Native
getters prove the local player/proxy; serial-checked Titan soul and boss handles
prove the owned Titan. Model names, family bounds and observed snapshots are
checked before writes. Pilot/weapon camo family is 1; Titan body family is 2.
Snapshot proof includes the logical selection as well as physical values.
Aliased entities share one saved owner.

The six `uu_apex_preview_*` integer variables use the logical ID or `-1`. CLIENT
preview code publishes that logical request, then passes the corresponding
physical row to the engine. Lobby mapping runs even without a local player.
`uu_apex_assets_ready` remains 0 until all 452 textures, the 276-row config, and
all twelve private placeholders are verified.

`build.cmd` uses MSVC `/W4 /WX`, builds the DLL and runs **167 self-tests**.
`verify_retail_abi.py` checks the pinned retail binaries without loading them.
`research/bank-lifetime-evidence.json` and `resident-assets-disasm.json` record
the pointer, draw-consumer, asset-publication and unload evidence. Generated
`apex_camo_paths.inc` is included, so compilation needs no Blender installation.

The complete draw consumer at client 0x26B310..0x26B9E7 reads the current camo
index and calls the array getter on every eligible draw invocation. Its only
camo-index skip condition is -1; there is no comparison against a previously
cached numeric index. The texture binding is passed to material-context virtual
slot +0x28 before drawing, with the paired +0x30 call afterward. Disassembly is
recorded in `research/camo-draw-consumer.json`; no invalidation call was invented.

The tests cover the original renderer, concurrent bodies/weapons, ownership,
logical/physical bounds, stale snapshots, private CAS restoration, changed
tables, foreign owners and unload states. **Normal restart loading is the
supported test path. Forced `reload_mods` or hot asset unloading is unproven**;
the read-only resident snapshots do not serialize arbitrary concurrent unload.
Full-catalog GPU presentation, pattern switching, respawn and map transitions
still require game testing. No runtime success is inferred from these fixtures.

Version 1.2.1 caches immutable schema checks by the table/RSON owner epoch and
uses a compact roster of loaded pack handles. It no longer walks all 452 assets
and 276 names every second while that epoch remains valid. Active selections
still re-read their GUID row, typed storage, owner status and full generation;
array identity and private compare-exchange checks remain in place.

Memory-region and RPak interface validation is reused only inside a short locked
native phase. Its cache is discarded before and after the original engine
callback, and does not retain memory protection results across frames. These
checks remain snapshots rather than lifetime pins.

## Renderer 1.2.2

The renderer checks each selected texture immediately before binding it.
It checks ownership again after the engine callback and verifies the original
texture before restoration. A readiness change is published immediately.
Unchanged readiness flags are refreshed every 250 ms and on VM resets.

The UU_RENDER log reports renderPerFrame and tickPerFrame in microseconds
per rendered frame. peakStage and peakTick are the longest individual samples
in the reporting interval. These timings exclude the original engine callback,
script VM and GPU. They do not measure overall game frame time.
