"""Creates the icon, LiveArea and boot background of the VPK in sce_sys/ from any images (PNG, JPG...).

Usage: python tools/make_sce_sys.py <cover> [--icon image] [--bg image] [--startup image] [--pic0 image]
                                    [--out sce_sys] [--fit cover|contain] [--pos x,y] [--color RRGGBB]
  <cover>  used wherever no specific image was given
  --fit    cover = fill and crop the excess (default); contain = whole image, with bars in the --color color
  --pos    point of the image at the center of the crop, 0 to 1 (default 0.5,0.5; e.g. 0.5,0.2 = near the top)
Then: tools/build.ps1 (CMakeLists.txt picks up whatever exists). Needs Pillow (pip install pillow).

Sizes and format match the VitaSDK samples (hello_world and pretty_livearea): 8-bit palette PNG, no transparency."""
import argparse
import os
import struct
import sys

try:
    from PIL import Image, ImageOps
except ImportError:
    sys.exit("[ERROR] Pillow is missing: python -m pip install pillow")

FILES = {   # option -> (file, width, height)
    "icon": ("icon0.png", 128, 128),
    "pic0": ("pic0.png", 960, 544),
    "bg": ("livearea/contents/bg.png", 840, 500),
    "startup": ("livearea/contents/startup.png", 280, 158),
}
TEMPLATE = """<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
</livearea>
"""


def check(path, w, h):
    """Reads back the PNG header: size, 8 bits, palette, not interlaced."""
    b = open(path, "rb").read()
    got = struct.unpack_from(">IIBBBBB", b, 16)
    if b[:8] != b"\x89PNG\r\n\x1a\n" or got != (w, h, 8, 3, 0, 0, 0) or b"tRNS" in b:
        sys.exit(f"[ERROR] {path}: unexpected format {got}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cover")
    for k in FILES:
        ap.add_argument("--" + k)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "sce_sys"))
    ap.add_argument("--fit", choices=("cover", "contain"), default="cover")
    ap.add_argument("--pos", default="0.5,0.5")
    ap.add_argument("--color", default="000000")
    a = ap.parse_args()
    pos = tuple(float(x) for x in a.pos.split(","))
    for k, (name, w, h) in FILES.items():
        src = getattr(a, k) or a.cover
        try:
            im = ImageOps.exif_transpose(Image.open(src)).convert("RGBA")
        except OSError as e:
            sys.exit(f"[ERROR] {src}: {e}")
        base = Image.new("RGBA", im.size, "#" + a.color)   # transparency becomes the background color
        im = Image.alpha_composite(base, im).convert("RGB")
        if im.width < w or im.height < h:
            print(f"[WARNING] {src} ({im.width}x{im.height}) is smaller than {name} ({w}x{h}): it will be upscaled")
        if a.fit == "cover":
            im = ImageOps.fit(im, (w, h), Image.LANCZOS, centering=pos)
        else:
            im = ImageOps.pad(im, (w, h), Image.LANCZOS, color="#" + a.color, centering=pos)
        im = im.quantize(256, method=Image.MEDIANCUT, dither=Image.FLOYDSTEINBERG)
        dst = os.path.join(a.out, name)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        im.save(dst, bits=8, optimize=False)
        check(dst, w, h)
        print(f"{dst}: {w}x{h}, {os.path.getsize(dst)} B")
    dst = os.path.join(a.out, "livearea", "contents", "template.xml")
    if not os.path.exists(dst):   # a hand-edited template is left alone
        with open(dst, "w", encoding="utf-8", newline="\n") as f:
            f.write(TEMPLATE)
        print(dst)


if __name__ == "__main__":
    main()
