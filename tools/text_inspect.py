"""Decodifica DA_LocalizeTextData_*.uasset (textos do jogo, todos os idiomas inline).
Uso: python tools/text_inspect.py <arquivo.uasset> [--lang pt-BR] [--max 10] [--tsv saida.tsv]

Layout do export (propriedades nao versionadas, verificado byte a byte):
  u16 header 0x0501 (pula 1 prop, 2 valores, ultimo fragmento)
  TArray<FString> Languages   (u32 n + FStrings)
  TArray<Entry>   Entries     (u32 n + n x Entry)
    Entry: u16 header 0x0500 (2 valores: prop 0 e 1), FString Key, TArray<FString> Texts (um por idioma)
  u32 0 (sem GUID do objeto)
"""
import argparse
import struct
import sys

sys.path.insert(0, __import__("os").path.dirname(__file__))
from zen_inspect import Zen  # noqa: E402


class R:
    def __init__(self, b, o):
        self.b, self.o = b, o

    def u16(self):
        v = struct.unpack_from("<H", self.b, self.o)[0]; self.o += 2; return v

    def u32(self):
        v = struct.unpack_from("<I", self.b, self.o)[0]; self.o += 4; return v

    def fstr(self):
        n = struct.unpack_from("<i", self.b, self.o)[0]; self.o += 4
        if n == 0:
            return ""
        if n > 0:
            s = self.b[self.o:self.o + n - 1].decode("latin1"); self.o += n
            return s
        s = self.b[self.o:self.o - 2 * n - 2].decode("utf-16-le"); self.o += -2 * n
        return s


def frag(v):
    return dict(skip=v & 0x7F, zeros=bool(v & 0x80), last=bool(v & 0x100), values=v >> 9)


def parse(b):
    z = Zen(b)
    ex = z.exports[0]
    r = R(b, z.header_size + ex["serial_off"])
    h = frag(r.u16())
    if (h["skip"], h["zeros"], h["last"], h["values"]) != (1, False, True, 2):
        raise ValueError(f"header inesperado {h}")
    langs = [r.fstr() for _ in range(r.u32())]
    entries = []
    for _ in range(r.u32()):
        eh = frag(r.u16())
        if (eh["skip"], eh["zeros"], eh["last"], eh["values"]) != (0, False, True, 2):
            raise ValueError(f"header de entrada inesperado {eh} em {r.o:#x}")
        key = r.fstr()
        texts = [r.fstr() for _ in range(r.u32())]
        if len(texts) != len(langs):
            raise ValueError(f"{key}: {len(texts)} textos para {len(langs)} idiomas")
        entries.append((key, texts))
    tail = r.u32()
    end = z.header_size + ex["serial_off"] + ex["serial_size"]
    return z.name, langs, entries, tail, end - r.o


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="+")
    ap.add_argument("--lang", default="pt-BR")
    ap.add_argument("--max", type=int, default=5)
    ap.add_argument("--tsv")
    a = ap.parse_args()
    out = open(a.tsv, "w", encoding="utf-8") if a.tsv else None
    total = 0
    for f in a.files:
        name, langs, entries, tail, rest = parse(open(f, "rb").read())
        li = [l.lower() for l in langs].index(a.lang.lower())  # "pt-BR" ou "pt-br" conforme o arquivo
        total += len(entries)
        print(f"{name}: {len(entries)} entradas, {len(langs)} idiomas, fim: u32={tail} sobra={rest}")
        for key, texts in entries[:a.max]:
            print(f"  {key}: {texts[li]!r}")
        if out:
            for key, texts in entries:
                out.write(f"{key}\t{texts[li]!r}\n")
    print(f"total: {total} entradas")


if __name__ == "__main__":
    main()
