/* mp4_test <arquivo.mp4> [saida.h264]: demux dos videos convertidos; a saida e comparada com a do ffmpeg */
#include <stdio.h>
#include <stdlib.h>

#include "pk_mp4.h"

int main(int argc, char **argv)
{
    if (argc < 2) { printf("uso: mp4_test <mp4> [saida.h264]\n"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    size_t n = (size_t)ftell(f);
    rewind(f);
    unsigned char *d = malloc(n);
    if (!d || fread(d, 1, n, f) != n) return 1;
    fclose(f);
    PkMp4 m;
    int r = pk_mp4_parse(&m, d, n);
    if (r) { printf("ERRO %d %s\n", r, argv[1]); return 1; }
    printf("%d %.6f %dx%d refs=%d reorder=%d es=%u\n", m.n, (double)m.frame_s, m.w, m.h, m.refs, m.reorder, m.off[m.n]);
    if (argc > 2 && (f = fopen(argv[2], "wb"))) { fwrite(m.es, 1, m.off[m.n], f); fclose(f); }
    /* arquivos cortados nao podem ler fora do buffer nem travar */
    for (size_t k = 0; k < n; k += n / 37 + 1) { PkMp4 t; if (pk_mp4_parse(&t, d, k) == 0) pk_mp4_free(&t); }
    pk_mp4_free(&m);
    free(d);
    return 0;
}
