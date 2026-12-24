"""Inspeciona um USoundWave em Bink Audio UE (UEBA) e remonta um arquivo .binka que o ffmpeg le.
Uso: python tools/ueba_inspect.py <som.uasset> [<som.ubulk>] [--out saida.binka] [--wav saida.wav]

- bulk inline de 28 bytes = cabecalho "ABEU" (UEBA): ver u8, canais u8, u16, rate u32, amostras u32, 8 bytes,
  u16 entradas, u16.
- os demais bulks (inline ou no .ubulk) sao os blocos de streaming, em ordem; o 1o bloco comeca com uma
  tabela "SEEK" (pulada) e depois vem a cadeia de quadros: u16 0x9999, u16 tamanho (0xFFFF = u16 tamanho real +
  u16 duracao), dados.
"""
import argparse
import struct
import subprocess
import sys
import os

sys.path.insert(0, os.path.dirname(__file__))
from zen_inspect import Zen  # noqa: E402
import pk_paths  # noqa: E402

FFMPEG = pk_paths.find_ffmpeg()


def frame_chain(b, o):
    """Segue a cadeia de quadros a partir de o; retorna (n_quadros, fim)."""
    n = 0
    while o + 4 <= len(b):
        mk, sz = struct.unpack_from("<HH", b, o)
        if mk != 0x9999:
            break
        hdr = 4
        if sz == 0xFFFF:
            sz = struct.unpack_from("<H", b, o + 4)[0]
            hdr = 8
        if o + hdr + sz > len(b):
            break
        o += hdr + sz
        n += 1
    return n, o


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("uasset")
    ap.add_argument("ubulk", nargs="?")
    ap.add_argument("--out")
    ap.add_argument("--wav")
    a = ap.parse_args()
    b = open(a.uasset, "rb").read()
    ub = open(a.ubulk, "rb").read() if a.ubulk else b""
    z = Zen(b)
    blobs = []
    for off, dup, size, fl in z.bulk:
        blobs.append(ub[off:off + size] if fl & 0x100 else b[z.header_size + off:z.header_size + off + size])
    hdr = blobs[0]
    assert hdr[:4] == b"ABEU", hdr[:4]
    ver, ch, _, rate, samples = struct.unpack_from("<BBHII", hdr, 4)
    print(f"UEBA v{ver}: {ch} canais, {rate} Hz, {samples} amostras ({samples / rate:.2f}s), {len(blobs) - 1} blocos")
    data = bytearray()
    total_frames = 0
    for i, c in enumerate(blobs[1:]):
        o = 0
        if c[:4] == b"SEEK":
            # acha o 1o quadro: primeiro 0x9999 a partir do qual a cadeia vai ate o fim do bloco
            o = 4
            while o < len(c):
                o = c.find(b"\x99\x99", o)
                if o < 0:
                    raise SystemExit("quadro inicial nao encontrado")
                n, end = frame_chain(c, o)
                if end == len(c) and n > 0:
                    break
                o += 1
            print(f"  bloco {i}: tabela SEEK de {o} bytes")
        n, end = frame_chain(c, o)
        if end != len(c):
            print(f"  bloco {i}: cadeia de quadros parou em {end}/{len(c)} (sobra {c[end:end + 8].hex()})")
        total_frames += n
        data += c[o:end]
    print(f"quadros: {total_frames}, dados: {len(data)} bytes")
    if a.out or a.wav:
        out = a.out or (a.wav + ".binka")
        with open(out, "wb") as f:
            f.write(hdr + bytes(data))
        if a.wav:
            r = subprocess.run([FFMPEG, "-hide_banner", "-loglevel", "error", "-y", "-f", "binka", "-i", out, a.wav],
                               capture_output=True, text=True)
            print("ffmpeg:", r.returncode, r.stderr.strip()[:300])
            if r.returncode == 0:
                w = open(a.wav, "rb").read()
                print(f"wav: {(len(w) - 44) // (2 * ch)} amostras por canal (esperado {samples})")


if __name__ == "__main__":
    main()
