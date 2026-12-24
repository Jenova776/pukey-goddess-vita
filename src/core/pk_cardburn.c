/* Queima da carta descartada: ver pk_cardburn.h */
#include "pk_cardburn.h"

#include <math.h>

static float fr(float x) { return x - floorf(x); }
static float sat(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
static float ss(float x) { return x * x * (3.0f - 2.0f * x); }
static float mix(float a, float b, float k) { return a + (b - a) * k; }

/* hash do shader: p3 = frac(p.xyx * 0,1031); p3 += dot(p3, p3.yzx + 33,33); frac((p3.x + p3.y) * p3.z) */
static float hash(float x, float y)
{
    float a = fr(x * 0.1031f), b = fr(y * 0.1031f), d = a * (b + 33.33f) + b * (a + 33.33f) + a * (a + 33.33f);
    return fr((a + d + b + d) * (a + d));
}

static float fbm(float x, float y)
{
    float s = 0.0f, w = 0.5f;
    for (int o = 0; o < 5; o++, w *= 0.5f) {
        float ix = floorf(x), iy = floorf(y), fx = ss(x - ix), fy = ss(y - iy);
        float a = mix(hash(ix, iy), hash(ix + 1.0f, iy), fx), b = mix(hash(ix, iy + 1.0f), hash(ix + 1.0f, iy + 1.0f), fx);
        s += w * mix(a, b, fy);
        x = x * 2.03f + 17.1f;
        y = y * 2.03f + 9.7f;
    }
    return s * 1.032258f;
}

/* NoiseScale 3,5, NoiseContrast 3,5, PatternNoise 0,68, BorderSlope 2,5, BorderNoise 0,3 (padroes do material) */
static float field(float u, float v)
{
    float b = sat(2.0f * fminf(fminf(u, 1.0f - u), fminf(v, 1.0f - v)));
    float n = (fbm(u * 3.5f, v * 3.5f) - 0.5f) * 3.5f + 0.5f, nc = n < -0.2f ? -0.2f : n > 1.2f ? 1.2f : n;
    float p = fminf(nc * 0.3f + b * 2.5f, mix(b, nc, 0.68f));
    if (p < 0.98f) return p;
    p = fminf(n * 0.3f + b * 2.5f, mix(b, n, 0.68f));
    return p > 0.98f ? p : 0.98f;
}

static uint8_t u8(float x) { return (uint8_t)(sat(x) * 255.0f + 0.5f); }

void pk_cardburn_rows(uint8_t *px, int y0, int y1)
{
    for (int y = y0; y < y1 && y < PK_BURN_H; y++)
        for (int x = 0; x < PK_BURN_W; x++) {
            uint8_t *q = px + 4 * (y * PK_BURN_W + x);
            q[0] = u8((field(((float)x + 0.5f) / PK_BURN_W, ((float)y + 0.5f) / PK_BURN_H) + 0.25f) / 1.5f);
            q[3] = 255;
        }
}

static float at(const uint8_t *px, int x, int y)
{
    x = x < 0 ? 0 : x >= PK_BURN_W ? PK_BURN_W - 1 : x;
    y = y < 0 ? 0 : y >= PK_BURN_H ? PK_BURN_H - 1 : y;
    return (float)px[4 * (y * PK_BURN_W + x)];
}

void pk_cardburn_finish(uint8_t *px)
{
    const float k = 1.5f / 255.0f;
    for (int y = 0; y < PK_BURN_H; y++)
        for (int x = 0; x < PK_BURN_W; x++) {
            float s = 0.0f;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) s += at(px, x + i, y + j);
            /* derivada por pixel de 225x400 (GradHalf 3 px ~ 1,5 celula); BandGrad 0,008, BandScaleMax 6 */
            float gx = (at(px, x + 2, y) - at(px, x - 2, y)) * k / 8.0f, gy = (at(px, x, y + 2) - at(px, x, y - 2)) * k / 8.0f;
            float g = sqrtf(gx * gx + gy * gy), b = 0.008f / (g > 1e-6f ? g : 1e-6f);
            uint8_t *q = px + 4 * (y * PK_BURN_W + x);
            q[1] = (uint8_t)(s / 9.0f + 0.5f);
            q[2] = u8(((b > 6.0f ? 6.0f : b) - 1.0f) / 5.0f);
        }
}

