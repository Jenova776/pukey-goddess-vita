"""Extrai o schema de reflexao (classes/structs nativas e suas UPROPERTY) das tabelas geradas pelo UHT no executavel
de shipping (UE 5.6, x64). Saida: JSON usado por tools/uprops.py para ler propriedades nao versionadas.

Uso: python tools/exe_reflect.py <exe> <saida.json>

Estruturas (verificadas byte a byte neste exe):
- FPropertyParamsBase: +0 NameUTF8, +8 RepNotify, +16 u64 PropertyFlags, +24 u8 GenFlags (tipo = &0x3F),
  +28 u32 ObjectFlags, +32 Setter, +40 Getter, +48 u16 ArrayDim, +50 u16 Offset (nao em Bool),
  +56 especifico (ClassFunc / ScriptStructFunc / EnumFunc ...).
- PropertyArray: ponteiros para os params em ordem de declaracao; "inner" de Array/Set/Optional vem 1 antes,
  de Map vem 2 antes (valor, chave), o UnderlyingType de Enum vem 1 antes.
- FClassParams: +0 ClassNoRegisterFunc, +8 ConfigName, +16 CppClassInfo, +24 DependencySingletonFuncArray (super 1o),
  +32 FunctionLinkArray, +40 PropertyArray, +48 Interfaces, +56 u32 bits (deps:4, funcs:11, props:11, ifaces:6),
  +60 u32 ClassFlags.
- Registro (compiled-in info): [func][ptr para nome UTF-16 "UFoo"/"AFoo"][ptr Info em .data]; func = StaticClass.
- FStructParams: +0 OuterFunc, +8 SuperFunc, +16 StructOpsFunc, +24 NameUTF8, +32 PropertyArray, +40 u16 NumProperties,
  +42 u16 SizeOf, +44 u8 AlignOf.
- Z_Construct_UClass_X / Z_Construct_UScriptStruct_X fazem lea do seu Params: e assim que se acha o super.
"""
import json
import struct
import sys

import numpy as np

from exe_pe import PE

GEN = ["Byte", "Int8", "Int16", "Int", "Int64", "UInt16", "UInt32", "UInt64", "UnsizedInt", "UnsizedUInt",
       "Float", "Double", "Bool", "SoftClass", "WeakObject", "LazyObject", "SoftObject", "Class", "Object",
       "Interface", "Name", "Str", "Array", "Map", "Set", "Struct", "Delegate", "InlineMulticastDelegate",
       "SparseMulticastDelegate", "Text", "Enum", "FieldPath", "LargeWorldCoordinatesReal", "Optional",
       "VerseValue", "Utf8Str", "AnsiStr"]


