"""Le o cabecalho de um MP4 guardado sem compressao dentro do .pak e mostra codec/resolucao/duracao.
Uso: python tools/mp4_inspect.py <arquivo.pak> <lista_pak.txt> <substring_do_nome> [...]
Le so os atoms necessarios (moov), nunca o arquivo todo.
"""
import struct
import sys

PAK_ENTRY_HEADER = 53  # FPakEntry serializado antes dos dados (v12, sem compressao): 8+8+8+4+20+1+4


def atoms(f, start, end):
    o = start
    while o + 8 <= end:
        f.seek(o)
        sz, typ = struct.unpack(">I4s", f.read(8))
        hs = 8
        if sz == 1:
            sz = struct.unpack(">Q", f.read(8))[0]; hs = 16
        if sz < 8:
            break
        yield typ.decode("latin1"), o, o + hs, o + sz
        o += sz


def walk(f, start, end, depth, info):
    for t, o, d, e in atoms(f, start, end):
        if t in ("moov", "trak", "mdia", "minf", "stbl"):
            walk(f, d, e, depth + 1, info)
        elif t == "mvhd":
            f.seek(d); b = f.read(32)
            if b[0] == 0:
                ts, dur = struct.unpack_from(">II", b, 12)
            else:
                ts, dur = struct.unpack_from(">IQ", b, 20)
            info["dur"] = dur / ts
        elif t == "tkhd":
            f.seek(e - 8); w, h = struct.unpack(">II", f.read(8))
            if w:
                info.setdefault("res", f"{w >> 16}x{h >> 16}")
        elif t == "stsd":
            f.seek(d + 8); b = f.read(8)
            info.setdefault("codecs", []).append(b[4:8].decode("latin1"))
        elif t == "stts":
            f.seek(d + 4); n = struct.unpack(">I", f.read(4))[0]
            if n:
                cnt, delta = struct.unpack(">II", f.read(8))
                info.setdefault("stts", []).append((cnt, delta))
        elif t == "mdhd":
            f.seek(d); b = f.read(24)
            info.setdefault("timescales", []).append(struct.unpack_from(">I", b, 12)[0])


def main():
    pak, lst = sys.argv[1], sys.argv[2]
    rows = [l.rstrip("\n").split("\t") for l in open(lst, encoding="utf-8")]
    with open(pak, "rb") as f:
        for sub in sys.argv[3:]:
            for r in rows:
                if sub in r[0] and r[0].endswith(".mp4"):
                    off, size = int(r[1]) + PAK_ENTRY_HEADER, int(r[2])
                    f.seek(off)
                    if f.read(8)[4:8] != b"ftyp":
                        print(r[0], "ftyp nao encontrado (offset do header errado?)")
                        continue
                    info = {}
                    walk(f, off, off + size, 0, info)
                    fps = ""
                    if info.get("stts") and info.get("timescales"):
                        fps = f"{info['timescales'][0] / info['stts'][0][1]:.2f}fps"
                    mbps = size * 8 / info.get("dur", 1) / 1e6
                    print(f"{r[0].split('/')[-1]}: {info.get('res')} {info.get('codecs')} {info.get('dur', 0):.1f}s {fps} {mbps:.1f}Mbps")


if __name__ == "__main__":
    main()
