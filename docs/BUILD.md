# Rebuilding EarthBound

Start in the project root on Linux. The repository contains the Android and Linux players, import rules, headers, build tools and tests. The first source checkout needs Git and internet access. The pinned game code and its dependencies live in `upstream/`. After importing the cartridge, both players work offline.

## Two build paths

* **SNES** uses the community 65816 disassembly, extracted cartridge resources, and the donor's sound program. The assembler and linker create a cartridge image. The verification step compares the result with every byte of the unheadered input.
* **Linux and Android** compile the [community C reconstruction](CREDITS.md) for the target CPU. The original game logic runs as native code. A software renderer implements SNES video behavior and HD tile composition. Smooth 4X uses the GPU where supported. LakeSnes runs the SPC700 sound program and DSP. The original studio C source and development history are unavailable.

Both paths target the US retail image. A 512-byte copier header is recognized and skipped. The unheadered image is 3,145,728 bytes. Its SHA-256 is `a8fe2226728002786d68c27ddddf0b90a894db52e4dfe268fdf72a68cae5f02e`.

## Native builds

Use Python 3.12 or newer, Git, CMake, Ninja, and a C compiler with fixed-width enum support. Clang is a good choice for older distributions. Build tools were exercised with Python 3.14, Clang 14 and 21, GCC 15, and the Android NDK Clang toolchain. Use `JOBS=2` to limit parallel compilation in the native players. A source-only fetch can be run separately.

```sh
python3 scripts/sources.py
```

The build uses `native/ppu.cmake` to insert hooks into a build-directory copy of the pinned PPU renderer. The adapter checks the source digest before applying the hooks. The checkout and recovered C sources are left unchanged. If you change the upstream renderer itself, review the hooks against the new revision. The source browser builds the unmodified renderer with `EB_SOURCE_INDEX=ON` so its links still refer to the recovered file and line numbers.

Both builds include the Postcard 8× generator. It runs after a local cartridge import. The [graphics guide](TEXTURES.md) covers the shared shader, texture file format and optional Python editor. Pillow is needed only for PNG work and the editing tests.

### Linux

Install SDL2 development headers and the SDL2 CMake package for a system build. Use SDL 2.24 or later to run the virtual-controller tests. The optional file picker looks for Zenity or KDialog. The command-line importer and drag-and-drop also work without a picker.

```sh
CC=clang scripts/linux.sh
./play.sh --rom "/absolute/path/to/EarthBound.smc"
```

The portable x86-64 build requires Docker, curl and sha256sum. It verifies the SDL 2.32.10 source archive and builds the toolchain in a Debian 12 image. Only the source directories and isolated build output are mounted for compilation. The image ID is cached in `build/linux-toolchain-id`. The resulting program links SDL2 statically and uses the host's window system and audio drivers.

```sh
scripts/linux.sh --portable
dist/EarthBound --help
```

Both commands write `dist/EarthBound`. The system and portable test binaries are under `build/linux/` and `build/portable/`, respectively. Use `--data-dir` for a separate play profile.

### Android

Set `JAVA_HOME` to a JDK 17 install and `ANDROID_HOME` to the SDK. The project uses platform 36, Build Tools 36.0.0, the NDK, CMake, Ninja, zip, and OpenSSL. The tested NDK was r27d (27.3.13750724). The script recognizes both `$ANDROID_HOME/ndk` and versioned installations. Set `ANDROID_NDK_HOME` to select a specific NDK. No Gradle download is needed.

```sh
scripts/android.sh
```

The signed APK is `dist/EarthBound-android.apk`. It targets Android API 36 and supports API 26 or newer on arm64-v8a and x86_64. It includes a 16 KiB aligned native library for each ABI. The build verifies the signature, alignment and declared permissions. The Android code and XML live in `android/`. `android/bridge.c` is the JNI boundary and `scripts/native-android.sh` builds the libraries and native tests independently.

