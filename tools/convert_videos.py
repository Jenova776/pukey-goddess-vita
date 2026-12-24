"""Conversor de videos (caminho A): le os MP4 originais de dentro do .pak (sem compressao) da copia do
usuario e gera versoes para o Vita em data_out/Movie/ (fora do git; nunca redistribuir).

Saida: H.264 Main@3.1, 960x540 (16:9 do original), yuv420p, mesmo fps; AAC-LC 48 kHz estereo 128k; +faststart.
Sem quadros B e com 2 referencias (fora da pasta Logo): o decodificador proprio (src/gfx/pk_avc.c) entrega cada quadro na hora.
Uso: python tools/convert_videos.py [--pak ...] [--out data_out] [--only substring] [--jobs 3] [--force]
"""
import argparse
import concurrent.futures as cf
import os
import struct
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "data_out", "Movie")
TMP = os.path.join(ROOT, "data_out", "_tmp")
PREFIX = "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Movie/"
PAK_ENTRY_HEADER = 53

sys.path.insert(0, os.path.dirname(__file__))
from pak_list import list_pak  # noqa: E402
import pk_paths  # noqa: E402

FFMPEG = pk_paths.find_ffmpeg()


def entries(pak):
    lst = os.path.join(TMP, "pak_list.txt")
    list_pak(pak, lst)
    for line in open(lst, encoding="utf-8"):
        f = line.rstrip("\n").split("\t")
        path = f[0].replace("../../../", "")
        if path.startswith(PREFIX) and path.endswith(".mp4"):
            if f[4] != "None":
                raise SystemExit(f"{path}: MP4 is compressed in the pak ({f[4]}), not expected")
            yield path, int(f[1]), int(f[2])


def convert(pak, path, off, size, force):
    rel = path[len(PREFIX):]
    dst = os.path.join(OUT, rel.replace("/", os.sep))
    if os.path.exists(dst) and not force:
        return rel, "already there", 0
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = os.path.join(TMP, rel.replace("/", "_"))
    with open(pak, "rb") as f, open(tmp, "wb") as o:
        f.seek(off)
        hdr = f.read(PAK_ENTRY_HEADER)
        if struct.unpack_from("<q", hdr, 8)[0] != size:
            raise RuntimeError(f"{path}: repeated FPakEntry does not match")
        left = size
        while left:
            chunk = f.read(min(left, 8 << 20))
            o.write(chunk)
            left -= len(chunk)
    t0 = time.time()
    part = dst[:-4] + ".part.mp4"   # so vira o nome final quando termina: interrompido, refaz
    cmd = [FFMPEG, "-hide_banner", "-loglevel", "error", "-y", "-i", tmp,
           "-vf", "scale=960:540:flags=lanczos", "-c:v", "libx264", "-profile:v", "main", "-level", "3.1",
           "-pix_fmt", "yuv420p", "-preset", "slow", "-crf", "21", "-maxrate", "6M", "-bufsize", "8M",
           *([] if rel.startswith("Logo/") else ["-bf", "0", "-refs", "2"]),
           "-c:a", "aac", "-ar", "48000", "-ac", "2", "-b:a", "128k", "-movflags", "+faststart", part]
    r = subprocess.run(cmd, capture_output=True, text=True)
    os.remove(tmp)
    if r.returncode != 0:
        return rel, "ERROR: " + r.stderr.strip()[:300], 0
    os.replace(part, dst)
    return rel, f"ok {os.path.getsize(dst) / 1048576:.1f} MB in {time.time() - t0:.0f}s", os.path.getsize(dst)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pak", help="padrao: o jogo achado por tools/pk_paths.py")
    ap.add_argument("--out", help="pasta de saida (padrao data_out); os videos vao em Movie/")
    ap.add_argument("--only")
    ap.add_argument("--skip", help="pula os caminhos com este trecho")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--force", action="store_true")
    a = ap.parse_args()
    global OUT, TMP
    if a.out:
        OUT, TMP = os.path.join(a.out, "Movie"), os.path.join(a.out, "_tmp")
    if not a.pak:
        paks = pk_paths.find_paks()
        a.pak = paks and f"{paks}/{pk_paths.NAME}-Windows.pak"
    if not a.pak or not os.path.exists(a.pak):
        sys.exit("[ERROR] game .pak not found: use --pak or the PK_GAME variable")
    if not FFMPEG:
        sys.exit("[ERROR] ffmpeg not found: put it in PATH or set PK_FFMPEG")
    os.makedirs(TMP, exist_ok=True)
    todo = [e for e in entries(a.pak) if (not a.only or a.only in e[0]) and not (a.skip and a.skip in e[0])]
    print(f"{len(todo)} videos")
    total, errs = 0, 0
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        for rel, msg, sz in ex.map(lambda e: convert(a.pak, *e, a.force), todo):
            print(f"{rel}: {msg}", flush=True)
            total += sz
            errs += msg.startswith("ERRO")
    print(f"done: {len(todo)} videos, {errs} errors, {total / 1048576:.1f} MB written")
    sys.exit(1 if errs else 0)


if __name__ == "__main__":
    main()
