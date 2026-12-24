#include "pk_post.h"

#include <math.h>

void pk_camfx_cmd(PkCamFx *f, int cmd, float value, float dur)
{
    if (cmd == PK_FX_DOF_SET || cmd == PK_FX_DOF_RESET) {
        f->dof_from = f->dof;
        f->dof_to = cmd == PK_FX_DOF_SET ? 1.0f / (value > 0.1f ? value : 0.1f) : 0.0f;
        f->dof_t = 0.0f;
        f->dof_dur = dur;
        if (dur <= 0.0f || (cmd == PK_FX_DOF_RESET && f->dof <= 0.0f)) f->dof = f->dof_to;
        return;
    }
    if (cmd >= PK_FX_DRUNK_SPAWN) {
        if (cmd == PK_FX_DRUNK_SPAWN) { f->drunk = f->drunk_on = 1; f->drunk_lv = -1; f->drunk_ga = 0; }
        if (cmd == PK_FX_DRUNK_DESTROY) f->drunk = 0;
        if (cmd == PK_FX_DRUNK_ENABLE) f->drunk_on = value != 0.0f;
        if (cmd == PK_FX_DRUNK_LEVEL) f->drunk_lv = value < 0.0f ? 0 : value > 4.0f ? 4 : (int)value;
        return;
    }
    f->wgt_from = f->wgt;
    f->vig_t = 0.0f;
    f->vig_dur = dur;
    if (cmd == PK_FX_VIG_SET) {
        if (value < 0.0f) value = 0.0f;
        f->vig_from = f->wgt <= 0.0f ? value : f->vig;
        f->vig_to = value;
        f->wgt_to = 1.0f;
        if (dur <= 0.0f) { f->vig = value; f->wgt = 1.0f; }
    } else {
        f->vig_from = f->vig_to = f->vig;
        f->wgt_to = 0.0f;
        if (dur <= 0.0f) f->wgt = 0.0f;
    }
}

void pk_camfx_radial(PkCamFx *f, float strength, float cx, float cy, float in, float dur)
{
    f->rad_c[0] = cx;
    f->rad_c[1] = cy;
    f->rad_t = 0.0f;
    f->rad_from = f->rad;
    f->rad_to = fmaxf(strength, 0.0f);
    f->rad_in = fmaxf(in, 0.0f);
    f->rad_dur = fmaxf(dur, 0.0f);
    f->rad_on = f->rad_to > 0.0f && (f->rad_in > 0.0f || f->rad_dur > 0.0f);
    if (f->rad_in <= 0.0f) f->rad = f->rad_to;
    if (!f->rad_on) f->rad = 0.0f;
}

/* MI_PostProcess_Drunk_00..04 e, por ultimo, os padroes do M_PostProcess_Drunk */
static const PkDrunkMat k_drunk[6] = {
    { 1.12f, -0.10f, 0.03f, 0.0f, 0.0f }, { 1.18f, -0.13f, 0.08f, 0.0f, 0.5f }, { 1.27f, -0.16f, 0.12f, 0.0f, 0.5f },
    { 1.27f, -0.20f, 0.01f, 1.0f, 0.5f }, { 1.27f, -0.20f, 0.12f, 1.0f, 0.5f }, { 1.00f, -0.20f, 0.00f, 0.0f, 0.5f },
};

const PkDrunkMat *pk_camfx_drunk(const PkCamFx *f)
{
    if (f->drunk && f->drunk_on) return &k_drunk[f->drunk_lv < 0 ? 5 : f->drunk_lv];
    return f->dark ? &k_drunk[5] : 0;   /* a escuridao usa o mesmo material, com os padroes dele */
}

static void look_fade(PkCamFx *f, float to, float dur)
{
    f->look_from = f->look_a;
    f->look_to = to;
    f->look_t = 0.0f;
    f->look_dur = dur;
}

int pk_camfx_look(PkCamFx *f, int level, int mode, int on)
{
    int want = on && mode && level >= 2 && level <= 4 ? level : 0;
    if (!want) {
        if (f->look && f->look_to > 0.0f) { look_fade(f, 0.0f, 0.5f); return 1; }
        return 0;
    }
    if (f->look == want && f->look_mode == mode && f->look_to > 0.0f) return 0;
    f->look = want;
    f->look_mode = mode;
    f->look_a = 0.0f;
    look_fade(f, 1.0f, 2.0f);
    return 1;
}

