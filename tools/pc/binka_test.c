/* Testa pk_binka contra a saida float do ffmpeg.
 * Uso: binka_test <arquivo.binka> <ref.f32>
 * (.binka gerado por tools/ueba_inspect.py --out; ref: ffmpeg -f binka -i x.binka -f f32le ref.f32) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_binka.h"

static unsigned char *load(const char *p, long *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)*n);
    if (b && fread(b, 1, (size_t)*n, f) != (size_t)*n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "uso: binka_test x.binka ref.f32\n"); return 1; }
    long n, rn;
    unsigned char *d = load(argv[1], &n);
    float *ref = (float *)load(argv[2], &rn);
    if (!d || !ref || memcmp(d, "ABEU", 4) != 0) { fprintf(stderr, "entrada invalida\n"); return 1; }
    int ch = d[5];
    unsigned rate = d[8] | d[9] << 8 | d[10] << 16 | (unsigned)d[11] << 24;
    unsigned total = d[12] | d[13] << 8 | d[14] << 16 | (unsigned)d[15] << 24;
    long ref_samples = rn / 4 / ch;
    printf("canais %d, %u Hz, %u amostras; ref %ld\n", ch, rate, total, ref_samples);

    PkBinka b;
    if (pk_binka_init(&b, ch, (int)rate) < 0) { fprintf(stderr, "init falhou\n"); return 1; }
    float *pcm = malloc(sizeof(float) * 8192 * ch);
    long o = 28, pos = 0, frames = 0;
    double max_err = 0, sum_err = 0, sum_ref = 0;
    while (o + 4 <= n) {
        unsigned mk = d[o] | d[o + 1] << 8, sz = d[o + 2] | d[o + 3] << 8;
        int hdr = 4;
        if (mk != 0x9999) { fprintf(stderr, "marcador ruim em %ld\n", o); return 1; }
        if (sz == 0xFFFF) { sz = d[o + 4] | d[o + 5] << 8; hdr = 8; }
        int got = pk_binka_decode(&b, d + o + hdr, (int)sz, pcm, 8192);
        if (got < 0) { fprintf(stderr, "decode falhou (%d) no quadro %ld\n", got, frames); return 1; }
        for (long i = 0; i < (long)got * ch && pos * ch + i < ref_samples * ch; i++) {
            double r = ref[pos * ch + i], e = fabs(pcm[i] - r);
            if (e > max_err) max_err = e;
            sum_err += e * e;
            sum_ref += r * r;
        }
        if (frames == 0) {
            printf("quadro 0: ours/ref:");
            for (int i = 200; i < 210; i++) printf(" %.4f", ref[i] != 0 ? pcm[i] / ref[i] : 0.0);
            printf("\n");
        }
        pos += got;
        frames++;
        o += hdr + sz;
    }
    printf("quadros %ld, amostras %ld (esperado %u), erro max %.3g, SNR %.1f dB\n", frames, pos, total, max_err,
           10.0 * log10(sum_ref / (sum_err > 0 ? sum_err : 1e-30)));
    pk_binka_free(&b);
    return (pos == (long)total && max_err < 1e-3) ? 0 : 2;
}
