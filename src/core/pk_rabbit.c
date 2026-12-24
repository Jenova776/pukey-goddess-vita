#include "pk_rabbit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M(n) (1u << (n))     /* indice da dica: MemoNN0 -> NN; Memo140 -> 13 */

typedef struct {
    uint8_t  spot[6], nspot;
    uint32_t memos;
    float    chance;
    uint8_t  appear;         /* 0 so vitoria, 1 so derrota, 2 ambos */
    uint8_t  need_fam_win, min_level;
    uint32_t required, forbidden;
} Rule;

/* RabbitRules, na ordem do ctor 0x144de7ff0 */
static const Rule k_rules[] = {
    { { 30 }, 1, M(0), 1.0f, 0, 1, 0, 0, M(0) },
    { { 20, 21, 22, 23, 25 }, 5, M(1) | M(2) | M(3) | M(4) | M(5) | M(6) | M(7) | M(8) | M(9) | M(11), 0.5f, 0, 0, 0, M(0), 0 },
    { { 24 }, 1, M(10), 1.0f, 1, 0, 0, M(0), 0 },
    { { 21 }, 1, M(12), 1.0f, 2, 0, 3, 0, 0 },
    { { 28 }, 1, M(13), 1.0f, 2, 0, 0, 0, 0 },
};
static const uint8_t k_coin_spots[4] = { 20, 22, 23, 25 };
#define COIN_CHANCE 0.5f
#define ALL_MEMOS   ((1u << PK_TIP_MEMOS) - 1u)

static float frac(uint32_t *x)
{
    union { uint32_t u; float f; } c;
    *x = *x * 0xbb38435u + 0x3619636bu;
    c.u = (*x >> 9) | 0x3f800000u;
    return c.f - 1.0f;
}

static int roll(uint32_t *x, float chance)
{
    return chance > 0.0f && (chance >= 1.0f || frac(x) < chance);
}

static int eligible(const Rule *r, const PkRabbitIn *in)
{
    if (r->appear != 2 && r->appear != (in->win ? 0 : 1)) return 0;
    if (in->level < r->min_level || (r->need_fam_win && !in->fam_won)) return 0;
    return (in->tips & r->required) == r->required && !(in->tips & r->forbidden);
}

int pk_rabbit_draw(const PkRabbitIn *in, PkRabbitDraw out[PK_RABBIT_MAX])
{
    uint8_t used[PK_RABBIT_SPOTS] = { 0 }, reserved[PK_RABBIT_SPOTS] = { 0 };
    uint32_t x = in->seed, taken = 0;
    const int nr = (int)(sizeof(k_rules) / sizeof(k_rules[0]));
    int n = 0;
    /* pontos exclusivos (regra de 1 ponto) ficam reservados */
    for (int i = 0; i < nr; i++) {
        const Rule *r = &k_rules[i];
        if (r->nspot == 1 && in->present[r->spot[0]] && eligible(r, in) && (r->memos & ~in->tips)) reserved[r->spot[0]] = 1;
    }
    for (int i = 0; i < nr && n < PK_RABBIT_MAX; i++) {
        const Rule *r = &k_rules[i];
        if (!eligible(r, in)) continue;
        uint32_t left = r->memos & ~in->tips & ~taken;
        int cand[PK_TIP_MEMOS], nc = 0, sp[8], ns = 0;
        for (int k = 0; k < PK_TIP_MEMOS; k++) if (left >> k & 1u) cand[nc++] = k;
        if (!nc) continue;
        for (int k = 0; k < r->nspot; k++) {
            int s = r->spot[k];
            if (in->present[s] && !used[s] && (r->nspot == 1 || !reserved[s])) sp[ns++] = s;
        }
        if (!ns || !roll(&x, r->chance)) continue;
        int s = sp[(int)(frac(&x) * (float)ns)], m = cand[(int)(frac(&x) * (float)nc)];
        out[n].spot = s;
        out[n++].memo = m;
        used[s] = 1;
        reserved[s] = 0;
        taken |= M(m);
    }
    if (in->win && (in->tips & ALL_MEMOS) == ALL_MEMOS && n < PK_RABBIT_MAX) {
        int sp[4], ns = 0;
        for (int k = 0; k < 4; k++) if (in->present[k_coin_spots[k]] && !used[k_coin_spots[k]]) sp[ns++] = k_coin_spots[k];
        if (ns && roll(&x, COIN_CHANCE)) {
            out[n].spot = sp[(int)(frac(&x) * (float)ns)];
            out[n++].memo = -1;
        }
    }
    return n;
}

void pk_rabbit_color(int spot, float rgb[3])
{
    float v = spot == 20 ? 0.8f : spot == 30 ? 0.4f : 0.3f;
    rgb[0] = rgb[1] = rgb[2] = v;
    if (spot == 24) rgb[2] = 1.0f;
    if (spot == 28) rgb[0] = 0.8f;
}

int pk_tip_find(const char *id)
{
    if (!strncmp(id, "PaintingMemo0", 13) && id[13] >= '1' && id[13] <= '3') return PK_TIP_MEMOS + id[13] - '1';
    if (!strcmp(id, "LustSoul")) return PK_TIP_LUST;
    if (strncmp(id, "Memo", 4)) return -1;
    int v = atoi(id + 4);
    if (v == 140) return PK_TIP_MEMOS - 1;
    return v >= 0 && v <= 120 && v % 10 == 0 ? v / 10 : -1;
}

void pk_tip_key(int tip, char *out, int cap)
{
    out[0] = 0;
    if (tip < 0 || tip >= PK_TIP_COUNT) return;
    if (tip >= PK_TIP_MEMOS) snprintf(out, (size_t)cap, "SYS_DIALOGUE_FEMMEART_%02d", tip - PK_TIP_MEMOS + 1);
    else snprintf(out, (size_t)cap, "SYS_MEMO_%03d", tip == PK_TIP_MEMOS - 1 ? 140 : tip * 10);
}

int pk_painting_find(const char *id)
{
    return !strcmp(id, "FamRoomPainting") ? 0 : !strcmp(id, "ToiletPainting") ? 1 : !strcmp(id, "BarPainting") ? 2 : -1;
}

int pk_painting_bit(int spot) { return spot == 32 ? 0 : spot == 19 ? 1 : spot == 31 ? 2 : -1; }

uint32_t pk_painting_open(uint32_t seen, uint32_t endings)
{
    if (endings >> 7 & 1u) return 7u;
    return 1u | (seen & 1u ? 2u : 0u) | (seen & 2u ? 4u : 0u);
}
