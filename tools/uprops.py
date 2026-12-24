"""Le propriedades nao versionadas (unversioned) de exports de pacotes zen, usando o schema extraido do exe
(tools/exe_reflect.py -> assets_test/schema.json) e a tabela ScriptObjects do global.utoc
(ios_test <global.utoc> dumptype 5 assets_test/script_objects.bin).

Uso: python tools/uprops.py <pacote.uasset|.umap> [--export N|nome] [--all]

Formato (UnversionedPropertySerialization.cpp):
- header: u16 fragmentos: SkipNum = v & 0x7F, HasZeroes = v & 0x80, IsLast = v & 0x100, ValueNum = v >> 9.
  Se algum fragmento tem zeros: mascara de bits (<=8: u8, <=16: u16, senao u32[ceil(n/32)]) sobre os valores desses
  fragmentos; bit 1 = valor zero (nao serializado).
- indice do schema: propriedades da classe primeiro, depois as do super (recursivo), cada uma com ArrayDim posicoes.
"""
import argparse
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
from zen_inspect import Zen  # noqa: E402

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCHEMA = os.environ.get("PK_SCHEMA_JSON") or os.path.join(HERE, "assets_test", "schema.json")
SCRIPT_OBJECTS = os.environ.get("PK_SCRIPT_OBJECTS") or os.path.join(HERE, "assets_test", "script_objects.bin")

# structs serializadas em binario (Serialize nativo / imutaveis); valores em double nas LWC (UE5)
BINARY_STRUCTS = {
    "Vector": "<3d", "Vector3d": "<3d", "Vector3f": "<3f", "Rotator": "<3d", "Rotator3d": "<3d", "Quat": "<4d", "Vector2D": "<2d",
    "Vector4": "<4d", "Vector4f": "<4f", "IntPoint": "<2i", "IntVector": "<3i", "Color": "<4B",
    "LinearColor": "<4f", "Guid": "<4I", "Plane": "<4d", "Box": "<6dB", "Box2D": "<4dB", "FrameNumber": "<i",
    "DateTime": "<q", "Timespan": "<q", "Vector_NetQuantize": "<3d", "Vector_NetQuantizeNormal": "<3d",
    "Vector_NetQuantize10": "<3d", "Vector_NetQuantize100": "<3d", "Sphere": "<4d", "Matrix": "<16d",
    "TwoVectors": "<6d", "IntVector2": "<2i", "Vector2f": "<2f", "Rotator3f": "<3f", "Quat4f": "<4f",
    "DeprecateSlateVector2D": "<2f",   # FVector2f com Serialize nativo (UMG: ImageSize etc.)
    "RichCurveKey": "<BBBffffff",      # Serialize nativo: interp, tangente, peso, tempo, valor, tangentes/pesos
    "MovieSceneFrameRange": "<BiBi",   # TRange<FFrameNumber>: (u8 tipo do limite, i32) x2; tipo 0 exclusivo, 1 inclusivo, 2 aberto
}


class ScriptObjects:
    def __init__(self, path=SCRIPT_OBJECTS):
        b = open(path, "rb").read()
        n, nbytes = struct.unpack_from("<II", b, 0)
        o = 8 + 8 + 8 * n
        lens = [(-(v & 0x7FFF) if v & 0x8000 else v) for v in struct.unpack_from(f">{n}H", b, o)]  # bit 15 = UTF-16
        o += 2 * n
        names = []
        for ln in lens:
            if ln < 0:
                names.append(b[o:o - 2 * ln].decode("utf-16-le"))
                o += -2 * ln
            else:
                names.append(b[o:o + ln].decode("latin1"))
                o += ln
        cnt = struct.unpack_from("<I", b, o)[0]
        o += 4
        ent = {}
        for i in range(cnt):
            ni, nn, gidx, outer, cdo = struct.unpack_from("<IIQQQ", b, o + 32 * i)
            nm = names[ni & 0x3FFFFFFF] + (f"_{nn - 1}" if nn else "")  # FMappedName: 2 bits de tipo no topo
            ent[gidx] = (nm, outer)
        self.ent = ent

    def path(self, idx):
        parts = []
        while idx in self.ent:
            nm, outer = self.ent[idx]
            parts.append(nm)
            idx = outer
        if not parts:
            return None
        parts.reverse()
        return parts[0] + ("." + ".".join(parts[1:]) if len(parts) > 1 else "")

    def short(self, idx):
        e = self.ent.get(idx)
        return e[0] if e else None


