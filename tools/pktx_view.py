"""Converte .pktx (saida do tex_convert) para PNG, para conferencia visual.
Uso: python tools/pktx_view.py <arquivo.pktx> <saida.png>
"""
import struct
import sys

sys.path.insert(0, __import__("os").path.dirname(__file__))
from zen_inspect import decode_dxt  # noqa: E402


def main():
    b = open(sys.argv[1], "rb").read()
    magic, ver, fmt, w, h, size = struct.unpack_from("<4sIIIII", b, 0)
    assert magic == b"PKTX", magic
    data = b[24:24 + size]
    from PIL import Image
    if fmt in (1, 5):
        img = Image.fromarray(decode_dxt(data, w, h, "PF_DXT1" if fmt == 1 else "PF_DXT5"))
    else:
        img = Image.frombytes("L", (w, h), data)
    img.save(sys.argv[2])
    print(f"{sys.argv[1]}: fmt={fmt} {w}x{h} -> {sys.argv[2]}")


if __name__ == "__main__":
    main()
