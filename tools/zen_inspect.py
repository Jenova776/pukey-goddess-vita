"""Inspeciona um zen package (.uasset do IoStore, UE 5.6) e, se for textura, o FTexturePlatformData.
Uso: python tools/zen_inspect.py <arquivo.uasset> [--ubulk arquivo.ubulk] [--png saida.png]

Layout verificado byte a byte (ver docs/FORMATS.md):
  FZenPackageSummary (0x3C bytes, UE5.6: com CellImportMap/CellExportMap)
  FNameMap: u32 N, u32 bytes, u64 hashver, u64 hash[N], i16be len[N], strings
  i64 PadSize + PadSize bytes, i64 BulkDataMapSize, FBulkDataMapEntry[] (32 bytes: off, dup, size, u32 flags, pad)
  ImportedPublicExportHashes, ImportMap (u64[]), ExportMap (72 bytes cada), ...
  Dados dos exports comecam em HeaderSize; CookedSerialOffset do ExportMap e relativo a isso.
  Textura: ... FString "PF_xxx" precedida de SizeX, SizeY, PackedData; depois FirstMip, NumMips,
  e por mip: i32 indice no bulk map, [payload inline], SizeX, SizeY, SizeZ.
"""
import argparse
import struct
import sys

BULK_FLAGS = {0x1: "AtEndOfFile", 0x8: "SingleUse", 0x40: "ForceInline", 0x80: "ForceStream",
              0x100: "SeparateFile", 0x400: "NotInline", 0x800: "Optional", 0x1000: "MemoryMapped",
              0x2000: "Size64", 0x4000: "DupNonOptional", 0x10000: "NoOffsetFixUp"}


def flags_str(v, table):
    return "|".join(n for b, n in table.items() if v & b) or "0"


