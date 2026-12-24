"""Gera src/ooz/kraken_port.cpp a partir de third_party/ooz/kraken.cpp (powzix/ooz, GPL-3),
tornando-o portavel (gcc x86 do MSYS2 e arm-vita-eabi):
  - troca stdafx.h por ooz_compat.h
  - troca casts (uintN*) por tipos desalinhados (evita LDRD em endereco desalinhado no ARMv7)
  - substitui os trechos SSE por versoes escalares
  - remove o main()/CLI do final (tudo depois de Kraken_Decompress)
Uso: python tools/ooz_port.py
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "third_party", "ooz", "kraken.cpp")
DST = os.path.join(ROOT, "src", "ooz", "kraken_port.cpp")


def must_replace(text, old, new, count=1):
    n = text.count(old)
    if n != count:
        sys.exit(f"esperava {count} ocorrencia(s), achei {n}: {old[:70]!r}")
    return text.replace(old, new)


def main():
    t = open(SRC, encoding="latin-1").read().replace("\r\n", "\n")

    t = must_replace(t, '#include "stdafx.h"', '#include "ooz_compat.h"')

    # Corta o CLI (error/load_file/main/LoadLib ...) depois de Kraken_Decompress
    cut = t.index("// The decompressor will write outside of the target buffer.")
    t = t[:cut]

    # COPY_64_BYTES / COPY_64_ADD (SSE) -> escalar
    t = re.sub(r"#define COPY_64_BYTES\(d, s\) \{.*?\n\}\n",
               "#define COPY_64_BYTES(d, s) { memcpy((d), (s), 64); }\n", t, count=1, flags=re.S)
    t = must_replace(
        t,
        "#define COPY_64_ADD(d, s, t) _mm_storel_epi64((__m128i *)(d), _mm_add_epi8(_mm_loadl_epi64((__m128i *)(s)), _mm_loadl_epi64((__m128i *)(t))))",
        "#define COPY_64_ADD(d, s, t) ooz_copy64_add((uint8*)(d), (const uint8*)(s), (const uint8*)(t))")

    # ReverseBitsArray2048 -> escalar: output[i] = input[bitrev11(i)] (ver teste em tools/ooz_test.cpp)
    t = re.sub(r"(static void ReverseBitsArray2048\(const byte \*input, byte \*output\) \{).*?\n\}\n",
               r"\1\n  for (int i = 0; i < 2048; i++)\n    output[i] = input[ooz_bitrev11(i)];\n}\n",
               t, count=1, flags=re.S)

    # Huff_ReadCodeLengthsNew: ramo SSE morto (if (1) ... else {SSE})
    t = re.sub(r"\n  \} else \{\n    // Ensure we don't read unknown data that could contaminate.*?\n    \}\n.*?return -1; // codeword too big\?\n  \}\n",
               "\n  }\n", t, count=1, flags=re.S)

    # Leviathan: permutacao da tabela recent_offs (2x 16 bytes) -> memmove de 8 int32
    t = must_replace(
        t,
        """    __m128i temp = _mm_loadu_si128((const __m128i *)&recent_offs[(size_t)offs_index + 4]);
    _mm_storeu_si128((__m128i *)&recent_offs[(size_t)offs_index + 1], _mm_loadu_si128((const __m128i *)&recent_offs[offs_index]));
    _mm_storeu_si128((__m128i *)&recent_offs[(size_t)offs_index + 5], temp);""",
        """    memmove(&recent_offs[(size_t)offs_index + 1], &recent_offs[offs_index], 8 * sizeof(recent_offs[0]));""")

    t = t.replace("_mm_prefetch((char*)", "__builtin_prefetch((const char*)").replace(", _MM_HINT_T0)", ")")
    t = t.replace("#define finline __forceinline", "#define finline inline __attribute__((always_inline))")

    # Casts de ponteiro -> tipos desalinhados
    for ty in ("uint64", "int64", "uint32", "int32", "uint16", "int16"):
        t = re.sub(r"\(\s*(const\s+)?" + ty + r"\s*\*\s*\)", lambda m: f"({m.group(1) or ''}{ty}_u*)", t)

    # _BitScan*/_rotl/_byteswap_* viram macros/inlines de ooz_compat.h
    if re.search(r"_mm_|__m128|__forceinline|tchar", t):
        bad = sorted(set(re.findall(r"(_mm_\w+|__m128\w*|__forceinline)", t)))
        sys.exit(f"ainda restam intrinsecos x86: {bad}")

    os.makedirs(os.path.dirname(DST), exist_ok=True)
    with open(DST, "w", encoding="utf-8", newline="\n") as f:
        f.write("// GERADO por tools/ooz_port.py a partir de third_party/ooz/kraken.cpp - NAO EDITAR A MAO\n")
        # Warnings do codigo de terceiro (estilo do original), silenciados so neste arquivo
        for w in ("unused-parameter", "unused-variable", "sign-compare", "unused-but-set-variable",
                  "maybe-uninitialized", "unused-function", "implicit-fallthrough", "parentheses",
                  "misleading-indentation", "strict-aliasing", "class-memaccess"):
            f.write(f'#pragma GCC diagnostic ignored "-W{w}"\n')
        f.write(t)
    print("ok ->", DST)


if __name__ == "__main__":
    main()
