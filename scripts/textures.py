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
COMPACT = b'EBHD2\r\n\x1a'
MAX_TILES = 262144
CAPTURE_LIMIT = HEADER.size + MAX_TILES*(KEY.size + 512)
LIMIT = HEADER.size + MAX_TILES*(KEY.size + 2 + 4096)
MANIFEST_LIMIT = MAX_TILES*256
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


def unpack_rows(value, bpp):
    if len(value) == 4096:
        return value
    if len(value) < 8 or not value[0] & 1:
        raise ValueError('Missing first row in compact tile')
    out = bytearray()
    pos = 8
    for y in range(64):
        if not value[y//8] & (1 << (y % 8)):
            out.extend(out[-64:])
            continue
        left = 64
        while left:
            if pos + (2 if bpp == 8 else 1) > len(value):
                raise ValueError('Truncated compact tile')
            code = value[pos]
            pos += 1
            if bpp == 8:
                n, color = code+1, value[pos]
                pos += 1
            else:
                n, color = (code >> 4)+1, code & 15
            if n > left or color >= 1 << bpp:
                raise ValueError('Invalid compact run')
            out.extend(bytes([color])*n)
            left -= n
    if pos != len(value):
        raise ValueError('Trailing bytes in compact tile')
    return bytes(out)


def pack_rows(value, bpp):
    out = bytearray(8)
    last = None
    for y in range(64):
        row = value[64*y:64*y+64]
        if row == last:
            continue
        last = row
        out[y//8] |= 1 << (y % 8)
        x = 0
        while x < 64:
            end = x+1
            limit = 64 if bpp == 8 else min(x+16,64)
            while end < limit and row[end] == row[x]:
                end += 1
            if bpp == 8:
                out.extend((end-x-1,row[x]))
            else:
                out.append(((end-x-1) << 4) | row[x])
            x = end
        if len(out) >= 4096:
            return value
    return bytes(out)


class Reader:
    """Read and validate one record at a time. Consume all rows before committing output."""
    def __init__(self, f):
        self.f = f
        header = f.read(HEADER.size)
        if len(header) != HEADER.size:
            raise ValueError('Truncated header')
        magic, scale, flags, size, count, length, crc, reserved = HEADER.unpack(header)
        self.compact = magic == COMPACT
        capture = magic == DUMP
        if not ((capture and scale == 0) or (magic == PACK and scale in SCALES)
                or (self.compact and scale == 8)):
            raise ValueError('Unknown EarthBound capture or texture pack format')
        limit = CAPTURE_LIMIT if capture else LIMIT
        if (flags > int(self.compact) or size != HEADER.size or any(reserved)
                or count > MAX_TILES or (scale and not count) or length+size > limit
                or length+size != os.fstat(f.fileno()).st_size):
            raise ValueError('Invalid header, file size or tile count')
        self.scale, self.count, self.flags = scale, count, flags
        self.crc = crc

    def __iter__(self):
        seen = set()
        crc = 0
        for i in range(self.count):
            key = self.f.read(KEY.size)
            if len(key) != KEY.size or key in seen:
                raise ValueError(f'Duplicate or incomplete record {i+1}')
            seen.add(key)
            tile = Tile(*KEY.unpack(key))
            tile.check(not self.scale)
            crc = zlib.crc32(key,crc)
            size = 64*self.scale*self.scale if self.scale else 2 << tile.bpp
            if self.compact:
                data = self.f.read(2)
                crc = zlib.crc32(data,crc)
                size = int.from_bytes(data,'little')
                if len(data) != 2 or not 0 < size <= 4096:
                    raise ValueError(f'Bad compact tile size in record {i+1}')
            value = self.f.read(size)
            if len(value) != size:
                raise ValueError(f'Truncated record {i+1}')
            crc = zlib.crc32(value,crc)
            if self.compact:
                value = unpack_rows(value,tile.bpp)
            if self.scale and tile.bpp < 8 and max(value) >= 1 << tile.bpp:
                raise ValueError(f'Invalid palette index in record {i+1}')
            yield tile,value
        if self.f.read(1) or crc != self.crc:
            raise ValueError('Unexpected trailing data or checksum mismatch')


def read(path):
    """Convenience interface for small packs and tests."""
    with path.open('rb') as f:
        source = Reader(f)
        return source.scale,dict(source)


def write_records(path, scale, records, force=False, compact=False, flags=0):
    if scale not in SCALES or (compact and scale != 8) or flags not in (0, int(compact)):
        raise ValueError('Use scale 2, 4 or 8. Compact packs require scale 8.')
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        tmp = Path(f.name)
        try:
            f.write(bytes(HEADER.size))
            count = crc = 0
            seen = set()
            for tile, pixels in records:
                tile.check()
                key = tile.encode()
                if count >= MAX_TILES or key in seen:
                    raise ValueError('A pack must have at most 262,144 unique tiles')
                seen.add(key)
                if len(pixels) != 64*scale*scale or max(pixels) >= 1 << tile.bpp:
                    raise ValueError('Replacement has the wrong size or palette indices')
                if compact:
                    pixels = pack_rows(pixels,tile.bpp)
                    key += len(pixels).to_bytes(2,'little')
                f.write(key)
                f.write(pixels)
                crc = zlib.crc32(pixels,zlib.crc32(key,crc))
                count += 1
            if not count:
                raise ValueError('No edits found. Edit the indexed sheets or use --include-unchanged.')
            length = f.tell()-HEADER.size
            f.seek(0)
            f.write(HEADER.pack(COMPACT if compact else PACK, scale, flags, HEADER.size,
                                count, length, crc, bytes(8)))
            f.flush()
            os.fsync(f.fileno())
            if force:
                os.replace(tmp, path)
            else:
                os.link(tmp, path)
        finally:
            tmp.unlink(missing_ok=True)
    print(f'Wrote {count:,} tiles at {scale}× to {path}')


def write(path, scale, records, force=False, compact=False, flags=0):
    write_records(path, scale, records.items(), force, compact, flags)


def inspect(args):
    with args.file.open('rb') as f:
        source = Reader(f)
        groups = Counter((k.layer,k.bpp) for k,_ in source)
    mode = f'{source.scale}× pack' if source.scale else 'capture'
    if source.compact:
        mode += ' · EBHD2' + (' · Postcard fallback' if source.flags else '')
    print(f'{args.file} · {mode} · {source.count:,} tiles')
    for (layer, bpp), count in sorted(groups.items()):
        print(f'  {SETS[layer]:7} {bpp} bpp   {count:7,}')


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
    # Group the editable sheets on disk. The decoded pixels of a maximum
    # size pack can occupy a full GiB even when the input is compact.
    with tempfile.TemporaryFile() as spool:
        export_sheets(args,spool)


def export_sheets(args,spool):
    from PIL import Image
    grouped = defaultdict(dict)
    with args.file.open('rb') as f:
        source = Reader(f)
        original_scale = source.scale
        if original_scale and (args.by_slot or args.smooth or args.scale not in (None, original_scale)):
            raise ValueError('Exporting a pack preserves its artwork, scale and slot rules.')
        scale = original_scale or args.scale or 4
        side = scale*8
        for k,value in source:
            if args.set and SETS[k.layer] not in args.set:
                continue
            if not (args.by_slot or original_scale):
                k = Tile(k.layer, k.bpp, ANY, k.source)
            group = grouped[k.layer, k.bpp]
            if k not in group:
                group[k] = spool.tell()
                spool.write(value)
    if not grouped:
        raise ValueError('No captured tiles match your selection')
    args.directory.mkdir(parents=True, exist_ok=False)
    # Even a completely redrawn sheet uses original patterns in tiles.tsv.
    (args.directory/'.gitignore').write_text('*\n', encoding='ascii')
    if source.compact:
        mode = 'EBHD2 Postcard' if source.flags else 'EBHD2'
        (args.directory/'pack-format.txt').write_text(mode+'\n',encoding='ascii')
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
                for cell, (k, offset) in enumerate(batch):
                    spool.seek(offset)
                    value = spool.read(side*side if original_scale else 2 << bpp)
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
    groups = defaultdict(list)
    seen = set()
    scale = None
    manifest = args.directory/'tiles.tsv'
    if manifest.stat().st_size > MANIFEST_LIMIT:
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
            if (len(page) not in (3,4) or not page.isdecimal() or int(page) >= MAX_TILES//256 or name != sheet_name(tile, int(page)) or
                    not 0 <= n < 256 or n != len(groups[name]) or tile in seen):
                raise ValueError(f'Invalid sheet, duplicate tile or cell on line {rows.line_num}')
            groups[name].append(tile)
            seen.add(tile)
    if not seen:
        raise ValueError('No cells in tiles.tsv')
    mode = args.directory/'pack-format.txt'
    compact,flags = args.compact,0
    if mode.exists():
        with mode.open('rb') as f:
            tag = f.read(32).strip()
        if tag not in (b'EBHD2', b'EBHD2 Postcard') or mode.stat().st_size > 31:
            raise ValueError('Unknown pack format')
        compact,flags = True,int(tag == b'EBHD2 Postcard')
    write_records(args.output, scale, edited_tiles(args,groups,scale), args.force, compact, flags)


def edited_tiles(args,groups,scale):
    from PIL import Image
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
                    yield tile,pixels


def merge(args):
    combined = {}
    scale,compact,flags = None,False,0
    with tempfile.TemporaryFile() as spool:
        for path in args.packs:
            with path.open('rb') as f:
                source = Reader(f)
                if not source.scale or scale not in (source.scale, None):
                    raise ValueError('Merge requires packs of the same scale')
                scale = source.scale
                compact |= source.compact
                flags |= source.flags
                for k,value in source:
                    if k in combined:
                        spool.seek(combined[k])
                        if not args.prefer_last:
                            if spool.read(len(value)) != value:
                                raise ValueError(f'Conflicting edits for {SETS[k.layer]} in {path}. Use --prefer-last to replace.')
                            continue
                    else:
                        if len(combined) >= MAX_TILES:
                            raise ValueError('Combined pack exceeds 262,144 tiles')
                        combined[k] = spool.seek(0,os.SEEK_END)
                    spool.write(value)

        def records():
            spool.seek(0)
            for tile in combined:
                yield tile,spool.read(64*scale*scale)
        write_records(args.output, scale, records(), args.force, compact, flags)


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
            action.add_argument('--compact', action='store_true', help='use EBHD2 compression for an 8× pack')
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