class Reader:
    def __init__(self, b, pos, end, pkg):
        self.b, self.o, self.end, self.pkg = b, pos, end, pkg

    def take(self, fmt):
        v = struct.unpack_from(fmt, self.b, self.o)
        self.o += struct.calcsize(fmt)
        if self.o > self.end:
            raise ValueError(f"passou do fim ({self.o} > {self.end})")
        return v

    def u8(self): return self.take("<B")[0]
    def u16(self): return self.take("<H")[0]
    def i32(self): return self.take("<i")[0]
    def u32(self): return self.take("<I")[0]

    def fname(self):
        i, n = self.take("<II")
        s = self.pkg.names[i] if i < len(self.pkg.names) else f"?name{i}"
        return s + (f"_{n - 1}" if n else "")

    def fstring(self):
        n = self.i32()
        if n == 0:
            return ""
        if n < 0:
            s = self.b[self.o:self.o - 2 * n].decode("utf-16-le", "replace")
            self.o += -2 * n
        else:
            s = self.b[self.o:self.o + n].decode("latin1")
            self.o += n
        return s.rstrip("\0")


class Props:
    def __init__(self, schema=SCHEMA):
        s = json.load(open(schema, encoding="utf-8"))
        self.classes, self.structs = s["classes"], s["structs"]
        self.so = ScriptObjects()
        self._flat = {}

    def flat(self, name, is_struct=False):
        """Lista de (prop, elemento) por indice do schema: as da propria classe primeiro, depois as do super
        (ordem do PropertyLink; verificado: StaticMeshActor idx 0 = StaticMeshComponent, 61 = RootComponent)."""
        key = (name, is_struct)
        if key in self._flat:
            return self._flat[key]
        table = self.structs if is_struct else self.classes
        d = table.get(name)
        if d is None:
            raise KeyError(f"{'struct' if is_struct else 'classe'} sem schema: {name}")
        out = []
        for p in d["props"]:
            for k in range(max(1, p["dim"])):
                out.append((p, k))
        if d.get("super"):
            out += self.flat(d["super"], is_struct)
        self._flat[key] = out
        return out

    def read_struct_props(self, r, name, is_struct):
        flat = self.flat(name, is_struct)
        frags = []
        zero_num = 0
        while True:
            v = r.u16()
            f = (v & 0x7F, bool(v & 0x80), v >> 9, bool(v & 0x100))
            frags.append(f)
            if f[1]:
                zero_num += f[2]
            if f[3]:
                break
        mask = 0
        if zero_num:
            if zero_num <= 8:
                mask = r.u8()
            elif zero_num <= 16:
                mask = r.u16()
            else:
                for k in range((zero_num + 31) // 32):
                    mask |= r.u32() << (32 * k)
        out = {}
        idx = 0
        zbit = 0
        for skip, has_z, num, last in frags:
            idx += skip
            for _ in range(num):
                if idx >= len(flat):
                    raise ValueError(f"indice {idx} fora do schema de {name} ({len(flat)})")
                p, el = flat[idx]
                key = p["name"] + (f"[{el}]" if p["dim"] > 1 else "")
                zero = False
                if has_z:
                    zero = bool(mask >> zbit & 1)
                    zbit += 1
                out[key] = 0 if zero else self.value(r, p)
                idx += 1
        return out

    def value(self, r, p):
        t = p["type"]
        if t in ("Byte",):
            return r.u8()
        if t == "Int8":
            return r.take("<b")[0]
        if t == "Int16":
            return r.take("<h")[0]
        if t == "Int":
            return r.i32()
        if t == "Int64":
            return r.take("<q")[0]
        if t == "UInt16":
            return r.u16()
        if t == "UInt32":
            return r.u32()
        if t == "UInt64":
            return r.take("<Q")[0]
        if t == "Float":
            return r.take("<f")[0]
        if t in ("Double", "LargeWorldCoordinatesReal"):
            return r.take("<d")[0]
        if t == "Bool":
            return bool(r.u8())
        if t == "Enum":
            u = p.get("underlying", "Byte")
            return self.value(r, {"type": u})
        if t == "Name":
            return r.fname()
        if t in ("Str", "Utf8Str", "AnsiStr"):
            return r.fstring()
        if t in ("Object", "Class", "WeakObject", "LazyObject", "Interface"):
            return ("obj", r.i32())
        if t in ("SoftObject", "SoftClass"):
            return ("soft", r.fname(), r.fname(), r.fstring())
        if t == "Text":
            return self.text(r)
        if t == "Array":
            n = r.i32()
            inner = p["inner"]
            if inner["type"] == "Enum":   # dentro de TArray o enum vai como FName ('EBoolColumnCellValue::MatchAny')
                return [r.fname() for _ in range(n)]
            return [self.value(r, inner) for _ in range(n)]
        if t == "Set":
            inner = p["inner"]
            fn = r.fname if inner["type"] == "Enum" else lambda: self.value(r, inner)
            rem = r.i32()
            for _ in range(rem):
                fn()
            n = r.i32()
            return [fn() for _ in range(n)]
        if t == "Map":
            kp, vp = p["key"], p["value"]
            kfn = r.fname if kp["type"] == "Enum" else lambda: self.value(r, kp)
            vfn = r.fname if vp["type"] == "Enum" else lambda: self.value(r, vp)
            rem = r.i32()
            for _ in range(rem):
                kfn()
            n = r.i32()
            return [(kfn(), vfn()) for _ in range(n)]
        if t == "Struct":
            sn = p["struct"]
            if sn in ("SoftObjectPath", "SoftClassPath"):   # FTopLevelAssetPath (2 FName) + FString subpath
                return ("soft", r.fname(), r.fname(), r.fstring())
            if sn in ("PerPlatformInt", "PerPlatformFloat", "PerPlatformBool", "PerPlatformFrameRate"):
                cooked = r.u32()   # bool cooked (u32) + Default; nao cozido teria o mapa por plataforma
                v = r.take({"PerPlatformInt": "<i", "PerPlatformFloat": "<f", "PerPlatformBool": "<I",
                            "PerPlatformFrameRate": "<2i"}[sn])
                if not cooked:
                    raise NotImplementedError(f"{sn} nao cozido")
                return v[0] if len(v) == 1 else v
            if sn in ("PerQualityLevelInt", "PerQualityLevelFloat"):
                r.u32()
                d = r.take("<i" if sn.endswith("Int") else "<f")[0]
                m = [r.take("<i" + ("i" if sn.endswith("Int") else "f")) for _ in range(r.i32())]
                return ("perquality", d, m)
            if sn == "InstancedStruct":   # i32 FPackageIndex do struct + i32 tamanho + dados (nao decodificados)
                idx = r.i32(); n = r.i32()
                return ("instanced", idx, r.take(f"{n}s")[0] if n else b"")
            if sn == "FontData":   # Serialize nativo (cozido): bool32 cooked, i32 FontFaceAsset, [FString, u8, u8], i32 SubFace
                cooked = r.u32()
                if not cooked:
                    raise NotImplementedError("FontData nao cozido")
                asset = r.i32()
                fn = None
                if asset == 0:
                    fn = r.fstring(); r.take("<2B")
                return ("font", asset, fn, r.i32())
            if sn in ("MovieSceneFloatChannel", "MovieSceneDoubleChannel"):
                # Serialize nativo (curva do Sequencer): u8 PreInfinityExtrap, u8 PostInfinityExtrap,
                # i32 tamanho(4) + TArray<FFrameNumber>, i32 tamanho(28/32) + TArray<valor>, valor padrao,
                # bool32 bHasDefaultValue, FFrameRate TickResolution (2 i32), bool32 bShowCurve
                pre, post = r.take("<2B")
                r.i32(); times = list(r.take(f"<{r.i32()}i")) if True else []
                es = r.i32(); n = r.i32()
                dbl = sn == "MovieSceneDoubleChannel"
                keys = []
                for _ in range(n):
                    raw = r.take(f"<{es}s")[0]
                    val = struct.unpack_from("<d" if dbl else "<f", raw)[0]
                    vo = 8 if dbl else 4
                    at, lt, aw, lw = struct.unpack_from("<4f", raw, vo)
                    twm, interp, tmode = raw[vo + 16], raw[vo + 20], raw[vo + 21]
                    keys.append((val, interp, tmode, at, lt, aw, lw, twm))
                dv = r.take("<d" if dbl else "<f")[0]
                hasdv = r.u32()
                tick = r.take("<2i")
                show = r.u32()
                return {"_channel": sn, "extrap": (pre, post), "times": times, "keys": keys,
                        "default": dv if hasdv else None, "tick": tick, "show": show}
            if sn == "GameplayTagContainer":   # Serialize nativo: TArray<FName>
                return ("tags", [r.fname() for _ in range(r.i32())])
            if sn in BINARY_STRUCTS:
                v = r.take(BINARY_STRUCTS[sn])
                return v if len(v) > 1 else v[0]
            return {"_struct": sn, **self.read_struct_props(r, sn, True)}
        if t == "Delegate":
            return ("delegate", r.i32(), r.fname())
        if t in ("InlineMulticastDelegate", "SparseMulticastDelegate"):
            n = r.i32()
            return [("delegate", r.i32(), r.fname()) for _ in range(n)]
        if t == "FieldPath":
            n = r.i32()
            path = [r.fname() for _ in range(n)]
            return ("field", path, r.i32())
        raise NotImplementedError(f"tipo {t} ({p.get('name')})")

    def text(self, r):
        flags = r.u32()
        hist = r.take("<b")[0]
        if hist == -1:   # None
            has = r.u32()
            return ("text", r.fstring() if has else "")
        if hist == 0:    # Base: namespace, key, source
            return ("text", r.fstring(), r.fstring(), r.fstring())
        if hist == 11:   # StringTableEntry
            return ("text_table", r.fname(), r.fstring())
        raise NotImplementedError(f"FText historico {hist} (flags {flags:#x})")


def name_batch(b, o, with_numbers=False):
    """Name batch (mesmo formato do name map): u32 n, u32 bytes, u64 hashver, u64[n], i16 BE len[n], strings.
    with_numbers: depois vem u32 numero[n] (ImportedPackageNames): numero k>0 -> sufixo _{k-1}."""
    n = struct.unpack_from("<I", b, o)[0]
    o += 16 + 8 * n
    lens = [(-(v & 0x7FFF) if v & 0x8000 else v) for v in struct.unpack_from(f">{n}H", b, o)]  # bit 15 = UTF-16
    o += 2 * n
    out = []
    for ln in lens:
        if ln < 0:
            out.append(b[o:o - 2 * ln].decode("utf-16-le"))
            o += -2 * ln
        else:
            out.append(b[o:o + ln].decode("latin1"))
            o += ln
    if with_numbers:
        nums = struct.unpack_from(f"<{n}I", b, o)
        out = [s + (f"_{k - 1}" if k else "") for s, k in zip(out, nums)]
    return out


def imported_packages(z):
    if not hasattr(z, "_imp_pkgs"):
        z._imp_pkgs = name_batch(z.b, z.off_imp_names, True) if z.off_imp_names < z.header_size else []
    return z._imp_pkgs


def resolve(props, z, idx):
    """FPackageIndex (i32) -> descricao: export local ou caminho do import."""
    if idx == 0:
        return None
    if idx > 0:
        return ("export", idx - 1, z.exports[idx - 1]["name"])
    v = z.imports[-idx - 1]
    t = v >> 62
    if t == 1:
        return ("script", props.so.path(v))
    if t == 2:
        pk = (v >> 32) & 0x3FFFFFFF
        pk_names = imported_packages(z)
        return ("package", pk_names[pk] if pk < len(pk_names) else f"?pkg{pk}", v & 0xFFFFFFFF)
    return ("null",)


def class_of(props, z, e):
    c = e["cls"]
    if c >> 62 == 1:
        return props.so.short(c)
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pkg")
    ap.add_argument("--export")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--full", action="store_true")
    a = ap.parse_args()
    b = open(a.pkg, "rb").read()
    z = Zen(b)
    props = Props()
    for i, e in enumerate(z.exports):
        if a.export is not None and a.export not in (str(i), e["name"]):
            continue
        cls = class_of(props, z, e)
        start = z.header_size + e["serial_off"]
        end = start + e["serial_size"]
        print(f"[{i}] {e['name']} : {cls or hex(e['cls'])}  ({e['serial_size']} B)")
        if not cls:
            print("   (classe nao nativa: schema do blueprint ainda nao suportado)")
            continue
        r = Reader(b, start, end, z)
        try:
            vals = props.read_struct_props(r, cls, False)
        except (KeyError, ValueError, NotImplementedError, struct.error) as ex:
            print(f"   ERRO: {ex}")
            continue
        for k, v in vals.items():
            if isinstance(v, tuple) and v and v[0] == "obj":
                v = resolve(props, z, v[1])
            elif isinstance(v, list) and v and isinstance(v[0], tuple) and v[0][0] == "obj":
                v = [resolve(props, z, x[1]) for x in v]
            s = repr(v)
            print(f"   {k} = {s if '--full' in sys.argv else s[:160]}")
        print(f"   -- props ate {r.o - start}/{e['serial_size']}, sobra: {b[r.o:min(end, r.o + 24)].hex(' ')}")
        if not a.all and a.export is None and i > 40:
            print("... (use --all)")
            break


if __name__ == "__main__":
    main()
