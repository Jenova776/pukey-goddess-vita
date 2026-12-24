# PUKEY GODDESS SHOT TRICK for PS Vita (unofficial port)

![Cover](docs/img/cover.png)

[Português](README.pt-BR.md) · [Buy me a coffee](https://buymeacoffee.com/jenova776)

A native C engine (VitaSDK + vitaGL) that runs the PC game **PUKEY GODDESS SHOT TRICK** on the PS Vita, reading the files from **your own copy**.
The game logic was rewritten; there is no emulation.

- **Unofficial**, not affiliated with the developers or with the publisher, Alliance Arts.
- **Does not contain the game data.** The only game images here are the cover, the icon and the LiveArea screens. It does not work without a copy of the PC game (Steam). Do not ask for or share game files or converted files.
- Only tested with version **1.0.2** of the game.

## Status

The intro, title screen, prologue, matches of all 5 levels, exploration, souls, endings, saving and Challenge Mode work, in the game's 15 languages.
See [Limitations](#limitations).

## Requirements

- PS Vita (PS TV not tested) with HENkaku/Ensō and VitaShell, with **unsafe homebrew enabled** (HENkaku Settings).
- `libshacccg.suprx` in `ur0:data/` (Sony's shader compiler, extracted from your own console, for example with the ShaRKBR33D homebrew). Not distributed here.
- About **1.2 GB** free on the memory card: 0.95 GB of game files and 0.25 GB of converted files.
- A Windows PC with 2 GB free, the game installed, [MSYS2](https://www.msys2.org/) and Python 3.9 or newer.

## Installation

### 1. Prepare the PC (once)

In the MSYS2 **UCRT64** terminal:

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-ffmpeg mingw-w64-ucrt-x86_64-harfbuzz
```

In PowerShell, in this repository's folder:

```
python -m pip install fonttools
```

Use a folder path with **ASCII characters only**. If MSYS2 is not in `C:\msys64`, copy `local.env.example` to `local.env` and edit it.

### 2. Convert your copy

```
python tools/convert_all.py --game "C:\Program Files (x86)\Steam\steamapps\common\PUKEY_GODDESS_SHOT_TRICK" --out data_out
```

Without `--game`, the script searches your Steam libraries. It builds the converters, runs the 13 stages, checks each one and, if interrupted,
**resumes where it stopped** when you run the same command again. `--list` shows what is missing.

Almost everything takes a few minutes; one stage (`vis`, scene visibility) took ~45 min with 4 threads. You can postpone it with `--skip vis`:
the game looks the same, it just draws more than it needs to while you walk.

### 3. Copy to the Vita

When it finishes, the script leaves a **`copy_to_vita`** folder with everything in its final place, including the 5 game files.

1. Download `pukey_vita.vpk` from [Releases](../../releases). If you put it in this repository's folder before converting, it goes into `copy_to_vita` too.
2. Connect the Vita by USB with VitaShell and paste the **`data`** folder and the VPK into the root of the memory card (`ux0:`). If Windows asks, merge
   the folders; your save is kept.
3. Install `pukey_vita.vpk` with VitaShell.

If the game and this folder are on the same drive, `copy_to_vita` takes almost no extra space (it uses hard links: do not edit the files in it).

<details>
<summary>What goes where, to copy by hand</summary>

| On the PC | On the Vita |
| --- | --- |
| from `data_out`: `schema.bin`, `light.bin`, `collide.bin`, `vis.bin`, `uimask.bin`, `worldtex.bin`, `texlz.bin` and the `Font` and `Movie` folders | `ux0:data/pukey/conv/` |
| contents of the game's `PUKEY_GODDESS_SHOT_TRICK\Content\Paks` (5 files) | `ux0:data/pukey/Paks/` |

`Tex`, `smalltex.bin` and `look.bin` stay on the PC: their contents are compressed inside `texlz.bin`.

</details>

The first time each scene appears the game compiles shaders and may pause for a few seconds; they are then kept in `ux0:data/pukey/shcache/`.

## Controls

| Button | Action |
| --- | --- |
| D-pad | menus, choices, focus on glasses and cards |
| Cross | confirm, interact |
| Circle | back, cancel |
| Triangle | "View status" (choosing a glass) and "View hand" (choosing drinks) |
| Left / right stick | walk / look (exploration) |
| L / R | switch tabs in menus |
| START | pause; hold during comic scenes to be asked about skipping |
| START + SELECT | quit the game |
| Touch screen | buttons, glasses and cards |

## Performance

Measured on a PS Vita with the 3D scene at 720×408 (default; the interface is always 960×544) and the **CPU at 500 MHz**. The port requests
444 MHz by itself and keeps a higher clock if a plugin has set one; 444 MHz was not measured.

| Section | Average FPS | Frames at 60 | Frames at 30 or more |
| --- | --- | --- | --- |
| Prologue | 58.7 | 92% | 99% |
| Match, level 1 | 58.5 | 90% | 99% |
| Match, level 2 | 54.8 | 79% | 99% |
| Match, level 3 | 51.7 | 68% | 99% |
| Match, level 4 | 54.6 | 79% | 99% |
| Match, Challenge Mode (level 5) | 59.0 | 92% | 99% |
| Exploration after a win, levels 1 to 4 | 55.9 to 59.8 | 81% to 97% | 99% |
| Exploration after a loss, levels 1 and 3 | 51.4 to 59.1 | 63% to 92% | 99% |

There are short stalls when some scenes load; the longest measured was 0.5 s. The first time the game runs, shaders are
still being compiled and the initial wait is longer (6.3 s was measured once).
Settings → Resolution offers 960×544 (sharper and slower), and the frame rate can be limited to 30.

## Limitations

- Some visual effects of the original are approximated or missing: film grain, depth-based outlines, smoke and light cone, card flames, liquid
  streaks on the scoreboard. Scene lighting is computed on the PC, per vertex.
- The PC quality, window mode and keyboard options are not shown. Website buttons on the title screen ask before opening the browser.
- Achievements are only recorded in the save file, with no screen. PC saves are not read.
- Other versions of the game may fail to convert or to run.

When reporting a problem, attach `ux0:data/pukey/log.txt`. **Do not attach game files.**

## Building

[VitaSDK](https://vitasdk.org/) (with vitaGL, vitaShaRK, SceShaccCgExt, taiHEN and math-neon), MSYS2 UCRT64 with `cmake` and `ninja`:

```
$env:VITASDK = "C:\vitasdk"
.\tools\build.ps1
```

The result is `build\pukey_vita.vpk`. In bash: `VITASDK=... bash tools/build.sh`. PC tests and converters are built with
`bash tools/pc/build_pc.sh` (UCRT64 terminal) into `build_pc/`.

**Icon and LiveArea**: `python tools/make_sce_sys.py my_image.png` (needs Pillow) creates `sce_sys/` with the sizes and format the Vita expects; CMake
includes the files if they exist.

File formats are documented in [docs/FORMATS.md](docs/FORMATS.md). Code comments and `log.txt` are still mostly in Portuguese.

## Support

The port is free. If you want to support my work on it, you can [buy me a coffee](https://buymeacoffee.com/jenova776). Donations go to the port's author, not to the
game's developers or publisher; to support them, buy the game.

## License and credits

Port by **jenova**. Copyright (C) 2026 jenova. Code under the **GPL 3 or later** ([LICENSE](LICENSE)); components and authors in [THIRD_PARTY.md](THIRD_PARTY.md). It uses ooz by powzix, FFmpeg's Bink Audio
decoder (Peter Ross, Daniel Verkamp), stb_truetype by Sean Barrett, bcdec by Sergii Kudlai, vitaGL and vitaShaRK by Rinnegatamante, SceShaccCgExt
by bythos14, math-neon by Lachlan Tychsen-Smith, taiHEN and VitaSDK.

The game, its characters, art, sounds and texts belong to their owners and are not covered by this license. The cover, icon and LiveArea
images (`docs/img/`, `sce_sys/`) use the game's art and logo, © Alliance Arts Inc.; "Vita Edition" was added by this port and is not an official product.
If you like the game, buy it.
