#!/usr/bin/env python3
"""Inspect captures, edit EarthBound tiles as indexed PNGs and build HD packs."""
import argparse
from collections import Counter, defaultdict
import csv
from dataclasses import dataclass
import os
from pathlib import Path
import struct
import tempfile
import zlib

HEADER = struct.Struct('<8sBBHIII8s')
KEY = struct.Struct('<BBH64s')
DUMP, PACK = b'EBTILES1', b'EBHD1\r\n\x1a'
LIMIT, MAX_TILES = 32*1024*1024, 65536
SETS = ('bg1', 'bg2', 'bg3', 'bg4', 'sprites')
SCALES = (2, 4, 8)
ANY = 65535
FIELDS = ('scale', 'sheet', 'cell', 'set', 'bpp', 'slot', 'pattern')


@dataclass(frozen=True)
class Tile:
    layer: int
    bpp: int
    slot: int
    source: bytes

    def encode(self):
        return KEY.pack(self.layer, self.bpp, self.slot, self.source)

    def check(self, capture=False):
        sprites = self.layer == 4
        if self.layer not in range(5) or self.bpp not in (2, 4, 8) or (sprites and self.bpp != 4):
            raise ValueError('Unknown layer or color depth')
        if not 0 <= self.slot <= (630 if sprites else 1040) and (capture or self.slot != ANY):
            raise ValueError('Invalid tile slot')
        if len(self.source) != 64 or not any(self.source) or max(self.source) >= 1 << self.bpp:
            raise ValueError('Invalid source pattern')


def read(path):
    with path.open('rb') as f:
        data = f.read(LIMIT+1)
    if not HEADER.size <= len(data) <= LIMIT:
        raise ValueError(f'{path} must be between 32 bytes and 32 MiB')
    magic, scale, flags, size, count, length, crc, reserved = HEADER.unpack_from(data)
    if not ((magic == DUMP and scale == 0) or (magic == PACK and scale in SCALES)):
        raise ValueError(f'{path} is not an EarthBound capture or pack')
    if (flags or size != HEADER.size or any(reserved) or count > MAX_TILES or
            (scale and not count) or length != len(data)-size or
            zlib.crc32(memoryview(data)[size:]) != crc):
        raise ValueError(f'{path} has an invalid header or checksum')
    pos, records = size, {}
    for i in range(count):
        if pos + KEY.size > len(data):
            raise ValueError(f'Truncated record {i+1}')
        tile = Tile(*KEY.unpack_from(data, pos))
        tile.check(not scale)
        pos += KEY.size
        end = pos + (64*scale*scale if scale else 2 << tile.bpp)
        if end > len(data) or tile in records:
            raise ValueError(f'Duplicate or incomplete record {i+1}')
        value = data[pos:end]
        if scale and max(value) >= 1 << tile.bpp:
            raise ValueError(f'Invalid palette index in record {i+1}')
        records[tile] = value
        pos = end
    if pos != len(data):
        raise ValueError('Unexpected trailing bytes')
    return scale, records


def write(path, scale, records, force=False):
    if scale not in SCALES or not 1 <= len(records) <= MAX_TILES:
        raise ValueError('A pack needs 1 to 65,536 edited tiles at one scale')
    if HEADER.size + (KEY.size + 64*scale*scale)*len(records) > LIMIT:
        raise ValueError('Pack exceeds 32 MiB. Export fewer tiles or choose a smaller scale.')
    payload = bytearray()
    for tile, pixels in records.items():
        tile.check()
        if len(pixels) != 64*scale*scale or max(pixels) >= 1 << tile.bpp:
            raise ValueError('Replacement has the wrong size or palette indices')
        payload.extend(tile.encode())
        payload.extend(pixels)
    header = HEADER.pack(PACK, scale, 0, HEADER.size, len(records), len(payload),
                         zlib.crc32(payload), bytes(8))
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        tmp = Path(f.name)
        try:
            f.write(header)
            f.write(payload)
            f.flush()
            os.fsync(f.fileno())
            if force:
                os.replace(tmp, path)
            else:
                os.link(tmp, path)
        finally:
            tmp.unlink(missing_ok=True)
    print(f'Wrote {len(records):,} tiles at {scale}× to {path}')


def inspect(args):
    scale, data = read(args.file)
    print(f"{args.file} · {str(scale)+'× pack' if scale else 'capture'} · {len(data):,} tiles")
    groups = Counter((k.layer, k.bpp) for k in data)
    for (layer, bpp), count in sorted(groups.items()):
        print(f'  {SETS[layer]:7} {bpp} bpp   {count:6,}')


