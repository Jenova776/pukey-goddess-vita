/* Efeitos de cena dos scripts: ver pk_scenefx.h */
#include "pk_scenefx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define SF_LOG pk_logf
#else
#define SF_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define VANISH_LEN (9.0f / 24.0f)
#define KEY_SILVER_TEX "/Game/Bacchus/Art/Prop/Key/T_KEY_I_00_SilverKey"
#define WAVE_TEX PK_SFX_WAVE_TEX
#define WAVE_RATE      0.857143f
#define KEY_GOLD_TEX   "/Game/Bacchus/Art/Prop/Key/T_KEY_I_01_GoldKey"

static void dark_to(PkSceneFx *f, float v, float dur)
{
    f->dark_from = f->dark;
    f->dark_to = v;
    f->dark_t = 0.0f;
    f->dark_dur = dur;
    if (dur <= 0.0f) f->dark = v;
}

static int find(const PkSceneFx *f, const char *name)
{
    for (int i = 0; i < PK_SFX_ACTORS; i++) if (f->a[i].on && !strcmp(f->a[i].name, name)) return i;
    return -1;
}

int pk_scenefx_cmd(PkSceneFx *f, const PkChobiCmd *k, int phase, PkGlassSys *gs, PkSchema *s, PkIoStore *ios)
{
    const char *n = k->cls + 17;
    if (strstr(n, "ScreenDark")) {
        if (!phase) dark_to(f, n[0] == 'S' ? k->f[0] : 0.0f, k->f[1]);
        return !k->b[0] || f->dark_t >= f->dark_dur;
    }
    if (!strcmp(n, "CameraShake")) {
        if (phase) return f->sh_t >= f->sh_dur;
        int slow = strstr(k->path, "Slow") != NULL;
        if (k->path[0] && !strstr(k->path, "OnlyAxisY") && !strstr(k->path, "CameraRig.ShakeY")) SF_LOG("[SCENEFX] CameraShake %s: nenhum script do jogo usa; tremendo como OnlyAxisY", k->path);
        f->sh_t = 0.0f;
        f->sh_dur = k->f[0];
        f->sh_amp = f->sh_freq = slow ? 1.0f : 10.0f;
        return !k->b[0];
    }
    if (!strcmp(n, "SpawnActor")) {
        if (strstr(k->path, "Event000_FamWave")) {
            memcpy(f->wave_pos, k->v, sizeof(f->wave_pos));
            f->wave_t = 0.0f;
            f->wave_on = 1;
            SF_LOG("[SCENEFX] Fam acenando em (%.0f, %.0f, %.0f)", f->wave_pos[0], f->wave_pos[1], f->wave_pos[2]);
            return 1;
        }
        const char *tex = strstr(k->path, "Key_Gold") ? KEY_GOLD_TEX : strstr(k->path, "Key_Silver") || strstr(k->path, "GoddessFragment") ? KEY_SILVER_TEX : NULL;
        if (!tex) { SF_LOG("[UNIMPLEMENTED] SpawnActor %s", k->path); return 1; }
        for (int i = 0; i < PK_SFX_ACTORS; i++) {
            if (f->a[i].on) continue;
            f->a[i].on = 1;
            f->a[i].van = -1.0f;
            memcpy(f->a[i].pos, k->v, sizeof(f->a[i].pos));
            snprintf(f->a[i].name, sizeof(f->a[i].name), "%s", k->key);
            snprintf(f->a[i].tex, sizeof(f->a[i].tex), "%s", tex);
            break;
        }
        return 1;
    }
    if (!strcmp(n, "DestroyActor")) {
        int i = find(f, k->key);
        if (i >= 0) f->a[i].on = 0;
        else SF_LOG("[SCENEFX] DestroyActor %s: ator nao criado", k->key);
        return 1;
    }
    if (!strcmp(n, "SetActorTexture")) {
        int i = find(f, k->key);
        if (i >= 0) snprintf(f->a[i].tex, sizeof(f->a[i].tex), "%s", k->path);
        return 1;
    }
    if (!strcmp(n, "VanishActor")) {
        int i = find(f, k->key);
        if (i < 0) return 1;
        if (!phase) f->a[i].van = 0.0f;
        return !k->b[1];
    }
    if (!strcmp(n, "ArrangeGlassesSymmetric")) {
        int m = 0, j = 0;
        for (int i = 0; gs && i < gs->n; i++) m += gs->g[i].alive;
        for (int i = 0; gs && i < gs->n; i++) {
            if (!gs->g[i].alive) continue;
            float t = ((float)j++ - (float)(m - 1) * 0.5f) * k->f[0], p[3];
            for (int c = 0; c < 3; c++) p[c] = gs->handler[c] + gs->offset[c] * t;
            p[2] = gs->g[i].pos[2];
            pk_glass_set_pos(gs, i, p);
        }
        return 1;
    }
    if (!strcmp(n, "BreakAllGlasses")) {
        f->brk_n = 0;
        for (int i = 0; gs && i < gs->n && f->brk_n < PK_SFX_BREAK; i++) {
            if (!gs->g[i].alive) continue;
            for (int c = 0; c < 3; c++) f->brk_pos[f->brk_n][c] = gs->g[i].pos[c] + (c == 2 && !k->v[2] ? 20.0f : k->v[c]);
            f->brk_n++;
        }
        pk_flipbook_free(&f->brk);
        if (!k->path[0] || pk_flipbook_load(s, ios, k->path, &f->brk) != 0) f->brk_n = 0;
        f->brk_t = 0.0f;
        f->brk_scale = k->f[0];
        if (gs) pk_glass_reset(gs);
        return 1;
    }
    return -1;
}

