"""Verifica um .ufont extraido do pak: procura o cabecalho sfnt e confere o checksum de cada tabela.
Uso: python tools/font_inspect.py <arquivo.ufont> [...]
"""
import struct
import sys


def checksum(b):
    b = b + b"\0" * (-len(b) % 4)
    return sum(struct.unpack(f">{len(b) // 4}I", b)) & 0xFFFFFFFF


def main():
    for path in sys.argv[1:]:
        b = open(path, "rb").read()
        base = next((o for o in range(0, 16, 4) if b[o:o + 4] in (b"\0\1\0\0", b"OTTO", b"true")), None)
        if base is None:
            print(path, "sfnt nao encontrado", b[:16].hex())
            continue
        n = struct.unpack_from(">H", b, base + 4)[0]
        bad, end = 0, 0
        for i in range(n):
            tag, cs, off, ln = struct.unpack_from(">4sIII", b, base + 12 + 16 * i)
            end = max(end, off + ln)
            t = b[base + off:base + off + ln]
            if tag != b"head" and checksum(t) != cs:
                bad += 1
        prefix = struct.unpack_from("<I", b, 0)[0] if base else None
        print(f"{path}: sfnt @ {base}, {n} tabelas, checksums ruins={bad}, fim das tabelas={end}, "
              f"tamanho={len(b)} (resto {len(b) - base - end}), prefixo={prefix}")


if __name__ == "__main__":
    main()
