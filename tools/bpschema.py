"""Schema de classes Blueprint (BP/WidgetBlueprint) para ler propriedades de instancias cujo tipo e uma classe BP.

A classe de um export pode ser um import de pacote (FPackageObjectIndex tipo 2): pacote importado + indice em
ImportedPublicExportHashes -> export com esse hash publico no pacote da classe (o *_C). As ChildProperties desse
export (tools/bpclass_inspect.py) viram uma entrada "BP:<pacote>.<classe>" no schema; o super pode ser nativo
(ScriptObjects) ou outra classe BP (recursivo). Ordem do indice nao versionado: propriedades da propria classe
primeiro, depois as do super (igual as classes nativas).

Pacotes de outras classes sao extraidos do utoc sob demanda com build_pc/ios_test.exe para assets_test/pkgcache/.

Uso: python tools/bpschema.py <pacote.uasset> [--export N] [--quiet]
"""
import os
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bpclass_inspect import bp_class_schema  # noqa: E402
from uprops import Props, Reader, Zen, imported_packages, resolve  # noqa: E402
import pk_paths  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.environ.get("PK_PKGCACHE") or os.path.join(
    ROOT, "assets_test" if os.path.isdir(os.path.join(ROOT, "assets_test")) else "w", "pkgcache")
UTOC = (pk_paths.find_paks() or "") + "/PUKEY_GODDESS_SHOT_TRICK-Windows.utoc"
IOS_TEST = os.path.join(ROOT, "build_pc", "ios_test.exe")

TYPE_MAP = {
    "ObjectProperty": "Object", "ObjectPtrProperty": "Object", "ClassProperty": "Object", "ClassPtrProperty": "Object",
    "WeakObjectProperty": "WeakObject", "LazyObjectProperty": "LazyObject", "InterfaceProperty": "Interface",
    "SoftObjectProperty": "SoftObject", "SoftClassProperty": "SoftClass",
    "MulticastInlineDelegateProperty": "InlineMulticastDelegate",
    "MulticastSparseDelegateProperty": "SparseMulticastDelegate",
    "MulticastDelegateProperty": "InlineMulticastDelegate", "DelegateProperty": "Delegate",
}


def game_to_ios(path):
    if path.startswith("/Game/"):
        return "PUKEY_GODDESS_SHOT_TRICK/Content/" + path[6:] + ".uasset"
    if path.startswith("/Engine/"):
        return "Engine/Content/" + path[8:] + ".uasset"
    p = path.lstrip("/")
    plug, _, rest = p.partition("/")
    return f"PUKEY_GODDESS_SHOT_TRICK/Plugins/{plug}/Content/{rest}.uasset"


