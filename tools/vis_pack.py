"""Precomputed scene visibility (vis.bin), so that nobody has to wait ~45 min for tools/vis_bake.sh.

tools/vis_cells.xz holds only the result of that computation: for each cell where the camera can be, which groups of triangles can be seen.
The triangle indices that vis.bin also carries come from the game's meshes, so they are NOT in it: they are put back from the light.bin made
from each person's own copy. It is only used if that light.bin has exactly the same meshes as the one it was computed with.

  python tools/vis_pack.py pack   <light.bin> <vis.bin> <vis_cells.xz>
  python tools/vis_pack.py unpack <light.bin> <vis_cells.xz> <vis.bin>
Formats: include/pk_vis.h, include/pk_light.h."""
import hashlib
import lzma
import os
import struct
import sys

MAGIC = b"PKVC\x01\0\0\0"
HEAD = "<3I10I4i"          # PkVisHead
NHEAD = struct.calcsize(HEAD)
MESH = "<7I7f"             # PkBakeMesh: hash, nverts, nindices, is32, nsections, nmats, offset, bounds


class Mismatch(Exception):
    pass


def light_meshes(path):
    """(digest of the instances and meshes, u16 indices of each mesh). The light colors are left out: they do not matter here."""
    b = open(path, "rb").read()
    h = struct.unpack_from("<8I", b)
    if b[:4] != b"PKLB":
        raise Mismatch("not a light.bin")
    dig = hashlib.sha256(struct.pack("<4I", h[1], h[2], h[4], h[5]) + b[32:32 + 12 * h[2]] + b[h[6]:h[7]]).digest()
    idx = []
    for i in range(h[5]):
        _, nv, ni, is32, nsec, nmat, off = struct.unpack_from(MESH, b, h[6] + i * struct.calcsize(MESH))[:7]
        # materials 160 B, sections, positions 12 + normal 4 + uv 8 per vertex, indices (4-byte aligned) up to the end of the mesh
        end = h[7]
        for j in range(i + 1, h[5]):
            nxt = struct.unpack_from(MESH, b, h[6] + j * struct.calcsize(MESH))
            if nxt[1]:
                end = nxt[6]
                break
        n = ni * (4 if is32 else 2)
        idx.append(b"" if is32 or not nv else b[end - (n + 3 & ~3):][:n])
    return dig, idx


def split(b):
    """Header and position of the indices inside a vis.bin with nidx taken from the header."""
    h = struct.unpack_from(HEAD, b)
    nmesh, ninst, nsec, _, ncell, nx, ny, nidx = h[3:11]
    at = NHEAD + (nmesh + ninst + nsec + 1) * 4 + nx * ny * 2 * 4
    return h, at, (nidx * 2 + 3) & ~3


def indices(vis, idx):
    """The index block that belongs in this vis.bin."""
    h, _, size = split(vis)
    first = struct.unpack_from(f"<{h[3]}I", vis, NHEAD)
    out = bytearray(size)
    for i, f in enumerate(first):
        if f != 0xFFFFFFFF:
            out[f * 2:f * 2 + len(idx[i])] = idx[i]
    if len(out) != size:
        raise Mismatch("mesh sizes")
    return bytes(out)


def pack(light, vis, out):
    dig, idx = light_meshes(light)
    b = open(vis, "rb").read()
    _, at, size = split(b)
    if b[at:at + size] != indices(b, idx):
        raise Mismatch("vis.bin was made with another light.bin")
    data = MAGIC + dig + hashlib.sha256(b).digest() + b[:at] + b[at + size:]
    with open(out, "wb") as f:
        f.write(lzma.compress(data, preset=9 | lzma.PRESET_EXTREME))
    return len(b), size, os.path.getsize(out)


def unpack(light, src, out):
    d = lzma.open(src).read()
    if d[:8] != MAGIC:
        raise Mismatch("unknown format")
    dig, idx = light_meshes(light)
    if d[8:40] != dig:
        raise Mismatch("the reduced meshes are not the same")
    b = d[72:]
    _, at, _ = split(b)
    b = b[:at] + indices(b, idx) + b[at:]
    if hashlib.sha256(b).digest() != d[40:72]:
        raise Mismatch("the rebuilt file is not the same")
    with open(out + ".part", "wb") as f:
        f.write(b)
    os.replace(out + ".part", out)


if __name__ == "__main__":
    if len(sys.argv) != 5 or sys.argv[1] not in ("pack", "unpack"):
        sys.exit(__doc__)
    try:
        r = {"pack": pack, "unpack": unpack}[sys.argv[1]](*sys.argv[2:])
    except Mismatch as x:
        sys.exit(f"[ERROR] {x}")
    print(f"{sys.argv[4]}: ok" + (f", {r[0]} B -> {r[2]} B ({r[1]} B of indices left out)" if r else ""))
