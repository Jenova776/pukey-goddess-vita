/* Teste no PC do leitor de .pak:
 *   pak_test <pak> all                  -> le todas as entradas, confere magics de mp4/ufont/locres
 *   pak_test <pak> dump <caminho> <out>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "pk_pak.h"

static int ends(const char *s, const char *suf) {
    size_t a = strlen(s), b = strlen(suf);
    return a >= b && strcmp(s + a - b, suf) == 0;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "uso: pak_test <pak> all|dump ...\n"); return 2; }
    PkPak pak;
    if (pk_pak_open(&pak, argv[1]) != 0) return 1;
    if (!strcmp(argv[2], "all")) {
        static const uint8_t LOCRES_MAGIC[16] = {0x0E,0x14,0x74,0x75,0x67,0x4A,0x03,0xFC,0x4A,0x15,0x90,0x9D,0xC3,0x37,0x7F,0x1B};
        uint32_t fails = 0, comp = 0, mp4 = 0, font = 0, loc = 0, badmagic = 0;
        double total = 0;
        clock_t t0 = clock();
        for (uint32_t i = 0; i < pak.count; i++) {
            uint8_t *b; size_t n;
            if (pk_pak_read_all(&pak, i, &b, &n) != 0) {
                if (fails++ < 10) printf("falha: %s\n", pak.entries[i].path);
                continue;
            }
            total += n;
            if (pak.entries[i].method) comp++;
            const char *p = pak.entries[i].path;
            if (ends(p, ".mp4")) { mp4++; if (n < 8 || memcmp(b + 4, "ftyp", 4)) { badmagic++; printf("mp4 sem ftyp: %s\n", p); } }
            if (ends(p, ".ufont")) {
                font++;
                /* .ufont = u32 tamanho da fonte + sfnt (ver tools/font_inspect.py) */
                uint32_t fsz = n >= 4 ? (uint32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24) : 0;
                if (n < 8 || fsz > n - 4 || (memcmp(b + 4, "\x00\x01\x00\x00", 4) && memcmp(b + 4, "OTTO", 4) && memcmp(b + 4, "ttcf", 4))) {
                    badmagic++; printf("fonte desconhecida %02x%02x%02x%02x: %s\n", b[4], b[5], b[6], b[7], p);
                }
            }
            if (ends(p, ".locres")) { loc++; if (n < 16 || memcmp(b, LOCRES_MAGIC, 16)) { badmagic++; printf("locres sem magic: %s\n", p); } }
            free(b);
        }
        double s = (double)(clock() - t0) / CLOCKS_PER_SEC;
        printf("entradas=%u falhas=%u comprimidas=%u mp4=%u fontes=%u locres=%u magic_ruim=%u total=%.1f MB em %.1fs\n",
               pak.count, fails, comp, mp4, font, loc, badmagic, total / 1048576.0, s);
        pk_pak_close(&pak);
        return fails || badmagic;
    }
    if (!strcmp(argv[2], "dump") && argc >= 5) {
        int i = pk_pak_find(&pak, argv[3]);
        if (i < 0) { fprintf(stderr, "nao achei %s\n", argv[3]); return 1; }
        uint8_t *b; size_t n;
        if (pk_pak_read_all(&pak, (uint32_t)i, &b, &n) != 0) return 1;
        FILE *f = fopen(argv[4], "wb"); fwrite(b, 1, n, f); fclose(f);
        printf("%s -> %s (%zu bytes)\n", argv[3], argv[4], n);
        free(b);
        pk_pak_close(&pak);
        return 0;
    }
    return 2;
}
