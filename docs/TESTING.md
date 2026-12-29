# EarthBound test record

These tests cover the US edition. The Android and desktop apps share their game, input sampling, storage, resource conversion, video and audio code. Controller events enter through platform-specific front ends.

## Postcard, pack loading and controls in v1.2.0

Tests on December 28, 2026 used the US cartridge, a portable Linux x86-64 build, an arm64 OnePlus 7 Pro and the project Android 15 emulator with 16 KiB pages. The physical phone tests used a separate profile for generated test saves and synthetic packs.

| Area | Observed result |
| --- | --- |
| Local generator | Two Linux exports matched byte for byte. Each contained 30,645 indexed 8× replacements in 7,911,879 bytes. Checked permissions and overwrite refusal. Reviewed opening, maps, sprites and battle scenes locally. |
| Large imports | Both players accepted 262,144 tiles in a 1,092,091,936-byte synthetic EBHD2 file. The Linux import peaked at about 38 MiB resident memory. Android imported through Options and the system picker. The installed checksum matched, the staged file was gone and a truncated replacement left the installed pack intact. |
| Renderer | 304,037,888 subpixels matched the native renderer in each run on Linux, arm64 Android and 16 KiB x86-64 Android. Tests include mixed 8-bit and 4-bit backgrounds, compressed rows, raw tiles, flips, priorities, fades, windows, transparency, malformed packs and lookups beyond 32 MiB. Linux passed the same synthetic cases under AddressSanitizer and UndefinedBehaviorSanitizer. |
| Game routes | Linux and the OnePlus matched at 47 gameplay and 30 scene checkpoints with matching audio blocks and battery saves. Unmodified 8× packs built from those captures also matched the original pixels across 384,972 and 242,537 tile runs respectively. The recorded routes cover selected scenes and part of the story. |
| Linux player | Tested the Zenity picker, capture, live reload, invalid replacement, F2 cycling, control changes from Continue, persistence and reset. All three virtual Xbox profiles passed button, trigger, remapping, swap and disconnect checks. The offscreen OpenGL Smooth 4X output matched the CPU reference. |
| Android controls | The physical phone detected the Xbox Wireless Controller. Tested changing A/B, using K to confirm, moving a touch button and saving its size. Android virtual Xbox Bluetooth and USB input exercised the remapped pause action. The emulator retained LT and Y across an update. Tested saving and canceling portrait layout changes. The JVM test checks 224 gamepad assignments. |
| Android installation | The signed APK installed fresh on the 7 Pro. The pulled APK matched the build. Verified 1,228 resources, selected Postcard 8× through Options and checked the default touch layout. On the 16 KiB emulator the signed APK also installed over the previous version and resumed a suspended session. |

Short, muted samples on the physical 7 Pro measured about 60 game updates per second in the Postcard intro, outside the house and in an animated battle. Each sample covered 600 game frames. Display refresh, long sessions, dense custom packs and other devices may differ. The software-rendered emulator ran more slowly. Use the [graphics guide](TEXTURES.md) for performance and storage considerations.

## Graphics in v1.1.0

Earlier results from December 27, 2026 follow.

