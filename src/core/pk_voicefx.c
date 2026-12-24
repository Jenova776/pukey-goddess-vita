#include "pk_voicefx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SR    48000.0f
#define RING  65536            /* um anel so: cada atraso e um trecho dele e a base anda 1 por amostra */
#define MASK  (RING - 1)
#define TAIL  (3 * 48000)      /* cauda: DecayTime 0,95 s */
#define FADE_DEFAULT 0.15f

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } Bq;   /* direta II transposta (0x144d52f60) */

struct PkVoiceFx {
    float    ring[RING];
    unsigned p;
    int      on, tail;
    float    b, b_from, b_to, t, dur;
    Bq       rhp[2], rlp[2], vhp, vlp;
    int      refl;                       /* trecho das reflexoes */
    int      tap[2];
    float    tap_gain[2];
    int      pre, pre_n;                 /* LateDelay */
    int      dif[4], dif_n[4];
    float    in_lp, damp_a, damp_b;
    struct { int mod, mod_n, d1, n1[4], ap, ap_n[3], d2, n2[3]; } tk[2];
    float    lfo;
};

/* atrasos em segundos lidos do ctor 0x141fb33c0 (tabela em 0x146c0a5bc..; amostras a 29761 Hz entre parenteses) */
static const float k_dif[4] = { 142 / 29761.0f, 107 / 29761.0f, 379 / 29761.0f, 277 / 29761.0f };
static const struct { float mod, d1[4], ap[3], d2[3]; } k_tank[2] = {
    { 0.030509725f, { 0.01186116f, 0.028124053f, 0.081885688f, 0.019824602f },   /* 908 | 353 837 2437 590 */
      { 0.0062833908f, 0.034978662f, 0.089244306f }, { 0.035818689f, 0.053996839f, 0.015557272f } },   /* 187 1041 (2656) | 1066 1607 463 */
    { 0.022579886f, { 0.0089378711f, 0.061993882f, 0.02899768f, 0.049695909f },  /* 672 | 266 1845 863 1479 */
      { 0.011256342f, 0.053022411f, 0.060481835f }, { 0.0040657236f, 0.063001916f, 0.05792816f } },    /* 335 1578 (1800) | 121 1875 1724 */
};
#define MOD_EXC 25.805584f   /* 0,000537616 s (16) */

/* parametros do SEP_VoiceAbyss_Reverb passados pelas contas de 0x143cc78e0 */
#define LATE_DELAY 0.035f                          /* LateDelay */
#define BW    (0.5f * 0.5f + 0.1f)                 /* AirAbsorptionGainHF 0,5 */
#define DIF1  ((0.85f - 0.05f) * 1.0526316f * 0.95f)   /* Diffusion 0,85 (ctor) */
#define DAMP  ((0.4f - 0.05f) * 0.52631575f * 0.999f)  /* DecayHFRatio 0,4 */
#define DECAY (1.0f - (0.99f + (0.45f - 0.99f) * 0.95f / 2.0f))   /* curva 0 -> 0,99, 2 -> 0,45 (0x143cbc460), DecayTime 0,95 */
#define DENS  (0.85f * 1.0526316f * 0.94f + 0.06f)     /* Density 0,85 (ctor) */
#define WET   0.224f

static Bq bq(int hp, float hz)   /* 0x144d53170 */
{
    float w = 6.2831855f * hz / SR, c = cosf(w), al = sinf(w) * 0.70710677f, k = 1.0f / (1.0f + al);
    Bq q;
    memset(&q, 0, sizeof(q));
    q.b0 = q.b2 = (hp ? 1.0f + c : 1.0f - c) * 0.5f * k;
    q.b1 = hp ? -(1.0f + c) * k : (1.0f - c) * k;
    q.a1 = -2.0f * c * k;
    q.a2 = (1.0f - al) * k;
    return q;
}

static inline float bq_run(Bq *q, float x)
{
    float y = x * q->b0 + q->z1;
    q->z1 = x * q->b1 - y * q->a1 + q->z2;
    q->z2 = x * q->b2 - y * q->a2;
    return y;
}

