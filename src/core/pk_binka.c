#include "pk_binka.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Frequencias criticas (Hz) das bandas, mesmas do WMA. */
static const uint16_t k_crit_freqs[25] = {
    100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000,
    2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 24500,
};

static const uint8_t k_rle_len[16] = { 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64 };

/* ---- leitor de bits little-endian (LSB primeiro) ---- */
typedef struct {
    const uint8_t *p;
    int64_t pos, size_bits;
} Bits;

static uint32_t bits_get(Bits *g, int n) /* n <= 32 */
{
    uint32_t v = 0;
    int got = 0;
    while (got < n) {
        int64_t pos = g->pos;
        if (pos >= g->size_bits) { g->pos += n - got; return v; } /* fora: zeros, erro checado por quem chama */
        int bit = (int)(pos & 7);
        int take = 8 - bit;
        if (take > n - got) take = n - got;
        uint32_t byte = g->p[pos >> 3];
        v |= ((byte >> bit) & ((1u << take) - 1u)) << got;
        got += take;
        g->pos += take;
    }
    return v;
}

static int64_t bits_left(const Bits *g) { return g->size_bits - g->pos; }

static float get_float(Bits *g)
{
    int power = (int)bits_get(g, 5);
    float f = ldexpf((float)bits_get(g, 23), power - 23);
    if (bits_get(g, 1)) f = -f;
    return f;
}

/* ---- DCT-III: y[n] = sum_k X[k] cos(pi k (2n+1) / (2N)), via FFT complexa de N pontos ----
 * z[m] = sum_k X[k] e^{i pi k/(2N)} e^{2 pi i k m / N};  Re z[m] = y[2m] (m < N/2), Re z[N-1-m] = y[2m+1]. */
static void fft_inplace(PkBinka *b, int n)
{
    float *re = b->fft_re, *im = b->fft_im;
    for (int i = 0; i < n; i++) {
        int j = b->bitrev[i];
        if (j > i) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        int half = len >> 1, step = n / len;
        for (int s = 0; s < n; s += len) {
            for (int k = 0; k < half; k++) {
                float wr = b->tw_cos[k * step], wi = b->tw_sin[k * step];
                int a = s + k, c = a + half;
                float xr = re[c] * wr - im[c] * wi;
                float xi = re[c] * wi + im[c] * wr;
                re[c] = re[a] - xr; im[c] = im[a] - xi;
                re[a] += xr;        im[a] += xi;
            }
        }
    }
}

static void dct3(PkBinka *b, const float *in, float *out, float scale)
{
    int n = b->frame_len;
    for (int k = 0; k < n; k++) {
        b->fft_re[k] = in[k] * b->pre_cos[k];
        b->fft_im[k] = in[k] * b->pre_sin[k];
    }
    fft_inplace(b, n);
    for (int m = 0; m < n / 2; m++) {
        out[2 * m]     = b->fft_re[m] * scale;
        out[2 * m + 1] = b->fft_re[n - 1 - m] * scale;
    }
}

int pk_binka_init(PkBinka *b, int channels, int rate)
{
    memset(b, 0, sizeof(*b));
    if (channels < 1 || channels > PK_BINKA_MAX_CH || rate <= 0) return -1;
    int bits = rate < 22050 ? 9 : rate < 44100 ? 10 : 11;
    b->channels = channels;
    b->rate = rate;
    b->frame_len = 1 << bits;
    b->overlap_len = b->frame_len / 16;
    b->out_len = b->frame_len - b->overlap_len;
    int half_rate = (int)(((int64_t)rate + 1) / 2);
    b->root = (float)(b->frame_len / (sqrt((double)b->frame_len) * 32768.0));
    for (int i = 0; i < 96; i++) b->quant_table[i] = expf(i * 0.15289164787221953823f) * b->root;
    for (b->num_bands = 1; b->num_bands < 25; b->num_bands++)
        if (half_rate <= k_crit_freqs[b->num_bands - 1]) break;
    b->bands[0] = 2;
    for (int i = 1; i < b->num_bands; i++)
        b->bands[i] = (unsigned)((k_crit_freqs[i - 1] * b->frame_len / half_rate) & ~1);
    b->bands[b->num_bands] = (unsigned)b->frame_len;
    b->first = 1;

    int n = b->frame_len;
    b->fft_re = malloc(sizeof(float) * n);
    b->fft_im = malloc(sizeof(float) * n);
    b->tw_cos = malloc(sizeof(float) * n / 2);
    b->tw_sin = malloc(sizeof(float) * n / 2);
    b->pre_cos = malloc(sizeof(float) * n);
    b->pre_sin = malloc(sizeof(float) * n);
    b->bitrev = malloc(sizeof(uint16_t) * n);
    if (!b->fft_re || !b->fft_im || !b->tw_cos || !b->tw_sin || !b->pre_cos || !b->pre_sin || !b->bitrev) {
        pk_binka_free(b);
        return -2;
    }
    for (int k = 0; k < n / 2; k++) {
        b->tw_cos[k] = (float)cos(2.0 * M_PI * k / n);
        b->tw_sin[k] = (float)sin(2.0 * M_PI * k / n);
    }
    for (int k = 0; k < n; k++) {
        b->pre_cos[k] = (float)cos(M_PI * k / (2.0 * n));
        b->pre_sin[k] = (float)sin(M_PI * k / (2.0 * n));
        unsigned r = 0;
        for (int i = 0; i < bits; i++) r |= ((k >> i) & 1u) << (bits - 1 - i);
        b->bitrev[k] = (uint16_t)r;
    }
    return 0;
}

