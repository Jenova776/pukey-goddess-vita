#ifndef PK_BENCH_H
#define PK_BENCH_H

/* Medicao de desempenho no aparelho (so diagnostico): arquivo ux0:data/pukey/bench -> o jogo entra sozinho na partida
 * (Continuar), mede cada etapa do desenho em 2 vistas, grava "[BENCH]" no log e fecha. O arquivo e apagado no inicio e
 * nada e salvo. Os tempos incluem a espera da GPU (glFinish). */
#include <stdint.h>

enum {
    BF_NOPOST = 1, BF_NODOF = 2, BF_NOBLOOM = 4, BF_NODRUNK = 8,   /* pos-processo */
    BF_NOOUTLINE = 16, BF_NOLIT = 32, BF_NOCUT = 64, BF_NOBLEND = 128, BF_NOMESH = 256,   /* cena */
    BF_SMALL = 512,                                                /* cena em 480x272 (so com BF_NOPOST) */
    BF_LOOK3 = 1024, BF_NOVIDEO = 2048, BF_LOOK2 = 4096, BF_LOOK4 = 8192,
    BF_NOVIS = 1 << 18,                                            /* malhas inteiras em vez das listas por celula (pk_vis) */
    BF_UIFULL = 1 << 20,                                           /* interface sem os recortes do pk_uimask */
    BF_PART = 1 << 21,                                             /* so redesenha os retangulos que mudaram (pk_dirty) */
    BF_LOW = 16384,                                                /* cena 3D em 720x408 */
    BF_CACHE = 32768, BF_SAME = 65536                              /* cena fixa guardada; quadro repetido (as outras medem sem) */
};
#define PK_BENCH_STAGES 14   /* 0 = cena; 1 + P_* = passe do pk_post; 13 = visual por nivel */

typedef struct {
    int      on;             /* medindo */
    unsigned flags;          /* o que esta desligado neste quadro */
    int      stages;         /* 1 = glFinish e tempo por passe */
    uint64_t t;
    uint32_t us[PK_BENCH_STAGES];
    int      idx, frames;
    uint64_t start;
    uint64_t cpu, gpu, ui;
    int      clocks;
} PkBench;

extern PkBench g_bench;
extern const char *g_bench_report;       /* NULL ou o arquivo que tambem recebe os resultados */

void pk_bench_start(void);
void pk_bench_mark(int stage);           /* fim de uma etapa (so com stages) */
int  pk_bench_view(void);                /* 0 partida, 1 salao */
/* fim do quadro; tempos em us. 1 = acabou tudo */
int  pk_bench_frame(uint32_t cpu, uint32_t gpu, uint32_t ui, int draws, int tris);

#endif /* PK_BENCH_H */
