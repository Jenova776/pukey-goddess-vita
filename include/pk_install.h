#ifndef PK_INSTALL_H
#define PK_INSTALL_H

#include <stdint.h>

/* Conferencia da instalacao antes de ligar o vitaGL: arquivos do jogo (Paks), pasta conv/ e libshacccg.suprx. Sem GL; a
 * tela de aviso e desenhada com pk_bmfont. No PC (tools/pc/install_test.c) le uma pasta comum. */
enum { PK_INST_MISSING, PK_INST_SIZE, PK_INST_IOERR, PK_INST_BAD };
enum { PK_INST_PAKS = 1, PK_INST_CONV = 2, PK_INST_SHACC = 4 };   /* o que explicar embaixo da lista */
#define PK_INST_MAX 14

typedef struct {
    char     path[96];    /* como mostrar (com ux0:data/pukey/) */
    int      kind, hard;  /* hard = sem isso o jogo nao abre */
    int64_t  have, want;
    unsigned err;
} PkInstItem;

typedef struct {
    PkInstItem it[PK_INST_MAX];
    int n, hard, groups;
    char optional[200];   /* arquivos opcionais ausentes (so log) */
    uint32_t sig;         /* assinatura do conjunto de avisos (para nao repetir um aviso ja aceito) */
} PkInstall;

/* dir = PK_DATA_DIR; fake = lista de pedacos de caminho separados por espaco, tratados como ausentes (diagnostico) ou NULL */
void pk_install_check(PkInstall *in, const char *dir, const char *fake);
void pk_install_add(PkInstall *in, const char *path, int kind, int hard, int group);
/* desenha a tela inteira (960x544, 0xAABBGGRR) */
void pk_install_draw(const PkInstall *in, uint32_t *fb, int stride);

#endif