void pk_scenefx_tick(PkSceneFx *f, float dt)
{
    if (f->wave_on) f->wave_t += dt;
    if (f->dark_t < f->dark_dur) {
        f->dark_t += dt;
        float k = f->dark_t >= f->dark_dur ? 1.0f : f->dark_t / f->dark_dur;
        f->dark = f->dark_from + (f->dark_to - f->dark_from) * k;
    }
    if (f->sh_t < f->sh_dur) f->sh_t += dt;
    for (int i = 0; i < PK_SFX_ACTORS; i++)
        if (f->a[i].on && f->a[i].van >= 0.0f && (f->a[i].van += dt) >= VANISH_LEN) f->a[i].on = 0;
    if (f->brk_n && (f->brk_t += dt) * f->brk.fps >= (float)f->brk.nframes) { f->brk_n = 0; pk_flipbook_free(&f->brk); }
}

static float grad(int i, float x)
{
    unsigned h = (unsigned)i * 2654435761u;
    h ^= h >> 15;
    return (h & 1 ? x : -x) * (0.5f + (float)(h >> 1 & 7) / 7.0f);
}

float pk_scenefx_shake(const PkSceneFx *f)
{
    if (f->sh_t >= f->sh_dur) return 0.0f;
    float x = f->sh_t * f->sh_freq + 0.37f;
    int i = (int)floorf(x);
    float u = x - (float)i, w = u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);
    return f->sh_amp * 2.0f * (grad(i, u) * (1.0f - w) + grad(i + 1, u - 1.0f) * w);
}

int pk_scenefx_quads(const PkSceneFx *f, const float cam[16], PkGlassQuad *out, int max)
{
    static const float cx[6] = { -1, 1, 1, -1, 1, -1 }, cz[6] = { 1, 1, -1, 1, -1, -1 };
    int n = 0;
    if (f->wave_on && max > 0) {
        float t = f->wave_t * WAVE_RATE;
        int fr = (int)((t - floorf(t)) * 28.0f);
        PkGlassQuad *q = &out[n++];
        memset(q, 0, sizeof(*q));
        q->tex = WAVE_TEX;
        q->slice = -1;
        for (int k = 0; k < 4; k++) q->color[k] = 1.0f;
        for (int v = 0; v < 6; v++) {   /* yaw -90, Plane com roll 90: u cresce para -Y e v para baixo */
            float uu = cx[v] * 0.5f + 0.5f, vv = 0.5f - cz[v] * 0.5f;
            q->uv[v][0] = ((float)(fr % 7) + uu) / 7.0f;
            q->uv[v][1] = ((float)(fr / 7) + vv) / 4.0f;
            q->xyz[v][0] = f->wave_pos[0];
            q->xyz[v][1] = f->wave_pos[1] - cx[v] * 35.0f;
            q->xyz[v][2] = f->wave_pos[2] + cz[v] * 35.0f;
        }
    }
    for (int i = 0; i < PK_SFX_ACTORS + f->brk_n && n < max; i++) {
        int key = i < PK_SFX_ACTORS;
        if (key && !f->a[i].on) continue;
        const float *p = key ? f->a[i].pos : f->brk_pos[i - PK_SFX_ACTORS];
        const PkSprite *sp = NULL;
        if (!key) {
            int fr = (int)(f->brk_t * f->brk.fps), si = fr < f->brk.nframes ? f->brk.frame[fr] : -1;
            if (si < 0 || si >= f->brk.nspr) continue;
            sp = &f->brk.spr[si];
        }
        float dx = cam[12] - p[0], dy = cam[13] - p[1], l = sqrtf(dx * dx + dy * dy);
        if (l < 1.0f) continue;
        float r[2] = { dy / l, -dx / l };   /* direita de quem olha */
        float van = key && f->a[i].van >= 0.0f ? f->a[i].van / VANISH_LEN : 0.0f;
        float c = cosf(0.31415927f), s = sinf(0.31415927f);
        PkGlassQuad *q = &out[n++];
        memset(q, 0, sizeof(*q));
        q->tex = key ? f->a[i].tex : sp->tex;
        q->slice = -1;
        q->translucent = 1;
        q->color[0] = q->color[1] = q->color[2] = 1.0f;
        q->color[3] = 1.0f - van;
        for (int v = 0; v < 6; v++) {
            float x, z;
            if (key) {
                float a = cx[v] * 15.1875f, b = cz[v] * 27.0f;
                x = a * c + b * s;
                z = b * c - a * s + 27.5f + 30.0f * van;   /* pivo 3,6 + KeyImage 23,9 */
                q->uv[v][0] = cx[v] * 0.5f + 0.5f;
                q->uv[v][1] = 0.5f - cz[v] * 0.5f;
            } else {
                x = sp->v[v][0] * f->brk_scale;
                z = sp->v[v][1] * f->brk_scale;
                q->uv[v][0] = sp->v[v][2];
                q->uv[v][1] = sp->v[v][3];
            }
            q->xyz[v][0] = p[0] + r[0] * x;
            q->xyz[v][1] = p[1] + r[1] * x;
            q->xyz[v][2] = p[2] + z;
        }
    }
    return n;
}

void pk_scenefx_wave_off(PkSceneFx *f)
{
    if (f->wave_on) SF_LOG("[SCENEFX] aceno da Fam terminou");
    f->wave_on = 0;
}

void pk_scenefx_reset(PkSceneFx *f)
{
    pk_flipbook_free(&f->brk);
    memset(f, 0, sizeof(*f));
}
