"""Schema de propriedades de uma classe Blueprint cozida (UE 5.6, zen): le as ChildProperties (FProperty) do export
*_C (BlueprintGeneratedClass / WidgetBlueprintGeneratedClass) e confere que a leitura chega no fim do UStruct.

Layout (validado byte a byte):
  props nao versionadas da UClass (schema do exe)
  u32 bHasGuid (+ FGuid 16 B se 1)
  i32 SuperStruct (FPackageIndex)
  TArray<i32> Children (funcoes)
  i32 n; n x FField:
     FName tipo (u32 idx, u32 num), FName nome, i32 ArrayDim, i32 ElementSize, u64 PropertyFlags, u16 RepIndex,
     FName RepNotifyFunc, u8 BlueprintReplicationCondition, + dados do tipo (ver read_field)
  i32 BytecodeBufferSize, i32 SerializedScriptSize, script[SerializedScriptSize]
  ... (UClass::Serialize)

Uso: python tools/bpclass_inspect.py <pacote.uasset> [--verbose]
"""
import struct
import sys

sys.path.insert(0, __file__.rsplit("\\", 1)[0].rsplit("/", 1)[0])
from uprops import Props, Reader, Zen, class_of  # noqa: E402


class R:
    def __init__(self, b, o, end, names):
        self.b, self.o, self.end, self.names = b, o, end, names

    def take(self, fmt):
        n = struct.calcsize(fmt)
        if self.o + n > self.end:
            raise ValueError(f"passou do fim ({self.o + n} > {self.end})")
        v = struct.unpack_from(fmt, self.b, self.o)
        self.o += n
        return v

    def i32(self):
        return self.take("<i")[0]

    def fname(self):
        i, n = self.take("<II")
        s = self.names[i] if i < len(self.names) else f"?{i}"
        return s if n == 0 else f"{s}_{n - 1}"


SIMPLE = {"IntProperty", "Int8Property", "Int16Property", "Int64Property", "UInt16Property", "UInt32Property",
          "UInt64Property", "FloatProperty", "DoubleProperty", "StrProperty", "NameProperty", "TextProperty",
          "Utf8StrProperty", "AnsiStrProperty"}
ONE_INDEX = {"ObjectProperty", "WeakObjectProperty", "LazyObjectProperty", "SoftObjectProperty", "StructProperty",
             "ByteProperty", "DelegateProperty", "MulticastDelegateProperty", "MulticastInlineDelegateProperty",
             "MulticastSparseDelegateProperty", "InterfaceProperty", "ObjectPtrProperty"}
TWO_INDEX = {"ClassProperty", "SoftClassProperty", "ClassPtrProperty"}


def read_field(r):
    t = r.fname()
    f = {"type": t, "name": r.fname()}
    f["dim"], f["elem"] = r.take("<ii")
    f["flags"] = r.take("<Q")[0]
    r.take("<H")
    r.fname()
    r.take("<B")
    if t in SIMPLE:
        pass
    elif t in ONE_INDEX:
        f["ref"] = r.i32()
    elif t in TWO_INDEX:
        f["ref"] = r.i32()
        f["meta"] = r.i32()
    elif t == "BoolProperty":
        f["bool"] = r.take("<6B")
    elif t == "EnumProperty":
        f["ref"] = r.i32()
        f["underlying"] = read_field(r)
    elif t in ("ArrayProperty", "SetProperty", "OptionalProperty"):
        f["inner"] = read_field(r)
    elif t == "MapProperty":
        f["key"] = read_field(r)
        f["value"] = read_field(r)
    elif t == "FieldPathProperty":
        f["ref"] = r.fname()
    else:
        raise NotImplementedError(f"tipo de FProperty desconhecido: {t}")
    return f


def describe(f):
    t = f["type"].replace("Property", "")
    if "inner" in f:
        return f"{t}<{describe(f['inner'])}>"
    if "key" in f:
        return f"{t}<{describe(f['key'])},{describe(f['value'])}>"
    if "ref" in f:
        return f"{t}({f['ref']})"
    return t


def bp_class_schema(b, z, ei):
    """-> (super, children, [fields], offset depois do script, fim do export)"""
    e = z.exports[ei]
    start = z.header_size + e["serial_off"]
    end = start + e["serial_size"]
    props = Props()
    cls = class_of(props, z, e)
    rr = Reader(b, start, end, z)
    props.read_struct_props(rr, cls, False)
    r = R(b, rr.o, end, z.names)
    if r.i32():          # UObject: bool32 bHasGuid (+ FGuid)
        r.take("<4I")
    sup = r.i32()
    children = [r.i32() for _ in range(r.i32())]
    fields = [read_field(r) for _ in range(r.i32())]
    _bc, script = r.take("<ii")
    r.o += script
    return sup, children, fields, r.o, end


def main():
    b = open(sys.argv[1], "rb").read()
    z = Zen(b)
    for i, e in enumerate(z.exports):
        if not e["name"].endswith("_C") or e["name"].startswith("Default__"):
            continue
        sup, children, fields, o, end = bp_class_schema(b, z, i)
        print(f"[{i}] {e['name']}: super={sup} funcoes={len(children)} propriedades={len(fields)} "
              f"(script termina em {o - z.header_size - e['serial_off']}/{e['serial_size']})")
        for f in fields:
            print(f"   {f['name']:40s} {describe(f)}  dim={f['dim']} elem={f['elem']} flags={f['flags']:#x}")
        if "--verbose" in sys.argv:
            rest = b[o:end]
            print("   resto:", rest[:96].hex(" "))


if __name__ == "__main__":
    main()
