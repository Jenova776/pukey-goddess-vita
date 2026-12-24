/* Testa pk_ueba (stream Bink Audio UE) sobre o IoStore.
 * ueba_test <utoc> all                     -> decodifica todos os USoundWave UEBA e confere o total de amostras
 * ueba_test <utoc> dump <uasset> <out.f32> -> grava o PCM float intercalado (comparar com o ffmpeg) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "pk_iostore.h"
#include "pk_ueba.h"
#include "pk_zen.h"

static int is_ueba(PkIoStore *ios, uint32_t idx)
{
    uint8_t *b;
    size_t n;
    if (pk_ios_read_all(ios, idx, &b, &n) != 0) return 0;
    PkZenPackage z;
    int ok = 0;
    if (pk_zen_parse(&z, b, n) == 0) {
        if (z.bulk_count >= 2 && !(z.bulk[0].flags & PK_BULK_SEPARATE_FILE)) {
            int64_t o = (int64_t)z.header_size + z.bulk[0].offset;
            ok = o >= 0 && o + 4 <= (int64_t)n && memcmp(b + o, "ABEU", 4) == 0;
        }
        pk_zen_free(&z);
    }
    free(b);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "uso: ueba_test <utoc> all | dump <uasset> <out.f32>\n"); return 1; }
    PkIoStore ios;
    if (pk_ios_open(&ios, argv[1]) != 0) { fprintf(stderr, "utoc falhou\n"); return 1; }
    static float buf[4096 * 2];

    if (!strcmp(argv[2], "dump") && argc >= 5) {
        PkUeba s;
        int r = pk_ueba_open(&s, &ios, argv[3]);
        if (r < 0) { fprintf(stderr, "open %d\n", r); return 1; }
        FILE *f = fopen(argv[4], "wb");
        long tot = 0;
        while ((r = pk_ueba_read(&s, buf, 4096)) > 0) {
            fwrite(buf, sizeof(float) * (size_t)s.channels, (size_t)r, f);
            tot += r;
        }
        fclose(f);
        printf("%d canais %d Hz, %ld/%u amostras, r=%d\n", s.channels, s.rate, tot, s.total_samples, r);
        pk_ueba_close(&s);
        return r < 0;
    }

    int total = 0, fail = 0, ch_hist[8] = {0};
    double secs = 0;
    clock_t t0 = clock();
    for (uint32_t i = 0; i < ios.file_count; i++) {
        const char *p = ios.files[i].path;
        size_t l = strlen(p);
        if (l < 7 || strcmp(p + l - 7, ".uasset") != 0) continue;
        if (!is_ueba(&ios, ios.files[i].toc_index)) continue;
        total++;
        PkUeba s;
        int r = pk_ueba_open(&s, &ios, p);
        if (r < 0) { printf("FALHA open %d: %s\n", r, p); fail++; continue; }
        long tot = 0;
        while ((r = pk_ueba_read(&s, buf, 4096)) > 0) tot += r;
        if (r < 0 || tot != (long)s.total_samples) {
            printf("FALHA r=%d %ld/%u: %s\n", r, tot, s.total_samples, p);
            fail++;
        }
        if (s.channels < 8) ch_hist[s.channels]++;
        secs += (double)s.total_samples / s.rate;
        static int rates_seen[8], nrates;
        int seen = 0;
        for (int k = 0; k < nrates; k++) seen |= rates_seen[k] == s.rate;
        if (!seen && nrates < 8) { rates_seen[nrates++] = s.rate; printf("taxa %d Hz (ex.: %s)\n", s.rate, p); }
        pk_ueba_close(&s);
    }
    double el = (double)(clock() - t0) / CLOCKS_PER_SEC;
    printf("UEBA: %d sons, %d falhas, %.1f min de audio em %.1f s; canais: 1=%d 2=%d outros=%d\n", total, fail,
           secs / 60, el, ch_hist[1], ch_hist[2], total - ch_hist[1] - ch_hist[2]);
    pk_ios_close(&ios);
    return fail != 0;
}
