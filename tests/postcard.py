#!/usr/bin/env python3
"""Generate the local 8x pack twice without changing a player's saved profile."""
import argparse
from collections import Counter
from hashlib import sha256
from pathlib import Path
import subprocess as sp
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'scripts'))
import textures as tx


def check(binary, rom, folder):
    data = folder/'profile'
    first = folder/'my first pack.ebhd'
    other = folder/'regenerated.ebhd'
    cmd = [binary.resolve(),'--data-dir',data]
    sp.run([*cmd,'--rom',rom.resolve(),'--make-postcard',first],check=True)
    assert not first.stat().st_mode & 0o077
    original = first.read_bytes()
    assert 0 < len(original) < 30645*(tx.KEY.size+4096)
    assert not list(data.glob('*.srm')) and not list(data.glob('suspend.*'))
    with first.open('rb') as stream:
        pack = tx.Reader(stream)
        assert pack.compact and pack.flags == 1 and pack.scale == 8
        counts = Counter()
        for key, value in pack:
            assert key.slot == tx.ANY and key.bpp == 4 and len(value) == 4096
            counts[key.layer] += 1
        assert counts == {0:9125,1:9125,4:12395}
    # Reuse the converted cache. Output is exclusive, even if the path
    # points at a pre-existing custom pack or a symbolic link.
    link = folder/'link.ebhd'
    link.symlink_to(first)
    for target in (first,link):
        assert sp.run([*cmd,'--make-postcard',target],capture_output=True).returncode != 0
        assert first.read_bytes() == original
    sp.run([*cmd,'--make-postcard',other],check=True)
    assert other.read_bytes() == original
    sp.run([*cmd,'--textures',first,'--import-only'],check=True)
    print('PASS 30,645 local Postcard tiles, deterministic generation, private mode and no overwrite')
    print(len(original),'bytes',sha256(original).hexdigest())


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path)
    p.add_argument('cartridge',type=Path,nargs='?',default=ROOT/'EarthBound.smc')
    args = p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.binary,args.cartridge,Path(tmp))
