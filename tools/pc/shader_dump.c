/* Extrai os grupos de shaders (chunks tipo 9, ShaderCode) para analise no PC.
 * uso: shader_dump <utoc> <lista.txt> <pasta>   lista: "<id 24 hex> <tamanho descomprimido>" por linha (tools/shader_lib.py) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pk_iostore.h"
#include "pk_oodle.h"

int main(int argc, char **argv)
{
    static PkIoStore ios;
    if (argc < 4 || pk_ios_open(&ios, argv[1]) != 0) { fprintf(stderr, "uso: shader_dump <utoc> <lista> <pasta>\n"); return 1; }
    FILE *l = fopen(argv[2], "r");
    if (!l) return 1;
    char hex[64];
    unsigned usize;
    int ok = 0, bad = 0;
    while (fscanf(l, "%63s %u", hex, &usize) == 2) {
        uint64_t id = 0;
        for (int i = 7; i >= 0; i--) {
            unsigned b = 0;
            sscanf(hex + i * 2, "%2x", &b);
            id = id << 8 | b;
        }
        uint32_t c = 0;
        while (c < ios.chunk_count && (ios.chunks[c].id != id || ios.chunks[c].type != 9)) c++;
        uint8_t *src = NULL, *dst = calloc(1, usize + PK_OODLE_SAFE_SPACE);
        size_t n = 0;
        int r = c < ios.chunk_count && dst ? pk_ios_read_all(&ios, c, &src, &n) : -1;
        if (r == 0) {
            if (n == usize) memcpy(dst, src, n);
            else r = pk_oodle_decompress(src, n, dst, usize) == (int)usize ? 0 : -2;
        }
        if (r == 0) {
            char p[512];
            snprintf(p, sizeof(p), "%s/%.16s.grp", argv[3], hex);
            FILE *f = fopen(p, "wb");
            if (f) { fwrite(dst, 1, usize, f); fclose(f); ok++; }
        } else { printf("grupo %s: erro %d (%zu bytes)\n", hex, r, n); bad++; }
        free(src);
        free(dst);
    }
    fclose(l);
    printf("%d grupos extraidos, %d erros\n", ok, bad);
    pk_ios_close(&ios);
    return bad != 0;
}
