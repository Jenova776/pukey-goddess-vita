/* text_test <utoc> <lang> [chave...] : carrega os textos e imprime algumas chaves */
#include <stdio.h>

#include "pk_iostore.h"
#include "pk_text.h"

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    PkIoStore ios;
    if (pk_ios_open(&ios, argv[1]) != 0) return 1;
    PkText t;
    if (pk_text_load(&t, &ios, argv[2]) != 0) return 1;
    for (int i = 3; i < argc; i++) {
        const char *s = pk_text_get(&t, argv[i]);
        printf("%s = %s\n", argv[i], s ? s : "(nao encontrado)");
    }
    pk_text_free(&t);
    pk_ios_close(&ios);
    return 0;
}
