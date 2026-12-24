"""Lista o conteudo de um .pak (v11/v12, indice nao criptografado) e de um .utoc (IoStore, indexado).
Uso: python tools/pak_list.py <arquivo.pak|.utoc> <saida.txt>
Formato da saida (pak):  caminho<TAB>offset<TAB>tam_descomp<TAB>tam_comp<TAB>metodo<TAB>blocos
Formato da saida (utoc): caminho<TAB>indice_toc<TAB>chunk_id_hex<TAB>chunk_type<TAB>offset<TAB>length
"""
import struct
import sys
import os

PAK_MAGIC = 0x5A6F12E1


class R:
    def __init__(self, b, o=0):
        self.b, self.o = b, o

    def u8(self):
        v = self.b[self.o]; self.o += 1; return v

    def u32(self):
        v = struct.unpack_from("<I", self.b, self.o)[0]; self.o += 4; return v

    def i32(self):
        v = struct.unpack_from("<i", self.b, self.o)[0]; self.o += 4; return v

    def u64(self):
        v = struct.unpack_from("<Q", self.b, self.o)[0]; self.o += 8; return v

    def raw(self, n):
        v = self.b[self.o:self.o + n]; self.o += n; return v

    def fstr(self):
        n = self.i32()
        if n == 0:
            return ""
        if n > 0:
            # pak v12 (Utf8PakDirectory) grava nomes sem o terminador nulo
            return self.raw(n).rstrip(b"\0").decode("utf-8", "replace")
        return self.raw(-n * 2).decode("utf-16-le", "replace").rstrip("\0")


def decode_entry(r):
    v = r.u32()
    bs = v & 0x3F
    if bs == 0x3F:
        block_size = r.u32()
    else:
        block_size = bs << 11
    method = (v >> 23) & 0x3F
    off = r.u32() if v & (1 << 31) else r.u64()
    usize = r.u32() if v & (1 << 30) else r.u64()
    if method:
        csize = r.u32() if v & (1 << 29) else r.u64()
    else:
        csize = usize
    enc = bool(v & (1 << 22))
    nblocks = (v >> 6) & 0xFFFF
    if nblocks > 0 and (enc or nblocks != 1):
        for _ in range(nblocks):
            r.u32()
    return off, usize, csize, method, nblocks, block_size


def list_pak(path, out):
    size = os.path.getsize(path)
    with open(path, "rb") as f:
        f.seek(size - 1024)
        tail = f.read()
        pos = tail.rfind(struct.pack("<I", PAK_MAGIC))
        _, ver, idx_off, idx_size = struct.unpack_from("<IIqq", tail, pos)
        rest = tail[pos + 44:]
        methods = ["None"] + [rest[i:i + 32].split(b"\0")[0].decode() for i in range(0, len(rest), 32)]
        f.seek(idx_off)
        idx = f.read(idx_size)
        r = R(idx)
        mount = r.fstr()
        n = r.i32()
        r.u64()  # path hash seed
        if r.u32():
            r.u64(); r.u64(); r.raw(20)
        if not r.u32():
            raise SystemExit("sem full directory index")
        fdi_off = r.u64(); fdi_size = r.u64(); r.raw(20)
        enc_size = r.i32()
        enc_blob = r.raw(enc_size)
        f.seek(fdi_off)
        fdi = R(f.read(fdi_size))
    rows = []
    ndirs = fdi.i32()
    for _ in range(ndirs):
        d = fdi.fstr()
        nf = fdi.i32()
        for _ in range(nf):
            fn = fdi.fstr()
            eo = fdi.i32()
            if eo >= 0:
                o, us, cs, m, nb, bsz = decode_entry(R(enc_blob, eo))
                rows.append((mount + d + fn, o, us, cs, methods[m] if m < len(methods) else str(m), nb))
            else:
                rows.append((mount + d + fn, -1, 0, 0, "nonencoded", 0))
    with open(out, "w", encoding="utf-8") as o:
        for row in rows:
            o.write("\t".join(str(x) for x in row) + "\n")
    print(f"pak v{ver}: {len(rows)} arquivos (index diz {n}) -> {out}")


def list_utoc(path, out):
    with open(path, "rb") as f:
        b = f.read()
    h = R(b, 16)
    ver = h.u8(); h.u8(); h.raw(2)
    hdr = h.u32(); n = h.u32(); nblk = h.u32(); blk_es = h.u32()
    nmeth = h.u32(); meth_len = h.u32(); blk_size = h.u32(); dir_size = h.u32(); h.u32()
    flags = b[80]
    seeds = struct.unpack_from("<I", b, 84)[0]
    no_ph = struct.unpack_from("<I", b, 96)[0]
    o = hdr
    chunk_ids = [b[o + i * 12:o + i * 12 + 12] for i in range(n)]; o += 12 * n
    offlen = []
    for i in range(n):
        e = b[o + i * 10:o + i * 10 + 10]
        off = int.from_bytes(e[0:5], "big")
        ln = int.from_bytes(e[5:10], "big")
        offlen.append((off, ln))
    o += 10 * n
    o += 4 * seeds + 4 * no_ph
    o += blk_es * nblk
    methods = [b[o + i * meth_len:o + (i + 1) * meth_len].split(b"\0")[0].decode() for i in range(nmeth)]
    o += nmeth * meth_len
    if flags & 4:
        hs = struct.unpack_from("<i", b, o)[0]
        o += 4 + hs * 2 + 20 * nblk
    r = R(b[o:o + dir_size])
    mount = r.fstr()
    dirs = [(r.u32(), r.u32(), r.u32(), r.u32()) for _ in range(r.i32())]
    files = [(r.u32(), r.u32(), r.u32()) for _ in range(r.i32())]
    strings = [r.fstr() for _ in range(r.i32())]
    rows = []
    NONE = 0xFFFFFFFF

    def walk(di, prefix):
        name, child, sib, ff = dirs[di]
        p = prefix + (strings[name] + "/" if name != NONE else "")
        fi = ff
        while fi != NONE:
            fn, nxt, ud = files[fi]
            cid = chunk_ids[ud]
            rows.append((mount + p + strings[fn], ud, cid.hex(), cid[11] & 0x3F, offlen[ud][0], offlen[ud][1]))
            fi = nxt
        c = child
        while c != NONE:
            walk(c, p)
            c = dirs[c][2]

    if dirs:
        walk(0, "")
    with open(out, "w", encoding="utf-8") as fo:
        for row in rows:
            fo.write("\t".join(str(x) for x in row) + "\n")
    print(f"utoc v{ver}: {n} chunks, {len(rows)} arquivos nomeados, metodos={methods} -> {out}")


def main():
    p, out = sys.argv[1], sys.argv[2]
    if p.lower().endswith(".pak"):
        list_pak(p, out)
    else:
        list_utoc(p, out)


if __name__ == "__main__":
    main()