def load_package(path):
    """/Game/... -> Zen (extrai do utoc para o cache se preciso)."""
    rel = game_to_ios(path)
    local = os.path.join(CACHE, rel.replace("/", os.sep))
    for cand in (rel, rel[:-7] + ".umap"):   # mapas (.umap) tambem tem bytecode (level script)
        local = os.path.join(CACHE, cand.replace("/", os.sep))
        if not os.path.exists(local):
            os.makedirs(os.path.dirname(local), exist_ok=True)
            subprocess.run([IOS_TEST, UTOC, "dump", cand, local], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if os.path.exists(local):
            break
    if not os.path.exists(local):
        raise KeyError(f"pacote nao encontrado no utoc: {path} ({rel})")
    return Zen(open(local, "rb").read())


def imported_hashes(z):
    if not hasattr(z, "_imp_hashes"):
        n = (z.off_imports - z.off_hashes) // 8
        z._imp_hashes = list(struct.unpack_from(f"<{n}Q", z.b, z.off_hashes)) if n > 0 else []
    return z._imp_hashes


class BPProps(Props):
    """Props que tambem entende classes BP (registra o schema sob demanda)."""

    def __init__(self):
        super().__init__()
        self._bp = {}   # (pacote, hash) -> nome no schema

    def _struct_name(self, z, idx):
        d = resolve(self, z, idx)
        if d and d[0] == "script":
            return d[1].rsplit(".", 1)[-1].rsplit("/", 1)[-1]
        raise NotImplementedError(f"struct nao nativo (UserDefinedStruct?) em propriedade BP: {d}")

    def _conv(self, z, f):
        t = f["type"]
        if t in TYPE_MAP:
            return {"name": f["name"], "type": TYPE_MAP[t], "dim": f["dim"]}
        if t == "StructProperty":
            return {"name": f["name"], "type": "Struct", "dim": f["dim"], "struct": self._struct_name(z, f["ref"])}
        if t == "EnumProperty":
            u = self._conv(z, f["underlying"])["type"]
            return {"name": f["name"], "type": "Enum", "dim": f["dim"], "underlying": u}
        if t in ("ArrayProperty", "SetProperty", "OptionalProperty"):
            return {"name": f["name"], "type": t[:-8], "dim": f["dim"], "inner": self._conv(z, f["inner"])}
        if t == "MapProperty":
            return {"name": f["name"], "type": "Map", "dim": f["dim"], "key": self._conv(z, f["key"]),
                    "value": self._conv(z, f["value"])}
        return {"name": f["name"], "type": t[:-8], "dim": f["dim"]}

    def bp_class(self, pkg_path, h):
        """(pacote da classe, hash publico) -> nome registrado no schema."""
        key = (pkg_path, h)
        if key in self._bp:
            return self._bp[key]
        z = load_package(pkg_path)
        ei = next((i for i, e in enumerate(z.exports) if e["hash"] == h), None)
        if ei is None:
            raise KeyError(f"export com hash {h:#x} nao existe em {pkg_path}")
        name = f"BP:{pkg_path}.{z.exports[ei]['name']}"
        sup, _children, fields, _o, _end = bp_class_schema(z.b, z, ei)
        props = [self._conv(z, f) for f in fields]
        self.classes[name] = {"super": self._class_name(z, sup), "props": props}
        self._bp[key] = name
        return name

    def _class_name(self, z, idx):
        """FPackageIndex de uma classe (super) -> nome no schema (nativo ou BP)."""
        if idx == 0:
            return None
        if idx > 0:
            raise NotImplementedError("super local ao pacote")
        v = z.imports[-idx - 1]
        t = v >> 62
        if t == 1:
            return self.so.short(v)
        if t == 2:
            pk = imported_packages(z)[(v >> 32) & 0x3FFFFFFF]
            return self.bp_class(pk, imported_hashes(z)[v & 0xFFFFFFFF])
        return None

    def class_of_export(self, z, e):
        c = e["cls"]
        t = c >> 62
        if t == 1:
            return self.so.short(c)
        if t == 2:
            pk = imported_packages(z)[(c >> 32) & 0x3FFFFFFF]
            return self.bp_class(pk, imported_hashes(z)[c & 0xFFFFFFFF])
        if t == 0:   # classe definida no proprio pacote (export *_C): instancia (ex. CDO)
            ci = c & 0xFFFFFFFF
            ex = z.exports[ci] if ci < len(z.exports) else None
            if ex is None:
                return None
            name = f"BP:{z.name}.{ex['name']}"
            if name not in self.classes:
                sup, _ch, fields, _o, _end = bp_class_schema(z.b, z, ci)
                self.classes[name] = {"super": self._class_name(z, sup), "props": [self._conv(z, f) for f in fields]}
            return name
        return None


def read_export(props, z, i):
    e = z.exports[i]
    cls = props.class_of_export(z, e)
    start = z.header_size + e["serial_off"]
    end = start + e["serial_size"]
    r = Reader(z.b, start, end, z)
    vals = props.read_struct_props(r, cls, False)
    return cls, vals, r.o - start, e["serial_size"]


def main():
    z = Zen(open(sys.argv[1], "rb").read())
    only = int(sys.argv[sys.argv.index("--export") + 1]) if "--export" in sys.argv else None
    quiet = "--quiet" in sys.argv
    width = 100000 if "--full" in sys.argv else 200
    props = BPProps()
    ok = bad = 0
    for i, e in enumerate(z.exports):
        if only is not None and i != only:
            continue
        if not (e["cls"] >> 62 == 2 or e["name"].startswith("Default__")) and only is None:
            continue
        try:
            cls, vals, used, size = read_export(props, z, i)
        except (KeyError, ValueError, NotImplementedError, struct.error, IndexError) as ex:
            bad += 1
            print(f"[{i}] {e['name']}: ERRO {ex}")
            continue
        ok += 1
        if quiet:
            continue
        print(f"[{i}] {e['name']} : {cls}  (props ate {used}/{size})")
        for k, v in vals.items():
            if isinstance(v, tuple) and v and v[0] == "obj":
                v = resolve(props, z, v[1])
            s = repr(v)
            print(f"   {k} = {s[:width]}")
    print(f"-- {ok} ok, {bad} com erro")


if __name__ == "__main__":
    main()
