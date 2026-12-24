"""Subconjunto de uma .ufont (u32 tamanho + sfnt) com fontTools (instalado em .pylib) -> .ufont.
Uso: python tools/font_subset.py <entrada.ufont> <saida.ufont> <faixas: 2000-206F,2190-21FF,...>
Usado pelo conversor (tools/convert_fonts.sh): simbolos do fallback "SC" do Font_Main (NotoSerifSC-Black) que o
Oswald nao tem (◀▶▼■●█, Ⅰ-Ⅴ...). Saida local, nunca redistribuir."""
import io
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".pylib"))
from fontTools import subset  # noqa: E402
from fontTools.ttLib import TTFont  # noqa: E402


def main():
    src, dst, ranges = sys.argv[1], sys.argv[2], sys.argv[3]
    b = open(src, "rb").read()
    n = struct.unpack_from("<I", b, 0)[0]
    font = TTFont(io.BytesIO(b[4:4 + n]), recalcTimestamp=False)   # saida igual a cada rodada
    cps = []
    for r in ranges.split(","):
        a, _, z = r.partition("-")
        cps += range(int(a, 16), int(z or a, 16) + 1)
    cmap = font.getBestCmap()
    keep = [c for c in cps if c in cmap]
    opt = subset.Options()
    opt.layout_features = []
    opt.name_IDs = ["*"]
    opt.notdef_outline = True
    sub = subset.Subsetter(opt)
    sub.populate(unicodes=keep)
    sub.subset(font)
    out = io.BytesIO()
    font.save(out)
    data = out.getvalue()
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "wb") as f:
        f.write(struct.pack("<I", len(data)) + data)
    print(f"{dst}: {len(keep)} glyphs, {len(data)} B")


if __name__ == "__main__":
    main()
