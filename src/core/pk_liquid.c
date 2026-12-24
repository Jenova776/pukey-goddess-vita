/* Liquido dos tubos do placar: ver pk_liquid.h (enderecos e valores). */
#include "pk_liquid.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TUBE_H    39.47f
#define TUBE_MAX  40.97f
#define MAX_SLOPE 0.35f
#define PI2       6.2831853f

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float rnd(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }

/* mola amortecida exata (d < 1) */
static void spring(float *x, float *v, float goal, float hz, float d, float h)
{
    float w = PI2 * hz, wd = w * sqrtf(1.0f - d * d), e = expf(-d * w * h), c = cosf(wd * h), s = sinf(wd * h);
    float x0 = *x - goal, v0 = *v, k = (v0 + d * w * x0) / wd;
    *x = goal + e * (x0 * c + k * s);
    *v = e * (v0 * c - (w * w * x0 + d * w * v0) / wd * s);
}

void pk_liquid_burst(PkLiquid *l, int i, int n)
{
    PkLiqTube *t = &l->t[i];
    t->burst = fminf(t->burst + (float)(n < 1 ? 12 : n), 30.0f);
    t->bsec = 0.3f;
}

void pk_liquid_goal(PkLiquid *l, int i, int alcohol, int max, int snap)
{
    PkLiqTube *t = &l->t[i];
    float g = max > 0 ? clampf((float)alcohol / (float)max, 0.0f, 1.0f) : 0.0f;
    if (snap || !t->set) {
        t->fill = t->goal = g;
        t->fvel = 0.0f;
        t->set = 1;
        return;
    }
    if (g == t->goal) return;
    if (g > t->goal) {
        pk_liquid_burst(l, i, 0);
        t->fvel += 0.02f;
    }
    t->goal = g;
    t->dir = t->fill < g ? -1.0f : 1.0f;
}

void pk_liquid_slosh(PkLiquid *l, const float right[3], float force)
{
    float n = sqrtf(right[0] * right[0] + right[1] * right[1]);
    if (n < 1e-4f) return;
    l->slosh_sign = l->slosh_sign > 0.0f ? -1.0f : 1.0f;
    float a = 1.9f * force * (l->slosh_t > 0.0f ? 0.8f : 1.0f) * l->slosh_sign;
    l->slosh_t = 0.5f;
    for (int i = 0; i < 2; i++)
        for (int k = 0; k < 2; k++) l->t[i].sv[k] += right[k] / n * a;
}

static void bubbles(PkLiqTube *t, float dt)
{
    float top = t->fill * TUBE_H, rate = t->fill > 0.001f ? 1.0f + 4.0f * clampf(t->fill, 0.0f, 1.0f) : 0.0f;
    int fast = 0;
    for (int i = 0; i < PK_LIQ_BUBBLES; i++) {
        PkBubble *b = &t->b[i];
        if (b->size > 0.0f && (b->z += b->vz * dt) > top - 0.2f) b->size = 0.0f;
    }
    if (rate <= 0.0f) { t->burst = 0.0f; return; }
    t->bacc += rate * dt;
    if (t->burst > 0.0f) {
        float n = t->bsec > dt ? t->burst * dt / t->bsec : t->burst;
        t->bsec -= dt;
        t->burst -= n;
        t->bacc += n;
        fast = 1;
    }
    for (int i = 0; i < PK_LIQ_BUBBLES && t->bacc >= 1.0f; i++) {
        PkBubble *b = &t->b[i];
        if (b->size > 0.0f) continue;
        b->x = rnd(-0.95f, 0.95f) * 1.04f;   /* literais -0,95 e 0,95: posicao lateral vista de frente */
        b->z = rnd(0.0f, top);
        b->vz = fast ? rnd(4.0f, 7.0f) : rnd(1.2f, 3.0f);
        b->size = fast ? rnd(0.1f, 0.46f) : rnd(0.08f, 0.36f);
        t->bacc -= 1.0f;
    }
    if (t->bacc > 1.0f) t->bacc = 1.0f;   /* sem lugar: descarta */
}

