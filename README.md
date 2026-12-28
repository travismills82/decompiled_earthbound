# EarthBound for Android and Linux

Play the US edition of EarthBound with an Xbox controller, touch controls or a keyboard. Both native players run offline after a one-time import. Choose original pixels, **Smooth 4X** or a [custom HD texture pack](docs/TEXTURES.md).

**Bring your own uncompressed US cartridge image** (`.smc` or `.sfc`). The downloads contain the players only. The game data comes from your own file.

## Downloads

| Platform | Package | Requirements |
| --- | --- | --- |
| Android | [EarthBound-android.apk](https://github.com/travismills82/decompiled_earthbound/releases/latest/download/EarthBound-android.apk) | Android 8 or newer, 64-bit ARM or x86 |
| Linux | [EarthBound-linux-x86_64.tar.gz](https://github.com/travismills82/decompiled_earthbound/releases/latest/download/EarthBound-linux-x86_64.tar.gz) | x86-64, glibc 2.34 or newer |

[Release notes](https://github.com/travismills82/decompiled_earthbound/releases/latest) · [SHA-256 checksums](https://github.com/travismills82/decompiled_earthbound/releases/latest/download/SHA256SUMS) · [Build from source](docs/BUILD.md) · [Test results](docs/TESTING.md)

## Credits

The native game logic and recovery tools come from [Brian Pugh and the EarthBound contributors](https://github.com/BrianPugh/earthbound/tree/228e93914f7d7859ac39caae8aa5259c754f2068). Their work builds on [Herringway's ebsrc disassembly](https://github.com/Herringway/ebsrc). This project adds the Android and Linux players, local cartridge importer, input and save features, build tools, source browser and test routes.

See [all contributors, repositories and dependency notices](docs/CREDITS.md) for the libraries and tools behind the port. This is an independent fan project.

## Play

**Android.** Install the APK, open EarthBound, tap **Choose cartridge**, and select your US image in the system file picker. No network or broad storage permission is requested. When you reopen the app, **Continue where you left off** restores a suspended session. **Start at title screen** opens the game from the beginning with your regular saves available.

**Linux.** Extract the package and run the included `EarthBound` executable. SDL 2 is included. The player checks for an existing cache and then looks for `EarthBound.smc` or `EarthBound.sfc` in the working directory or next to the executable. You can drop a file onto the window, use Zenity or KDialog, or supply the path directly.

```sh
tar -xzf EarthBound-linux-x86_64.tar.gz
cd EarthBound-linux-x86_64
./EarthBound --rom "/path/to/EarthBound.smc"
./EarthBound --fullscreen --wide
./EarthBound --help
```

On Linux, **A** or **Menu** opens the system file picker from the import screen. Use the mouse or keyboard to choose the file. The player skips this step when it finds a verified cache or a compatible cartridge.

At the title screen, press **Menu** on Xbox, **Start** on the phone or **Enter** on the keyboard. Press **A** on Xbox or **X** on the keyboard to confirm. If the opening logos are playing, wait a moment and press Start again.

## Graphics

Open **Pause → Graphics** while playing. Both apps start in **Original** and remember the mode you select. **Smooth 4X** smooths pixel edges with a GPU shader on supported hardware, with a software fallback. It needs no extra files.

For **Custom pack**, choose **Import pack** and select an EarthBound `.ebhd` file. The player supports 2×, 4× and 8× indexed replacements. Unmatched tiles keep their original art. Linux also accepts drag-and-drop, **F2** to switch modes and **F3** to reload. Try `./EarthBound --textures 4x` for a single launch.

The [texture guide](docs/TEXTURES.md) covers importing, capturing tiles, editing indexed PNG sheets, building packs and live reload. The Linux archive includes the Python editor. The downloads contain no replacement artwork.

## Xbox controls

Connect through your operating system using USB or Bluetooth. Android's **Auto** setting hides the touch deck while a controller is connected. Click the right stick to pause. Disconnecting during gameplay pauses both players.

| Xbox | Keyboard | Action |
| --- | --- | --- |
| D-pad or left stick | Arrows | Move and navigate |
| A | X or Space | Confirm or open commands |
| B | Z | Back or party status |
| X | S | Town map when available |
| Y | A | SNES Y |
| LB or LT | Q | Talk or check |
| RB | W | Bicycle bell |
| Menu | Enter | Start |
| View | Shift | Select |
| Right stick click | Escape | Pause or resume |
| Hold RT | Tab | 3× speed, sound temporarily off |

**Xbox labels** is the default. **SNES positions** swaps A with B and X with Y during gameplay. Player menus always use A to confirm and B to go back. Change layouts in Android under **Pause → Controls and rotation → Xbox and other gamepads** or **Gamepad · Connected**. On Linux, use the Gamepad row in Pause, F4, or launch with `--snes-layout`.

**Android.** Tap pause at the top right, press Back, or tap the display if controls are hidden. The double arrow and Tab toggle fast-forward. The pause menu controls sound, classic 4∶3 or expanded 16∶9 view, haptics, rotation, and touch controls. The app remembers your choices. It suspends when moved to the background.

**Linux.** Right-click or press Escape to pause. F5 quick saves, F8 quick loads, F9 switches the view, F11 toggles fullscreen, M toggles sound and holding Tab speeds up play. Closing the window saves the current session. Use `--title` to start from the game's opening, `--resume` to load a suspend point, or `--stats` for timing information. The default view is 4∶3.

## Saves and transfer

Call Dad in the game and choose **Record**. The three normal game slots share one 8,192-byte `EarthBound.srm`. Use this file for transfers. A quick save or suspend point alone does not update it.

* On Android use **Pause → Manage saves → Export battery save** or **Import battery save**. On successful import the previous battery file can be retrieved with **Export previous save**. An import replaces all three slots. Choose your file in the game's file menu after importing.
* On Linux the default folder is `$XDG_DATA_HOME/earthbound-us` or `~/.local/share/earthbound-us`. Quit the player before using the commands below. The export needs a new destination. A successful import keeps the prior file as `before-import.srm`.
* Quick saves and automatic suspension are separate, local snapshots. Each keeps two generations. They can represent an older session than a newly imported battery save. Export the battery file before uninstalling, changing signing keys or clearing app data.
* Loading a snapshot resumes the scene and restarts the current music track. The sound processor's exact playback position is outside the snapshot.

```sh
./EarthBound --export-save "$HOME/EarthBound-transfer.srm" --import-only
./EarthBound --import-save "/path/to/phone-save.srm" --import-only
./EarthBound --title
```

The importer requires the unmodified US cartridge, 3,145,728 bytes with an optional 512-byte copier header. The game is converted locally to a checked cache. Changing the filename cannot make a different edition compatible.

## Working with the source

A first build fetches pinned engine and compression sources. You can build the players without a cartridge. To try the Linux version from a checkout with SDL 2 development files installed, run the following commands.

```sh
CC=clang scripts/linux.sh
./play.sh --rom "/path/to/EarthBound.smc"
```

The [build guide](docs/BUILD.md) also covers the portable Linux package, signed Android APK and optional SNES rebuild. The [test record](docs/TESTING.md) describes the checks and limits.

With a matching cartridge, `scripts/rebuild.sh` creates an editable local source tree and searchable `private/recovered/SOURCE.html`. It assembles the 48 ROM banks and compares the output with your input byte for byte. Keep the cartridge, recovered resources, saves and signing identity private.
