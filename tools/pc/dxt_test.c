/* dxt_test <utoc> <caminho.uasset no utoc> <max_dim> <saida.ppm>: le o mip 0 (fatia 0) DXT1/DXT5, reduz com
 * pk_dxt_reduce e grava a imagem sobre cinza, para conferir a olho. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "pk_dxt.h"
#include "pk_iostore.h"
#include "pk_oodle.h"
#include "pk_zen.h"

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "uso: dxt_test utoc uasset max_dim out.ppm\n"); return 2; }
    PkIoStore ios;
    if (pk_ios_open(&ios, argv[1]) != 0) return 3;
    int idx = pk_ios_find(&ios, argv[2]);
    uint8_t *pkg = NULL;
    size_t size = 0;
    if (idx < 0 || pk_ios_read_all(&ios, (uint32_t)idx, &pkg, &size) != 0) { fprintf(stderr, "nao li %s\n", argv[2]); return 4; }
    PkZenPackage z;
    PkTexInfo t;
    int found = 0;
    if (pk_zen_parse(&z, pkg, size) != 0) return 5;
    for (uint32_t e = 0; e < z.export_count && !found; e++) found = pk_zen_texture_info(&z, e, &t) == 0;
    if (!found || strncmp(t.pixel_format, "PF_DXT", 6)) { fprintf(stderr, "nao e DXT\n"); return 6; }
    const PkTexMip *m = &t.mips[0];
    uint8_t *px = (uint8_t *)malloc((size_t)m->size + PK_OODLE_SAFE_SPACE);
    if (!px) return 7;
    if (m->inline_offset >= 0) memcpy(px, pkg + m->inline_offset, (size_t)m->size);
    else {
        char ub[512];
        snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)strlen(argv[2]) - 7, argv[2]);
        int bi = pk_ios_find(&ios, ub);
        if (bi < 0 || pk_ios_read(&ios, (uint32_t)bi, (uint64_t)m->bulk_offset, px, (size_t)m->size) != 0) return 8;
    }
    int dxt1 = !strcmp(t.pixel_format, "PF_DXT1"), k = pk_dxt_reduce_factor(m->w, m->h, atoi(argv[3])), nw, nh;
    size_t ns;
    clock_t c0 = clock();
    uint8_t *r = pk_dxt_reduce(px, m->w, m->h, dxt1, k, &nw, &nh, &ns);
    if (!r) return 9;
    printf("%s %dx%d k=%d -> %dx%d (%u B) em %ld ms\n", t.pixel_format, m->w, m->h, k, nw, nh, (unsigned)ns,
           (long)((clock() - c0) * 1000 / CLOCKS_PER_SEC));
    uint8_t *rgb = (uint8_t *)malloc((size_t)nw * nh * 3);
    if (!rgb) return 10;
    for (int by = 0; by < nh / 4; by++)
        for (int bx = 0; bx < nw / 4; bx++) {
            uint8_t b[16][4];
            pk_dxt_decode_block(r + ((size_t)by * (nw / 4) + bx) * (dxt1 ? 8 : 16), dxt1, b);
            for (int i = 0; i < 16; i++)
                for (int c = 0; c < 3; c++)
                    rgb[((size_t)(by * 4 + (i >> 2)) * nw + bx * 4 + (i & 3)) * 3 + c] =
                        (uint8_t)((b[i][c] * b[i][3] + 96 * (255 - b[i][3])) / 255);
        }
    FILE *f = fopen(argv[4], "wb");
    if (!f) return 11;
    fprintf(f, "P6\n%d %d\n255\n", nw, nh);
    fwrite(rgb, 3, (size_t)nw * nh, f);
    fclose(f);
    return 0;
}
