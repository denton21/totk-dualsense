# Zelda DualSense

**Adaptive triggers, detailed haptics, controller audio and touchpad map gestures for TotK PC Recomp.**

[Download 5.0](https://github.com/denton21/totk-dualsense/releases/tag/v5.0.0) · [Русская инструкция](README.ru.md) · [Changelog](CHANGELOG.md) · [Validation](VALIDATION.md)

A standalone Windows DLL mod for [TotK PC Recomp](https://github.com/valentderah/totk-pc-recomp). Extract next to the original `totk.exe` and launch the game normally. No replacement game executable or external controller app is required.

> **Release 5.0.** Functions are resolved from the executable's symbols and checked against relocation-independent ABI fingerprints. There is no whole-executable SHA requirement. One DLL carries reviewed ABI profiles for runtime **0.5.1** and **0.5.3**. Runtime 0.5.1 sound and haptic output are confirmed in game; the 0.5.3 profile passes startup validation (12 game hooks + 2 SDL import hooks). Broader feature regression is ongoing.

## Features

| Feature in the current core | Data used by the mod |
| --- | --- |
| Adaptive bow trigger | Player bow state and the game's charge setter |
| HD haptics | Original per-side, two-band rumble frequencies and amplitudes |
| Event and surface textures | Identified game voices before mixing, with relevant state/ownership checks |
| Controller speaker | Selected original game voices decoded at runtime |
| HP lightbar | Player health values (green at full, amber at half, red when low) |
| Map gestures | Touchpad drag, one zoom step per pinch gesture, double tap to recenter |
| Paraglider layer | Confirmed flight action and measured player movement |

Runtime 0.3.1, 0.5.1 and 0.5.3 use 12 game hooks plus two SDL import hooks. The 0.5.x build matches its expanded mixer layout and six-channel output ring. Each connection can provide many events; this is not the number of effects. The mod also reads relevant game structures. Sounds are decoded from your own installation: the TSV contains recognition fingerprints, not game audio recordings.

Accepted tuning is retained: footsteps **0.50**, atmospheric wind **0.04**, speaker volume **100**. The 3.3 core doubles the continuous glider layer, maintains continuous waveform phases, and ducks flight/engine background feedback during damage and successful parries. Expanded vehicle, elemental and five-sage stages remain development work.

## Compatibility

- Windows x64, USB DualSense. Bluetooth and DualSense Edge have not been validated.
- Game **1.4.3** with a compatible TotK PC Recomp runtime. This source tree has separate reviewed ABI profiles for runtime **0.3.1** (`ab1dee5bdb9089399b2000880eaa8f702a846f89`), **0.5.1** (`889da4e742729f9d810d0e6cafd20884b11e566b`) and **0.5.3** (`63570a36`); build with the profile matching the setup used for the target install. The 5.0 release DLL embeds both 0.5 profiles at once (`--profile` repeated): the loader validates them in order and uses the first that matches, so one DLL serves 0.5.1 and 0.5.3. 0.3.1 has a different mixer layout and remains a separate build. Runtime **0.5.2** needs its own profile generated from TotK Setup 0.5.2 and the installed 0.5.2 executable; no 0.5.2 profile is included yet. SDL **3.4.18** was tested on 0.3.1.
- Runtime **0.5.x** has a separate mixer layout in the mod build, including its device worker and six-channel output ring.
- A COFF symbol table in `totk.exe`, as supplied by the tested setup build. Stripped executables are currently unsupported; no map or PDB file is needed.
- The mod finds functions and globals by name, then validates 40 code/data profiles. Calls, global references, constants and structure-access instructions are checked; link-dependent displacements are normalized. Checks run once at startup, outside PCM generation and the game loop.
- Tested on the original executable and an independently relinked executable with a different SHA-256 and changed addresses for all 40 primary symbols. Benign metadata/resource/debug differences are not a whole-file rejection reason.

This does not promise support for every runtime, compiler configuration or game version. Changed function code/ABI, missing or ambiguous symbols and unsupported guest versions are rejected before hooks are installed. The log names the failing symbol or reference. Additional runtime ABIs need their own reviewed profiles; disabling validation is not required or supported.

The `reference_sha256` in `compatibility.json` records the provenance of the profile generator's input. It is **not** a runtime whitelist or an installation requirement. This project does not supply a game executable.

## Install

1. Close the game and check compatibility above.
2. Download a ZIP built for the same runtime as the target install from [Releases](https://github.com/denton21/totk-dualsense/releases). Release 5.0 targets runtimes 0.5.1 and 0.5.3; beta.2 targets runtime 0.3.1. The automatic **Source code** archives are for developers.
3. Extract the mod ZIP into the directory containing `totk.exe`:

```text
game/
├── totk.exe                         your original executable
├── version.dll                      mod loader
└── ZeldaDualSense/
    ├── ZeldaDualSense.dll            mod core
    ├── ZeldaDualSense.ini            settings
    ├── dualsense-sounds.tsv          recognition fingerprints
    ├── README.md
    └── licenses/
```

4. Connect DualSense by USB and run your usual game shortcut.
5. Check `ZeldaDualSense/ZeldaDualSense.log` for `ACTIVE` and 12 game hooks. Controller detection, catalog loading, speaker audio and USB output are reported separately in the game's log.

Installation does not require changing `totk.exe`, `SDL3.dll`, `totk.ini` or saves. If another mod supplies `version.dll`, do not overwrite it: proxy chaining is not implemented. If you used an older executable with embedded DualSense code, restore your own original executable first.

## Settings and removal

Edit `ZeldaDualSense/ZeldaDualSense.ini` while the game is closed:

```ini
[Mod]
Enabled=1
Trace=0

[Feedback]
Strength=260
Curve=0.45
SpeakerVolume=100

[Haptics]
Hd=1             ; HD rumble
Events=1         ; recognized sound events
Combat=1         ; combat, contacts, guard, results, bow
Background=1     ; paraglider and vehicle layer

[Lightbar]
Mode=hp          ; hp, static or off
Color=0,0,255    ; R,G,B for static
LowHealthPulse=1
```

Haptic groups take 0-2. The haptic output is limited per band (low/high) after a DC blocker, and the log reports per-source RMS and band gains every 10 seconds. Healing and a new heart container get their own soft rising texture, a low-health heartbeat quickens as HP falls (`Heartbeat=1`), and elemental states of the player (burning, frozen, shocked) have their own textures. The HP lightbar stays readable in menus and cutscenes. Speech and dialogue never produce haptics or speaker output: catalog entries named Talk or Voice are classified as voice and dropped.

These values apply to the mod's output; the game's settings file is not rewritten. Restart to apply changes. `Trace=1` enables additional event diagnostics.

Close the game and set `Enabled=0` to disable hooks, or rename `version.dll` to `version.dll.off` to stop loading the mod entirely. To uninstall, remove only this mod's `version.dll` and `ZeldaDualSense` directory. The game's ordinary rumble may remain after disabling the mod.

## Build and tests

Requires Python 3 and LLVM/runtime headers from the TotK Setup version matching the selected profile. Building the DLL no longer requires a game dump, map or generated game headers. The reviewed ABI fingerprints are included as hashes and relocation metadata; translated game instructions or object files are not linked into the mod.

```powershell
python build.py --setup "path\TotK-Setup-0.3.1-windows" --out "build"
python build.py --setup "path\TotK-Setup-0.5.1-windows" --profile compatibility-0.5.1.json --out "build-0.5.1"
# One 0.5.x DLL for several runtimes: repeat --profile (all must share the 0.5 mixer layout)
python build.py --setup "path\TotK-Setup-0.5.3-windows" --profile compatibility-0.5.1.json --profile compatibility-0.5.3.json --out "build-0.5.x"
```

A new runtime profile is generated from its own `totk.exe` (with COFF symbols) and the matching Setup:

```powershell
python make_profile.py --reference "path\totk.exe" --reference-sha256 "<sha256 of totk.exe>" --llvm "path\TotK-Setup-0.5.3-windows\llvm\bin" --names-from compatibility-0.5.1.json --runtime-commit "<runtime commit>" --runtime-layout 0.5 --label 0.5.3 --out compatibility-0.5.3.json
```

Result: `build/release/version.dll` and `build/release/ZeldaDualSense/`. Core and compatibility-parser tests require no game dump or controller:

```powershell
python test.py --clang "path\llvm\bin\clang.exe" --out "build\tests"
```

## Feedback and credits

For bug reports include the executable SHA-256, controller model/connection, reproducible action and relevant mod/game log excerpt. Remove personal paths before posting. Do not upload saves or game files.

Independent project; not an official Nintendo, Sony or upstream recomp release. No game executable, ROMFS, EXEFS, saves or audio recordings are distributed.

- [TotK PC Recomp](https://github.com/valentderah/totk-pc-recomp), MIT.
- `audio_mixer.c` retains upstream attribution to MacNativeGames and Ryujinx contributors.
- [MinHook 1.3.4](https://github.com/TsudaKageyu/minhook/tree/v1.3.4), BSD. One local change lets a trampoline stop before an AVX instruction once its jump prefix is complete; it does not add general AVX relocation support.

See [LICENSE](LICENSE) and `third_party/` for notices.
