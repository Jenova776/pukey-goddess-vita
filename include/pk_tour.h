#ifndef PK_TOUR_H
#define PK_TOUR_H

/* Passeio de medicao (so diagnostico): arquivo ux0:data/pukey/passeio -> o jogo passa sozinho pelo prologo, pelas partidas dos
 * niveis 1 a 5 e pela exploracao (vitoria e derrota), com a taxa em 60, e grava ux0:data/pukey/relatorio_fps.txt; no fim roda
 * tambem a medicao do pk_bench e fecha. O arquivo e apagado no inicio e nenhum save e gravado. Conteudo opcional do arquivo =
 * duracao de cada trecho em % (vazio = 100). Sem GL. */
#include <stdint.h>

typedef enum { PK_TOUR_NEWGAME = 0, PK_TOUR_MATCH, PK_TOUR_SCRIPT } PkTourKind;

typedef struct { const char *name; PkTourKind kind; int level; const char *script; float secs; } PkTourSeg;

/* fases dentro de um trecho */
enum { PKT_COMIC = 0, PKT_BOTTLES, PKT_CARDS, PKT_GLASS, PKT_CHEER, PKT_DRAW, PKT_END, PKT_WALK, PKT_SCENE, PKT_PHASES };

typedef struct {
    int      on, seg, gen;      /* gen: muda a cada trecho */
    int      entered;           /* o mundo do trecho ja abriu */
    float    t;                 /* tempo dentro do mundo */
    int      percent;
    uint32_t n[PKT_PHASES];
    double   ms[PKT_PHASES];
    uint32_t worst[PKT_PHASES];
    uint32_t hist[200];         /* quadros por duracao (ms) */
    uint32_t hitches;           /* quadros > 100 ms */
    uint64_t prev;
    char     path[128];
} PkTour;

int  pk_tour_count(void);
const PkTourSeg *pk_tour_seg(const PkTour *t);              /* NULL = acabou */
void pk_tour_begin(PkTour *t, const char *report, int percent, const char *info);
void pk_tour_enter(PkTour *t);                              /* o mundo do trecho abriu */
/* fim de um quadro (relogio em us). 1 = acabou o tempo do trecho */
int  pk_tour_frame(PkTour *t, uint64_t now, int phase);
void pk_tour_next(PkTour *t, const char *why);              /* grava o resultado do trecho e passa ao seguinte */

#endif /* PK_TOUR_H */
