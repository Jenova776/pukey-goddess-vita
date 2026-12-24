/* Particulas dos scripts: ver pk_fx.h (origem dos valores). */
#include "pk_fx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float rnd(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }

int pk_fx_spawn(PkFx *f, const char *path, const char *name, const float pos[3])
{
    if (!strstr(path, "NS_Firefly_Fam")) return 0;
    int i = 0;
    for (int k = 0; k < PK_FX_EMIT; k++) if (f->e[k].on && !strcmp(f->e[k].name, name)) { i = k; goto set; }
    while (i < PK_FX_EMIT - 1 && f->e[i].on) i++;
set:
    memset(&f->e[i], 0, sizeof(f->e[i]));
    snprintf(f->e[i].name, sizeof(f->e[i].name), "%s", name);
    memcpy(f->e[i].pos, pos, sizeof(f->e[i].pos));
    f->e[i].on = 1;
    return 1;
}

void pk_fx_stop(PkFx *f, const char *name, int now)
{
    for (int i = 0; i < PK_FX_EMIT; i++)
        if (f->e[i].on && !strcmp(f->e[i].name, name)) f->e[i].on = 0;
    if (!now) return;
    int any = 0;
    for (int i = 0; i < PK_FX_EMIT; i++) any |= f->e[i].on;
    if (!any) memset(f->p, 0, sizeof(f->p));
}

static int slot(const PkFx *f)
{
    for (int i = 0; i < PK_FX_PART; i++) if (!f->p[i].kind) return i;
    return -1;
}

void pk_fx_tick(PkFx *f, float dt)
{
    for (int i = 0; i < PK_FX_PART; i++) {
        if (!f->p[i].kind) continue;
        if ((f->p[i].t += dt) >= f->p[i].life) { f->p[i].kind = 0; continue; }
        if (f->p[i].kind != 1) continue;
        float a = f->p[i].turn * dt, c = cosf(a), s = sinf(a), k = expf(-0.4f * dt), x = f->p[i].v[0], y = f->p[i].v[1];
        f->p[i].v[0] = (c * x - s * y) * k;
        f->p[i].v[1] = (s * x + c * y) * k;
        f->p[i].v[2] *= k;
        for (int j = 0; j < 3; j++) f->p[i].p[j] += f->p[i].v[j] * dt;
    }
    for (int e = 0; e < PK_FX_EMIT; e++) {
        if (!f->e[e].on) continue;
        f->e[e].acc = fminf(f->e[e].acc + 10.0f * dt, 3.0f);
        f->e[e].tacc = fminf(f->e[e].tacc + 7.0f * dt, 3.0f);
        for (int i; f->e[e].acc >= 1.0f && (i = slot(f)) >= 0; f->e[e].acc -= 1.0f) {
            float z = rnd(-1.0f, 1.0f), a = rnd(0.0f, 6.2831853f), q = sqrtf(1.0f - z * z), r = 10.0f * cbrtf(rnd(0.0f, 1.0f)), v = rnd(5.0f, 20.0f);
            float d[3] = { q * cosf(a), q * sinf(a), z };
            for (int j = 0; j < 3; j++) { f->p[i].p[j] = f->e[e].pos[j] + d[j] * r; f->p[i].v[j] = d[j] * v; }
            f->p[i].t = 0.0f;
            f->p[i].life = rnd(2.0f, 5.0f);
            f->p[i].size = rnd(2.0f, 5.0f);
            f->p[i].turn = rnd(-2.0f, 2.0f);
            f->p[i].kind = 1;
        }
        for (int i; f->e[e].tacc >= 1.0f && (i = slot(f)) >= 0; f->e[e].tacc -= 1.0f) {
            int s = rand() % PK_FX_PART, k = 0;
            while (k < PK_FX_PART && f->p[s].kind != 1) { s = (s + 1) % PK_FX_PART; k++; }
            if (k == PK_FX_PART) break;
            f->p[i] = f->p[s];
            f->p[i].t = 0.0f;
            f->p[i].life = rnd(1.0f, 3.0f);
            f->p[i].size = rnd(1.0f, 3.0f);
            f->p[i].kind = 2;
        }
    }
}

int pk_fx_points(const PkFx *f, PkFxPoint *out, int max)
{
    /* (10,10,55) x alfa 0,3 x exposicao da partida 1/16 = (0,19; 0,19; 1,03) linear, em cor de tela */
    static const float col[3] = { 0.46f, 0.46f, 0.88f };
    int n = 0;
    for (int i = 0; i < PK_FX_PART && n < max; i++) {
        if (!f->p[i].kind) continue;
        float a = f->p[i].t / f->p[i].life, u = a < 0.3f ? 0.0f : (a - 0.3f) / 0.7f;
        PkFxPoint *o = &out[n++];
        memcpy(o->pos, f->p[i].p, sizeof(o->pos));
        o->size = f->p[i].size * (a < 0.5f ? 0.6f + 0.8f * a : 1.0f);
        memcpy(o->color, col, sizeof(col));
        o->color[3] = (1.0f - u * u * (3.0f - 2.0f * u));
    }
    return n;
}