def smooth(src, scale):
    side = 8
    while side < 8*scale:
        dst = bytearray(4*side*side)
        for y in range(side):
            for x in range(side):
                i = y*side+x
                e = src[i]
                a = src[i-side] if y else e
                b = src[i+side] if y+1 < side else e
                l = src[i-1] if x else e
                r = src[i+1] if x+1 < side else e
                j = 4*side*y+2*x
                active = a != b and l != r
                dst[j] = l if active and l == a else e
                dst[j+1] = r if active and r == a else e
                dst[j+2*side] = l if active and l == b else e
                dst[j+2*side+1] = r if active and r == b else e
        src = dst
        side *= 2
    return bytes(src)


def nearest(source, scale):
    return b''.join(b''.join(bytes([i])*scale for i in source[y:y+8])*scale for y in range(0,64,8))


def colors(bpp):
    # Distinct, stable editing indices even when the game is fading to black.
    palette = [0, 0, 0, 250, 242, 219, 57, 63, 104, 117, 232, 191,
               255, 113, 106, 250, 205, 109, 81, 140, 210, 172, 114, 200,
               29, 26, 53, 135, 201, 245, 57, 130, 121, 180, 68, 99,
               230, 147, 94, 162, 200, 87, 214, 169, 228, 157, 154, 175]
    for i in range(16, 256):
        palette += [i, (79*i) % 256, (143*i) % 256]
    return bytes(palette[:3 << bpp])


def sheet_name(tile, number):
    return f'{SETS[tile.layer]}-{tile.bpp}bpp-{number:03}.png'


