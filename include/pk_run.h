#ifndef PK_RUN_H
#define PK_RUN_H

/* As tres formas de "Continuar" depois de um final (snapshots do PkSave) e os campos que usam PkSave.reserved.
 *
 * BCS_PlayerProgressSubsystem: LastBattleSnapshot +0x1c0 (0x144e08260, chamado ao iniciar o jogo principal, ainda com a fase
 * de busca ativa: por isso a busca dele vale quando a partida veio dela), RetryFromSearchSnapshot +0x1c8.
 * ResetProgressForNewGame 0x144e106f0 (moedas, +0x238, e OneNightCount, +0x260, sobrevivem); RetryFromPreviousSearch
 * 0x144e0f870; GetRetryOpenLevelOptions = "From=Continue?" (busca), "" (ultima batalha ou desafio) ou "From=NewGame?". */
#include <stdint.h>

#include "pk_save.h"

/* indices em PkSave.reserved / PkMainGame.save_res (0 = padrao) */
enum {
    PKR_FLAGS = 0,        /* PKR_F_* */
    PKR_ACHIEVEMENTS,     /* bit n = TROPHY_n (registro local) */
    PKR_RUN_ALCOHOL,      /* RunAlcoholConsumed (save +0x1dc) */
    PKR_SRCH_TOTAL,       /* buscas no inicio da fase (RetryFromPreviousSearch repoe) */
    PKR_CH_BGM            /* ChallengeBGMGameLevel (+0x1e4) */
};
#define PKR_F_FIRST_HELP 1u   /* SeenFirstPlayHelp (save +0x17a) */
#define PKR_F_LEVEL_HELP 2u   /* SeenLevelHelp (+0x17b) */
#define PKR_F_CHALLENGE  4u   /* bHasPressedChallengeButton (+0x1b0) */

enum { PK_RETRY_NONE = 0, PK_RETRY_SEARCH, PK_RETRY_BATTLE };
enum { PK_FROM_NEWGAME = 0, PK_FROM_CONTINUE, PK_FROM_NONE };   /* opcao do OpenLevel */

typedef struct {
    PkSave last_battle, search;
    int    has_battle, has_search;
    int    mode;                 /* PK_RETRY_* pedido pelo script do final */
} PkRetry;

/* inicio do jogo principal: LastBattleSnapshot */
void pk_run_battle(PkRetry *r, const PkSave *cur);
/* RetryFromSearchOnRetry / RetryFromPreviousSearchOnRetry (altera 'cur') / RetryFromLastBattleOnRetry */
void pk_run_retry_search(PkRetry *r, const PkSave *cur);
int  pk_run_retry_previous(PkRetry *r, PkSave *cur);   /* 1 = cur mudou */
void pk_run_retry_battle(PkRetry *r);
/* ResetProgressForNewGame: devolve PK_FROM_* e zera o pedido. challenge = save do Modo Desafio */
int  pk_run_reset(PkRetry *r, PkSave *cur, int challenge);
/* save novo do Modo Desafio (StartChallengeFromTitle 0x144e0e010) a partir do save normal */
void pk_run_challenge(PkSave *out, const PkSave *base);

#endif /* PK_RUN_H */
