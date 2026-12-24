"""Inspeciona um UStaticMesh cozido (UE 5.6) de um pacote zen: LODs, secoes, vertices, indices; exporta OBJ.
Uso: python tools/mesh_inspect.py <SM.uasset> [--obj saida.obj] [--lod N]

Layout (conferido byte a byte com SM_lightplane_A; fluxo do CUE4Parse):
 export StaticMesh: props nao versionadas | u32 bHasGuid(0) | strip(2) | bool32 bCooked | i32 BodySetup |
   i32 NavCollision | FGuid LightingGuid | TArray<i32> Sockets | RenderData:
 RenderData: TArray<LOD> (i32 n, LODs) | u8 NumInlinedLODs | Nanite ... (nao lido)
 LOD: strip(2) | TArray<Section> | FBoxSphereBounds (7 doubles, UE 5.6) | f32 MaxDeviation | bool32 bIsLODCookedOut |
   bool32 bInlined | u32 bHasRayTracingGeometry | [inline] Buffers | 12 B (tamanhos)
 Section: i32 Material, First, NumTris, MinV, MaxV, bool32 collision, shadow, forceOpaque, visibleRT, affectDF
 Buffers: strip(2) | Position: i32 stride, i32 n, bulk(i32 elsize, i32 count, dados f32x3) |
   VertexBuffer: strip(2), i32 NumTexCoords, i32 n, bool32 fullPrecUV, bool32 highPrecTangent,
     bulk tangentes (2 FPackedNormal: TangentX, TangentZ; ou 2x RGBA16N), bulk UVs (half2 ou float2 por canal) |
   Color: strip(2), i32 stride, i32 n, [bulk FColor se n>0] |
   Index: bool32 is32, bulk bytes, bool32 bShouldExpandTo32Bit | ReversedIB (se !class&4) | DepthOnlyIB |
   ReversedDepthOnlyIB (se !class&4) | [Wireframe se editor] | [RayTracing se !class&8] |
   FWeightedRandomSampler[nsections] + 1 (TArray<f32>, TArray<i32>, f32)
"""
import argparse
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from zen_inspect import Zen  # noqa: E402
from uprops import Props, Reader, resolve  # noqa: E402


class R:
    def __init__(self, b, o):
        self.b, self.o = b, o

    def take(self, fmt):
        v = struct.unpack_from(fmt, self.b, self.o)
        self.o += struct.calcsize(fmt)
        return v

    def i32(self): return self.take("<i")[0]
    def b32(self): return bool(self.i32())

    def strip(self):
        return self.take("<BB")

    def bulk(self):
        el, n = self.take("<ii")
        d = self.b[self.o:self.o + el * n]
        self.o += el * n
        return el, n, d

    def index_buffer(self):
        is32 = self.b32()
        el, n, d = self.bulk()
        expand = self.b32()
        idx = np.frombuffer(d, dtype="<u4" if is32 else "<u2")
        return idx, is32, expand


def read_lod(r):
    lod = {}
    gs, cs = r.strip()
    lod["strip"] = (gs, cs)
    ns = r.i32()
    secs = []
    for _ in range(ns):
        mat, first, ntri, minv, maxv = r.take("<5i")
        flags = r.take("<5i")
        secs.append(dict(mat=mat, first=first, ntri=ntri, minv=minv, maxv=maxv, flags=flags))
    lod["sections"] = secs
    lod["bounds"] = r.take("<7d")
    lod["max_dev"] = r.take("<f")[0]
    cooked_out = r.b32()
    inlined = r.b32()
    lod["cooked_out"], lod["inlined"] = cooked_out, inlined
    if gs & 2 or cooked_out:
        return lod
    r.i32()  # bHasRayTracingGeometry
    if not inlined:
        raise NotImplementedError("LOD em bulk data (streaming) ainda nao suportado")
    bgs, bcs = r.strip()
    # posicoes
    stride, nv = r.take("<ii")
    el, n, d = r.bulk()
    lod["pos"] = np.frombuffer(d, dtype="<f4").reshape(-1, 3)
    # vertex buffer
    r.strip()
    ntc, nv2 = r.take("<ii")
    full_uv, high_tan = r.b32(), r.b32()
    el, n, d = r.bulk()
    if high_tan:
        tan = np.frombuffer(d, dtype="<i2").reshape(-1, 2, 4).astype(np.float32) / 32767.0
    else:
        tan = np.frombuffer(d, dtype="<i1").reshape(-1, 2, 4).astype(np.float32) / 127.0
    lod["normal"] = tan[:, 1, :3]
    el, n, d = r.bulk()
    uv = np.frombuffer(d, dtype="<f4" if full_uv else "<f2").astype(np.float32)
    lod["uv"] = uv.reshape(-1, ntc, 2)[:nv2]
    lod["ntc"], lod["full_uv"], lod["high_tan"] = ntc, full_uv, high_tan
    # cores
    r.strip()
    cstride, cn = r.take("<ii")
    if cn > 0:
        el, n, d = r.bulk()
        lod["color"] = np.frombuffer(d, dtype="u1").reshape(-1, 4)
    lod["index"], lod["is32"], _ = r.index_buffer()
    if not bcs & 4:
        r.index_buffer()
    r.index_buffer()   # depth only
    if not bcs & 4:
        r.index_buffer()
    if not bgs & 1:
        r.index_buffer()  # wireframe
    if not bcs & 8:
        raise NotImplementedError("ray tracing geometry presente")
    for _ in range(len(secs) + 1):
        np_ = r.i32()
        r.o += 4 * np_
        na = r.i32()
        r.o += 4 * na
        r.o += 4
    lod["buf_sizes"] = r.take("<3I")
    return lod


