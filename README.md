# Zelda DualSense

**Adaptive triggers, detailed haptics, controller audio and touchpad map gestures for TotK PC Recomp.**

[Download beta](https://github.com/denton21/totk-dualsense/releases/tag/v3.3.0-beta.1) · [Русская инструкция](README.ru.md) · [Changelog](CHANGELOG.md) · [Validation](VALIDATION.md)

A standalone Windows DLL mod for [TotK PC Recomp](https://github.com/valentderah/totk-pc-recomp). Extract next to the original `totk.exe` and launch the game normally. No replacement game executable or external controller app is required.

> **Compatibility-limited beta.** Only the exact executable fingerprint below is supported. DLL loading, hook installation and USB output have been verified; a complete in-game and physical regression pass after the DLL migration is still pending. Different builds with the same version number may be incompatible.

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

There are 12 game hooks and two SDL import hooks. Each connection can provide many events; this is not the number of effects. The mod also reads relevant game structures. Sounds are decoded from your own installation: the TSV contains recognition fingerprints, not game audio recordings.

Accepted tuning is retained: footsteps **0.50**, atmospheric wind **0.04**, speaker volume **100**. The 3.3 core doubles the continuous glider layer, maintains continuous waveform phases, and ducks flight/engine background feedback during damage and successful parries. Expanded vehicle, elemental and five-sage stages remain development work.

## Compatibility

- Windows x64, USB DualSense. Bluetooth and DualSense Edge have not been validated.
- Tested: TotK PC Recomp **0.3.1**, runtime commit `ab1dee5bdb9089399b2000880eaa8f702a846f89`, game **1.4.3**, SDL **3.4.18**.
- Required original `totk.exe` SHA-256:

```text
fcf9acd58d940c6c70a0ade0c77075470267ee24ccd9170757a2b360e23d5aeb
```

Check it in PowerShell from the game directory:

```powershell
Get-FileHash .\totk.exe -Algorithm SHA256
```

Unsupported executables are rejected before game hooks are installed; the game can continue without the mod. This project does not supply a game executable.

## Install

1. Close the game and check compatibility above.
2. Download **`Zelda-DualSense-Mod-3.3.0-beta.1.zip`** from [Releases](https://github.com/denton21/totk-dualsense/releases/tag/v3.3.0-beta.1). The automatic **Source code** archives are for developers.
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
5. Check `ZeldaDualSense/ZeldaDualSense.log` for `ACTIVE: stock exe verified; 12 game hooks + 2 SDL import hooks.` Controller detection, catalog loading and USB output are reported separately in the game's log.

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

Requires Python 3, LLVM/runtime headers from TotK Setup 0.3.1, and your own verified executable with its matching `totk.map` and generated headers. Translated game object files are not linked into the mod. The local map supplies native function addresses for the pinned compatibility profile.

```powershell
python build.py --setup "path\TotK-Setup-0.3.1-windows" --game "path\original\totk.exe" --map "path\temp\Zelda-...\build\totk.map" --out "build"
```

Result: `build/release/version.dll` and `build/release/ZeldaDualSense/`. Unknown executable fingerprints are refused at build time too. Core tests require no game dump or controller:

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
