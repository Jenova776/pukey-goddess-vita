#include "pk_glow.h"

#include <math.h>
#include <string.h>

#include "pk_light.h"

/* parametros de MI_OverlayOutline_Focus_Glow / MI_OverlayOutline_Hint_SoulGlow_M2 */
typedef struct { float color[3], white, line, low, peak, period, rise, decay; } Par;
static const Par k_par[2] = {
    { { 2.0f, 0.2f, 1.8f }, 0.45f, 2.0f, 0.75f, 1.6f, 0.9f, 0.15f, 4.0f },
    { { 0.45f, 0.75f, 2.0f }, 0.35f, 1.4f, 0.45f, 1.7f, 2.8f, 0.12f, 5.0f },
};
static const float k_exit[3] = { 0.45f, 0.75f, 2.0f };
#define INTENSITY    4.5f
#define EDGE_PX      1.5f
#define BURST_TIME   0.6f
#define BURST_BRIGHT 1.5f
#define EXIT_DIM     0.55f
#define EXIT_SHRINK  0.3f

int pk_glow_eval(PkGlowKind kind, float t, float since_start, float since_end, float exposure, PkGlow *out)
{
    const Par *p = &k_par[kind];
    float e = 0.0f, b = 0.0f;
    if (kind == PK_GLOW_FOCUS) {
        if (since_end >= PK_GLOW_EXIT) return 0;
        if (since_end > 0.0f) e = since_end / PK_GLOW_EXIT;
        b = expf(-4.0f * since_start / BURST_TIME);
    }
    float f = t / p->period;
    f -= floorf(f);
    float v = f / p->rise;
    v = f < p->rise ? v * v * (3.0f - 2.0f * v) : expf(-(f - p->rise) * p->decay);
    float op = (p->low + (p->peak - p->low) * v) * (1.0f + (EXIT_DIM - 1.0f) * e);
    float a = op > 1.0f ? 1.0f : op, c[3], m = 0.0f;
    for (int k = 0; k < 3; k++) {
        c[k] = (p->color[k] + (k_exit[k] - p->color[k]) * e) * INTENSITY;
        if (c[k] > m) m = c[k];
    }
    for (int k = 0; k < 3; k++)
        c[k] = (c[k] + (m - c[k]) * p->white) * p->line * (1.0f + BURST_BRIGHT * b) * op / a * exposure;
    pk_light_tonemap(c, out->color);
    out->color[3] = a;
    out->px = EDGE_PX * 2.5f * (1.0f - EXIT_SHRINK * e);
    return 1;
}

void pk_glow_tick(PkGlowState *s, int f, float dt)
{
    s->t += dt;
    s->t_in += dt;
    s->t_out += dt;
    if (f == s->focus) return;
    if (s->focus) { s->out = s->focus; s->t_out = 0.0f; }
    if (f && f == s->out) s->out = 0;
    s->focus = f;
    s->t_in = 0.0f;
}
