/* Placar de alcool: ver pk_board.h (origem dos valores). */
#include "pk_board.h"

#include <math.h>
#include <string.h>
#include <stdio.h>

#define RAD 0.0174532925f

void pk_board_shake(PkBoardPose *p) { p->shaking = 1; p->shake_t = 0.0f; }

void pk_board_tilt(PkBoardPose *p, int reset)
{
    p->tilted = reset ? 3 : 1;   /* 1 inclinando, 2 inclinado, 3 voltar no proximo tick */
    p->tilt_t = 0.0f;
}

/* bytecode 2572..2886: se a Timeline ainda toca, a rotacao pula para o fim antes de recomecar */
void pk_board_rotate(PkBoardPose *p)
{
    if (p->turning) p->yaw0 = p->yaw0 > 0.0f ? 0.0f : 180.0f;
    p->turning = 1;
    p->turn_t = 0.0f;
}

int pk_board_back(const PkBoardPose *p) { return p->yaw > 90.0f && p->yaw < 270.0f; }

static float shake_z(float t)
{
    static const float k[4][2] = { { 0.0f, 0.0f }, { 0.08233267f, 0.1850934f }, { 0.11905533f, -0.08895534f }, { 0.2f, 0.0f } };
    for (int i = 0; i < 3; i++)
        if (t < k[i + 1][0]) return k[i][1] + (k[i + 1][1] - k[i][1]) * (t - k[i][0]) / (k[i + 1][0] - k[i][0]);
    return 0.0f;
}

int pk_board_pose_tick(PkBoardPose *p, float dt)
{
    int ch = 0;
    if (p->shaking) {
        p->shake_t += dt;
        float t = p->shake_t, s = t <= 0.4f ? sinf(47.1239f * t) : 0.0f;
        p->z = shake_z(t);
        p->shake = s > 0.0f ? -3.0f * s : 0.0f;
        if (t > 0.4f) p->shaking = 0;
        ch = 1;
    }
    if (p->turning) {
        p->turn_t += dt;
        float a = p->turn_t / 0.25f;
        if (a >= 1.0f) { p->turning = 0; p->yaw = p->yaw0 = p->yaw0 > 0.0f ? 0.0f : 180.0f; }
        else p->yaw = p->yaw0 + 180.0f * a * a * (3.0f - 2.0f * a);
        ch = 1;
    }
    if (p->tilted == 1) {
        p->tilt_t += dt;
        float a = p->tilt_t / 0.18f;
        if (a >= 1.0f) { a = 1.0f; p->tilted = 2; }
        float b = 1.0f - a;
        p->tilt = p->tilted == 2 ? -15.0f : -15.0f * (1.0f - b * b * b + 0.25f * a * sinf(3.14159265f * a));
        ch = 1;
    } else if (p->tilted == 3) {
        p->tilt = 0.0f;
        p->tilted = 0;
        ch = 1;
    }
    return ch;
}

void pk_board_pose_apply(const PkBoardPose *p, const float ax[3], const float az[3], float v[3], int point)
{
    float x = 0.0f, z = 0.0f;
    if (p->yaw != 0.0f) {   /* antes do pitch: RelativeRotation do BoardMesh */
        float ay[3] = { az[1] * ax[2] - az[2] * ax[1], az[2] * ax[0] - az[0] * ax[2], az[0] * ax[1] - az[1] * ax[0] };
        float y = 0.0f, c = cosf(p->yaw * RAD), s = sinf(p->yaw * RAD);
        for (int k = 0; k < 3; k++) { x += v[k] * ax[k]; y += v[k] * ay[k]; }
        for (int k = 0; k < 3; k++) v[k] += (c * x - s * y - x) * ax[k] + (s * x + c * y - y) * ay[k];
        x = 0.0f;
    }
    for (int k = 0; k < 3; k++) { x += v[k] * ax[k]; z += v[k] * az[k]; }
    /* FRotationMatrix: X' = (cos P, 0, sin P), Z' = (-sin P, 0, cos P) */
    float cs = cosf(p->shake * RAD), ss = sinf(p->shake * RAD), ct = cosf(p->tilt * RAD), st = sinf(p->tilt * RAD);
    float x1 = cs * x - ss * z, z1 = ss * x + cs * z + (point ? p->z : 0.0f);
    float x2 = ct * x1 - st * z1, z2 = st * x1 + ct * z1;
    for (int k = 0; k < 3; k++) v[k] += (x2 - x) * ax[k] + (z2 - z) * az[k];
}

void pk_board_count_set(PkBoardCount *c, int v)
{
    c->cur = c->goal = v;
    c->on = 0;
}

static void count_step(PkBoardCount *c)
{
    c->cur += c->goal > c->cur ? 1 : -1;
    c->count++;
    c->t = 0.0f;
}

