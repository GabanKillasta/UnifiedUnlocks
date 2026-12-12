# Camo asset credits

Original game artwork: Respawn Entertainment / Electronic Arts.
Community texture collection, port, and game categorization: Snowy Snowtime.

Textures: https://github.com/SnowySnowtime/snow_titanfallcamosystem
Game tags: https://github.com/SnowySnowtime/ARC-9-SnowtimesCamos/blob/main/lua/arc9/common/attachments_bulk/snow_camos_titanfall_apex.lua
Related collection: https://steamcommunity.com/sharedfiles/filedetails/?id=2910543921

The 652 VTF files in the categorized ARC9 repository have the same Git blob hashes as the texture source used for conversion. The game tags therefore refer to exactly the same tiles, without guessing from their appearance or their numeric ordering.

The main picker now contains 148 named patterned camo IDs from the English game catalog. Original archive matching supersedes the community game tags. Three duplicate community tiles and 16 unlocalized TF2 variants remain in Other Patterns; Riot Grassland (community index 649) is included in the main collection. The other collection has 471 tiles, giving 619 non-solid textures overall. Community indices remain separate from native game asset IDs.

43 pixel-uniform color images are excluded; use Blender's existing camo color picker for flat colors. The source collection icon and the two TEMP / missing-texture placeholders are also excluded. No patterned tile was removed for being visually simple or low contrast.

605 PNGs preserve the original community VTF RGB pixels at their largest mip level. Thirteen missing tiles and the patched Bullseye texture use the original game BC1 data at 256 x 256. Artwork remains attributed to its original owners; the extension code license does not relicense that artwork.

## Original game asset mapping (2.9.8)

Original camo RPak / Starpak files were supplied in:
`Titanfall2_Camo_References_20261006_043321_e812fa.zip`.
All 924 input-file checksums were verified. Two hundred original camo texture
IDs were decoded; archive patch edit streams were resolved before extracting
the highest-resolution image. TEMP textures were not added to the catalog.

English names use the exact CAMO_SKIN text from the client localization:
https://github.com/Syampuuh/Titanfall2/blob/master/resource/r1_english.txt

The catalog supplies 159 named camo IDs. Eleven are uniform Stoic colors and
use the color picker, leaving 148 patterned camos. All 148 have their native
texture IDs and exact English labels in `NAMES.md`. The base game and all three
20-camo DLC packs are represented. The repeated Ocean Hex and Warship Warm
names refer to separate IDs, so both previews are retained.

The 134 unique existing community textures match their original game images
at full 256 x 256 resolution, with aligned RGB RMSE below 3/255. These small
differences reflect BC1-to-RGB conversion; the comparison is not claimed to
be byte-identical. The 14 directly decoded images match their native decoded
pixel hashes exactly. No rotation, crop, recoloring, or inferred list ordering
is used to assign names.

`manifest.json` records each original texture name, native ID, localization key,
archive chain checksums, compressed-block hash, decoded-pixel hash, and matching
method. Source decoder format references:
https://github.com/r-ex/LegionPlus
https://github.com/r-ex/rsx
https://github.com/r-ex/RePak
The research adapters are not included in or required by the extension.

Names of unrelated Apex/unclassified tiles and the 16 unlocalized native
variants remain unverified. Those entries are outside the main named selection.
All old community filenames are retained so existing image references work.
