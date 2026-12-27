# EarthBound test record

Results from December 27, 2026. These tests cover the US edition. The Android and desktop apps share their game, input sampling, storage, resource conversion, video and audio code. Controller events enter through platform-specific front ends.

## Results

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
