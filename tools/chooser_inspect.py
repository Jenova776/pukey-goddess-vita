"""Mostra um pacote com InstancedStructs decodificados recursivamente (ChooserTable, etc.).
Uso: python tools/chooser_inspect.py <pacote .uasset extraido> [export]"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uprops  # noqa: E402
from zen_inspect import Zen  # noqa: E402


def deep(P, z, b, v, depth=0):
    if isinstance(v, tuple) and v and v[0] == "instanced":
        idx, data = v[1], v[2]
        if idx == 0:
            return None
        sn = None
        if idx < 0:
            imp = z.imports[-idx - 1]
            if imp >> 62 == 1:
                sn = P.so.short(imp)
        if not sn:
            return ("instanced?", idx, data.hex(" "))
        r = uprops.Reader(data, 0, len(data), z)
        try:
            out = P.read_struct_props(r, sn, True)
        except Exception as ex:  # noqa: BLE001
            return ("instanced-erro", sn, str(ex), data.hex(" "))
        res = {"_inst": sn}
        for k, x in out.items():
            res[k] = deep(P, z, b, x, depth + 1)
        if r.o != len(data):
            res["_sobra"] = data[r.o:].hex(" ")
        return res
    if isinstance(v, tuple) and v and v[0] == "obj":
        return uprops.resolve(P, z, v[1])
    if isinstance(v, list):
        return [deep(P, z, b, x, depth + 1) for x in v]
    if isinstance(v, dict):
        return {k: deep(P, z, b, x, depth + 1) for k, x in v.items()}
    return v


def show(v, ind=0, key=None):
    pad = "  " * ind
    pre = f"{key} = " if key is not None else ""
    if isinstance(v, dict):
        name = v.get("_inst") or v.get("_struct") or ""
        print(f"{pad}{pre}{{{name}}}")
        for k, x in v.items():
            if k in ("_inst", "_struct"):
                continue
            show(x, ind + 1, k)
    elif isinstance(v, list) and v and any(isinstance(x, (dict, list)) for x in v):
        print(f"{pad}{pre}[{len(v)}]")
        for i, x in enumerate(v):
            show(x, ind + 1, f"[{i}]")
    else:
        print(f"{pad}{pre}{v!r}")


def main():
    b = open(sys.argv[1], "rb").read()
    only = sys.argv[2] if len(sys.argv) > 2 else None
    z = Zen(b)
    P = uprops.Props()
    for i, e in enumerate(z.exports):
        if only is not None and only not in (str(i), e["name"]):
            continue
        cls = uprops.class_of(P, z, e)
        print(f"[{i}] {e['name']} : {cls}")
        if not cls:
            continue
        start = z.header_size + e["serial_off"]
        r = uprops.Reader(b, start, start + e["serial_size"], z)
        try:
            vals = P.read_struct_props(r, cls, False)
        except (KeyError, ValueError, NotImplementedError, struct.error) as ex:
            print("   ERRO:", ex)
            continue
        for k, x in vals.items():
            show(deep(P, z, b, x), 1, k)


if __name__ == "__main__":
    main()