void pk_binka_free(PkBinka *b)
{
    free(b->fft_re); free(b->fft_im); free(b->tw_cos); free(b->tw_sin);
    free(b->pre_cos); free(b->pre_sin); free(b->bitrev);
    b->fft_re = b->fft_im = b->tw_cos = b->tw_sin = b->pre_cos = b->pre_sin = NULL;
    b->bitrev = NULL;
}

void pk_binka_reset(PkBinka *b) { b->first = 1; }

/* Um bloco (todos os canais). 0 ok, <0 dados insuficientes. */
static int decode_block(PkBinka *b, Bits *g)
{
    float quant[25];
    const int qbits = 7; /* Bink Audio 2 */
    const int n = b->frame_len;
    float *c = b->coeffs;

    bits_get(g, 2);
    for (int ch = 0; ch < b->channels; ch++) {
        if (bits_left(g) < 58) return -1;
        c[0] = get_float(g) * b->root;
        c[1] = get_float(g) * b->root;
        if (bits_left(g) < (int64_t)b->num_bands * qbits) return -1;
        for (int i = 0; i < b->num_bands; i++) {
            unsigned v = bits_get(g, qbits);
            quant[i] = b->quant_table[v > 95 ? 95 : v];
        }
        int k = 0;
        float q = quant[0];
        int i = 2;
        while (i < n) {
            int j;
            if (bits_get(g, 1)) j = i + k_rle_len[bits_get(g, 4)] * 8;
            else j = i + 8;
            if (j > n) j = n;
            int width = (int)bits_get(g, 4);
            if (width == 0) {
                memset(c + i, 0, sizeof(float) * (size_t)(j - i));
                i = j;
                while (b->bands[k] < (unsigned)i) q = quant[k++];
            } else {
                for (int m = i; m < j; m++) c[m] = (float)bits_get(g, width);
                while (i < j) {
                    if (b->bands[k] == (unsigned)i) q = quant[k++];
                    if (c[i] > 0) c[i] *= bits_get(g, 1) ? -q : q;
                    i++;
                }
            }
            if (bits_left(g) < 0) return -1;
        }
        /* ffmpeg: coeffs[0] /= 0.5 e DCT-III com X[0]/2 -> peso 1 no DC; escala 2/N (ajustado contra o ffmpeg). */
        dct3(b, c, b->out[ch], 2.0f / (float)n);
    }

    for (int ch = 0; ch < b->channels; ch++) {
        int count = b->overlap_len * b->channels;
        if (!b->first) {
            int j = ch;
            for (int i = 0; i < b->overlap_len; i++, j += b->channels)
                b->out[ch][i] = (b->previous[ch][i] * (float)(count - j) + b->out[ch][i] * (float)j) / (float)count;
        }
        memcpy(b->previous[ch], &b->out[ch][n - b->overlap_len], sizeof(float) * (size_t)b->overlap_len);
    }
    b->first = 0;
    return 0;
}

int pk_binka_decode(PkBinka *b, const uint8_t *data, int size, float *out, int max_samples)
{
    Bits g = { data, 0, (int64_t)size * 8 };
    int written = 0;
    while (bits_left(&g) > 0) {
        if (written + b->out_len > max_samples) return -3;
        if (decode_block(b, &g) < 0) return -1;
        for (int i = 0; i < b->out_len; i++)
            for (int ch = 0; ch < b->channels; ch++)
                out[(written + i) * b->channels + ch] = b->out[ch][i];
        written += b->out_len;
        g.pos = (g.pos + 31) & ~(int64_t)31; /* alinha em 32 bits (o prefixo de 4 B do ffmpeg nao muda isso) */
    }
    return written;
}
