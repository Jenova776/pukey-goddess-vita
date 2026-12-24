"""Arvore de widgets de um WidgetBlueprint (WB_*): WidgetTree.RootWidget -> paineis (Slots[]) -> slot.Content.

Uso: python tools/widget_tree.py /Game/Bacchus/Art/UI/Title/WB_Title [--all]
     --all: mostra todas as propriedades de cada widget/slot (senao so as de layout)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bpschema import BPProps, load_package, read_export  # noqa: E402
from uprops import resolve  # noqa: E402

LAYOUT_KEYS = ("LayoutData", "bAutoSize", "ZOrder", "Padding", "HorizontalAlignment", "VerticalAlignment", "Size",
               "WidthOverride", "HeightOverride", "Brush", "Text", "Font", "ColorAndOpacity", "Justification",
               "Visibility", "RenderTransform", "RenderTransformPivot", "RenderOpacity", "ShadowOffset",
               "ShadowColorAndOpacity", "bOverride_WidthOverride", "bOverride_HeightOverride", "ComponentText",
               "In Width Override", "In Height Override")


def short(v, n=160):
    s = repr(v)
    return s if len(s) <= n else s[:n] + "..."


def main():
    path = sys.argv[1]
    show_all = "--all" in sys.argv
    z = load_package(path)
    props = BPProps()
    cache = {}

    def get(i):
        if i not in cache:
            try:
                cache[i] = read_export(props, z, i)[:2]
            except (KeyError, ValueError, NotImplementedError, struct.error, IndexError) as ex:
                cache[i] = ("?", {"_erro": str(ex)})
        return cache[i]

    def ref(v):
        if isinstance(v, tuple) and v and v[0] == "obj":
            return v[1]
        return 0

    def dump(i, depth, slot_i=None):
        cls, vals = get(i)
        name = z.exports[i]["name"]
        ind = "  " * depth
        print(f"{ind}[{i}] {name} : {cls.split('.')[-1] if isinstance(cls, str) else cls}")
        if slot_i is not None:
            scls, svals = get(slot_i)
            shown = {k: v for k, v in svals.items() if k not in ("Parent", "Content") and (show_all or k in LAYOUT_KEYS)}
            print(f"{ind}    slot {scls.split('.')[-1]}: {short(shown, 400)}")
        for k, v in vals.items():
            if k in ("Slots", "Slot", "WidgetTree"):
                continue
            if show_all or k in LAYOUT_KEYS:
                if isinstance(v, tuple) and v and v[0] == "obj":
                    v = resolve(props, z, v[1])
                print(f"{ind}    {k} = {short(v)}")
        for s in vals.get("Slots", []):
            si = ref(s)
            if si <= 0:
                continue
            _sc, sv = get(si - 1)
            ci = ref(sv.get("Content"))
            if ci > 0:
                dump(ci - 1, depth + 1, si - 1)
        # widgets de classe BP: sub-arvore vem do pacote da classe (nao seguida aqui)

    trees = [i for i, e in enumerate(z.exports) if e["name"] == "WidgetTree"]
    for t in trees:
        cls, vals = get(t)
        root = ref(vals.get("RootWidget"))
        print(f"WidgetTree [{t}] outer={z.exports[t].get('outer')} root={root - 1}")
        if root > 0:
            dump(root - 1, 1)


if __name__ == "__main__":
    main()