def preview_palette(raw):
    out = []
    for (c,) in struct.iter_unpack('<H', raw):
        out.extend([(c >> 11)*255//31, ((c >> 5) & 63)*255//63, (c & 31)*255//31])
    return bytes(out)


def export(args):
    from PIL import Image
    original_scale, data = read(args.file)
    if original_scale and (args.by_slot or args.smooth or args.scale not in (None, original_scale)):
        raise ValueError('Exporting a pack preserves its artwork, scale and slot rules.')
    scale = original_scale or args.scale or 4
    side = scale*8
    grouped = defaultdict(dict)
    for k, value in data.items():
        if args.set and SETS[k.layer] not in args.set:
            continue
        if not (args.by_slot or original_scale):
            k = Tile(k.layer, k.bpp, ANY, k.source)
        grouped[k.layer, k.bpp].setdefault(k, value)
    if not grouped:
        raise ValueError('No captured tiles match your selection')
    args.directory.mkdir(parents=True, exist_ok=False)
    # Even a completely redrawn sheet uses original patterns in tiles.tsv.
    (args.directory/'.gitignore').write_text('*\n', encoding='ascii')
    if not original_scale:
        (args.directory/'preview').mkdir()
    with (args.directory/'tiles.tsv').open('x', newline='', encoding='utf-8') as f:
        writer = csv.writer(f, delimiter='\t', lineterminator='\n')
        writer.writerow(FIELDS)
        for (_, bpp), group in sorted(grouped.items()):
            items = list(group.items())
            for start in range(0, len(items), 256):
                batch = items[start:start+256]
                size = (16*side, ((len(batch)+15)//16)*side)
                sheet = Image.new('P', size)
                sheet.putpalette(colors(bpp))
                name = sheet_name(batch[0][0], start//256)
                if not original_scale:
                    preview = Image.new('RGBA', size)
                for cell, (k, value) in enumerate(batch):
                    point = (cell % 16*side, cell//16*side)
                    pixels = value if original_scale else (smooth if args.smooth else nearest)(k.source, scale)
                    indexed = Image.frombytes('P', (side, side), pixels)
                    sheet.paste(indexed, point)
                    if not original_scale:
                        indexed.putpalette(preview_palette(value))
                        indexed.info['transparency'] = 0
                        preview.paste(indexed.convert('RGBA'), point)
                    writer.writerow((scale, name, cell, SETS[k.layer], bpp, k.slot, k.source.hex()))
                sheet.save(args.directory/name, transparency=0, optimize=False)
                if not original_scale:
                    preview.save(args.directory/'preview'/name)
    print(f'Exported {sum(map(len,grouped.values())):,} cells at {scale}× to {args.directory}')


def build(args):
    from PIL import Image
    groups = defaultdict(list)
    seen = set()
    scale = None
    manifest = args.directory/'tiles.tsv'
    if manifest.stat().st_size > LIMIT:
        raise ValueError('Oversized manifest')
    with manifest.open(encoding='utf-8', newline='') as f:
        rows = csv.DictReader(f, delimiter='\t')
        if tuple(rows.fieldnames or ()) != FIELDS:
            raise ValueError('Invalid tiles.tsv column names')
        for row in rows:
            if len(seen) >= MAX_TILES or None in row or None in row.values():
                raise ValueError(f'Unexpected manifest data on line {rows.line_num}')
            s = int(row['scale'])
            if s not in SCALES or scale not in (None,s):
                raise ValueError('Choose one scale per pack')
            scale = s
            tile = Tile(SETS.index(row['set']), int(row['bpp']), int(row['slot']),
                        bytes.fromhex(row['pattern']))
            tile.check()
            n = int(row['cell'])
            name = row['sheet']
            page = name.rpartition('-')[2].removesuffix('.png')
            if (len(page) != 3 or not page.isdecimal() or name != sheet_name(tile, int(page)) or
                    not 0 <= n < 256 or n != len(groups[name]) or tile in seen):
                raise ValueError(f'Invalid sheet, duplicate tile or cell on line {rows.line_num}')
            groups[name].append(tile)
            seen.add(tile)
    if not seen:
        raise ValueError('No cells in tiles.tsv')
    out = {}
    side = 8*scale
    for name, group in groups.items():
        bpp = group[0].bpp
        size = (16*side, ((len(group)+15)//16)*side)
        with Image.open(args.directory/name) as sheet:
            if sheet.format != 'PNG' or sheet.mode != 'P' or sheet.size != size:
                raise ValueError(f'{name} must be indexed PNG, {size[0]} × {size[1]} pixels')
            palette = colors(bpp)
            if bytes(sheet.getpalette()[:len(palette)]) != palette or sheet.info.get('transparency') != 0:
                raise ValueError(f'{name} must keep the original palette with transparent index 0')
            for cell, tile in enumerate(group):
                x, y = cell % 16*side, cell//16*side
                pixels = sheet.crop((x,y,x+side,y+side)).tobytes()
                if max(pixels) >= 1 << bpp:
                    raise ValueError(f'{name} cell {cell} uses an index outside 0–{(1 << bpp)-1}')
                if args.include_unchanged or pixels != nearest(tile.source, scale):
                    out[tile] = pixels
    if not out:
        raise ValueError('No edits found. Edit the indexed sheets or use --include-unchanged.')
    write(args.output, scale, out, args.force)


def merge(args):
    combined = {}
    scale = None
    for path in args.packs:
        new_scale, records = read(path)
        if not new_scale or scale not in (new_scale, None):
            raise ValueError('Merge requires packs of the same scale')
        scale = new_scale
        for k, value in records.items():
            if not args.prefer_last and k in combined and combined[k] != value:
                raise ValueError(f'Conflicting edits for {SETS[k.layer]} in {path}. Use --prefer-last to replace.')
            combined[k] = value
        if HEADER.size+(KEY.size+64*scale*scale)*len(combined) > LIMIT:
            raise ValueError('Combined pack exceeds 32 MiB')
    write(args.output, scale, combined, args.force)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    actions = p.add_subparsers(required=True)
    for fn in (inspect, export, build, merge):
        action = actions.add_parser(fn.__name__)
        action.set_defaults(fn=fn)
        if fn in (inspect, export):
            action.add_argument('file', type=Path, help='capture (.ebtiles) or pack (.ebhd)')
        if fn in (export, build):
            action.add_argument('directory', type=Path)
        if fn == export:
            action.add_argument('--scale', type=int, choices=SCALES, help='default 4 for captures')
            action.add_argument('--by-slot', action='store_true', help='keep separate tile numbers')
            action.add_argument('--set', action='append', choices=SETS, help='repeat to select layers')
            action.add_argument('--smooth', action='store_true', help='seed sheets with Scale2x passes')
        if fn in (build, merge):
            action.add_argument('output', type=Path)
            action.add_argument('--force', action='store_true', help='atomically replace the output file')
        if fn == build:
            action.add_argument('--include-unchanged', action='store_true', help='include nearest-neighbor cells')
        if fn == merge:
            action.add_argument('packs', type=Path, nargs='+')
            action.add_argument('--prefer-last', action='store_true')
    args = p.parse_args()
    try:
        args.fn(args)
    except (ValueError, OSError, csv.Error, struct.error) as e:
        p.error(str(e))
    except ModuleNotFoundError:
        p.error('Install Pillow to work with indexed PNG sheets.')


if __name__ == '__main__':
    main()
