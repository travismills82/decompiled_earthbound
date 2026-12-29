# Graphics and HD texture packs

On either player, open **Options** from Pause or the Continue screen. Press Back on Android, Escape on Linux or the right stick on an Xbox controller to pause. The pause menu also has a direct **Graphics** shortcut.

| Mode | What you see |
| --- | --- |
| Original | The original pixel grid. This is the default. |
| Smooth 4X | A four-times edge-aware filter with the game's colors. |
| Postcard 8× | Locally generated 64×64 indexed tiles with additional drawing rules for selected details. |
| Custom pack | Your installed EarthBound `.ebhd` file, at 2×, 4× or 8×. |

All modes support classic and widescreen play. The player remembers the graphics selection separately from normal saves, quick saves and suspend points. The output display determines how much fine detail is visible.

## Use Postcard 8×

Select **Options → Graphics → Postcard 8×**. The player builds a private pack from the verified game data on first use in each session. No download, file picker or account is needed. Generating it leaves your separate custom pack installed.

The generator scans 20 sets of map tiles and their animations, five overworld sprite banks and 110 battle sprite groups. The US import yields 9,125 distinct nonblank patterns for each of BG1 and BG2 and 12,395 sprite patterns, or 30,645 replacements. The generator follows the contours of the original indexed shapes and adds drawn details to selected tiles, including roofs, flowers, paths, masonry and sprites. Most tiles use procedural enlargement. Dynamically assembled graphics such as lettering use the same contour treatment on demand. The palette stays live for time of day, flashes and fades.

To save an editable copy on Linux, close the player and run the following commands in the extracted release folder. If you have imported the cartridge before, you can omit `--rom` and the cartridge path. The output filename must be new.

```sh
mkdir -p private
./EarthBound --rom "/path/to/EarthBound.smc" --make-postcard private/Postcard-8x.ebhd
python3 scripts/textures.py inspect private/Postcard-8x.ebhd
./EarthBound --textures postcard
```

You can transfer the generated file privately to Android and load it as a custom pack. Keep copies of the file, captures, exported sheets and other cartridge-derived artwork out of public repositories and release uploads.

## Load an HD texture pack

1. Choose **Options → Load HD texture pack**. Select an EarthBound `.ebhd` file. The same command is available in Graphics.
2. Wait for validation. The player checks the header, tile keys, palette indices, lengths, duplicates and checksum before replacing the installed pack.
3. The player selects **Custom pack** and shows its scale and tile count. Return to the game or resume the suspended session. Switching graphics modes leaves the installed file in place.

**Android** uses the system file picker and stores its own private copy. Choose a local file in Downloads for a large import. You can remove the original from Downloads once the import succeeds. Keep a separate backup of custom work.

**Linux** uses Zenity or KDialog. You can also drop an `.ebhd` file onto the running game. The installed copy is `textures.ebhd` in the data folder. A file with that name next to the executable is used when the installed copy is absent. Use F2 to cycle available modes or F3 to reload and select the custom pack.

For one Linux launch you can specify a mode or pack path. F3 rereads an explicit file path while you edit. An import switches back to the installed copy.

```sh
./EarthBound --textures original
./EarthBound --textures 4x
./EarthBound --textures postcard
./EarthBound --textures "/path/to/my pack.ebhd"
```

A failed import or reload keeps the active artwork. Startup falls back to Original if Custom pack was selected and the installed file is missing or corrupt. An invalid explicit file argument stops startup with an error. The loader accepts EarthBound EBHD files only. A Secret of Mana pack, emulator pack, ZIP archive or PNG needs to be authored in the EarthBound format first.

## Make a pack on Linux

The Linux download includes `scripts/textures.py`. Run these commands from the extracted folder. From a source checkout, substitute `./dist/EarthBound` for `./EarthBound`. Use Python 3.10 or newer with Pillow for PNG editing. Play and capture do not require Python.

### 1. Capture the scenes you want

```sh
mkdir -p private
./EarthBound --dump-tiles private/walk.ebtiles
python3 scripts/textures.py inspect private/walk.ebtiles
```

Play normally, then quit from the pause menu to finish the file. Use a fresh filename each time. A capture stores up to 262,144 distinct nonblank tiles and their first observed palettes. It includes animation frames encountered during play. Keep captures, sheets, previews and packs containing original game pixels private.

### 2. Export editable sheets

```sh
python3 scripts/textures.py export private/walk.ebtiles private/art --scale 4
```

Open the indexed PNGs next to `tiles.tsv`. For a color reference, look in `preview/`. These previews show the first captured palette for each tile. The editable sheets use a consistent palette so you can distinguish indices even during a fade. Changes in the preview directory have no effect on the pack. The exporter adds a local `.gitignore` to keep the sheets and original tile patterns out of Git by default.

- Keep the image dimensions, palette order, transparency and cell positions. Save as indexed PNG with palette optimization disabled. Keep `tiles.tsv` alongside the sheets.
- Index **0** is transparent. Use indices 0–3 for 2-bit tiles, 0–15 for 4-bit tiles and 0–255 for 8-bit tiles. The player applies live palettes, flips, priorities, masks, fades and blending.
- Each sheet has 16 columns and up to 16 rows. A tile covers 16×16 pixels at 2×, 32×32 at 4×, or 64×64 at 8×. Blank cells at the end are unused.
- Use `--set sprites` for objects. Background layers are `bg1`, `bg2`, `bg3` and `bg4`. Repeat `--set` to select several. Scenes can use the same layer for different purposes.
- A tile matches by layer, bit depth and the original 8×8 pattern. Add `--by-slot` to distinguish identical patterns at different tile numbers. A slot-specific edit wins over a general edit.
- Add `--smooth` to seed the editable cells with successive Scale2x passes. This works tile by tile. Inspect the seams across adjacent cells. The built-in Smooth 4X filter sees the entire picture.

