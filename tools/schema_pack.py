"""Empacota o schema de reflexao (JSON do tools/exe_reflect.py) num binario compacto lido pelo motor (pk_schema.c).
Uso: python tools/schema_pack.py assets_test/schema.json data_out/schema.bin

Formato (little endian):
  "PKSC" u32 versao=1
  u32 nstr, u32 bytes; strings terminadas em 0 (indice = ordem)
  u32 ntipos; por tipo: u32 nome, i32 super (indice de tipo ou -1), u8 kind (0 classe, 1 struct), u8 0, u16 nprops,
      props (desc recursivo)
  desc: u32 nome, u8 tipo (EPropertyGenFlags & 0x3F, ver GEN em exe_reflect.py), u8 dim, u8 nfilhos, u8 extra,
        i32 struct (indice de tipo ou -1), filhos (Array/Set/Optional: inner; Map: chave, valor)
        extra = tipo do UnderlyingType de Enum (ou 0)
"""
import json
import struct
import sys

sys.path.insert(0, __import__("os").path.dirname(__file__))
from exe_reflect import GEN  # noqa: E402


def main():
    s = json.load(open(sys.argv[1], encoding="utf-8"))
    strings, sidx = [], {}

    def S(x):
        x = x or ""
        if x not in sidx:
            sidx[x] = len(strings)
            strings.append(x)
        return sidx[x]

    types = []   # (kind, name, data)
    tidx = {}
    for name, d in s["classes"].items():
        tidx[("c", name)] = len(types)
        types.append((0, name, d))
    for name, d in s["structs"].items():
        tidx[("s", name)] = len(types)
        types.append((1, name, d))
    gen = {g: i for i, g in enumerate(GEN)}

    def desc(p):
        kids = []
        if "inner" in p:
            kids = [p["inner"]]
        elif "key" in p:
            kids = [p["key"], p["value"]]
        st = tidx.get(("s", p["struct"]), -1) if p.get("struct") else -1
        und = gen.get(p.get("underlying", ""), 0)
        out = struct.pack("<IBBBBi", S(p["name"]), gen[p["type"]], min(p["dim"], 255), len(kids), und, st)
        for k in kids:
            out += desc(k)
        return out

    body = bytearray()
    missing = 0
    for kind, name, d in types:
        sup = -1
        if d.get("super"):
            sup = tidx.get(("c" if kind == 0 else "s", d["super"]), -1)
            missing += sup < 0
        body += struct.pack("<IiBBH", S(name), sup, kind, 0, len(d["props"]))
        for p in d["props"]:
            body += desc(p)
    blob = b"".join(x.encode("utf-8") + b"\0" for x in strings)
    out = b"PKSC" + struct.pack("<I", 1) + struct.pack("<II", len(strings), len(blob)) + blob
    out += struct.pack("<I", len(types)) + body
    with open(sys.argv[2], "wb") as f:
        f.write(out)
    print(f"{len(types)} types, {len(strings)} strings, {len(out)} bytes (supers not found: {missing})")


if __name__ == "__main__":
    main()
