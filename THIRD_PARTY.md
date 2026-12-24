# Third-party code

The port is distributed under the **GNU GPL, version 3 or later** ([LICENSE](LICENSE)). The reason is ooz: `kraken.cpp` is GPL-3+ and is part of
the same executable, so the whole must be GPL-3 compatible.

## In this repository

| Component | Where | License stated in the file itself | Use |
| --- | --- | --- | --- |
| ooz (powzix), commit `05038060` | `third_party/ooz/kraken.cpp`; `src/ooz/kraken_port.cpp` is generated from it by `tools/ooz_port.py` | "GNU General Public License (...) either version 3 of the License, or (at your option) any later version", Copyright (C) 2016, Powzix | Oodle decompression on the Vita and the PC |
| FFmpeg, `libavcodec/binkaudio.c` | `src/core/pk_binka.c`, `include/pk_binka.h` (derived, modified) | LGPL 2.1 or later, Copyright (c) 2007-2011 Peter Ross; Copyright (c) 2009 Daniel Verkamp | Bink Audio decoder |
| stb_truetype 1.28 (Sean Barrett) | `third_party/stb/stb_truetype.h` | MIT or public domain, your choice, Copyright (c) 2017 Sean Barrett | fonts |
| bcdec 0.985 (Sergii Kudlai), commit `80859ed3` | `third_party/bcdec/bcdec.h` | MIT or Unlicense, your choice, Copyright (c) 2022 Sergii Kudlai | BC7/BC5/BC6H, PC converter only |

The ooz repository has no license file; the header of `kraken.cpp` applies. `bitknit.cpp` and `lzna.cpp`, which have no license header, are
**neither used nor included**.

## Linked into the executable, not included here

| Library | License | Source of the information |
| --- | --- | --- |
| vitaGL, vitaShaRK (Rinnegatamante) | LGPL 3 or later ([text](licenses/LGPL-3.0.txt)) | `vitaGL.h` and `vitashark.h` headers |
| math-neon (Lachlan Tychsen-Smith) | MIT | `math_neon.h` header |
| SceShaccCgExt (bythos14) | LGPL 2.1 ([text](licenses/LGPL-2.1.txt)) | project page on GitHub |
| taiHEN (stub) | MIT | project page on GitHub |
| newlib, libgcc/libstdc++, VitaSDK stubs | those of VitaSDK | not checked one by one |

PC only, not in this repository: FFmpeg, fontTools, Pillow, HarfBuzz, MSYS2. The ready-to-use converter ZIP does include Python, fontTools, FFmpeg and
HarfBuzz; see `app/licenses/SOURCES.txt` in it.

## Compatibility

- MIT, public domain, LGPL 2.1+ and LGPL 3+ can be combined with GPL 3. No incompatibility was found among these components.
- SceShaccCgExt: its page says "LGPL-2.1" without stating whether "or later" applies. Section 3 of LGPL 2.1 allows converting a copy to the GPL
  (version 2 or newer), which covers both cases.
- **Uncertainty**: at run time the port loads `libshacccg.suprx`, a proprietary Sony module that is **not** distributed here. Whether it counts
  as a GPL 3 "System Library" is a matter of interpretation; other GPL programs that use vitaGL are in the same situation.
- Anyone distributing a prebuilt VPK must also offer the corresponding source code (GPL 3, section 6): publish the VPK next to the tag with the
  code that produced it.

## Original game

PUKEY GODDESS SHOT TRICK, its names, characters, art, sounds and texts belong to their owners and are not covered by the license above. The only
game images here are the cover, the icon, the LiveArea screens and a few screenshots (`docs/img/`, `docs/screenshots/`, `sce_sys/`). The port reads the files from each person's own copy.
