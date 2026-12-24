#ifndef PK_TEXLZ_H
#define PK_TEXLZ_H

/* conv/texlz.bin: tudo o que o motor le do cartao para virar textura, comprimido sem perda (pk_lz4.h). No Vita o cartao entrega ~13 MB/s
 * (medido: 28 MB do worldtex em 2,1 s; 26 MB dos quadros da vitoria em 2,2 s): menos bytes = carga mais curta. Os bytes que saem sao os
 * mesmos de smalltex.bin, worldtex.bin, look.bin e data_out/Tex: o conversor le esses arquivos, comprime e confere um a um
 * ("light_bake ... <saida> TEXLZ <data_out>", segundos). Mudou um deles: gerar de novo. Sem este arquivo o jogo le os outros, como antes.
 * Arquivo: 16 B (magica, versao, entradas, 0), as entradas e os dados. */

#include <stddef.h>
#include <stdint.h>

#define PK_TEXLZ_MAGIC   0x5A4C4B50u   /* "PKLZ" */
#define PK_TEXLZ_VERSION 1u

enum {
    PK_LZ_SMALL = 0,   /* hash da chave do smalltex.bin ("<caminho>@<lado>", "<caminho>#<fatia>@<lado>") */
    PK_LZ_WORLD,       /* hash do caminho, como no worldtex.bin */
    PK_LZ_PKTX,        /* hash do nome relativo a conv/Tex; dados = arquivo inteiro (cabecalho de 24 B junto) */
    PK_LZ_LOOK,        /* PK_LOOKDATA_VERSION << 8 | id; dados = canais separados, cada byte menos o anterior */
};

typedef struct {
    uint32_t hash, kind;
    uint32_t offset, csize, size;   /* csize == size: guardado sem comprimir */
    uint16_t w, h, levels, dxt1;    /* como no PkTexPackEntry; LOOK: levels = canais */
    char     fmt[12];
} PkTexLzEntry;

int  pk_texlz_open(const char *path);   /* 0 = aberto (fica o jogo todo) */
void pk_texlz_close(void);
const PkTexLzEntry *pk_texlz_find(int kind, uint32_t hash);
/* dados descomprimidos (malloc) ou NULL. sliced = na thread de leitura (fatias pequenas) */
uint8_t *pk_texlz_read(const PkTexLzEntry *e, int sliced);
/* tabela do visual por nivel em RGBA8, igual a pk_lookdata_load; NULL = nao tem */
/* dst (cap bytes, alinhado em 4) ou NULL = malloc; devolve onde ficou */
uint8_t *pk_texlz_look(int id, int *w, int *h, uint8_t *dst, size_t cap);

#endif /* PK_TEXLZ_H */
