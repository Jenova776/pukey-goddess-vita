/* Tempo de montar widgets: wload_test <utoc> <global.utoc> <schema.bin> <vezes> /Game/... [...] */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "pk_iostore.h"
#include "pk_uprops.h"
#include "pk_widget.h"

int main(int c, char **v)
{
    static PkIoStore ios, glob;
    static PkSchema s;
    static PkWidgetSys ws;
    if (c < 6 || pk_ios_open(&ios, v[1]) != 0 || pk_ios_open(&glob, v[2]) != 0 || pk_schema_load(&s, v[3], &glob) != 0) return 1;
    for (int i = 5; i < c; i++) {
        clock_t t = clock();
        int n = atoi(v[4]), rc = 0;
        for (int k = 0; k < n; k++) {
            rc |= pk_widget_init(&ws, &s, &ios, NULL, NULL);
            rc |= pk_widget_load(&ws, v[i]);
            pk_widget_free(&ws);
        }
        fprintf(stderr, "%s: rc %d, %.2f ms\n", v[i], rc, (double)(clock() - t) * 1000.0 / CLOCKS_PER_SEC / n);
    }
    return 0;
}
