#!/usr/bin/env python3
"""Check the built packages without touching an installed app or personal save."""
import argparse
from hashlib import sha256
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess as sp
import tarfile
import tempfile
from zipfile import ZipFile, ZIP_STORED

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / 'dist'
CACHE = '9adbd57a7d5c3a5c845d7387f45c37692d980b756df6b3c481c0e91d93285389'
LIBS = {'lib/arm64-v8a/libearthbound_us.so':183, 'lib/x86_64/libearthbound_us.so':62}
APK_FILES = {'AndroidManifest.xml', 'classes.dex', 'res/drawable/icon.xml', 'resources.arsc',
             'assets/notices/CREDITS.md', 'assets/notices/Tamp.txt', 'assets/notices/SHA-256.md',
             'assets/notices/LakeSnes.txt', *LIBS}
PROJECT = 'EarthBound-project'
LINUX = 'EarthBound-linux-x86_64'


def verify_library(blob, machine):
    assert blob.startswith(b'\x7fELF\x02\x01') and struct.unpack_from('<H', blob, 18)[0] == machine
    phoff = struct.unpack_from('<Q', blob, 32)[0]
    size, count = struct.unpack_from('<HH', blob, 54)
    loads = 0
    for i in range(count):
        kind, _, off, va, _, _, _, align = struct.unpack_from('<II6Q', blob, phoff + i * size)
        if kind == 1:
            assert align >= 16384 and (va - off) % 16384 == 0
            loads += 1
    assert loads


def android_payload(path):
    with ZipFile(path) as archive, path.open('rb') as binary:
        assert archive.testzip() is None
        assert len(archive.namelist()) == len(set(archive.namelist()))
        app = {}
        for entry in archive.infolist():
            if re.fullmatch(r'META-INF/(MANIFEST\.MF|EARTHBOU\.(SF|RSA))', entry.filename):
                continue
            assert entry.filename in APK_FILES, entry.filename
            blob = archive.read(entry)
            if entry.filename in LIBS:
                assert entry.compress_type == ZIP_STORED
                binary.seek(entry.header_offset + 26)
                filename_len, extra = struct.unpack('<HH', binary.read(4))
                assert (entry.header_offset + 30 + filename_len + extra) % 16384 == 0
                verify_library(blob, LIBS[entry.filename])
            app[entry.filename] = blob
        assert app.keys() == APK_FILES
        return app


def match_android(original, rebuilt):
    for name, data in original.items():
        other = rebuilt[name]
        if data == other:
            continue
        assert name in LIBS, name
        # Compare the entire ELF except for the 20-byte GNU linker build ID.
        header = struct.pack('<III', 4, 20, 3) + b'GNU\0'
        assert data.count(header) == 1 and other.count(header) == 1
        i = data.index(header) + len(header)
        assert data[:i] == other[:i] and data[i+20:] == other[i+20:], name
        print('Different linker build ID only', name)


def main():
    if not __debug__:
        raise SystemExit('Do not use -O for verification')
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('cartridge', type=Path, nargs='?', default=ROOT/'EarthBound.smc')
    p.add_argument('--compare', type=Path, help='dist folder from an independent rebuild')
    args = p.parse_args()
    sp.run(['sha256sum', '-c', 'SHA256SUMS'], cwd=DIST, check=True)
    payload = android_payload(DIST/'EarthBound-android.apk')
    linux = (DIST/'EarthBound').read_bytes()
    assert linux.startswith(b'\x7fELF\x02\x01')
    if args.compare:
        assert linux == (args.compare/'EarthBound').read_bytes()
        match_android(payload, android_payload(args.compare/'EarthBound-android.apk'))
    print('PASS Android ABIs, library alignment and package contents')
    with ZipFile(DIST/(PROJECT+'.zip')) as z:
        assert z.testzip() is None
        for entry in z.infolist():
            name = PurePosixPath(entry.filename).relative_to(PROJECT)
            assert '..' not in name.parts and name.parts[0] not in {'upstream','private','build','dist'}
            assert name.suffix in {'.h','.c','.md','.java','.xml','.inc','.cmake','.sh','.txt','.html','.py','.Dockerfile'} \
                or str(name)=='.gitignore', name
            assert z.read(entry) == (ROOT/name).read_bytes()
            assert '\0' not in z.read(entry).decode('utf-8')
            if name.suffix == '.sh':
                assert entry.external_attr >> 16 & 0o111
    with tarfile.open(DIST/(LINUX+'.tar.gz')) as tf, tempfile.TemporaryDirectory() as tmp:
        for entry in tf:
            path = PurePosixPath(entry.name).relative_to(LINUX)
            assert '..' not in path.parts and entry.isfile()
            if path.name == 'EarthBound':
                assert entry.mode & 0o111 and tf.extractfile(entry).read() == linux
            elif str(path) == 'scripts/textures.py':
                assert tf.extractfile(entry).read() == (ROOT/path).read_bytes()
            else:
                assert path.suffix in {'.md','.txt'}
        tf.extractall(tmp, filter='data')
        for f in ['docs/TEXTURES.md','scripts/textures.py']:
            assert (Path(tmp)/LINUX/f).read_bytes() == (ROOT/f).read_bytes()
        binary = Path(tmp) / LINUX / 'EarthBound'
        profile = Path(tmp) / 'temporary game'
        cmd = [binary, '--import-only', '--data-dir', profile]
        assert sp.run(cmd, cwd=tmp, capture_output=True).returncode == 1
        sp.run(cmd+['--rom', args.cartridge.resolve()], cwd=tmp, check=True)
        cache = profile/'retail-v1.ebdata'
        assert sha256(cache.read_bytes()).hexdigest() == CACHE
        sp.run(cmd, cwd=tmp, check=True)
        assert not (profile/'EarthBound.srm').exists()
    print('PASS project files, Linux archive, fresh import and cache-only reopen')


if __name__ == '__main__':
    main()
