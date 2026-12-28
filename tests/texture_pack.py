#!/usr/bin/env python3
"""Run the portable HD renderer fixtures and editing round trip without a ROM."""
import argparse
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import zlib
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'scripts'))
import textures as tx


def fixtures(folder):
    for scale in tx.SCALES:
        edits = {}
        for layer, bpp, slot in [(0,4,3),(1,4,5),(4,4,7),(0,2,3),(0,8,3)]:
            source = bytes((x+2*y+layer+1) % 4 if y else 0 for y in range(8) for x in range(8))
            replacement = bytes(1+(i+2*j+layer) % ((1 << bpp)-1) if (i+3*j+layer) % 5 else 0
                                for j in range(8*scale) for i in range(8*scale))
            if layer == 0:
                # The exact entry has to override this transparent wildcard.
                edits[tx.Tile(layer,bpp,tx.ANY,source)] = bytes(64*scale*scale)
            else:
                slot = tx.ANY
            edits[tx.Tile(layer,bpp,slot,source)] = replacement
        tx.write(folder/f'fixture{scale}.ebhd',scale,edits)
    blob = (folder/'fixture2.ebhd').read_bytes()
    head = tx.HEADER.size
    step = tx.KEY.size+256

    def change(offset, value):
        data = bytearray(blob)
        data[offset:offset+len(value)] = value
        data[20:24] = zlib.crc32(data[head:]).to_bytes(4,'little')
        return data

    for i, invalid in enumerate([
            b'not a pack', blob[:-1], blob+b'!', change(8,b'\x03'),
            blob[:-1]+bytes([blob[-1]^1]), change(head+step,blob[head:head+step]),
            change(head+tx.KEY.size,b'\x10'), change(head,b'\x05'), change(24,b'\x01')]):
        path = folder/f'bad{i}.ebhd'
        path.write_bytes(invalid)
        try:
            tx.read(path)
        except ValueError:
            pass
        else:
            raise AssertionError(f'Invalid pack accepted: {i}')


def cli(*args, ok=True):
    r = sp.run([sys.executable,ROOT/'scripts/textures.py',*args],text=True,capture_output=True)
    if (r.returncode == 0) != ok:
        raise AssertionError((args, r.stdout, r.stderr))
    return r.stdout


def test(folder, binary):
    fixtures(folder)
    sp.run([binary.resolve(),folder],check=True)
    supplied = folder/'fixture8.ebhd'
    assert (folder/'profile/textures.ebhd').read_bytes() == supplied.read_bytes()
    capture = folder/'capture.ebtiles'
    assert tx.read(capture)[0] == 0
    assert 'sprites' in cli('inspect',capture)
    art = folder/'indexed art'
    cli('export',capture,art,'--by-slot','--scale','4')
    assert (art/'.gitignore').read_bytes()==b'*\n'
    built = folder/'custom.ebhd'
    cli('build',art,built,ok=False)
    manifest = art/'tiles.tsv'
    original = manifest.read_bytes()
    for bad in (b'../bg1-4bpp-000.png', b'bg1-4bpp--01.png', b'bg1-4bpp-000.png.bak'):
        manifest.write_bytes(original.replace(b'bg1-4bpp-000.png',bad))
        cli('build',art,built,'--include-unchanged',ok=False)
    manifest.write_bytes(original)
    src = art/'bg1-4bpp-000.png'
    with Image.open(src) as image:
        assert image.mode == 'P' and image.info['transparency'] == 0
        image.putpixel((0,0),14)
        image.save(src)
    cli('build',art,built)
    scale, tiles = tx.read(built)
    assert scale == 4 and len(tiles) == 1 and next(iter(tiles.values()))[0] == 14
    assert (art/'preview'/src.name).is_file()
    cli('build',art,built,ok=False)
    with Image.open(src) as image:
        image.putpixel((0,0),12)
        image.save(src)
    other = folder/'other.ebhd'
    cli('build',art,other)
    merged = folder/'merged.ebhd'
    cli('merge',merged,built,built)
    assert tx.read(merged) == tx.read(built)
    cli('merge',merged,built,other,'--force',ok=False)
    assert tx.read(merged) == tx.read(built)
    cli('merge',merged,built,other,'--force','--prefer-last')
    assert tx.read(merged) == tx.read(other)
    cli('merge',merged,built,supplied,'--force',ok=False)
    with Image.open(src) as image:
        image.convert('RGB').save(src)
    cli('build',art,built,'--force',ok=False)
    assert tx.read(built) == (scale, tiles)
    for n in tx.SCALES:
        source = folder/f'fixture{n}.ebhd'
        tmp = folder/f'sheets-{n}'
        cli('export',source,tmp)
        cli('build',tmp,other,'--include-unchanged','--force')
        assert tx.read(other) == tx.read(source)
    cli('export',capture,folder/'smooth','--smooth','--set','sprites')
    cli('build',folder/'smooth',other,'--force','--include-unchanged')
    assert all(k.layer == 4 and k.slot == tx.ANY for k in tx.read(other)[1])
    print('PASS indexed sheet editing, round trip, CRC, invalid reload, merging, palette and scale checks')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path,nargs='?')
    p.add_argument('--fixtures',type=Path,help='write synthetic files for the Android native test')
    a = p.parse_args()
    if a.fixtures:
        a.fixtures.mkdir(parents=True,exist_ok=False)
        fixtures(a.fixtures)
    elif a.binary:
        with tempfile.TemporaryDirectory() as tmp:
            test(Path(tmp),a.binary)
    else:
        p.error('specify eb-hd-test or --fixtures DIR')