| Area | Observed result |
| --- | --- |
| Smooth 4X | Read back the Linux OpenGL output at 4× in wide, classic and wide views. All pixels matched two CPU Scale2x passes. The test pattern changed 161,885 subpixels in wide view and 117,826 in classic view compared with nearest-neighbor scaling. The OnePlus 7 Pro selected the Android GPU shader. |
| Custom packs | Synthetic 2×, 4× and 8× packs passed 211,943,424 subpixel comparisons per run on Linux x86-64, the OnePlus 7 Pro and a 16 KiB page Android x86-64 emulator. Covered flips, priorities, sprite order, transparency, windows, fades, color math, edge extension and invalid reloads. Linux also passed with address and undefined-behavior sanitizers. |
| Game artwork | Captured both test routes locally and built unmodified 4× packs with 4,153 and 5,492 replacement tiles. Compared each output subpixel with its original game pixel at 47 gameplay and 30 scene checkpoints. All matched, covering 384,972 and 242,537 matching tile runs respectively. Both original-mode replays matched on Linux and the physical 7 Pro, including audio checksums and battery saves. |
| Linux player | Tested the software fallback, tile capture, importing a pack through Zenity, cycling modes, reloading a changed scale, retaining the active pack after an invalid edit and restoring the choice at launch. Virtual Xbox profiles navigated the graphics menu. The editor passed indexed PNG edits, format checks, round trips and merge conflicts. |
| Android player | Used a separate test installation on the 7 Pro for graphics changes. Checked the system picker, the private copy of an imported 4× pack, cold startup and all three pack scales. On an Android 16 emulator an invalid import kept the working pack. The signed update also launched on the 16 KiB emulator. |
| In-place update | On the 7 Pro the signed APK replaced v1.0.0 with the same signing certificate, app ID, data folder and original install time. The installed APK matched the build byte for byte. The app verified the existing cache and offered Continue. The update check stopped there to leave the saved session untouched. |

Short, muted opening runs in the separate 7 Pro profile measured 60.07 game updates per second with Smooth 4X and 60.09, 58.99 and 60.06 with 2×, 4× and 8× packs respectively. Each sample covered 600 game frames with about 1,200 replacement tiles in each pack. These measurements cover engine updates. Display refresh, pack density and sustained thermal performance can vary.

## Original release tests

| Area | Observed result |
| --- | --- |
| Cartridge | Recovered and assembled twice, including from a fresh source checkout. All 48 ROM banks and all 3,145,728 bytes matched. |
| Source browser | 19,395 ROM labels, 2,049 compiled non-vendor C definitions and 686 unique name matches. Opened the local index in a browser. |
| Import | All 1,228 aligned resources matched the extraction tool's reference pack. The dialogue conversion used 6,074 labels and 2,998 relocated fields. Verified a headered image and rejection of altered, short or oversized inputs. |
| OnePlus 7 Pro | Physical GM1911, Android 17, arm64-v8a, 4 KiB pages. Installed and launched the signed app. Tested file selection, first import, cached startup, portrait, landscape, touch controls, wide view, quick save/load, background suspend, resume, and battery save transfer. Observed about 60 game updates per second at normal speed. Android reported the Skia OpenGL display pipeline. |
| Android update | Installed the controller build in place with the same signing identity. Verified the installed base APK against the local file, confirmed cache reuse, loaded the existing suspend point, paused and saved again. |
| Android x86-64 | Android 15 API 35 emulator with 16 KiB pages. Tested invalid and valid picker inputs, cached launch, controller profiles, suspend and resume. The virtual device was slower than the phone under CPU load. |
| Linux x86-64 | Portable binary used the SDL software renderer on X11 under Xvfb. Tested Zenity with spaces in the path, keyboard, mouse, quick save, reload, wide view, mute, fullscreen, fast-forward, quit, continue and title. A timing run logged 59.95 and 60.09 game updates per second. The renderer can skip a late display frame. A separate offscreen OpenGL test confirmed activity on the Intel GPU. |
| Saves | Transferred recorded 8 KiB saves in both directions, including an equipped bat and party test. Verified export, previous-save backup, corrupt import rejection, single-copy repair, snapshot fallback, cache recovery, session locking and interrupted writes. |
| Rebuild | The independent portable executable matched byte for byte. The Android DEX and resources matched. Each stripped Android library differed only in the 20-byte GNU linker build ID. Signing metadata therefore also differed. The release APK adds the expanded credit notice to the phone-tested build. Its DEX, native libraries, manifest and resources match the tested APK byte for byte. Its signature uses the same certificate. |

## Xbox

The paired **Xbox Wireless Controller** on the 7 Pro identified as Microsoft 045e:0b13. Observed real D-pad, button, and stick activity. The app recognized the controller by name and hid the touch deck on Auto. Also used Android-injected gamepad keys to verify menu selection, A to resume, right-stick click to pause, B to go back, and suspend and close. A keyboard-style D-pad can use its first press to move Android out of touch mode.