class Reflect:
    def __init__(self, path):
        self.pe = pe = PE(path)
        self.text = pe.section(".text")
        self.rdata = pe.section(".rdata")
        self.data = pe.section(".data")

    def qwords(self, sec):
        _, va, vsize, roff, rsize = sec
        n = min(vsize, rsize) // 8
        return va, np.frombuffer(self.pe.b, dtype="<u8", count=n, offset=roff)

    def u64(self, va):
        return self.pe.u64(va)

    def wstr(self, va, maxlen=256):
        o = self.pe.off(va)
        if o is None:
            return None
        raw = bytes(self.pe.b[o:o + maxlen * 2])
        e = 0
        while e + 1 < len(raw) and (raw[e] or raw[e + 1]):
            e += 2
        try:
            s = raw[:e].decode("utf-16-le")
        except UnicodeDecodeError:
            return None
        return s if s and s.isascii() and s.isprintable() else None

    def lea_targets(self, fva, span=160):
        """Alvos de lea reg,[rip+disp32] no inicio da funcao (segue um jmp rel32 inicial)."""
        b = self.pe.b
        o = self.pe.off(fva)
        if o is None:
            return []
        if b[o] == 0xE9:
            fva = fva + 5 + struct.unpack_from("<i", b, o + 1)[0]
            o = self.pe.off(fva)
            if o is None:
                return []
        out = []
        for i in range(span - 7):
            if b[o + i] in (0x48, 0x4C) and b[o + i + 1] == 0x8D and (b[o + i + 2] & 0xC7) == 0x05:
                out.append(fva + i + 7 + struct.unpack_from("<i", b, o + i + 3)[0])
        return out

    def is_param_array(self, arr, n):
        """Os n primeiros ponteiros apontam para FPropertyParams com nome ASCII?"""
        for k in range(min(n, 3)):
            p = self.u64(arr + 8 * k)
            if p is None or self.pe.off(p) is None:
                return False
            nm = self.u64(p)
            s = self.pe.cstr(nm, 200) if nm and self.pe.off(nm) is not None else None
            if not s or not s.replace("_", "").isalnum() and not s.isprintable():
                return False
        return True

    def run(self):
        t0, t1 = self.text[1], self.text[1] + self.text[2]
        r0, r1 = self.rdata[1], self.rdata[1] + self.rdata[2]
        d0, d1 = self.data[1], self.data[1] + self.data[2]
        secs = [self.qwords(self.rdata), self.qwords(self.data)]

        # registros: [func .text][nome .rdata][info .data]
        self.func_name = {}      # StaticClass -> nome sem prefixo
        for base, q in secs:
            in_t = (q >= t0) & (q < t1)
            in_r = (q >= r0) & (q < r1)
            in_d = (q >= d0) & (q < d1)
            cand = np.nonzero(in_r[1:-1] & in_t[:-2] & in_d[2:])[0] + 1
            for i in cand:
                name = self.wstr(int(q[i]))
                if not name or len(name) < 2:
                    continue
                if name[0] in "UA" and name[1].isupper():
                    self.func_name.setdefault(int(q[i - 1]), name[1:])
        print(f"registros de classe: {len(self.func_name)}", file=sys.stderr)

        funcs = np.array(sorted(self.func_name), dtype="<u8")
        self.class_params = {}   # va -> nome
        self.struct_params = {}
        for base, q in secs:
            in_t = (q >= t0) & (q < t1)
            in_r = (q >= r0) & (q < r1)
            in_d = (q >= d0) & (q < d1)
            ptr = in_r | in_d
            z = q == 0
            # FClassParams
            hit = np.nonzero(np.isin(q[:-8], funcs))[0]
            for i in hit:
                if not (z[i + 1] or in_r[i + 1]) or not ptr[i + 2] or not (in_d[i + 3] or z[i + 3]):
                    continue
                if not (z[i + 4] or ptr[i + 4]) or not (z[i + 5] or ptr[i + 5]) or not (z[i + 6] or ptr[i + 6]):
                    continue
                bits = int(q[i + 7]) & 0xFFFFFFFF
                ndeps, nprops = bits & 0xF, (bits >> 15) & 0x7FF
                if ndeps == 0 or (nprops > 0) != bool(q[i + 5]):
                    continue
                if nprops and not self.is_param_array(int(q[i + 5]), nprops):
                    continue
                self.class_params[base + int(i) * 8] = self.func_name[int(q[i])]
            # FStructParams: Outer .text, Super .text|0, Ops .text|0, Name, PropArray|0, u16 n, u16 size, u8 align
            sc = np.nonzero(in_t[:-6] & (in_t[1:-5] | z[1:-5]) & (in_t[2:-4] | z[2:-4]) & in_r[3:-3]
                            & (ptr[4:-2] | z[4:-2]))[0]
            for i in sc:
                w = int(q[i + 5])
                nprops, sizeof, align = w & 0xFFFF, (w >> 16) & 0xFFFF, (w >> 32) & 0xFF
                if align not in (1, 2, 4, 8, 16, 32, 64) or sizeof == 0 or nprops > 2000:
                    continue
                if (nprops > 0) != bool(q[i + 4]):
                    continue
                name = self.pe.cstr(int(q[i + 3]), 128)
                if not name or not name.replace("_", "").isalnum():
                    continue
                if nprops and not self.is_param_array(int(q[i + 4]), nprops):
                    continue
                self.struct_params[base + int(i) * 8] = name
        names = {}
        for va, n in self.class_params.items():
            names.setdefault(n, []).append(va)
        dup = {n: v for n, v in names.items() if len(v) > 1}
        print(f"FClassParams: {len(self.class_params)} ({len(dup)} nomes repetidos, ex.: {list(dup)[:5]})",
              file=sys.stderr)
        print(f"FStructParams: {len(self.struct_params)}", file=sys.stderr)

        self.zc_cache = {}
        out = {"classes": {}, "structs": {}}
        for va, name in self.class_params.items():
            c = self.read_class(va)
            old = out["classes"].get(name)
            # nome repetido = falso positivo em algum candidato: fica o que tem super e mais propriedades
            if old is None or (bool(c["super"]), len(c["props"])) > (bool(old["super"]), len(old["props"])):
                out["classes"][name] = c
        for va, name in self.struct_params.items():
            out["structs"][name] = self.read_struct(va)
        return out

    def construct_target(self, fva):
        if fva in self.zc_cache:
            return self.zc_cache[fva]
        r = None
        for t in self.lea_targets(fva):
            if t in self.class_params:
                r = ("class", self.class_params[t])
                break
            if t in self.struct_params:
                r = ("struct", self.struct_params[t])
                break
        self.zc_cache[fva] = r
        return r

    def read_props(self, arr, n):
        ptrs = [self.u64(arr + 8 * k) for k in range(n)]
        params = [self.read_param(p) for p in ptrs]
        # monta top-level consumindo os "inner" (que vem antes do pai)
        out = []
        k = n - 1
        stack = []
        while k >= 0:
            p = params[k]
            k -= 1
            need = {"Array": 1, "Set": 1, "Optional": 1, "Map": 2}.get(p["type"], 0)
            if p["type"] == "Enum" and k >= 0 and params[k]["name"] == "UnderlyingType":
                p["underlying"] = params[k]["type"]
                k -= 1
            if need:
                inner = params[k]
                k -= 1
                if inner["type"] == "Enum" and k >= 0 and params[k]["name"] == "UnderlyingType":
                    inner["underlying"] = params[k]["type"]
                    k -= 1
                if need == 2:
                    val = params[k]
                    k -= 1
                    if val["type"] == "Enum" and k >= 0 and params[k]["name"] == "UnderlyingType":
                        val["underlying"] = params[k]["type"]
                        k -= 1
                    p["key"] = self.slim(inner)
                    p["value"] = self.slim(val)
                else:
                    p["inner"] = self.slim(inner)
            stack.append(self.slim(p))
        stack.reverse()
        return stack

    def slim(self, p):
        return {k: v for k, v in p.items() if k not in ("va",)}

    def read_param(self, va):
        b = self.pe.b
        o = self.pe.off(va)
        name = self.pe.cstr(struct.unpack_from("<Q", b, o)[0], 256)
        flags = struct.unpack_from("<Q", b, o + 16)[0]
        gen = b[o + 24] & 0x3F
        t = GEN[gen] if gen < len(GEN) else f"Gen{gen}"
        dim = struct.unpack_from("<H", b, o + 48)[0]
        p = {"name": name, "type": t, "dim": dim, "flags": flags, "va": va}
        if t in ("Object", "WeakObject", "LazyObject", "SoftObject", "Interface", "Class", "SoftClass"):
            f = struct.unpack_from("<Q", b, o + 56)[0]
            p["class"] = self.func_name.get(f)
        elif t == "Struct":
            f = struct.unpack_from("<Q", b, o + 56)[0]
            tg = self.construct_target(f) if f else None
            p["struct"] = tg[1] if tg else None
        elif t == "Bool":
            p["native"] = bool(b[o + 24] & 0x40)
        return p

    def read_class(self, va):
        deps = self.u64(va + 24)
        bits = self.u64(va + 56) & 0xFFFFFFFF
        ndeps = bits & 0xF
        nprops = (bits >> 15) & 0x7FF
        sup = None
        for k in range(ndeps):
            f = self.u64(deps + 8 * k)
            if f in self.func_name:   # a dependencia e o StaticClass do super
                sup = self.func_name[f]
                break
            tg = self.construct_target(f) if f else None
            if tg and tg[0] == "class":
                sup = tg[1]
                break
        arr = self.u64(va + 40)
        props = self.read_props(arr, nprops) if nprops else []
        return {"super": sup, "flags": self.u64(va + 56) >> 32, "props": props}

    def read_struct(self, va):
        sf = self.u64(va + 8)
        tg = self.construct_target(sf) if sf else None
        w = self.u64(va + 40)
        nprops = w & 0xFFFF
        arr = self.u64(va + 32)
        props = self.read_props(arr, nprops) if nprops else []
        return {"super": tg[1] if tg else None, "size": (w >> 16) & 0xFFFF, "props": props}


def main():
    r = Reflect(sys.argv[1])
    out = r.run()
    sup_ok = sum(1 for c in out["classes"].values() if c["super"])
    st_ok = sum(1 for c in out["structs"].values() if c["super"])
    unres = sum(1 for c in list(out["classes"].values()) + list(out["structs"].values()) for p in c["props"]
                if p["type"] == "Struct" and not p.get("struct"))
    print(f"classes {len(out['classes'])} (com super: {sup_ok}), structs {len(out['structs'])} (com super: {st_ok}),"
          f" props Struct sem tipo: {unres}", file=sys.stderr)
    with open(sys.argv[2], "w", encoding="utf-8") as f:
        json.dump(out, f, indent=0)


if __name__ == "__main__":
    main()