void pk_cardburn_time(float t, float *dissolve, float *preheat)
{
    float s = t - PK_BURN_DELAY, u = sat(s / PK_BURN_SECS);
    *dissolve = u >= 0.94f ? 0.97f + (u - 0.94f) * 0.5f : u >= 0.82f ? 0.8038874f + (u - 0.82f) * 1.3842716f : powf(u, 1.1f);
    *preheat = 0.04f * (s < 0.0f ? t / PK_BURN_DELAY : sat(1.0f - s * 5.882353f));
}

void pk_cardburn_shade(float c[4], const float pat[3], float u, float v, float dis, float pre, float phase)
{
    static const float k_hot[3] = { 0.95f, 0.45f, 0.12f }, k_edge[3] = { 0.9f, 0.16f, 0.015f }, k_char[3] = { 0.02f, 0.008f, 0.004f };
    static const float k_heat[3] = { 0.28f, 0.065f, 0.012f }, k_pre[3] = { 0.45f, 0.09f, 0.02f };
    float cut = 0.14f - dis * 1.12f, d = (fminf(pat[1] * 1.5f - 0.25f, 0.98f) + cut) * (1.0f + 5.0f * pat[2]);
    float w = (1.0f - 0.55f * dis) * 0.075f;
    float ch = sat((d - w) * 20.0f), he = (1.0f - ss(sat((d - w - 0.05f) * 20.0f))) * 0.35f;
    float q = sat(d / w), e = ss(sat((q - 0.02f) * 2.32558f));
    float gl = (1.0f - q) * (1.0f - ss(sat((dis - 0.92f) * 12.5f))) * 0.4f *
               (0.9f + 0.1f * sinf((phase + u * 1.3f + v * 2.1f) * 6.28318f)), on = sat(dis * 1000.0f);
    for (int i = 0; i < 3; i++) {
        float b = c[i] * c[i], x = mix(k_char[i], mix(b, k_heat[i], he), ch);
        x = mix(mix(b, x, on), k_pre[i], pre);
        c[i] = sqrtf(mix(x, mix(k_hot[i], k_edge[i], e), gl * on));
    }
    c[3] *= sat((fminf(pat[0] * 1.5f - 0.25f, 0.98f) + cut) * 60.0f);
}

int pk_cardburn_ember(int i, float dissolve, int mirror, float *x, float *y, float *size, float rgba[4])
{
    float k = (float)i + (mirror ? 31.0f : 0.0f), h1 = hash(k, 3.0f), h2 = hash(k, 17.0f), h3 = hash(k, 41.0f), h4 = hash(k, 71.0f);
    float born = ((float)i + h1) / PK_BURN_EMBERS * 0.9f, t = (dissolve - born) * PK_BURN_SECS, life = mix(0.35f, 0.8f, h2) * 0.6f;
    if (t <= 0.0f || t >= life) return 0;
    /* a queima vai da borda para o centro: retangulo encolhido pela metade do Dissolve */
    float in = born * 0.5f, a = h3 * 4.0f, e = fr(a) * (1.0f - 2.0f * in) + in;
    int side = (int)a;
    *x = side == 0 ? in : side == 1 ? 1.0f - in : e;
    *y = side == 2 ? in : side == 3 ? 1.0f - in : e;
    *x += (h4 - 0.5f) * 60.0f / 225.0f * t;
    *y -= mix(60.0f, 140.0f, h1) / 400.0f * t;
    float u = t / life;
    *size = mix(2.5f, 6.0f, h4) * (1.0f - 0.6f * u);
    rgba[0] = 1.0f;
    rgba[1] = mix(0.72f, 0.4f, u);
    rgba[2] = mix(0.38f, 0.12f, u);
    rgba[3] = 1.0f - u * u;
    return 1;
}