int pk_board_count_to(PkBoardCount *c, int v, float dur)
{
    int prev = c->goal, n = v > prev ? v - prev : prev - v;
    c->goal = v;
    c->cur = prev;
    c->count = 0;
    c->on = n > 0;
    if (!n) return 0;
    c->step = dur / (float)n;
    count_step(c);
    return 1;
}

int pk_board_count_tick(PkBoardCount *c, float dt)
{
    if (!c->on) return 0;
    c->t += dt;
    if (c->t < c->step) return 0;
    if (c->cur == c->goal) { c->t = c->step; c->on = 0; return 0; }
    count_step(c);
    return 1;
}

void pk_board_count_sound(int up, int index, char *out, int cap)
{
    snprintf(out, (size_t)cap, "Baccuhs_Number%s_%d", up ? "Up" : "Down", index >= 1 && index <= 9 ? index : 9);
}

int pk_board_sound_steps(int i, int n, int max)
{
    if (n <= 0) return 0;
    if (i > n) i = n;
    if (i < 0) i = 0;
    return max > 0 && n > max ? i * max / n : i;
}

/* ---- olhos (ver pk_board.h) ---- */
#define EYE_HIDE 0.12f
#define EYE_HALO 0.5f

int pk_board_eyes_set(PkBoardEyes *e, int gauge, int snap)
{
    int ch = 0, was = e->lit[0] + e->lit[1] + e->lit[2];
    if (gauge > 3) gauge = 3;
    for (int i = 0; i < 3; i++) {
        int on = i < gauge;
        if (e->lit[i] == on && !snap) continue;
        ch |= e->lit[i] != on;
        e->lit[i] = on;
        e->on_t[i] = snap ? 10.0f : 0.0f;
        e->off_t[i] = snap ? 10.0f : 0.0f;
    }
    e->streak = !snap && gauge == 3 && was < 3;
    if (e->streak) for (int i = 0; i < 3; i++) e->on_t[i] = 0.0f;   /* AppearStartTime dos tres = agora */
    return ch;
}

void pk_board_eyes_tick(PkBoardEyes *e, float dt)
{
    for (int i = 0; i < 3; i++) {
        if (e->on_t[i] < 10.0f) e->on_t[i] += dt;
        if (e->off_t[i] < 10.0f) e->off_t[i] += dt;
    }
}

static float eye_curve(float t, const float v[4])
{
    static const float k_t[4] = { 0.0f, 0.03f, 0.1f, 0.45f };   /* AppearT1..T3 */
    for (int i = 1; i < 4; i++)
        if (t < k_t[i]) return v[i - 1] + (v[i] - v[i - 1]) * (t - k_t[i - 1]) / (k_t[i] - k_t[i - 1]);
    return v[3];
}

int pk_board_eye(const PkBoardEyes *e, int i, float rgb[3], float *scale)
{
    static const float k_c[3] = { 0.83077f, 0.06301f, 0.34670f }, k_e[3] = { 0.18782f, 0.00402f, 0.05613f };   /* CenterColor, EdgeColor */
    static const float k_w[3] = { 1.0f, 0.87137f, 0.95597f };                                                    /* AppearWhiteColor */
    static const float k_em[4] = { 1.5f, 3.0f, 1.6f, 1.0f }, k_wh[4] = { 0.02f, 0.05f, 0.01f, 0.0f }, k_sc[4] = { 0.85f, 1.2f, 1.05f, 1.0f };
    const float edge = 0.8f / 6.0f;   /* FresnelStrength 0,8 x media de (1 - N.V)^2 no disco (FresnelPower 2) = 1/6 */
    float t = e->on_t[i], out = 1.0f;
    if (!e->lit[i]) {
        if (e->off_t[i] >= EYE_HIDE) return 0;
        out = 1.0f - e->off_t[i] / EYE_HIDE;
        t = 10.0f;
    }
    float em = eye_curve(t, k_em) * 0.7f * 13.0f * out, wh = eye_curve(t, k_wh);   /* BodyEmissive x EmissiveScale */
    for (int k = 0; k < 3; k++) {
        float c = k_c[k] + (k_e[k] - k_c[k]) * edge;
        rgb[k] = (c + (k_w[k] - c) * wh) * em;
    }
    *scale = eye_curve(t, k_sc);
    return 1;
}

float pk_board_eye_halo(const PkBoardEyes *e, int i, float rgb[3])
{
    static const float k_h[3] = { 1.0f, 0.07819f, 0.42869f };   /* HaloColor */
    memcpy(rgb, k_h, sizeof(k_h));
    float t = e->on_t[i];
    if (!e->lit[i] || t >= EYE_HALO) return 0.0f;
    if (t < 0.03f) return t / 0.03f;                            /* HaloT1 */
    if (t < 0.14f) return 1.0f;                                 /* HaloT2 */
    float x = (t - 0.14f) / (0.45f - 0.14f);                    /* HaloT3 */
    return x >= 1.0f ? 0.0f : expf(-4.0f * x) * (1.0f - x);     /* HaloDecay 4 */
}