static int smp(float sec) { return (int)(sec * SR); }

PkVoiceFx *pk_voicefx_new(void)
{
    PkVoiceFx *f = calloc(1, sizeof(*f));
    if (!f) return NULL;
    int o = 0;
    static const float ms[2] = { 83.0f, 149.0f }, lp[2] = { 3200.0f, 2600.0f }, db[2] = { -15.0f, -19.0f };
    for (int i = 0; i < 2; i++) {
        f->tap[i] = (int)(ms[i] * 0.001f * SR + 0.5f);
        f->tap_gain[i] = powf(10.0f, db[i] / 20.0f);
        f->rhp[i] = bq(1, 250.0f);
        f->rlp[i] = bq(0, lp[i]);
    }
    f->vhp = bq(1, 180.0f);
    f->vlp = bq(0, 3800.0f);
    f->refl = o;
    o += f->tap[1] + 1;
    f->pre = o;
    f->pre_n = smp(LATE_DELAY);
    o += f->pre_n + 1;
    for (int i = 0; i < 4; i++) { f->dif[i] = o; f->dif_n[i] = smp(k_dif[i]); o += f->dif_n[i] + 1; }
    for (int k = 0; k < 2; k++) {
        f->tk[k].mod = o;
        f->tk[k].mod_n = smp(k_tank[k].mod);
        o += f->tk[k].mod_n + (int)MOD_EXC + 3;
        f->tk[k].d1 = o;
        int a = 0;
        for (int i = 0; i < 4; i++) f->tk[k].n1[i] = a += smp(k_tank[k].d1[i]);
        o += a + 1;
        f->tk[k].ap = o;
        f->tk[k].ap_n[0] = smp(k_tank[k].ap[0]);
        f->tk[k].ap_n[1] = f->tk[k].ap_n[0] + smp(k_tank[k].ap[1]);
        f->tk[k].ap_n[2] = smp(k_tank[k].ap[2]);
        o += f->tk[k].ap_n[2] + 1;
        f->tk[k].d2 = o;
        a = 0;
        for (int i = 0; i < 3; i++) f->tk[k].n2[i] = a += smp(k_tank[k].d2[i]);
        o += a + 1;
    }
    if (o > RING) { free(f); return NULL; }
    return f;
}

void pk_voicefx_free(PkVoiceFx *f) { free(f); }

void pk_voicefx_set(PkVoiceFx *f, int on, float fade)
{
    if (fade < 0.0f) fade = FADE_DEFAULT;
    if (f->on == !!on && !(fade == 0.0f && f->t < f->dur)) return;   /* mesmo perfil: so interrompe a transicao (0x144d52630) */
    f->on = !!on;
    f->b_from = f->b;
    f->b_to = on ? 1.0f : 0.0f;
    f->t = 0.0f;
    f->dur = fade;
    if (fade <= 0.0f) f->b = f->b_to;
    f->tail = TAIL;
}

int pk_voicefx_busy(const PkVoiceFx *f) { return f->on || f->b != f->b_to || f->tail > 0; }

#define R(off) r[(p + (unsigned)(off)) & MASK]

