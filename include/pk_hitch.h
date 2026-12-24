#ifndef PK_HITCH_H
#define PK_HITCH_H

/* Medidor de engasgos (so Vita): divide o quadro em etapas, soma as leituras do IoStore feitas pela thread principal e
 * escreve no log os quadros longos ("[ENGASGO] ...", ate 150 por sessao) e a media das etapas no [PERF].
 * Custo por quadro: algumas leituras do relogio. */

#include <stdint.h>

typedef enum {
    PK_HP_LOGIC = 0,   /* entrada, scripts, jogo principal, layout da UI, carga de telas */
    PK_HP_VIDEO,       /* abrir/trocar/ler o quadro do video */
    PK_HP_WORLD,       /* cena + pos-processo (inclui a espera da GPU que o vitaGL faz ao abrir uma cena) */
    PK_HP_UI,
    PK_HP_SWAP,        /* troca de buffers: espera da GPU / do vsync */
    PK_HP_COUNT
} PkHitchPhase;

void     pk_hitch_mark(PkHitchPhase ended);   /* a etapa 'ended' acaba agora */
void     pk_hitch_frame(void);                /* fim do quadro */
void     pk_hitch_reset(void);                /* volta de um trecho sem medicao (titulo, carga): o quadro recomeca agora */
void     pk_hitch_perf(void);                 /* linha com as medias desde a ultima chamada */
uint64_t pk_hitch_now(void);
void     pk_hitch_read(const void *ios, uint32_t toc_index, uint32_t bytes, uint64_t t0);

#endif /* PK_HITCH_H */
