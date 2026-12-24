/* Segmentos de quebra de linha de cada linha da entrada padrao, separados por '|' (ver tools/linebreak_check.py).
 * Uso: lb_test [arquivo.words] < textos.txt */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_linebreak.h"

int main(int argc, char **argv)
{
    static char line[65536];
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        if (!f) { fprintf(stderr, "sem %s\n", argv[1]); return 1; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *w = (char *)calloc(1, (size_t)n + 1);
        if (!w || fread(w, 1, (size_t)n, f) != (size_t)n) return 1;
        fclose(f);
        pk_lb_set_thai_words(w);
    }
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        for (const char *p = line; *p;) {
            size_t vis, n = pk_lb_segment(p, &vis);
            if (!n) break;
            if (p != line) putchar('|');
            fwrite(p, 1, n, stdout);
            p += n;
        }
        putchar('\n');
    }
    return 0;
}