On the isolated Android emulator, `tests/android-pad.py` used [Android's uinput driver](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/cmds/uinput/README.md) with Bluetooth and USB Xbox profiles. Tested D-pad and analog navigation, face buttons, Menu, right-stick pause, swapping layouts, and reconnection. Holding RT yielded 1,800 game frames in 600 renderer updates with no output samples. Releasing it restored normal speed and audio. Removing the test controller while playing paused the game and restored the touch deck.

Linux used [SDL virtual game controllers](https://wiki.libsdl.org/SDL2/SDL_JoystickAttachVirtualEx) for Xbox Wireless (0b13), Series X (0b12) and Xbox 360 (028e). The test uses the player's SDL event dispatcher and checks buttons, triggers, stick dead zones, diagonals, D-pad priority, both layouts, menus and disconnection with a button held. It verifies that A and Menu request the picker on first launch and clicking the right stick leaves the Continue screen open. Physical USB operation and a physical controller on Linux remain unverified.

## Game coverage

The native test runner links the same game library as each player. It checks frame hashes at marked points, position, mode, track IDs, checksums of every generated audio block, and battery and cache bytes. Separate tests exercise the visible apps. Test runs use disposable directories independent of player profiles.

* **Recorded gameplay** runs 41,576 frames with 47 marked checkpoints. It uses game inputs from boot, file select and naming through the opening, the roadblock, return home, second night, equipment, recruiting King and Pokey, recording with Dad, a Coil Snake battle and victory, returning to the map, quick save, suspend, reset and loading the in-game record. Linux, the physical ARM64 7 Pro and the 16 KiB x86-64 Android emulator produced the same trace. Linux address and undefined-behavior sanitizer builds also matched.
* **Scene tests** run 45,561 frames with 30 checkpoints. Test-only commands in `eb-check` load 13 named map destinations, including Summers, Deep Darkness, Tenda Village and the Underworld. They enter the cast and credits separately and let each run to completion. Reloading a snapshot gave identical pictures after 180 frames in each sequence. Linux, the Linux sanitizer build and the physical 7 Pro produced the same trace. These direct scene tests skip story prerequisites.
* **Limits** include a continuous beginning-to-end playthrough, every optional event, prolonged battery or thermal testing, and listening to the speaker output. Audio testing measured generated PCM and submission to the device. Loading a snapshot restarts the active track because the sound processor state is separate. The exact SNES byte result applies to the reassembled cartridge. The native results establish consistency across tested platforms.

| Verification | SHA-256 |
| --- | --- |
| Donor and rebuilt SNES image | `a8fe2226728002786d68c27ddddf0b90a894db52e4dfe268fdf72a68cae5f02e` |
| Converted cache | `9adbd57a7d5c3a5c845d7387f45c37692d980b756df6b3c481c0e91d93285389` |
| Gameplay trace | `7c67854b3771e0153c6e4b49e35ca154a037488bc49ed5a1323a26584e5e4da8` |
| Gameplay battery save | `f8687c8b06906f7ed2f7df662a09dc0cf2c609cd1c278620385373c0cae88e3f` |
| Scene trace | `9ae2b1b8f7eb099be15bd105fd8cc7d25a4134a516e43b14315422bedc44b84a` |

## Repeat the tests

Follow [BUILD.md](BUILD.md) first. In these examples the test input is `EarthBound.smc` in the project root. Test captures and cartridge-derived artifacts stay in local build directories.

```sh
cmp EarthBound.smc private/recovered/build/earthbound.sfc
build/portable/eb-import-test EarthBound.smc private/recovered/build/reference.ebdata
build/portable/eb-controller-test
python3 tests/replay.py build/portable/eb-check --opening --screens
python3 tests/replay.py build/portable/eb-check --screens
python3 tests/replay.py build/portable/eb-check --scenes --screens
python3 tests/storage.py dist/EarthBound build/portable/eb-check EarthBound.smc build/story/data/EarthBound.srm
python3 tests/artifacts.py
```

### Graphics checks

The synthetic renderer and editor tests need Python 3.10 or newer and Pillow. The shader test needs a working OpenGL context. The Android test runs a standalone executable and synthetic fixtures in a temporary folder on the specified device. These tests need no cartridge.

```sh
python3 tests/texture_pack.py build/portable/eb-hd-test
build/portable/eb-shader-test
scripts/native-android.sh
DEVICE=SERIAL EXPECT_DEVICE=OnePlus7Pro tests/device-textures.sh
```

To test the generator, supply the local US cartridge. The test uses a temporary profile. To compare unedited replacement tiles against the original game, run the gameplay replay first. Substitute `scenes` for `story` to exercise the second route. These commands skip the screenshot instructions. Keep generated art and captures private.

```sh
python3 tests/postcard.py dist/EarthBound EarthBound.smc
work=$(mktemp -d build/graphics.XXXXXXXX)
sed '/^shot /d' build/story/start.play >"$work/route.play"
build/portable/eb-check "$work/capture" EarthBound.smc --dump-tiles "$work/run.ebtiles" <"$work/route.play"
python3 scripts/textures.py export "$work/run.ebtiles" "$work/sheets" --scale 8
python3 scripts/textures.py build "$work/sheets" "$work/run.ebhd" --include-unchanged --compact
build/portable/eb-check "$work/compare" EarthBound.smc --verify-identity "$work/run.ebhd" <"$work/route.play"
```

To check Android bindings on a desktop JVM, first build the APK. The Android SDK is required at compile time.

```sh
mkdir -p build/binding-tests
javac --release 11 -cp "$ANDROID_HOME/platforms/android-36/android.jar:build/apk/classes" -d build/binding-tests tests/ControlMapTest.java
java -cp build/apk/classes:build/binding-tests org.earthbound.us.ControlMapTest
```

### Player and storage checks

Use the byte comparison command directly for an unheadered input. The recovery script handles the optional header automatically. Passing `--compare /path/to/second/dist` to the artifact test also checks an independent build. The controller test needs SDL 2.24 or newer and no physical pad connected to that Linux process. The desktop window test needs Xvfb, xauth, xdotool, Zenity and Pillow with X11 support.

```sh
python3 tests/desktop.py dist/EarthBound EarthBound.smc "$(mktemp -d)"
cmake -G Ninja -S . -B build/asan -DEB_PLAYER=OFF -DEB_SANITIZE=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/asan --target eb-check --parallel 2
UBSAN_OPTIONS=halt_on_error=1 python3 tests/replay.py build/asan/eb-check
UBSAN_OPTIONS=halt_on_error=1 python3 tests/replay.py build/asan/eb-check --scenes
```

For a selected test phone, build the Android test programs and first run both local replays. Replace SERIAL with the one intended ADB device. The script checks the product, creates a private temporary directory on the device, verifies the pushed files, compares the result to the local run, and removes that temporary directory. It leaves the installed app and its data alone.

```sh
scripts/native-android.sh
DEVICE=SERIAL EXPECT_DEVICE=OnePlus7Pro tests/device-replay.sh story
DEVICE=SERIAL EXPECT_DEVICE=OnePlus7Pro tests/device-replay.sh scenes
```

For Android input testing, `tests/avd.sh 35` starts a project-local AVD on emulator-5582 using the SDK image `system-images;android-35;google_apis_ps16k;x86_64`. Install the APK and perform the one-time import in that test profile. Keep the game in front, then run `python3 tests/android-pad.py bluetooth` or `python3 tests/android-pad.py usb`. Enter commands such as `RS`, `down right`, `B`, `+RT`, `-RT` and `quit`. The script is restricted to the project emulator ports. Stop the test emulator after use.

The replay commands write local logs under `build/story/`, `build/scenes/` and `build/proof/`. Test screenshots, temporary cartridge copies and saves are excluded from the repository and release packages.