### 3. Build, preview and revise

```sh
python3 scripts/textures.py build private/art private/my-pack.ebhd
python3 scripts/textures.py inspect private/my-pack.ebhd
./EarthBound --textures private/my-pack.ebhd
```

For a new 8× pack, add `--compact` to use EBHD2 compression. For compatibility with v1.1, use a small EBHD1 pack. The builder omits tiles that are identical to a nearest-neighbor enlargement. If nothing changed, edit a cell first or use `--include-unchanged`. To update an existing output, pause the game, build again with `--force`, then press F3. The builder writes a complete temporary file before replacing the old output.

To edit an existing pack, export its `.ebhd` to a new folder. It keeps the original scale and matching rules. Leave `pack-format.txt` next to `tiles.tsv` for compact packs. This file preserves the format and optional Postcard fallback. Use `--include-unchanged` for a round trip that also retains unedited overrides. To combine packs of the same scale, use the merge command.

```sh
python3 scripts/textures.py merge private/combined.ebhd private/maps.ebhd private/people.ebhd
```

Identical edits merge once. A conflicting edit stops the merge unless you pass `--prefer-last`. The last input containing that entry then wins. The result keeps EBHD2 compression or Postcard fallback if any input uses it.

## Rendering and limits

Smooth 4X uses a shared Scale4x shader on Linux with SDL's OpenGL renderer and on hardware-accelerated Android 13 or newer. Other drivers and older Android releases use two CPU Scale2x passes. The CPU runs the native game logic and SNES video renderer. HD packs replace indexed background and sprite tiles during composition. The host scales the result for the display.

The largest 8× frame is 2816×1792. More detail can cost frame time and battery life. Try Smooth 4X or a smaller custom pack on slower devices. Menus drawn by the player, touch buttons and true-color overlays are outside the tile format. Deliberate mosaic effects retain the original block pattern.

### How large can a pack be?

Version 1.1 held the whole pack in memory during validation and retained the old one for a safe reload. The 32 MiB cap limited peak memory use. Version 1.2 reads one record at a time, keeps a sorted key index, and decodes only tiles needed by the renderer. Both players and the editor accept **262,144 tiles**. Linux can also capture this many source patterns in one session.

| File | Maximum bytes including header |
| --- | ---: |
| 2× EBHD1 | 84,934,688 |
| 4× EBHD1 | 286,261,280 |
| 8× EBHD1 | 1,091,567,648 |
| 8× EBHD2 | 1,092,091,936 |
| Capture with 256-color palettes | 152,043,552 |

These are upper bounds at the maximum record count. Compression usually reduces the size. The current Postcard file takes about 7.5 MiB. The previous 32 MiB ceiling no longer applies.

Allow free disk space for the previous pack and the incoming copy until validation finishes. Android renames the staged file into place. Linux keeps a private scratch copy for safe live editing and needs additional space for an installed copy. The editor uses temporary disk space for decoded pixels during export and merge.

## Binary format

All integers are little-endian. Each file begins with a 32-byte header.

| Offset | Bytes | Contents |
| --- | --- | --- |
| 0 | 8 | `EBHD1\r\n\x1A`, `EBHD2\r\n\x1A` or `EBTILES1` |
| 8 | 1 | EBHD1 uses 2, 4 or 8. EBHD2 uses 8. A capture uses 0. |
| 9 | 1 | EBHD2 bit 0 enables Postcard treatment for unmatched tiles. All other flags are zero. |
| 10 | 2 | Header size, 32 |
| 12 | 4 | Record count, at most 262,144. A pack needs at least one record. |
| 16 | 4 | Payload size in bytes |
| 20 | 4 | IEEE CRC-32 of the entire payload as stored |
| 24 | 8 | Reserved zeros |

Each record starts with a 68-byte key. It contains a layer byte (0–3 for BG1–BG4, 4 for sprites), a bit-depth byte (2, 4 or 8, always 4 for sprites), a 16-bit slot and the original 64 palette indices. Slot ranges are 0–1040 for backgrounds and 0–630 for sprites, including subtiles. Slot 65535 in a pack matches any slot. Source patterns need a nonzero index.

* **EBTILES1** stores `2^bit_depth` RGB565 palette entries after each key, two bytes each.
* **EBHD1** stores `(8 × scale)²` replacement indices after each key, one byte per pixel in row-major order before flips.
* **EBHD2** stores a 16-bit payload length after each key. A length of 4096 means a raw 64×64 indexed tile. Smaller lengths describe a compressed tile, including its eight-byte row mask.

In a compressed tile, bit `y % 8` of mask byte `y / 8` indicates a new scanline, counting from the least significant bit. Row zero must be present. An unset bit repeats the previous row. Each new scanline contains runs covering exactly 64 pixels. For 2-bit or 4-bit graphics, one byte encodes a run. The high nibble stores the length minus one and the low nibble stores the palette index. For 8-bit graphics the length minus one and the index occupy one byte each. Duplicate keys, invalid indices, malformed runs, truncation and trailing data are rejected.

A normal pack leaves unmatched tiles at their original appearance. The optional EBHD2 flag supplies a procedural fallback for unmatched nonblank tiles. A specific slot takes precedence over a wildcard, and both take precedence over the fallback.
