/* Mistura das cameras da partida: regras no pk_cammix.h */
#include "pk_cammix.h"
#include <string.h>

void pk_cammix_reset(PkCamMix *c) { c->n = 0; }

static int blends(int from, int to)
{
    if (from == 2 || to == 2) return 0;
    return to != 0 || from == 1;
}

void pk_cammix_tick(PkCamMix *c, int mode, float dt, const float rigs[4][6], float out[6])
{
    mode &= 3;
    for (int i = 0; i < c->n; i++) c->t[i] += dt;
    if (!c->n || c->mode[c->n - 1] != mode) {
        int mix = c->n && blends(c->mode[c->n - 1], mode);
        if (!mix) c->n = 0;
        if (c->n == PK_CAMMIX_N) {   /* 4 trocas em meio segundo: descarta a mais antiga */
            memmove(c->mode, c->mode + 1, sizeof(c->mode[0]) * (PK_CAMMIX_N - 1));
            memmove(c->t, c->t + 1, sizeof(c->t[0]) * (PK_CAMMIX_N - 1));
            c->n--;
        }
        c->mode[c->n] = mode;
        c->t[c->n++] = mix ? 0.0f : PK_CAMMIX_TIME;
    }
    int base = 0;
    for (int i = 0; i < c->n; i++)
        if (c->t[i] >= PK_CAMMIX_TIME) base = i;
    if (base) {
        c->n -= base;
        memmove(c->mode, c->mode + base, sizeof(c->mode[0]) * (size_t)c->n);
        memmove(c->t, c->t + base, sizeof(c->t[0]) * (size_t)c->n);
    }
    memcpy(out, rigs[c->mode[0]], sizeof(float) * 6);   /* exato quando nao ha mistura: a lista de triangulos visiveis vale */
    for (int i = 1; i < c->n; i++) {
        float k = c->t[i] / PK_CAMMIX_TIME;
        k = k * k * (3.0f - 2.0f * k);
        for (int j = 0; j < 6; j++) out[j] += (rigs[c->mode[i]][j] - out[j]) * k;
    }
}
