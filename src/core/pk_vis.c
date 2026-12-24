/* Visibilidade por celula: formato e regras no pk_vis.h */
#include "pk_vis.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pk_file.h"

uint32_t pk_vis_light_key(const PkBakeMesh *m, uint32_t nmesh, uint32_t verts)
{
    const uint8_t *b = (const uint8_t *)m;
    uint32_t h = 2166136261u ^ verts;
    for (size_t i = 0; i < (size_t)nmesh * sizeof(*m); i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

int pk_vis_load(PkVis *v, const char *path, uint32_t light, uint32_t ninst)
{
    memset(v, 0, sizeof(*v));
    PkFile *f = pk_file_open(path);
    if (!f) return -1;
    PkVisHead *h = &v->h;
    int r = pk_file_read_at(f, 0, h, sizeof(*h)) != 0 || h->magic != PK_VIS_MAGIC || h->version != PK_VIS_VERSION ? -2
            : h->light != light || h->ninst != ninst ? -3 : 0;
    size_t cells = (size_t)h->nx * h->ny * 2, n = 0;
    if (!r) {
        n = ((size_t)h->nmesh + h->ninst + h->nsec + 1 + h->ncell) * 4 + cells * 4 + (((size_t)h->nidx * 2 + 3) & ~(size_t)3) + h->bits;
        v->mem = malloc(n);
        if (!v->mem) r = -4;
        else if (pk_file_read_at(f, sizeof(*h), v->mem, n) != 0) r = -5;
    }
    pk_file_close(f);
    if (r) { pk_vis_free(v); return r; }
    const uint32_t *p = (const uint32_t *)(const void *)v->mem;
    v->mesh = p; p += h->nmesh;
    v->base = p; p += h->ninst;
    v->g0 = p; p += h->nsec + 1;
    v->grid = (const uint16_t *)p;
    v->zok = v->grid + cells;
    v->idx = v->zok + cells;
    p = (const uint32_t *)(const void *)(v->mem + (((size_t)((const uint8_t *)(v->idx + h->nidx) - v->mem) + 3) & ~(size_t)3));
    v->cell = p; p += h->ncell;
    v->bits = (const uint8_t *)p;
    /* arquivo estragado: nenhum indice pode sair das tabelas (daqui em diante ninguem confere) */
    uint32_t nb = (h->ngrp + 7) / 8;
    int bad = v->g0[h->nsec] > h->ngrp;
    for (uint32_t i = 0; i < h->nsec; i++) bad |= v->g0[i] > v->g0[i + 1];
    for (size_t i = 0; i < cells; i++) bad |= v->grid[i] > h->ncell;
    for (uint32_t i = 0; i < h->ncell && !bad; i++) {
        bad = v->cell[i] > h->bits || h->bits - v->cell[i] < (nb + 3) / 4;
        uint32_t lit = v->cell[i] + (nb + 3) / 4;
        for (uint32_t k = 0; k < nb && !bad; k++) lit += (v->bits[v->cell[i] + (k >> 2)] >> (k & 3) * 2 & 3) == 2;
        bad |= lit > h->bits;
    }
    if (bad) { pk_vis_free(v); return -6; }
    return 0;
}

void pk_vis_free(PkVis *v)
{
    free(v->mem);
    memset(v, 0, sizeof(*v));
}

int pk_vis_cell(const PkVis *v, const float eye[3])
{
    if (!v->mem) return -1;
    int low = eye[2] < -100.0f;
    int x = (int)floorf(eye[0] / PK_VIS_VOX) - v->h.x0, y = (int)floorf(eye[1] / PK_VIS_VOX) - v->h.y0;
    int z = (int)floorf(eye[2] / PK_VIS_VOX) - v->h.z0[low];
    if (x < 0 || y < 0 || z < 0 || z > 15 || x >= (int)v->h.nx || y >= (int)v->h.ny) return -1;
    size_t i = ((size_t)low * v->h.ny + (size_t)y) * v->h.nx + (size_t)x;
    return v->zok[i] >> z & 1 ? (int)v->grid[i] - 1 : -1;
}

void pk_vis_unpack(const PkVis *v, int cell, uint8_t *map)
{
    uint32_t n = (v->h.ngrp + 7) / 8;
    const uint8_t *tag = v->bits + v->cell[cell], *lit = tag + (n + 3) / 4;
    for (uint32_t i = 0; i < n; i++) {
        unsigned t = tag[i >> 2] >> (i & 3) * 2 & 3;
        map[i] = t == 2 ? *lit++ : t ? 0xFF : 0;
    }
}

uint32_t pk_vis_gather(const PkVis *v, const uint8_t *map, uint32_t sec, const uint16_t *src, uint32_t n, uint16_t *out)
{
    enum { G = PK_VIS_GROUP * 3 };
    uint32_t g = v->g0[sec], end = v->g0[sec + 1], k = 0;
    while (g < end) {
        if (!(g & 7) && !map[g >> 3]) { g += 8; continue; }
        if (!(map[g >> 3] >> (g & 7) & 1)) { g++; continue; }
        uint32_t a = g++;   /* trecho seguido */
        while (g < end && map[g >> 3] >> (g & 7) & 1) g++;
        uint32_t i0 = (a - v->g0[sec]) * G, i1 = (g - v->g0[sec]) * G;
        if (i1 > n) i1 = n;
        memcpy(out + k, src + i0, (size_t)(i1 - i0) * 2);
        k += i1 - i0;
    }
    return k;
}
