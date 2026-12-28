# Smooth 4X and HD texture packs

Open **Pause → Graphics**. On Android, tap the pause button or press Back. On Linux, press Escape or right-click. With an Xbox controller, click the right stick.

| Mode | What you see |
| --- | --- |
| Original | The original pixel grid. This is the default. |
| Smooth 4X | An edge-aware filter at four times the source resolution, with the game's colors. No additional files are needed. |
| Custom pack | Your own 2×, 4× or 8× replacement tiles, with original art wherever there is no match. |

The player remembers your selection. You can change modes during play without changing your saves. Classic and widescreen views work with all three modes. Smooth 4X and custom packs are separate choices. Screen size limits how much detail is visible.

## Load a custom pack

**Android** — Put an EarthBound `.ebhd` file in Downloads. Choose **Pause → Graphics → Import pack** and select the file. The player checks the file, keeps a private copy and selects **Custom pack**. The menu shows the scale and number of tiles. Choose **Done → Resume**. Import another file to replace the installed pack.

**Linux** — Drop an `.ebhd` file onto the running game or choose **Pause → Graphics → Import pack**. The player installs a copy named `textures.ebhd` in your data folder. You can also put a file with this name beside the executable. The data folder takes precedence. Use **F2** to cycle the available modes and **F3** or **Reload pack** to reread and select the pack. The file picker uses Zenity or KDialog.

For one Linux launch, choose a mode or point directly at a file. With a file argument, F3 rereads that file. This is useful while editing. An explicit import switches back to the installed copy.

```sh
./EarthBound --textures original
./EarthBound --textures 4x
./EarthBound --textures "/path/to/my pack.ebhd"
```

An invalid import or reload leaves the current artwork in place. A missing or damaged installed pack at startup falls back to Original. An invalid explicit file argument stops startup with an error. The game accepts only EarthBound packs in the format below. A Secret of Mana pack, emulator pack, ZIP archive or PNG must be authored for EarthBound before use.

## Make a pack on Linux

The Linux download includes `scripts/textures.py`. Run these commands from the extracted folder. From a source checkout, substitute `./dist/EarthBound` for `./EarthBound`. Use Python 3.10 or newer with Pillow for PNG editing. Play and capture do not require Python.

### 1. Capture the scenes you want

```sh
mkdir -p private
./EarthBound --dump-tiles private/walk.ebtiles
python3 scripts/textures.py inspect private/walk.ebtiles
```

Play normally, then quit from the pause menu to finish the file. Use a fresh filename each time. A capture stores up to 65,536 distinct nonblank tiles and their first observed palettes, with a 32 MiB file limit. It includes animation frames encountered during play. Keep captures, sheets, previews and packs containing original game pixels private.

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

The builder omits tiles that are identical to a nearest-neighbor enlargement. If nothing changed, edit a cell first or use `--include-unchanged`. To update an existing output, pause the game, build again with `--force`, then press F3. The builder writes a complete temporary file before replacing the old output.

To edit an existing pack, export its `.ebhd` to a new folder. It keeps the original scale and matching rules. Use `--include-unchanged` for a round trip that also retains unedited overrides. To combine packs of the same scale, use the merge command.

```sh
python3 scripts/textures.py merge private/combined.ebhd private/maps.ebhd private/people.ebhd
```

Identical edits merge once. A conflicting edit stops the merge unless you pass `--prefer-last`. The last input containing that entry then wins.

## Rendering and limits

Smooth 4X uses a shared Scale4x shader on Linux with SDL's OpenGL renderer and on hardware-accelerated Android 13 or newer. Other drivers and older Android releases use two CPU Scale2x passes. The CPU still runs the native game logic and SNES video renderer. HD packs replace indexed background and sprite tiles during rendering. The host scales the result for the screen.

The largest 8× frame is 2816×1792. Large or dense packs can cost more memory and reduce frame rate. Try 4× or 2× on slower devices. The player's own menus, touch buttons and true-color overlays are outside the tile format. Deliberate mosaic effects keep the original block pattern on the affected background layers.

## Binary format

All integers are little-endian. Each file starts with a 32-byte header. The total size limit is 32 MiB, including the header.

| Offset | Bytes | Contents |
| --- | --- | --- |
| 0 | 8 | Pack magic `EBHD1\r\n\x1A` or capture magic `EBTILES1` |
| 8 | 1 | Pack scale 2, 4 or 8. Zero for captures |
| 9 | 1 | Zero |
| 10 | 2 | Header size, 32 |
| 12 | 4 | Record count, at most 65,536. A pack needs at least one record |
| 16 | 4 | Payload size in bytes |
| 20 | 4 | IEEE CRC-32 of the entire payload |
| 24 | 8 | Reserved zeros |

Each record begins with a layer byte (0–3 for BG1–BG4, 4 for sprites), a bit-depth byte (2, 4 or 8, always 4 for sprites), a 16-bit slot and 64 original palette indices. Slot ranges are 0–1040 for backgrounds and 0–630 for sprites, including subtiles. Slot 65535 in a pack matches any slot. Original patterns must contain at least one nonzero index.

A pack record ends with `(8 × scale)²` replacement indices. Pixels are one byte per index in row-major order, before any flip. A capture record instead ends with `2^bit_depth` RGB565 palette values, each two bytes. Duplicate keys, invalid indices, truncation and trailing data are rejected.