def parse_mesh(b, z, ei, props):
    e = z.exports[ei]
    start = z.header_size + e["serial_off"]
    end = start + e["serial_size"]
    pr = Reader(b, start, end, z)
    vals = props.read_struct_props(pr, "StaticMesh", False)
    r = R(b, pr.o)
    has_guid = r.i32()
    if has_guid:
        r.o += 16
    r.strip()
    cooked = r.b32()
    body, nav = r.i32(), r.i32()
    r.o += 16  # LightingGuid
    nsock = r.i32()
    r.o += 4 * nsock
    nlod = r.i32()
    lods = []
    for _ in range(nlod):
        lods.append(read_lod(r))
    return vals, lods, r.o - start, e["serial_size"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("uasset")
    ap.add_argument("--obj")
    ap.add_argument("--lod", type=int, default=0)
    a = ap.parse_args()
    b = open(a.uasset, "rb").read()
    z = Zen(b)
    props = Props()
    ei = next(i for i, e in enumerate(z.exports) if props.so.short(e["cls"]) == "StaticMesh")
    vals, lods, used, size = parse_mesh(b, z, ei, props)
    for i, m in enumerate(vals.get("StaticMaterials", [])):
        print(f"material[{i}] {m.get('MaterialSlotName')}: {resolve(props, z, m['MaterialInterface'][1])}")
    for li, lod in enumerate(lods):
        if "pos" not in lod:
            print(f"LOD{li}: sem buffers (strip={lod['strip']}, cooked_out={lod['cooked_out']})")
            continue
        p = lod["pos"]
        print(f"LOD{li}: {len(p)} vertices, {len(lod['index']) // 3} tris ({'32' if lod['is32'] else '16'} bits), "
              f"{lod['ntc']} UVs {'f32' if lod['full_uv'] else 'f16'}, tangente {'16' if lod['high_tan'] else '8'} bits, "
              f"cores {'sim' if 'color' in lod else 'nao'}, strip {lod['strip']}")
        print(f"   bbox {p.min(0).round(2)} .. {p.max(0).round(2)}  bounds origem {np.round(lod['bounds'][:3], 2)} "
              f"ext {np.round(lod['bounds'][3:6], 2)}  |n| medio {np.linalg.norm(lod['normal'], axis=1).mean():.3f}")
        for s in lod["sections"]:
            print(f"   secao mat {s['mat']}: first {s['first']} tris {s['ntri']} v {s['minv']}..{s['maxv']}")
        assert lod["index"].max() < len(p)
    print(f"lido ate {used}/{size} do export (resto: inline LOD count, Nanite, distance field, bounds...)")
    if a.obj:
        lod = lods[a.lod]
        with open(a.obj, "w") as f:
            for v in lod["pos"]:
                f.write(f"v {v[0]:.4f} {v[2]:.4f} {v[1]:.4f}\n")
            for t in lod["uv"][:, 0]:
                f.write(f"vt {t[0]:.5f} {1 - t[1]:.5f}\n")
            idx = lod["index"].reshape(-1, 3) + 1
            for t in idx:
                f.write(f"f {t[0]}/{t[0]} {t[2]}/{t[2]} {t[1]}/{t[1]}\n")
        print("obj:", a.obj)


if __name__ == "__main__":
    main()