void pk_camfx_look_restart(PkCamFx *f)
{
    if (!f->look || f->look_to <= 0.0f) return;
    f->look_a = 0.0f;
    look_fade(f, 1.0f, 2.0f);
}

void pk_camfx_nega(PkCamFx *f, float scale)
{
    f->nega_on = 1;
    f->nega_t = 0.0f;
    f->nega_scale = scale;
}

/* envelope 0x144dfb920; pi/po = expoente do EaseOut (0 = SinusoidalIn) */
static float envelope(float t, float in, float hold, float out, float pi, float po)
{
    float a = 1.0f, p = pi;
    if (t < in) a = t / in;
    else if (t >= in + hold) {
        a = (t - in - hold) / out;
        if (a >= 1.0f) return 0.0f;
        p = po;
    } else return 1.0f;
    a = p > 0.0f ? 1.0f - powf(1.0f - a, p) : 1.0f - cosf(a * 1.57079633f);
    return t < in ? a : 1.0f - a;
}

int pk_camfx_alcohol(PkCamFx *f, int cur, int max)
{
    if (!f->drunk || !f->drunk_ga || cur == f->drunk_alc) return 0;
    f->drunk_alc = cur;
    float p = max > 0 ? (float)cur / (float)max : 0.0f;
    int lv = p > 0.6f ? 2 : p > 0.2f ? 1 : 0, old = f->drunk_lv;
    f->drunk_lv = lv;
    return lv != old;
}

void pk_camfx_tick(PkCamFx *f, float dt)
{
    if (dt < 0.0f) dt = 0.0f;
    f->time = fmodf(f->time + dt, 3600.0f);
    if (f->look && f->look_t < f->look_dur) {
        f->look_t = fminf(f->look_t + dt, f->look_dur);
        f->look_a = f->look_from + (f->look_to - f->look_from) * (f->look_t / f->look_dur);
        if (f->look_a <= 0.0f && f->look_to <= 0.0f) f->look = f->look_mode = 0;
    }
    if (f->nega_on) {
        f->nega_t += dt;
        if (f->nega_t >= PK_NEGA_LEN) f->nega_on = 0;
        f->nega = f->nega_on ? envelope(f->nega_t, 0.435f, 0.07f, 0.835f, 0.0f, 0.0f) * f->nega_scale : 0.0f;
        f->zoom = f->nega_on ? envelope(f->nega_t, 0.05f, 0.0f, 0.5f, 3.0f, 2.0f) * 0.06f : 0.0f;
        f->shift = f->nega_on ? envelope(f->nega_t, 0.26f, 0.03f, 0.4f, 3.0f, 2.0f) * 0.012f : 0.0f;
    }
    if (f->rad_on) {
        f->rad_t += dt;
        float over = f->rad_t - f->rad_in;
        if (over < 0.0f) f->rad = f->rad_from + (f->rad_to - f->rad_from) * (f->rad_t / f->rad_in);
        else if (over >= f->rad_dur) { f->rad = 0.0f; f->rad_on = 0; }
        else { float k = 1.0f - over / f->rad_dur; f->rad = k * k * f->rad_to; }
    }
    const PkDrunkMat *dm = pk_camfx_drunk(f);
    if (dm) f->drunk_uv = fmodf(f->drunk_uv + dt * dm->speed, 1.0f);
    if (f->dof_dur > 0.0f && f->dof_t < f->dof_dur) {
        f->dof_t = fminf(f->dof_t + dt, f->dof_dur);
        f->dof = f->dof_from + (f->dof_to - f->dof_from) * (f->dof_t / f->dof_dur);
    }
    if (f->vig_dur > 0.0f && f->vig_t < f->vig_dur) {
        f->vig_t = fminf(f->vig_t + dt, f->vig_dur);
        float a = f->vig_t / f->vig_dur;
        f->vig = f->vig_from + (f->vig_to - f->vig_from) * a;
        f->wgt = f->wgt_from + (f->wgt_to - f->wgt_from) * a;
    }
}

float pk_camfx_coc(const PkCamFx *f, float fov_h, float aspect, float dist, int quality)
{
    if (f->dof <= 0.0f) return 0.0f;
    float mm = 6.912f / (tanf(fov_h * 0.5f * 0.01745329f) / aspect);
    float d = fmaxf(dist * 10.0f, mm + 1.0f);
    return mm * mm * f->dof / (d - mm) * 0.03616898f / aspect * (quality > 0 ? 1.5f : 1.0f);
}
