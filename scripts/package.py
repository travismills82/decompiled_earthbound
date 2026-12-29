#!/usr/bin/env python3
"""Build local player and project archives from explicit inputs, without user data."""
from hashlib import sha256
import gzip
import io
from pathlib import Path
import subprocess
import tarfile
import tempfile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / 'dist'
LINUX = 'EarthBound-linux-x86_64'
PROJECT = 'EarthBound-project'
DOCS = ['README.md', 'docs/BUILD.md', 'docs/CREDITS.md', 'docs/TESTING.md', 'docs/TEXTURES.md']
FILES = DOCS + """
.gitignore CMakeLists.txt play.sh
android/AndroidManifest.xml android/bridge.c
android/res/drawable/icon.xml android/res/values/style.xml
android/src/org/earthbound/us/ControlMap.java
android/src/org/earthbound/us/GameActivity.java
android/src/org/earthbound/us/GameCanvas.java
android/src/org/earthbound/us/GameRunner.java
android/src/org/earthbound/us/Gamepad.java
android/src/org/earthbound/us/NativeGame.java
android/src/org/earthbound/us/SmoothShader.java
android/src/org/earthbound/us/TouchLayout.java
native/controls.h native/postcard.h native/postcard.c native/card_writer.inc
native/hallz.c native/hallz.h native/import.c native/import.h
native/hd.c native/hd.h native/hd_composite.inc native/hd_tiles.inc
native/ppu.cmake native/smooth.c native/smooth_gl.h
native/linux.c native/overlay.h native/player.c native/player.h native/storage.c native/storage.h
native/layout/asset_ids.h native/layout/conversion.inc native/layout/embedded_assets.h
native/layout/embedded_assets_decl.h native/layout/items_generated.h native/layout/layout.h
native/layout/music_generated.h native/layout/registry.c
scripts/Linux.Dockerfile scripts/android.sh scripts/index.html scripts/index.py
scripts/linux.sh scripts/make_registry.py scripts/native-android.sh scripts/notices.sh
scripts/package.py scripts/rebuild.sh scripts/recover.py scripts/requirements.txt
scripts/source-map.sh scripts/sources.py scripts/textures.py
tests/ControlMapTest.java tests/android-pad.py tests/artifacts.py tests/avd.sh tests/check.c tests/controller.c tests/desktop.py
tests/device-replay.sh tests/import.c tests/onett.txt tests/replay.py tests/route.py
tests/device-textures.sh tests/hd.c tests/postcard.py tests/shader.c tests/texture_pack.py
tests/run_opening.py tests/scenes.py tests/storage.py
third_party/sha256/LICENSE.md third_party/sha256/sha-256.c third_party/sha256/sha-256.h
""".split()


def checked_file(path):
    if not path.is_file() or path.resolve() != path:
        raise SystemExit(f'Expected a regular file at {path}')
    return path.read_bytes()


def project_zip(path):
    with ZipFile(path, 'w') as archive:
        for name in sorted(FILES):
            data = checked_file(ROOT / name)
            data.decode('utf-8')
            if b'\0' in data:
                raise SystemExit(f'Unexpected binary input: {name}')
            entry = ZipInfo(f'{PROJECT}/{name}')
            entry.create_system = 3
            entry.external_attr = (0o100755 if name.endswith('.sh') else 0o100644) << 16
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(path) as archive:
        if archive.testzip() or len(archive.namelist()) != len(set(FILES)):
            raise SystemExit('Project archive failed verification')


def linux_archive(path, notices, binary):
    contents = {'EarthBound': binary, 'scripts/textures.py': checked_file(ROOT/'scripts/textures.py')}
    contents.update({name: checked_file(ROOT / name) for name in DOCS})
    for name in ['Tamp.txt', 'LakeSnes.txt', 'SHA-256.md', 'SDL2.txt']:
        contents['notices/' + name] = checked_file(notices / name)
    with path.open('wb') as stream, gzip.GzipFile(filename='', fileobj=stream, mode='wb',
                                                  mtime=0) as out, tarfile.open(fileobj=out, mode='w') as tar:
        for name, data in sorted(contents.items()):
            info = tarfile.TarInfo(f'{LINUX}/{name}')
            info.mode = 0o755 if name == 'EarthBound' else 0o644
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
    with tarfile.open(path) as tar:
        for name, data in contents.items():
            if tar.extractfile(f'{LINUX}/{name}').read() != data:
                raise SystemExit(f'Linux archive differs at {name}')


def main():
    binary = checked_file(DIST / 'EarthBound')
    if binary != checked_file(ROOT / 'build/portable/EarthBound.stripped'):
        raise SystemExit('First build the portable Linux player with scripts/linux.sh --portable')
    apk = checked_file(DIST / 'EarthBound-android.apk')
    with ZipFile(io.BytesIO(apk)) as package:
        required = {'classes.dex', 'AndroidManifest.xml', 'lib/arm64-v8a/libearthbound_us.so',
                    'lib/x86_64/libearthbound_us.so', 'assets/notices/CREDITS.md'}
        if not required.issubset(package.namelist()) or package.testzip():
            raise SystemExit('Incomplete Android package')
        if package.read('assets/notices/CREDITS.md') != checked_file(ROOT / 'docs/CREDITS.md'):
            raise SystemExit('Rebuild the APK to update its notices')
    with tempfile.TemporaryDirectory(dir=DIST) as d:
        temp = Path(d)
        notices = temp / 'notices'
        subprocess.run([ROOT / 'scripts/notices.sh', notices, 'linux'], check=True)
        project = temp / (PROJECT + '.zip')
        desktop = temp / (LINUX + '.tar.gz')
        project_zip(project)
        linux_archive(desktop, notices, binary)
        lines = []
        for artifact in [DIST / 'EarthBound', DIST / 'EarthBound-android.apk', desktop, project]:
            lines.append(f'{sha256(artifact.read_bytes()).hexdigest()}  {artifact.name}\n')
        for artifact in [project, desktop]:
            artifact.replace(DIST / artifact.name)
        result = temp / 'SHA256SUMS'
        result.write_text(''.join(lines))
        result.replace(DIST / result.name)
    subprocess.run(['sha256sum', '--check', 'SHA256SUMS'], cwd=DIST, check=True)


if __name__ == '__main__':
    main()
