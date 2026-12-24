"""Confere pk_linebreak.c contra o iterador de linha da ICU (icu.dll do Windows) em todos os textos do jogo.
Uso: python tools/linebreak_check.py [th.words]"""
import collections
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_fonts_lang import HERE, icu_segments, texts  # noqa: E402

exe = os.path.join(HERE, "build_pc", "lb_test.exe")
for lang in ("pt-BR", "en", "fr", "ru", "ja", "zh-Hans", "zh-Hant", "ko", "th"):
    lines = [x for _, t in texts(None, lang) for x in t.replace("\r", "").split("\n") if x]
    args = [exe] + ([sys.argv[1]] if len(sys.argv) > 1 and lang == "th" else [])
    out = subprocess.run(args, input="\n".join(lines).encode() + b"\n", capture_output=True, check=True).stdout.decode().replace("\r", "").split("\n")
    same = nb = miss = extra = 0
    ex = collections.Counter()
    for x, got in zip(lines, out):
        a, b, p = set(), set(), 0
        for s in icu_segments(x, lang.split("-")[0]):
            p += len(s)
            a.add(p)
        p = 0
        for s in got.split("|") if "|" not in x else [x]:
            p += len(s)
            b.add(p)
        same += a == b
        nb += len(a)
        miss += len(a - b)
        extra += len(b - a)
        for q in a - b:
            ex["falta " + x[q - 1:q + 1]] += 1
        for q in b - a:
            ex["sobra " + x[q - 1:q + 1]] += 1
    print(f"{lang}: {same}/{len(lines)} linhas iguais, {nb} pontos, faltam {miss}, sobram {extra}", ex.most_common(7))
