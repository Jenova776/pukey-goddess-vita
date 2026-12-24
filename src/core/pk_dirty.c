#include "pk_dirty.h"

#include <math.h>
#include <string.h>

void pk_dirty_begin(PkDirty *d, const float vp[16], int w, int h)
{
    memcpy(d->vp, vp, sizeof(d->vp));
    d->w = w;
    d->h = h;
    d->all = d->n = 0;
}

PkRect pk_dirty_project(const PkDirty *d, const float (*p)[3], int n)
{
    const float *m = d->vp;
    const PkRect full = { 0, 0, (short)d->w, (short)d->h };
    float a = 1e9f, b = 1e9f, c = -1e9f, e = -1e9f;
    for (int i = 0; i < n; i++) {
        float w = m[3] * p[i][0] + m[7] * p[i][1] + m[11] * p[i][2] + m[15];
        if (!(w > 10.0f)) return full;   /* plano proximo = 15 cm */
        float x = ((m[0] * p[i][0] + m[4] * p[i][1] + m[8] * p[i][2] + m[12]) / w * 0.5f + 0.5f) * (float)d->w;
        float y = ((m[1] * p[i][0] + m[5] * p[i][1] + m[9] * p[i][2] + m[13]) / w * 0.5f + 0.5f) * (float)d->h;
        a = fminf(a, x); b = fminf(b, y); c = fmaxf(c, x); e = fmaxf(e, y);
    }
    if (n <= 0 || c < 0.0f || e < 0.0f || a > (float)d->w || b > (float)d->h) return (PkRect){ 0, 0, 0, 0 };
    PkRect r = { (short)fmaxf(floorf(a) - 1.0f, 0.0f), (short)fmaxf(floorf(b) - 1.0f, 0.0f), (short)fminf(ceilf(c) + 1.0f, (float)d->w),
                 (short)fminf(ceilf(e) + 1.0f, (float)d->h) };
    return r;
}

static int empty(PkRect r) { return r.x0 >= r.x1 || r.y0 >= r.y1; }
static int area(PkRect r) { return empty(r) ? 0 : (r.x1 - r.x0) * (r.y1 - r.y0); }

PkRect pk_dirty_union(PkRect a, PkRect b)
{
    if (empty(a)) return b;
    if (empty(b)) return a;
    if (b.x0 < a.x0) a.x0 = b.x0;
    if (b.y0 < a.y0) a.y0 = b.y0;
    if (b.x1 > a.x1) a.x1 = b.x1;
    if (b.y1 > a.y1) a.y1 = b.y1;
    return a;
}

void pk_dirty_add(PkDirty *d, PkRect r)
{
    if (empty(r)) return;
    r.x0 = (short)(r.x0 & ~1);
    r.y0 = (short)(r.y0 & ~1);
    r.x1 = (short)((r.x1 + 1) & ~1);
    r.y1 = (short)((r.y1 + 1) & ~1);
    if (d->n == PK_DIRTY_RAW) d->r[d->n - 1] = pk_dirty_union(d->r[d->n - 1], r);
    else d->r[d->n++] = r;
}

int pk_dirty_end(PkDirty *d, PkRect out[PK_DIRTY_MAX])
{
    if (d->all) return -1;
    while (d->n > 1) {   /* junta o par que menos aumenta a area, enquanto compensa ou sobram retangulos */
        int bi = 0, bj = 1, best = 0x7FFFFFFF;
        for (int i = 0; i < d->n; i++)
            for (int j = i + 1; j < d->n; j++) {
                int g = area(pk_dirty_union(d->r[i], d->r[j])) - area(d->r[i]) - area(d->r[j]);
                if (g < best) { best = g; bi = i; bj = j; }
            }
        if (d->n <= PK_DIRTY_MAX && best > 2000) break;
        d->r[bi] = pk_dirty_union(d->r[bi], d->r[bj]);
        d->r[bj] = d->r[--d->n];
    }
    int s = 0;
    for (int i = 0; i < d->n; i++) s += area(out[i] = d->r[i]);
    return s > d->w * d->h * 17 / 20 ? -1 : d->n;
}

int pk_dirty_hit(const PkRect *a, int na, const PkRect *b, int nb, int g)
{
    for (int i = 0; i < na; i++)
        for (int j = 0; j < nb; j++)
            if (!empty(a[i]) && !empty(b[j]) && a[i].x0 - g < b[j].x1 && b[j].x0 < a[i].x1 + g && a[i].y0 - g < b[j].y1 && b[j].y0 < a[i].y1 + g) return 1;
    return 0;
}

