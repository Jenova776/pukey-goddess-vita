"""Troca o param.sfo do VPK pelo conjunto de campos do vita-mksfoex antigo (o de ports que registram trofeus no Vita real).
Uso: python tools/make_sfo.py <vpk> <TITLE_ID> <APP_VER> <TITLE>

O vita-mksfoex atual inventa um CONTENT_ID de loja (HB0001-<TITLEID>_00-000...), SAVEDATA_MAX_SIZE e outros, e nao grava
NP_COMMUNICATION_ID; o -e dele (sem valores padrao) termina com rc 0 sem gravar o arquivo.
Campos, valores e tamanhos: param.sfo do NFS Most Wanted Vita (912 bytes)."""
import os
import struct
import sys
import zipfile


def make(title_id, app_ver, title):
    f = [("APP_VER", app_ver, 8), ("ATTRIBUTE", 0x8000), ("ATTRIBUTE2", 12), ("ATTRIBUTE_MINOR", 16), ("BOOT_FILE", "", 32), ("CATEGORY", "gd", 4),
         ("CONTENT_ID", "", 48), ("EBOOT_APP_MEMSIZE", 0), ("EBOOT_ATTRIBUTE", 0), ("EBOOT_PHY_MEMSIZE", 0), ("LAREA_TYPE", 0),
         ("NP_COMMUNICATION_ID", "", 16), ("PARENTAL_LEVEL", 0), ("PSP2_DISP_VER", "00.000", 8), ("PSP2_SYSTEM_VER", 0), ("STITLE", title, 52),
         ("TITLE", title, 128), ("TITLE_ID", title_id, 12), ("VERSION", "00.00", 8)]
    index = keys = data = b""
    for name, val, *size in f:
        if size:
            b = val.encode("utf-8") + b"\0"
            if len(b) > size[0]:
                sys.exit(f"{name}: texto maior que {size[0]} bytes")
            index += struct.pack("<HHIII", len(keys), 0x0204, len(b), size[0], len(data))
            data += b.ljust(size[0], b"\0")
        else:
            index += struct.pack("<HHIII", len(keys), 0x0404, 4, 4, len(data))
            data += struct.pack("<I", val)
        keys += name.encode() + b"\0"
    keys += bytes(-len(keys) % 4)
    k = 20 + len(index)
    return struct.pack("<4sIIII", b"\0PSF", 0x101, k, k + len(keys), len(f)) + index + keys + data


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    vpk, sfo, tmp = sys.argv[1], make(*sys.argv[2:]), sys.argv[1] + ".tmp"
    with zipfile.ZipFile(vpk) as a, zipfile.ZipFile(tmp, "w") as b:
        for i in a.infolist():
            b.writestr(i, sfo if i.filename == "sce_sys/param.sfo" else a.read(i), i.compress_type)
    os.replace(tmp, vpk)
    print(f"{vpk}: param.sfo com {len(sfo)} bytes")


if __name__ == "__main__":
    main()