The first APK build generates a private local signing identity. Keep **both** files in `private/signing/` private and backed up. For builds in another folder set `EB_SIGNING_DIR` to that original directory. A local build with a new key cannot update an installed GitHub release. Updates require the same signing identity to preserve the installed app data. Avoid removing the existing app to work around a signature mismatch. Export the battery save first. ADB users can install a verified matching update with `adb -s SERIAL install -r dist/EarthBound-android.apk`.

## Recover the cartridge and browse sources

Also install the cc65 tools (`ca65` and `ld65`), binutils (`nm` and `addr2line`), Python venv support, and pip. The tested cc65 distribution package was 2.19. The recovery script creates an isolated environment in `build/recovery-env` and installs the versions in `scripts/requirements.txt`. Use a new target directory for a new extraction.

```sh
# Fresh project with the donor at EarthBound.smc
CC=clang scripts/rebuild.sh

# Existing extracted tree in this workspace
CC=clang scripts/rebuild.sh --reuse

# Separate verification run in a fresh directory
ROM="/absolute/path/to/EarthBound.smc" WORK="$PWD/private/second" CC=clang scripts/rebuild.sh
```

The script declines to overwrite an existing extraction unless explicitly asked to reuse its sources. Reuse reassembles and regenerates build outputs. An intentional change to the retail bytes fails the exact comparison. Keep a separate working tree for experimentation.

Open `private/recovered/SOURCE.html` directly in a browser. It works without a server. Search by name or address and switch between ROM labels, C definitions and banks. The C links indicate unique name matches and do not establish identical implementations.

| Default path under `private/recovered/` | Contents |
| --- | --- |
| `asm/`, `include/`, `snes.cfg` | Annotated assembly, definitions and linker configuration |
| `asm/bin/`, `src/assets/` | Extracted binary resources and editable assets |
| `src/game/`, `src/entity/`, `src/intro/`, `src/core/` | C game logic, entities, startup and state |
| `build/earthbound.sfc`, `build/verification.json` | Verified SNES image and comparison result |
| `build/US/*.lst`, `build/earthbound.map`, `.sym`, `.dbg` | Assembler listings and linker outputs |
| `build/symbols.tsv`, `build/functions.tsv`, `build/banks.tsv` | Navigable source and bank tables |
| `build/resource-hashes.tsv`, `build/reference.ebdata` | Asset offsets, lengths, digests and reference cache |

The normal player builds use the pinned `upstream/earthbound/src` plus the checked-in layout tables. The source index is built against the recovered C copy. To test C changes to that copy in a separate SDL build, use a distinct CMake output directory.

```sh
CC=clang cmake -S . -B build/edited -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DGAME="$PWD/private/recovered/src"
cmake --build build/edited --parallel 2
build/edited/EarthBound --data-dir "$PWD/build/edited/profile" --rom "$PWD/EarthBound.smc"
```

The native importer deliberately checks the retail data. Edits to extracted assets do not silently change the user cache. `scripts/make_registry.py` regenerates and checks the conversion tables during recovery. The runtime reads and verifies all 1,228 resources, expands and relocates the dialogue, and repacks graphics when required. The cache is 3,837,909 bytes with SHA-256 `9adbd57a7d5c3a5c845d7387f45c37692d980b756df6b3c481c0e91d93285389`.

## Local packages

After both the portable Linux build and the Android build, run the following.

```sh
python3 scripts/package.py
(cd dist && sha256sum -c SHA256SUMS)
```

The Linux tarball contains the executable with the pack generator, the texture editor, docs and dependency notices. The project ZIP is assembled from an explicit list of text files. It excludes the build tree, upstream checkout, cartridge, converted cache, extracted resources, signing files, test screenshots, tile captures, custom packs and saves. Extract with a tool that preserves shell script permissions. Keep private data and the signing identity out of published packages. See [credits](CREDITS.md) and the [test record](TESTING.md).