/* saida de tools/fam_rect.py (pixels de 960x540, y para baixo; visivel = g - max(r, b) < 0,5, folga de 6 px) */
static const struct { const char *name; short r[4]; } k_fam[] = {
    { "T_FAM_BOW_A", { 230, 36, 728, 540 } },
    { "T_FAM_CHEERS_A_TYPEA", { 230, 36, 740, 540 } },
    { "T_FAM_CHEERS_A_TYPEA_Still", { 230, 36, 728, 540 } },
    { "T_FAM_CHEERS_A_TYPEB", { 182, 0, 812, 540 } },
    { "T_FAM_CHEERS_A_TYPEC_01", { 290, 0, 700, 540 } },
    { "T_FAM_CHEERS_A_TYPEC_02", { 228, 0, 746, 540 } },
    { "T_FAM_DRINK_A_KEY", { 0, 32, 878, 540 } },
    { "T_FAM_DRINK_A_TYPEA_01", { 240, 34, 726, 540 } },
    { "T_FAM_DRINK_A_TYPEA_02", { 26, 0, 848, 540 } },
    { "T_FAM_DRINK_A_TYPEC_01", { 12, 32, 878, 540 } },
    { "T_FAM_DRINK_B_TYPEA_01", { 238, 0, 722, 540 } },
    { "T_FAM_DRINK_B_TYPEA_02", { 26, 0, 848, 540 } },
    { "T_FAM_PUKE_A_03", { 252, 22, 694, 540 } },
    { "T_FAM_PUKE_A_04", { 120, 18, 944, 540 } },
    { "T_FAM_PUKE_A_05", { 196, 42, 764, 540 } },
    { "T_FAM_RESULT_A_TYPEA_02", { 220, 24, 740, 540 } },
    { "T_FAM_RESULT_A_TYPEB_02", { 220, 24, 740, 540 } },
    { "T_FAM_RESULT_A_TYPEC", { 76, 8, 886, 540 } },
    { "T_FAM_RULE_CUTIN", { 246, 34, 742, 512 } },
    { "T_FAM_SHUFFLE_A_TYPEB", { 230, 36, 738, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_01", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_02", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_03", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_04", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_05", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_06", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_07", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_08", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_09", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_10", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_11", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_12", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_13", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_14", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_15", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_CLOSE", { 230, 36, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEA_MABATAKI", { 230, 34, 730, 540 } },
    { "T_FAM_STANDBY_A_TYPEB", { 224, 20, 726, 540 } },
    { "T_FAM_STANDBY_A_TYPEB_02", { 220, 8, 766, 540 } },
    { "T_FAM_STANDBY_A_TYPEC_01", { 298, 254, 682, 540 } },
    { "T_FAM_STANDBY_A_TYPEC_03", { 272, 20, 690, 540 } },
    { "T_FAM_STANDBY_A_TYPEC_04", { 22, 16, 910, 540 } },
    { "T_FAM_STANDBY_A_TYPEC_05", { 272, 200, 902, 540 } },
    { "T_FAM_STANDBY_A_TYPEC_06", { 126, 40, 300, 540 } },
    { "T_FAM_STANDBY_A_TYPEC_07", { 220, 88, 686, 504 } },
    { "T_FAM_SUGGEST_A_TYPEA", { 238, 30, 740, 540 } },
    { "T_FAM_SUGGEST_A_TYPEB", { 238, 30, 740, 540 } },
    { "T_FAM_SUGGEST_A_TYPEC", { 238, 30, 740, 540 } },
    { "T_FAM_WIN_A_TYPEB", { 162, 6, 738, 540 } },
    { "T_FAM_YES_A_TYPEA", { 236, 12, 794, 540 } },
    { "T_FAM_YES_A_TYPEB", { 236, 12, 794, 540 } },
    { "T_FAM_YES_A_TYPEC", { 236, 12, 794, 540 } },
};

void pk_famrect(const char *path, float uv[4])
{
    uv[0] = uv[1] = 0.0f;
    uv[2] = uv[3] = 1.0f;
    if (!path) return;
    const char *s = strrchr(path, '/');
    s = s ? s + 1 : path;
    const char *e = strrchr(s, '.');
    size_t n = e ? (size_t)(e - s) : strlen(s);
    for (size_t i = 0; i < sizeof(k_fam) / sizeof(k_fam[0]); i++)
        if (strlen(k_fam[i].name) == n && !memcmp(k_fam[i].name, s, n)) {
            for (int k = 0; k < 4; k++) uv[k] = (float)k_fam[i].r[k] / (k & 1 ? 540.0f : 960.0f);
            return;
        }
}
