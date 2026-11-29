# Zelda DualSense

**Adaptive triggers, detailed haptics, controller audio and touchpad map gestures for TotK PC Recomp.**

[Download 4.0](https://github.com/denton21/totk-dualsense/releases/tag/v4.0.0) · [Русская инструкция](README.ru.md) · [Changelog](CHANGELOG.md) · [Validation](VALIDATION.md)

A standalone Windows DLL mod for [TotK PC Recomp](https://github.com/valentderah/totk-pc-recomp). Extract next to the original `totk.exe` and launch the game normally. No replacement game executable or external controller app is required.

> **Release 4.0.** Functions are resolved from the executable's symbols and checked against relocation-independent ABI fingerprints. There is no whole-executable SHA requirement. Runtime 0.5.1 sound and haptic output are confirmed in game; broader feature regression is ongoing.

## Features

| Feature in the current core | Data used by the mod |
| --- | --- |
| Adaptive bow trigger | Player bow state and the game's charge setter |
| HD haptics | Original per-side, two-band rumble frequencies and amplitudes |
| Event and surface textures | Identified game voices before mixing, with relevant state/ownership checks |
| Controller speaker | Selected original game voices decoded at runtime |
| HP lightbar | Player health values |
| Map gestures | Touchpad drag, one zoom step per pinch gesture, double tap to recenter |
| Paraglider layer | Confirmed flight action and measured player movement |

Runtime 0.3.1 and 0.5.1 use 12 game hooks plus two SDL import hooks. The 0.5.1 build matches its expanded mixer layout and six-channel output ring. Each connection can provide many events; this is not the number of effects. The mod also reads relevant game structures. Sounds are decoded from your own installation: the TSV contains recognition fingerprints, not game audio recordings.

Accepted tuning is retained: footsteps **0.50**, atmospheric wind **0.04**, speaker volume **100**. The 3.3 core doubles the continuous glider layer, maintains continuous waveform phases, and ducks flight/engine background feedback during damage and successful parries. Expanded vehicle, elemental and five-sage stages remain development work.

## Compatibility

- Windows x64, USB DualSense. Bluetooth and DualSense Edge have not been validated.
- Game **1.4.3** with a compatible TotK PC Recomp runtime. This source tree has separate reviewed ABI profiles for runtime **0.3.1** (`ab1dee5bdb9089399b2000880eaa8f702a846f89`) and **0.5.1** (`889da4e742729f9d810d0e6cafd20884b11e566b`); build with the profile matching the setup used for the target install. SDL **3.4.18** was tested on 0.3.1.
- Runtime **0.5.1** has a separate mixer layout in the mod build, including its device worker and six-channel output ring.
- A COFF symbol table in `totk.exe`, as supplied by the tested setup build. Stripped executables are currently unsupported; no map or PDB file is needed.
- The mod finds functions and globals by name, then validates 40 code/data profiles. Calls, global references, constants and structure-access instructions are checked; link-dependent displacements are normalized. Checks run once at startup, outside PCM generation and the game loop.
- Tested on the original executable and an independently relinked executable with a different SHA-256 and changed addresses for all 40 primary symbols. Benign metadata/resource/debug differences are not a whole-file rejection reason.

This does not promise support for every runtime, compiler configuration or game version. Changed function code/ABI, missing or ambiguous symbols and unsupported guest versions are rejected before hooks are installed. The log names the failing symbol or reference. Additional runtime ABIs need their own reviewed profiles; disabling validation is not required or supported.

The `reference_sha256` in `compatibility.json` records the provenance of the profile generator's input. It is **not** a runtime whitelist or an installation requirement. This project does not supply a game executable.

## Install

1. Close the game and check compatibility above.
2. Download a ZIP built for the same runtime as the target install from [Releases](https://github.com/denton21/totk-dualsense/releases). Release 4.0 targets runtime 0.5.1; beta.2 targets runtime 0.3.1. The automatic **Source code** archives are for developers.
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
```

These values apply to the mod's output; the game's settings file is not rewritten. Restart to apply changes. `Trace=1` enables additional event diagnostics.

Close the game and set `Enabled=0` to disable hooks, or rename `version.dll` to `version.dll.off` to stop loading the mod entirely. To uninstall, remove only this mod's `version.dll` and `ZeldaDualSense` directory. The game's ordinary rumble may remain after disabling the mod.

## Build and tests

Requires Python 3 and LLVM/runtime headers from the TotK Setup version matching the selected profile. Building the DLL no longer requires a game dump, map or generated game headers. The reviewed ABI fingerprints are included as hashes and relocation metadata; translated game instructions or object files are not linked into the mod.

```powershell
python build.py --setup "path\TotK-Setup-0.3.1-windows" --out "build"
python build.py --setup "path\TotK-Setup-0.5.1-windows" --profile compatibility-0.5.1.json --out "build-0.5.1"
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
