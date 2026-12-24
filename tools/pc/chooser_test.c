/* Teste da ChooserTable no PC: chooser_test <utoc> <global.utoc> <schema.bin> /Game/...CT <tag> <alcool> <nivel> <mult10>
 * Imprime as tabelas e o asset escolhido (e as saidas OutputFloatColumn). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_chooser.h"

typedef struct { double alcohol, level, mult10; } Ctx;

static int get(void *u, int ctx, const char *prop, double *out)
{
    const Ctx *c = (const Ctx *)u;
    (void)ctx;
    if (!strcmp(prop, "AlcoholCurrent")) *out = c->alcohol;
    else if (!strcmp(prop, "CurrentGameLevel")) *out = c->level;
    else if (!strcmp(prop, "bIsMultipleOfTenRound")) *out = c->mult10;
    else return -1;
    return 0;
}

static void set(void *u, int ctx, const char *prop, double v)
{
    (void)u;
    printf("  saida: contexto %d.%s = %g\n", ctx, prop, v);
}

int main(int argc, char **argv)
{
    if (argc < 9) { fprintf(stderr, "uso: chooser_test <utoc> <global.utoc> <schema.bin> /Game/...CT <tag> <alcool> <nivel> <mult10>\n"); return 1; }
    PkIoStore ios, g;
    if (pk_ios_open(&ios, argv[1]) != 0 || pk_ios_open(&g, argv[2]) != 0) return 1;
    PkSchema s;
    if (pk_schema_load(&s, argv[3], &g) != 0) return 1;
    PkChooser c;
    if (pk_chooser_load(&c, &s, &ios, argv[4]) != 0) { fprintf(stderr, "falhou\n"); return 1; }
    for (int i = 0; i < c.nt; i++) {
        const PkChooserTable *t = &c.t[i];
        printf("[%d] %s: %d linhas, %d colunas, fallback %s\n", i, t->name, t->nres, t->ncols,
               t->fallback.path[0] ? t->fallback.path : "-");
        for (int k = 0; k < t->ncols; k++)
            printf("   col %d tipo %d ctx %d '%s' linhas %d (all %d dir %d exact %d)\n", k, t->cols[k].type, t->cols[k].ctx,
                   t->cols[k].prop, t->cols[k].nrows, t->cols[k].match_all, t->cols[k].dir, t->cols[k].exact);
    }
    Ctx cx = { atof(argv[6]), atof(argv[7]), atof(argv[8]) };
    PkChooserCtx ctx = { argv[5], &cx, get, set };
    const char *r = pk_chooser_eval(&c, &ctx);
    printf("tag %s alcool %g nivel %g mult10 %g -> %s\n", argv[5], cx.alcohol, cx.level, cx.mult10, r ? r : "(nada)");
    pk_chooser_free(&c);
    return 0;
}