class Zen:
    def __init__(self, b):
        self.b = b
        (self.has_ver, self.header_size, name_idx, name_num, self.pkg_flags, self.cooked_hdr,
         self.off_hashes, self.off_imports, self.off_exports, self.off_bundles, self.off_dep_hdr,
         self.off_dep_ent, self.off_imp_names, self.off_cell_imp, self.off_cell_exp) = struct.unpack_from("<15I", b, 0)
        o = 0x3C
        if self.has_ver:
            sys.exit("versioning info presente: nao suportado ainda")
        n, nbytes = struct.unpack_from("<II", b, o); o += 8
        o += 8 + 8 * n  # hash version + hashes
        # FSerializedNameHeader: u16 BE, bit 15 = UTF-16, 15 bits = tamanho em caracteres
        raw = [struct.unpack_from(">H", b, o + 2 * i)[0] for i in range(n)]; o += 2 * n
        lens = [-(v & 0x7FFF) if v & 0x8000 else v for v in raw]
        self.names = []
        for ln in lens:
            if ln < 0:
                s = b[o:o - 2 * ln].decode("utf-16-le", "surrogatepass").encode("utf-8", "replace").decode("utf-8", "replace"); o += -2 * ln
            else:
                s = b[o:o + ln].decode("latin1"); o += ln
            self.names.append(s)
        pad = struct.unpack_from("<q", b, o)[0]; o += 8 + pad  # i64 PadSize + PadSize bytes (alinha o bulk map)
        bulk_size = struct.unpack_from("<q", b, o)[0]; o += 8
        self.bulk = []
        for i in range(bulk_size // 32):
            off, dup, size, fl = struct.unpack_from("<qqqI", b, o + 32 * i)
            self.bulk.append((off, dup, size, fl))
        self.name = self.names[name_idx]
        self.imports = [struct.unpack_from("<Q", b, self.off_imports + 8 * i)[0]
                        for i in range((self.off_exports - self.off_imports) // 8)]
        self.exports = []
        for i in range((self.off_cell_imp - self.off_exports) // 72):
            e = struct.unpack_from("<QQIIQQQQQIB", b, self.off_exports + 72 * i)
            self.exports.append(dict(serial_off=e[0], serial_size=e[1], name=self.names[e[2]],
                                     outer=e[4], cls=e[5], super=e[6], template=e[7], hash=e[8], flags=e[9]))
        self.name_num = name_num

    def dump(self):
        print(f"pacote: {self.name}  header_size={self.header_size:#x} cooked_header={self.cooked_hdr:#x} flags={self.pkg_flags:#x}")
        print(f"names ({len(self.names)}): {self.names[:12]}{' ...' if len(self.names) > 12 else ''}")
        for i, (off, dup, size, fl) in enumerate(self.bulk):
            print(f"bulk[{i}]: off={off:#x} dup={dup} size={size} flags={fl:#x} {flags_str(fl, BULK_FLAGS)}")
        print(f"imports: {[hex(x) for x in self.imports]}")
        for i, e in enumerate(self.exports):
            print(f"export[{i}]: {e['name']} off={e['serial_off']:#x} size={e['serial_size']:#x} class={e['cls']:#x}")


def find_texture(z, ex):
    b = z.b
    start = z.header_size + ex["serial_off"]
    end = start + ex["serial_size"]
    p = start
    while True:
        p = b.find(b"PF_", p, end)
        if p < 0:
            return None
        ln = struct.unpack_from("<i", b, p - 4)[0]
        if 4 < ln < 32 and b[p + ln - 1] == 0:
            break
        p += 3
    sx, sy, packed = struct.unpack_from("<iiI", b, p - 16)
    fmt = b[p:p + ln - 1].decode()
    o = p + ln
    opt = None
    if packed & (1 << 30):
        opt = struct.unpack_from("<II", b, o); o += 8  # ExtData, NumMipsInTail
    first_mip, nmips = struct.unpack_from("<ii", b, o); o += 8
    mips = []
    for m in range(nmips):
        bi = struct.unpack_from("<i", b, o)[0]; o += 4
        off, dup, size, fl = z.bulk[bi]
        inline = None
        if fl & 0x100 == 0 and fl & 0x800 == 0:
            inline = start + off  # relativo ao export (Texture2DArray: textura no export 1)
            if inline != o:
                print(f"  aviso: payload inline esperado em {o:#x}, bulk diz {inline:#x}")
            o += size
        mx, my, mz = struct.unpack_from("<iii", b, o); o += 12
        mips.append(dict(bulk=bi, off=off, size=size, flags=fl, inline=inline, w=mx, h=my, d=mz))
    is_virtual = struct.unpack_from("<i", b, o)[0]; o += 4
    return dict(fmt=fmt, w=sx, h=sy, packed=packed, opt=opt, first_mip=first_mip, mips=mips,
                is_virtual=is_virtual, fmt_off=p, end=o)


def decode_dxt(data, w, h, fmt):
    import numpy as np
    bw, bh = (w + 3) // 4, (h + 3) // 4
    bs = 16 if fmt == "PF_DXT5" else 8
    blk = np.frombuffer(data[:bw * bh * bs], dtype=np.uint8).reshape(bh * bw, bs)
    out = np.zeros((bh * bw, 16, 4), dtype=np.uint8)
    cb = blk[:, bs - 8:]
    c0 = cb[:, 0].astype(np.uint32) | cb[:, 1].astype(np.uint32) << 8
    c1 = cb[:, 2].astype(np.uint32) | cb[:, 3].astype(np.uint32) << 8

    def rgb(c):
        r = ((c >> 11) & 31) * 255 // 31; g = ((c >> 5) & 63) * 255 // 63; b_ = (c & 31) * 255 // 31
        return np.stack([r, g, b_], 1).astype(np.int32)
    p0, p1 = rgb(c0), rgb(c1)
    four = (c0 > c1) | (fmt == "PF_DXT5")
    p2 = np.where(four[:, None], (2 * p0 + p1) // 3, (p0 + p1) // 2)
    p3 = np.where(four[:, None], (p0 + 2 * p1) // 3, 0)
    pal = np.stack([p0, p1, p2, p3], 1)
    idx = cb[:, 4].astype(np.uint32) | cb[:, 5].astype(np.uint32) << 8 | cb[:, 6].astype(np.uint32) << 16 | cb[:, 7].astype(np.uint32) << 24
    for i in range(16):
        sel = (idx >> (2 * i)) & 3
        out[:, i, :3] = pal[np.arange(len(sel)), sel]
    out[:, :, 3] = 255
    if fmt == "PF_DXT1":
        for i in range(16):
            sel = (idx >> (2 * i)) & 3
            out[:, i, 3] = np.where((~four) & (sel == 3), 0, 255)
    if fmt == "PF_DXT5":
        a0 = blk[:, 0].astype(np.int32); a1 = blk[:, 1].astype(np.int32)
        ab = np.zeros(len(blk), dtype=np.uint64)
        for i in range(6):
            ab |= blk[:, 2 + i].astype(np.uint64) << np.uint64(8 * i)
        apal = np.zeros((len(blk), 8), dtype=np.int32)
        apal[:, 0] = a0; apal[:, 1] = a1
        big = a0 > a1
        for k in range(1, 7):
            apal[:, k + 1] = np.where(big, ((7 - k) * a0 + k * a1) // 7, 0)
        for k in range(1, 5):
            apal[:, k + 1] = np.where(big, apal[:, k + 1], ((5 - k) * a0 + k * a1) // 5)
        apal[:, 6] = np.where(big, apal[:, 6], 0)
        apal[:, 7] = np.where(big, apal[:, 7], 255)
        for i in range(16):
            sel = ((ab >> np.uint64(3 * i)) & np.uint64(7)).astype(np.int64)
            out[:, i, 3] = apal[np.arange(len(sel)), sel]
    img = out.reshape(bh, bw, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(bh * 4, bw * 4, 4)
    return img[:h, :w]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("uasset")
    ap.add_argument("--ubulk")
    ap.add_argument("--png")
    a = ap.parse_args()
    b = open(a.uasset, "rb").read()
    z = Zen(b)
    z.dump()
    for ex in z.exports:
        t = find_texture(z, ex)
        if not t:
            continue
        print(f"textura: {t['fmt']} {t['w']}x{t['h']} packed={t['packed']:#x} opt={t['opt']} first_mip={t['first_mip']} "
              f"virtual={t['is_virtual']} (fmt @ {t['fmt_off']:#x}, fim @ {t['end']:#x}, export fim @ "
              f"{z.header_size + ex['serial_off'] + ex['serial_size']:#x})")
        for i, m in enumerate(t["mips"]):
            where = f"inline@{m['inline']:#x}" if m["inline"] is not None else f"ubulk off={m['off']:#x}"
            print(f"  mip{i}: {m['w']}x{m['h']}x{m['d']} size={m['size']} {flags_str(m['flags'], BULK_FLAGS)} {where}")
        if a.png and t["fmt"] in ("PF_DXT1", "PF_DXT5"):
            from PIL import Image
            m = t["mips"][0]
            if m["inline"] is not None:
                data = b[m["inline"]:m["inline"] + m["size"]]
            elif a.ubulk:
                with open(a.ubulk, "rb") as f:
                    f.seek(m["off"]); data = f.read(m["size"])
            else:
                print("mip0 fora do .uasset: passe --ubulk"); return
            Image.fromarray(decode_dxt(data, m["w"], m["h"], t["fmt"]), "RGBA").save(a.png)
            print("png ->", a.png)


if __name__ == "__main__":
    main()
