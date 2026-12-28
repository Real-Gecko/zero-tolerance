# Zero Tolerance for Windows and Linux

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

A native PC port of **Zero Tolerance**, the 1994 first-person shooter by Technopop for the
Sega Mega Drive / Genesis. The game's 68000 code was translated by hand into C++ and runs on
SDL3. It is not an emulator: there is no ROM and no emulated console at run time.

## Freely available

Randel B. Reiss, the owner of the Zero Tolerance copyright and trademark, made the original
Mega Drive ROM royalty-free for distribution. From the [Technopop site](http://www.technopop.net/):

> Randel Reiss, the owner of the Zero Tolerance copyright and trademark, has made the original
> Zero Tolerance Sega Genesis ROM image royalty-free for distribution. Portions of the ROM image
> are copyright Sega and although Sega has not actively prevented royalty-free distribution,
> they have never official granted permission for distribution.

Everything in `data/` was extracted from that ROM: levels, graphics, palettes, text, music
and sound effects. Because the game is freeware, the release ships the complete game and you
don't need to supply anything.

## What the port does

- Runs the original game logic, so levels, enemies and saves behave as on the console.
- Draws the 3D view with its own renderer at the window's resolution, with upscaled walls,
  sprites and weapons. F2 switches to the classic look.
- Plays the music on an emulated YM2612 sound chip, as the console does. Sound effects come
  from the original data.
- Adds mouse look and gamepad support.
- Leaves out the two-console link cable mode.

## Download

Get the zip for your system from [Releases](../../releases):

- **Windows:** `zt-<version>-Windows-x64.zip`. Unpack it and run `zt.exe`.
- **Linux:** `zt-<version>-Linux-x64.tar.gz`. Install SDL3 from your distribution, unpack, and run `./zt`.

## Controls

| Action | Keyboard and mouse | Gamepad |
| --- | --- | --- |
| Move, strafe | W / S, A / D | Left stick |
| Turn | Mouse | Right stick |
| Look up / down (view only) | Mouse | Right stick |
| Look up / down on / off | F3 | |
| D-pad | Arrows | D-pad |
| Jump | Space | Left bumper |
| Crouch (toggle) | Left Ctrl | Right bumper |
| Fire | Left click | Right trigger |
| Switch item | Right click | Left trigger |
| Map | Tab | Select |
| Pause menu | Escape | Start (in gameplay) |
| Pad A / B / C | Z / X / C | South / West / East |
| Pad Start | Enter | Start (outside gameplay) |
| Fullscreen | Alt+Enter | |
| HD / classic graphics | F2 | |

The original pad is the arrows (or the gamepad's D-pad), Z/X/C (South/West/East) and
Enter. Everything else is a separate PC control that works only in gameplay.

Escape opens the pause menu and releases the mouse, a click captures it again. The menu also
switches HD textures, looking up and down, the crosshair, and
the music and sound
effects. Restored sound samples are in `data/sfx/hd` (rebuilt by `python3 tools/restore_sfx.py`).

### Sound sources (all optional)

The pause menu's MUSIC and EFFECTS rows choose where sound comes from; so do
`--music fm|mt32|sc55` and `--effects original|restored|cm32l|sc55`. The game starts on the SC-55 if
it can, else MT-32 and CM-32L, else FM and the restored samples. A source whose ROMs are not
found says so in the menu and FM or the samples play instead; ROMs added while the game runs are
picked up when the source is chosen again. No ROMs are included.

| Source | Needs at build time | Needs in the project folder |
| --- | --- | --- |
| FM, original and restored samples | nothing | nothing |
| MT-32 music, CM-32L effects | Munt's library (macOS: `brew install mt32emu`) | CM-32L control and PCM ROMs in `mt32/` |
| SC-55 music and effects | `tools/fetch_sc55.sh` (Nuked-SC55) | SC-55mk2 ROMs in `sc55/`: `rom1.bin`, `rom2.bin`, `rom_sm.bin`, `waverom1.bin`, `waverom2.bin` |

#### Building with MT-32 and SC-55 support

On macOS, from the project folder:

```sh
brew install cmake sdl3 mt32emu   # mt32emu is Munt, for MT-32
sh tools/fetch_sc55.sh            # the SC-55 emulator, needs git
cmake -S . -B build
make
```

Run the `cmake` line again whenever you add Munt or the emulator to a folder that was built before:
`make` alone does not notice them. Then put the ROMs in place (below) and run `./zt`. In the pause
menu, `NOT BUILT` means a source was left out of the build and `NO ROMS` that its files were not
found. Each source is optional: skip `mt32emu` or the fetch script to leave it out. The Windows
cross-build leaves both out; Linux has not been tried.

#### Where the ROMs go

The MT-32 and SC-55 sources **only work with their ROM files in the right folder**. Both folders are
in the repository but empty: copy your own dumps into them. They sit next to `data/`, where the game
looks for `<data>/../mt32` and `<data>/../sc55`, and git ignores everything else in them.

```
zt
data/
mt32/            CM-32L ROMs, any file names (recognised by content)
  cm32l_ctrl_1_02.rom    control ROM (v1.02 is preferred, any CM-32L one works)
  cm32l_pcm.rom          PCM ROM, 1 MB
sc55/            SC-55mk2 ROMs, exactly these names
  rom1.bin         32 KB
  rom2.bin        512 KB
  rom_sm.bin        4 KB
  waverom1.bin      2 MB
  waverom2.bin      1 MB
```

A plain MT-32 ROM set is not enough, and nor is another SC-55 model's.

The synthesisers play the MIDI versions of the music in `data/music_mt32`, and have effects for
punches, the handgun, laser guns, enemy gunfire, explosions, doors and footsteps; everything else,
speech included, keeps its sample. Nuked-SC55 is GPL v2 or later: a build that includes it may
only be passed on under that licence.

## Command line

| Option | Meaning |
| --- | --- |
| `--data <dir>` | Game data folder (default `data`) |
| `--scale <n>` | Window size as a multiple of 320x224 (default 3) |
| `--classic` | Start with the original textures and view resolution |
| `--no-look` | Start with looking up and down off (shots always go level) |

Saves go to `%APPDATA%\ZeroTolerance\zt` on Windows and `~/.local/share/ZeroTolerance/zt`
on Linux.

## Building

Needs CMake 3.20+, a C++20 compiler and SDL3.

```sh
make        # Linux: ./zt
make win    # Windows cross-build with mingw-w64: zt.exe and its DLLs
```

`make win` downloads the official SDL3 Windows release into `build/win-deps`.

`make hd` rebuilds the 4x wall and sprite sheets in `data/hd` from the originals
(`tools/upscale.cpp`, the MMPX pixel-art filter). The sheets in `data/hd` were made with
Real-ESRGAN instead; `python3 tools/upscale_ai.py <realesrgan-ncnn-vulkan>` rebuilds those.
A sheet there can also be repainted by hand: any multiple of 32 pixels
per block works, indexed or RGBA.

Pushing a tag runs `.github/workflows/release.yml`, which builds both versions and attaches
the archives to a GitHub release.

## License

The project has parts with different owners:

- **Port code:** the files in `src/` outside `src/game/` and `src/ymfm/`, the build files and the release
  workflow are under the [MIT License](https://opensource.org/license/mit), except
  `src/sc55/core.cpp`, which follows the emulator's main loop and is GPL v2 or later.
- **Game code:** `src/game/` is translated from the original Zero Tolerance and stays
  © Randel B. Reiss. It is distributed under his royalty-free permission quoted above.
- **Game data:** everything in `data/` was extracted from the ROM and is © Randel B. Reiss,
  with portions © Sega, under the same permission.
- **Libraries:** `src/ymfm/` is [ymfm](https://github.com/aaronsgiles/ymfm) by Aaron Giles
  (BSD-3-Clause). The Windows release includes SDL3 (zlib license).