void pk_voicefx_run(PkVoiceFx *f, float *bus, int n)
{
    if (f->dur > 0.0f && f->t < f->dur) {
        f->t += (float)n / SR;
        f->b = f->t >= f->dur ? f->b_to : f->b_from + (f->b_to - f->b_from) * f->t / f->dur;
    }
    const float send = 0.79432823f * f->b, dry = 1.0f + (0.98287886f - 1.0f) * f->b;   /* -2 dB, -0,15 dB */
    float *r = f->ring;
    unsigned p = f->p;
    /* LFO de 1 Hz do difusor modulado (0x141fb9180): atraso + excursao x (0,5 + 0,5 seno); 1 passo por bloco de 16 */
    float mod[2] = { 0.0f, 0.0f };
    int heard = 0;
    for (int i = 0; i < n; i++) {
        const float x = (bus[2 * i] + bus[2 * i + 1]) * 0.5f * send;
        if (x != 0.0f) heard = 1;
        if ((i & 15) == 0) {
            f->lfo += 6.2831855f * 16.0f / SR;
            if (f->lfo > 6.2831855f) f->lfo -= 6.2831855f;
            mod[0] = (float)f->tk[0].mod_n + MOD_EXC * (0.5f + 0.5f * sinf(f->lfo));
            mod[1] = (float)f->tk[1].mod_n + MOD_EXC * (0.5f + 0.5f * cosf(f->lfo));
        }
        p--;
        /* reflexoes */
        R(f->refl) = x;
        float refl = 0.0f;
        for (int k = 0; k < 2; k++)
            refl += bq_run(&f->rlp[k], bq_run(&f->rhp[k], R(f->refl + f->tap[k]))) * f->tap_gain[k];
        /* reverb: atraso, passa-baixas de entrada, 4 difusores */
        R(f->pre) = bq_run(&f->vlp, bq_run(&f->vhp, x));
        float v = f->in_lp += BW * (R(f->pre + f->pre_n) - f->in_lp);
        for (int k = 0; k < 4; k++) {
            const float g = k < 2 ? DIF1 : DIF1 - 0.125f, d = R(f->dif[k] + f->dif_n[k]), w = v - g * d;
            R(f->dif[k]) = w;
            v = d + g * w;
        }
        /* tanque: cada metade recebe o fim da outra x DECAY */
        const float end[2] = { R(f->tk[0].d2 + f->tk[0].n2[2]), R(f->tk[1].d2 + f->tk[1].n2[2]) };
        for (int k = 0; k < 2; k++) {
            float y = v + end[k ^ 1] * DECAY;
            const int mi = (int)mod[k];
            const float fr = mod[k] - (float)mi, a = R(f->tk[k].mod + mi), b = R(f->tk[k].mod + mi + 1);
            const float d = a + (b - a) * fr, w = y + DENS * d;   /* difusor 1 com ganho -Density */
            R(f->tk[k].mod) = w;
            R(f->tk[k].d1) = d - DENS * w;
            float *z = k ? &f->damp_b : &f->damp_a;
            *z = R(f->tk[k].d1 + f->tk[k].n1[3]) * (1.0f - DAMP) * (1.0f - DAMP) + *z * DAMP;
            y = *z * DECAY;
            const float g2 = DENS - 0.15f, d2 = R(f->tk[k].ap + f->tk[k].ap_n[2]), w2 = y - g2 * d2;
            R(f->tk[k].ap) = w2;
            R(f->tk[k].d2) = d2 + g2 * w2;
        }
#define A f->tk[0]
#define B f->tk[1]
        const float l = R(B.d1 + B.n1[0]) + R(B.d1 + B.n1[2]) - R(B.ap + B.ap_n[1]) + R(B.d2 + B.n2[1])
                      - R(A.d1 + A.n1[1]) - R(A.ap + A.ap_n[0]) - R(A.d2 + A.n2[0]);
        const float q = R(A.d1 + A.n1[0]) + R(A.d1 + A.n1[2]) - R(A.ap + A.ap_n[1]) + R(A.d2 + A.n2[1])
                      - R(B.d1 + B.n1[1]) - R(B.ap + B.ap_n[0]) - R(B.d2 + B.n2[0]);
#undef A
#undef B
        bus[2 * i]     = bus[2 * i] * dry + refl + l * WET;
        bus[2 * i + 1] = bus[2 * i + 1] * dry + refl + q * WET;
    }
    f->p = p;
    f->tail = heard ? TAIL : f->tail - n;
    if (!f->on && f->b == f->b_to && f->tail <= 0) {   /* silencio: evita denormais e estado velho na proxima vez */
        memset(f->ring, 0, sizeof(f->ring));
        f->in_lp = f->damp_a = f->damp_b = 0.0f;
    }
}
