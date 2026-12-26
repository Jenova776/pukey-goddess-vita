# PUKEY GODDESS SHOT TRICK for PS Vita (unofficial port)

![Cover](docs/img/cover.png)

[Português](README.pt-BR.md) · [Buy me a coffee](https://buymeacoffee.com/jenova776)

A native C engine (VitaSDK + vitaGL) that runs the PC game **PUKEY GODDESS SHOT TRICK** on the PS Vita, reading the files from **your own copy**.
The game logic was rewritten; there is no emulation.

- **Unofficial**, not affiliated with the developers or with the publisher, Alliance Arts.
- **Does not contain the game data.** The only game images here are the cover, the icon, the LiveArea screens and a few screenshots. It does not work without a copy of the PC game (Steam). Do not ask for or share game files or converted files.
- Only tested with version **1.0.2** of the game.

| | |
| --- | --- |
| ![Prologue toast](docs/screenshots/1_cheers.png) | ![Choosing the drinks](docs/screenshots/2_drinks.png) |
| ![Trick cards](docs/screenshots/3_tricks.png) | ![Taking the shot](docs/screenshots/4_shot.png) |

## Status

The intro, title screen, prologue, matches of all 5 levels, exploration, souls, endings, saving and Challenge Mode work, in the game's 15 languages (English by default; change it in Settings).
See [Limitations](#limitations).

## Requirements

- PS Vita (PS TV not tested) with HENkaku/Ensō and VitaShell, with **unsafe homebrew enabled** (HENkaku Settings).
- `libshacccg.suprx` in `ur0:data/` (Sony's shader compiler, extracted from your own console, for example with the ShaRKBR33D homebrew). Not distributed here.
- About **1.2 GB** free on the memory card: 0.95 GB of game files and 0.25 GB of converted files.
- A 64-bit Windows 10 (1903 or newer) or 11 PC with 2 GB free and the game installed. Nothing else to install.

## Installation

1. Download the two files from [Releases](../../releases): `PukeyGoddessVita-Converter-vX.X.X-Windows.zip` (converts your game files) and
   `pukey_vita.vpk` (the game for the Vita). Extract the whole ZIP to a folder.
2. Double-click **`Convert.bat`**. It finds the game in your Steam libraries; if it does not, drag the game folder into the window when asked.
   It takes about 5 minutes on a mid-range PC and, if interrupted, **resumes where it stopped** when you run it again.
3. The **`copy_to_vita`** folder opens. Connect the Vita by USB with VitaShell and paste **`data`** and the **`pukey_vita.vpk`** you downloaded into the root of the
   memory card (`ux0:`). If Windows asks, merge the folders; your save is kept.
4. In VitaShell, install `pukey_vita.vpk`.

### Updating from an older version

**Already converted the game for v1.0.1 or v1.1.0? Do not convert again.** Download only `pukey_vita.vpk` and install it over the old one with VitaShell.
The converted files on the memory card still work and your save is kept.

If Windows shows "Windows protected your PC", click *More info* and *Run anyway*: the program is not signed. You can delete the folder when you are done.

`copy_to_vita` takes almost no extra space when it is on the same drive as the game (it uses hard links: do not edit the files in it).

<details>
<summary>What the finished folder looks like</summary>

```text
copy_to_vita/
|-- HOW_TO_COPY.txt
`-- data/pukey/
    |-- Paks/                 the 5 files of the game's Content\Paks folder
    `-- conv/
        |-- Font/  Movie/
        `-- schema.bin  light.bin  collide.bin  vis.bin  uimask.bin  worldtex.bin  texlz.bin
```

</details>

<details>
<summary>Running the converter from the source code</summary>

Needs [MSYS2](https://www.msys2.org/) and Python 3.9 or newer. In the MSYS2 **UCRT64** terminal:

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-ffmpeg mingw-w64-ucrt-x86_64-harfbuzz
```

In PowerShell, in this repository's folder (its path must be ASCII only):

```
python -m pip install fonttools
python tools/convert_all.py --out data_out
```

Add `--game "<game folder>"` if it is not found, and `--list` to see the state of the 13 stages. If MSYS2 is not in `C:\msys64`, copy
`local.env.example` to `local.env` and edit it.
`tools/make_package.py` builds the ready-to-use ZIP.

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
| SELECT | achievements (title screen and pause menu) |
| START + SELECT | quit the game |
| Touch screen | buttons, glasses and cards |

## Achievements and trophies

The 35 achievements of the Steam version are included, with a list (SELECT) and a notification.
They can also be real Vita trophies, with the system notification: install the optional
[NoTrpDrm](https://github.com/Rinnegatamante/NoTrpDrm) plugin. Without it, only the port's own list and notification are used.
The platinum trophy and the bronze/silver/gold grades are this port's choice; Steam has neither. **Do not sync these trophies with PSN.**

## Performance

Measured on a PS Vita with the 3D scene at 720×408 (default; the interface is always 960×544) and the CPU at 444 MHz, which the port requests by
itself (no overclock plugin needed).

| Section | Average FPS | Frames at 60 | Frames at 30 or more |
| --- | --- | --- | --- |
| Prologue | 57.2 | 91% | 99% |
| Match, level 1 | 58.5 | 90% | 99% |
| Match, level 2 | 54.7 | 77% | 99% |
| Match, level 3 | 52.3 | 70% | 99% |
| Match, level 4 | 54.2 | 76% | 99% |
| Match, Challenge Mode (level 5) | 58.5 | 89% | 99% |
| Exploration after a win, levels 1 to 4 | 55.2 to 59.8 | 74% to 97% | 99% |
| Exploration after a loss, levels 1 and 3 | 51.9 to 59.2 | 61% to 92% | 99% |

There are short stalls when some scenes load; the longest measured was 0.7 s. The first time the game runs, shaders are
still being compiled and the initial wait is longer (6.3 s was measured once).
Settings → Resolution offers 960×544 (sharper and slower), and the frame rate can be limited to 30.

## Limitations

- Some visual effects of the original are approximated or missing: film grain, depth-based outlines, smoke and light cone, card flames, liquid
  streaks on the scoreboard. Scene lighting is computed on the PC, per vertex.
- The PC quality, window mode and keyboard options are not shown. Website buttons on the title screen ask before opening the browser.
- PC saves are not read.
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
images and the screenshots (`docs/img/`, `docs/screenshots/`, `sce_sys/`) use the game's art and logo, © Alliance Arts Inc.; "Vita Edition" was added by this port and is not an official product.
If you like the game, buy it.