void pk_liquid_tick(PkLiquid *l, int i, const float m[16], float dt)
{
    PkLiqTube *t = &l->t[i];
    if (dt <= 0.0f) return;
    if (!i) { l->time = fmodf(l->time + dt, 200.0f); if (l->slosh_t > 0.0f) l->slosh_t -= dt; }
    float p[3], ax[3], want[2] = { 0.0f, 0.0f }, d2 = 0.0f, dot = 0.0f, ang = 0.0f;
    for (int k = 0; k < 3; k++) {
        p[k] = m[12 + k] + m[8 + k] * TUBE_H * 0.5f;
        ax[k] = m[k];
        d2 += (p[k] - t->pos[k]) * (p[k] - t->pos[k]);
        dot += ax[k] * t->ax[k];
    }
    if (t->ok) ang = acosf(clampf(dot, -1.0f, 1.0f));
    if (!t->ok || d2 > 400.0f || ang > 0.5235988f) {   /* TeleportDistance 20 cm, TeleportAngle 30 graus */
        memset(t->vel, 0, sizeof(t->vel));
        ang = 0.0f;
        t->ok = 1;
    } else {
        float a = 1.0f - expf(-dt / 0.07f);
        for (int k = 0; k < 3; k++) {
            float dv = ((p[k] - t->pos[k]) / dt - t->vel[k]) * a;
            t->vel[k] += dv;
            if (k < 2) want[k] = -(dv / dt) / 980.0f;
        }
        float n = sqrtf(want[0] * want[0] + want[1] * want[1]);
        if (n > MAX_SLOPE) { want[0] *= MAX_SLOPE / n; want[1] *= MAX_SLOPE / n; }
    }
    memcpy(t->pos, p, sizeof(t->pos));
    memcpy(t->ax, ax, sizeof(t->ax));
    int n = (int)ceilf(dt / 0.05f);
    n = n < 1 ? 1 : n > 4 ? 4 : n;
    float h = fminf(dt, 0.2f) / (float)n;
    for (int q = 0; q < n; q++) {
        float f0 = t->fill, s0 = t->s[0], s1 = t->s[1];
        spring(&t->fill, &t->fvel, t->goal, 2.5f, 0.7f, h);
        float over = (t->goal - t->fill) * t->dir, lim = 0.3f / TUBE_H;   /* FillOvershootMax 0,3 cm */
        if (over > lim) { t->fill = t->goal - lim * t->dir; t->fvel = 0.0f; }
        for (int k = 0; k < 2; k++) spring(&t->s[k], &t->sv[k], want[k], 1.6f, 0.25f, h);
        float sn = sqrtf(t->s[0] * t->s[0] + t->s[1] * t->s[1]);
        if (sn > MAX_SLOPE)
            for (int k = 0; k < 2; k++) { t->s[k] *= MAX_SLOPE / sn; t->sv[k] = 0.0f; }
        float ds = sqrtf((t->s[0] - s0) * (t->s[0] - s0) + (t->s[1] - s1) * (t->s[1] - s1));
        t->agit = clampf(t->agit * expf(-h / 0.8f) + ds + fabsf(t->fill - f0), 0.0f, 1.0f);
    }
    t->rot = clampf(t->rot * expf(-dt / 0.25f) + ang, 0.0f, 0.35f);
    bubbles(t, dt);
}

int pk_liquid_points(const PkLiquid *l, int i, const float m[16], const float cam[3], PkFxPoint *out, int max)
{
    /* User.BubbleColor (1; 0,7; 0,95). ViewDirLocal: a bolha fica na face virada para a camera, 0,04 cm a frente do liquido */
    static const float col[4] = { 1.0f, 0.7f, 0.95f, 0.6f };
    const PkLiqTube *t = &l->t[i];
    float dx = 0.0f, dy = 0.0f;
    int n = 0;
    for (int k = 0; k < 3; k++) { dx += (cam[k] - m[12 + k]) * m[k]; dy += (cam[k] - m[12 + k]) * m[4 + k]; }
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1.0f) return 0;
    dx /= len;
    dy /= len;
    for (int b = 0; b < PK_LIQ_BUBBLES && n < max; b++) {
        const PkBubble *q = &t->b[b];
        if (q->size <= 0.0f) continue;
        float f = sqrtf(fmaxf(1.0816f - q->x * q->x, 0.0f)) + 0.04f, x = dx * f - dy * q->x, y = dy * f + dx * q->x;
        PkFxPoint *o = &out[n++];
        for (int k = 0; k < 3; k++) o->pos[k] = m[12 + k] + m[k] * x + m[4 + k] * y + m[8 + k] * q->z;
        o->size = q->size;
        memcpy(o->color, col, sizeof(col));
    }
    return n;
}

void pk_liquid_out(const PkLiquid *l, int i, const float m[16], PkLiqOut *o)
{
    const PkLiqTube *t = &l->t[i];
    float n[3] = { -t->s[0], -t->s[1], 1.0f }, q[3];
    for (int a = 0; a < 3; a++) q[a] = n[0] * m[a * 4] + n[1] * m[a * 4 + 1] + n[2] * m[a * 4 + 2];
    float z = fmaxf(q[2] / sqrtf(n[0] * n[0] + n[1] * n[1] + 1.0f), 0.3f), len = sqrtf(n[0] * n[0] + n[1] * n[1] + 1.0f);
    o->height = clampf(t->fill * TUBE_H, 0.0f, TUBE_MAX);
    o->k = clampf(o->height * 0.5f, 0.0f, 1.0f);
    o->slope[0] = -q[0] / len / z * o->k;
    o->slope[1] = -q[1] / len / z * o->k;
    o->wave = (fmaxf(t->agit, t->rot) * 0.1f + 0.04f) * o->k;
}
