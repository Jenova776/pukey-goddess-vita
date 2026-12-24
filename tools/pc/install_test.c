/* Tela de instalacao incompleta. Uso: install_test <pasta (Paks, conv)> <saida.ppm> [pedacos de caminho a fingir ausentes] [bad] */
#include <stdio.h>
#include <stdlib.h>

#include "pk_install.h"

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    static PkInstall in;
    static uint32_t fb[960 * 544];
    pk_install_check(&in, argv[1], argc > 3 ? argv[3] : NULL);
    if (argc > 4) pk_install_add(&in, "ux0:data/pukey/conv/schema.bin", PK_INST_BAD, 1, PK_INST_CONV);
    printf("%d itens, obrigatorio %d, grupos %d, opcionais:%s\n", in.n, in.hard, in.groups, in.optional);
    for (int i = 0; i < in.n; i++) printf("  %s tipo %d\n", in.it[i].path, in.it[i].kind);
    pk_install_draw(&in, fb, 960);
    FILE *f = fopen(argv[2], "wb");
    if (!f) return 1;
    fprintf(f, "P6\n960 544\n255\n");
    for (int i = 0; i < 960 * 544; i++) { fputc(fb[i] & 255, f); fputc(fb[i] >> 8 & 255, f); fputc(fb[i] >> 16 & 255, f); }
    fclose(f);
    return 0;
}
