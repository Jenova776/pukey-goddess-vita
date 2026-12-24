/* Fade e lente do video da carta de truque: origem dos valores no pk_trickfade.h */
#include "pk_trickfade.h"

void pktf_out(PkTrickFade *f, float dur)
{
    if (f->a >= 1.0f && f->rate >= 0.0f) return;
    f->rate = 1.0f / (dur > 0.02f ? dur : 0.02f);
    f->black = 0.0f;
}

void pktf_in(PkTrickFade *f)
{
    f->card = f->ending = 0;
    if (f->a > 0.0f) f->rate = -1.0f / PK_TF_IN;
}

int pktf_black(const PkTrickFade *f) { return f->a >= 1.0f && f->rate >= 0.0f; }

void pktf_tick(PkTrickFade *f, float dt)
{
    if (pktf_black(f)) {
        f->black += dt;
        if (f->black > PK_TF_MAX_BLACK) pktf_in(f);
        return;
    }
    f->a += f->rate * dt;
    if (f->a >= 1.0f) { f->a = 1.0f; f->rate = 0.0f; }
    if (f->a <= 0.0f && f->rate <= 0.0f) f->a = f->rate = 0.0f;
}

static float seg(float t, float a, float b)   /* 0 -> 1, tangentes zero */
{
    float k = (t - a) / (b - a);
    k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
    return k * k * (3.0f - 2.0f * k);
}

float pktf_lens(const unsigned char on[3], const float t[3])
{
    float b = 0.0f, v;
    if (on[0] && (v = 1.0f - seg(t[0], 5.0f / 60.0f, 56.0f / 60.0f)) > b) b = v;
    if (on[1] && (v = seg(t[1], 9.0f / 60.0f, 50.0f / 60.0f) - seg(t[1], 129.0f / 60.0f, 3.0f)) > b) b = v;
    if (on[2] && (v = seg(t[2], 9.0f / 60.0f, 50.0f / 60.0f)) > b) b = v;
    return 0.3f * 3.5f / 3.0f * b;
}
