/* LS_PukePlayer e velas de vida: ver pk_puke.h */
#include "pk_puke.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define PU_LOG pk_logf
#else
#define PU_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define TICK 24000.0f
#define PUKE_LEN 10.0f
#define FLAME_DIR "/Game/Bacchus/Art/Effect/Fire/Animation/"

int pk_puke_start(PkPuke *p, PkSchema *s, PkIoStore *ios, const char *path)
{
    if (strcmp(path, PK_PUKE_LS)) { PU_LOG("[UNIMPLEMENTED] PlaySequence: %s", path); return -1; }
    if (pk_ls_camera_load(s, ios, path, p->loc, p->rot, &p->fade) != 0) { PU_LOG("[PUKE] %s ilegivel", path); return -1; }
    p->on = 1;
    p->t = 0.0f;
    p->len = PUKE_LEN;
    p->fov = 2.0f * atanf(23.76f * 0.5f / 8.0f) * 57.29578f;
    PU_LOG("[PUKE] LS_PukePlayer: %.1f s, FOV %.1f, camera (%.0f, %.0f, %.0f), %d chaves de fade", (double)p->len, (double)p->fov,
           (double)p->loc[0].v[0], (double)p->loc[1].v[0], (double)p->loc[2].v[0], p->fade.n);
    return 0;
}

static int cross(float a, float b, float x) { return a < x && b >= x; }

int pk_puke_tick(PkPuke *p, float t)
{
    if (!p->on) return PK_PUKE_END;
    int ev = 0;
    if (cross(p->t, t, 49600.0f / TICK)) ev |= PK_PUKE_SE;
    if (cross(p->t, t, 152400.0f / TICK)) ev |= PK_PUKE_SE_OUT;
    p->t = t;
    if (t >= p->len) { p->on = 0; ev |= PK_PUKE_END; }
    return ev;
}

void pk_puke_camera(const PkPuke *p, float pos[3], float rot[3])
{
    float r[3], k = 0.0f;
    for (int i = 0; i < 3; i++) { pos[i] = pk_curve_eval(&p->loc[i], p->t); r[i] = pk_curve_eval(&p->rot[i], p->t); }
    rot[0] = r[1];
    rot[1] = r[2];
    rot[2] = r[0];
    float st = p->t < 1.0f ? 0.0f : p->t < 2.0f ? 1.0f : p->t >= 5.5667f ? 5.5667f : -1.0f, en = st >= 5.0f ? 10.0f : st + 1.0f;
    if (st >= 0.0f) k = fminf(1.0f, fminf((p->t - st) / 0.2f, (en - p->t) / 0.2f)) * 0.2f;   /* PlayScale 0,2; BlendIn/Out 0,2 */
    float w = k * sinf((p->t - st) * 3.14159265f);   /* 1 Hz x multiplicador 0,5 */
    for (int i = 0; i < 3; i++) pos[i] += w;
}

void pk_candles_add(PkPuke *p, const float pos[3], int line)
{
    if (p->nc >= PK_CANDLES) return;
    memcpy(p->c[p->nc].pos, pos, 3 * sizeof(float));
    p->c[p->nc].line = line;
    p->c[p->nc++].st = 0;
}

void pk_candles_set(PkPuke *p, int lp)
{
    for (int i = 0; i < p->nc; i++) { p->c[i].st = p->c[i].line <= lp; p->c[i].t = 0.0f; }
}

void pk_candles_out(PkPuke *p, int lp)
{
    for (int i = 0; i < p->nc; i++)
        if (p->c[i].st == 1 && p->c[i].line > lp) {
            p->c[i].st = 2;
            p->c[i].t = 0.0f;
            PU_LOG("[PUKE] vela %d apagou (LP %d)", p->c[i].line, lp);
        }
}

void pk_candles_tick(PkPuke *p, float dt) { for (int i = 0; i < p->nc; i++) p->c[i].t += dt; }

int pk_candles_quads(PkPuke *p, PkSchema *s, PkIoStore *ios, const float cam[16], PkGlassQuad *out, int max)
{
    int n = 0, any = 0;
    if (cam[14] > -100.0f) return 0;   /* as velas ficam no banheiro (z -500); do bar nao aparecem */
    for (int i = 0; i < p->nc; i++) any |= p->c[i].st;
    if (!any || p->fb_ok < 0) return 0;
    if (!p->fb_ok) {
        p->fb_ok = pk_flipbook_load(s, ios, FLAME_DIR "PF_FIRE_A_TYPEB_LOOP1", &p->fb[0]) == 0 &&
                   pk_flipbook_load(s, ios, FLAME_DIR "PF_FIRE_A_TYPEB_OUT", &p->fb[1]) == 0 ? 1 : -1;
        if (p->fb_ok < 0) { PU_LOG("[PUKE] chama das velas nao carregou"); return 0; }
    }
    for (int i = 0; i < p->nc && n < max; i++) {
        const PkFlipbook *fb = &p->fb[p->c[i].st == 2];
        int f = (int)(p->c[i].t * fb->fps);
        if (!p->c[i].st || !fb->nframes) continue;
        if (p->c[i].st == 1) f %= fb->nframes;
        else if (f >= fb->nframes) { p->c[i].st = 0; continue; }
        const PkSprite *sp = fb->frame[f] >= 0 && fb->frame[f] < fb->nspr ? &fb->spr[fb->frame[f]] : NULL;
        const float *c = p->c[i].pos;
        float dx = cam[12] - c[0], dy = cam[13] - c[1], l = sqrtf(dx * dx + dy * dy);
        if (!sp || l < 1.0f) continue;
        PkGlassQuad *q = &out[n++];
        memset(q, 0, sizeof(*q));
        q->tex = sp->tex;
        q->slice = -1;
        for (int k = 0; k < 4; k++) q->color[k] = 1.0f;
        for (int v = 0; v < 6; v++) {
            q->xyz[v][0] = c[0] + sp->v[v][0] * 0.02f * dy / l;
            q->xyz[v][1] = c[1] - sp->v[v][0] * 0.02f * dx / l;
            q->xyz[v][2] = c[2] + (5.0f + 6.1245f) * 0.99f + sp->v[v][1] * 0.02f;   /* socket "Effect" do SM_Candle01 (z 5) + RelativeLocation; escala 0,99 */
            q->uv[v][0] = sp->v[v][2];
            q->uv[v][1] = sp->v[v][3];
        }
    }
    return n;
}

void pk_puke_free(PkPuke *p)
{
    if (p->fb_ok > 0) { pk_flipbook_free(&p->fb[0]); pk_flipbook_free(&p->fb[1]); }
    memset(p, 0, sizeof(*p));
}
