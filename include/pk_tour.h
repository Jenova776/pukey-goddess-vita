#ifndef PK_TOUR_H
#define PK_TOUR_H

/* Teste automatico (so diagnostico): arquivo ux0:data/pukey/passeio -> o jogo passa sozinho por todos os trechos de k_seg em 720x408, repete tudo
 * em 960x544 (a resolucao so muda na memoria), roda a medicao do pk_bench (tambem nas duas) e fecha. Mede FPS e confere os recursos
 * (pk_proof.h). Grava ux0:data/pukey/relatorio_fps.txt a cada trecho, com as tabelas no fim. O arquivo e apagado no inicio; save, configuracoes
 * e conquistas nao sao gravados. Conteudo opcional: duracao de cada trecho em % (vazio = 100) e " so=A-B" = so os trechos A a B;
 * " uma" = so em 720x408 e sem a medicao detalhada do pk_bench no fim (confere tudo em metade do tempo). Sem GL. */
#include <stdint.h>

typedef enum { PK_TOUR_NEWGAME = 0, PK_TOUR_MATCH, PK_TOUR_SCRIPT } PkTourKind;

/* o que o piloto faz no trecho alem de jogar */
enum { PK_TF_MENU = 1, PK_TF_CARDS = 2, PK_TF_DOOR = 4, PK_TF_KEY = 8, PK_TF_ROOM = 16, PK_TF_SEARCH = 32 /* comeca numa busca salva */, PK_TF_SOUL = 64 /* 3 almas nos pontos */, PK_TF_HELP = 128 /* botoes "?" */ };
typedef struct { const char *name; PkTourKind kind; int level; const char *script; float secs; int flags; } PkTourSeg;
#define PK_TOUR_PASSES 2
#define PK_TOUR_MAX 32

/* fases dentro de um trecho */
enum { PKT_COMIC = 0, PKT_BOTTLES, PKT_CARDS, PKT_GLASS, PKT_CHEER, PKT_DRAW, PKT_END, PKT_WALK, PKT_SCENE, PKT_PHASES };

typedef struct {
    int      on, seg, gen;      /* gen: muda a cada trecho */
    int      pass, first, last; /* pass 0 = 720x408, 1 = 960x544 */
    int      npass;             /* 1 = so 720x408 (" uma") */
    float    fps[PK_TOUR_PASSES][PK_TOUR_MAX];   /* 0 = nao medido */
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
    char     note[96];          /* linha extra do trecho (memoria) */
} PkTour;

int  pk_tour_count(void);
const PkTourSeg *pk_tour_seg(const PkTour *t);              /* NULL = acabou */
void pk_tour_begin(PkTour *t, const char *report, const char *opt);
const char *pk_tour_res(int pass);                          /* "720x408" ou "960x544" */
void pk_tour_out(PkTour *t, const char *s);                 /* uma linha no relatorio e no log */
void pk_tour_enter(PkTour *t);                              /* o mundo do trecho abriu */
/* fim de um quadro (relogio em us). 1 = acabou o tempo do trecho */
int  pk_tour_frame(PkTour *t, uint64_t now, int phase);
void pk_tour_next(PkTour *t, const char *why);              /* grava o resultado do trecho e passa ao seguinte (ou a outra resolucao) */
void pk_tour_tables(PkTour *t, const char *why);            /* FPS lado a lado e recursos conferidos; chamada no fim ou se o teste for interrompido */

#endif /* PK_TOUR_H */
