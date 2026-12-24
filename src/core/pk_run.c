/* Snapshots de "Continuar" depois de um final (regras em pk_run.h) */
#include "pk_run.h"

#include <string.h>

#define CHALLENGE_COINS 300   /* BCS_MainGameRuleDataAsset.ChallengeInitialCoins (+0xe0) */

/* XP, dificuldade, OneNight, finais, dicas, quadros e ajudas vistas nunca voltam atras */
static void keep(PkSave *to, const PkSave *cur)
{
    to->total_xp = cur->total_xp;
    to->difficulty = cur->difficulty;
    to->fam_rule_seen = cur->fam_rule_seen;
    to->endings_mask = cur->endings_mask;
    to->tips_mask = cur->tips_mask;
    to->tips_seen = cur->tips_seen;
    to->paintings_mask = cur->paintings_mask;
    memcpy(to->skill_seen, cur->skill_seen, sizeof(to->skill_seen));
    to->one_night = cur->one_night;
    to->reserved[PKR_FLAGS] = cur->reserved[PKR_FLAGS];
    to->reserved[PKR_ACHIEVEMENTS] = cur->reserved[PKR_ACHIEVEMENTS];
}

void pk_run_battle(PkRetry *r, const PkSave *cur)
{
    r->last_battle = *cur;
    r->has_battle = 1;
}

void pk_run_retry_search(PkRetry *r, const PkSave *cur)
{
    r->has_search = cur->srch_on != 0;
    if (r->has_search) r->search = *cur;
    r->mode = r->has_search ? PK_RETRY_SEARCH : PK_RETRY_NONE;
}

int pk_run_retry_previous(PkRetry *r, PkSave *cur)
{
    if (!r->has_battle || !r->last_battle.srch_on) {
        r->mode = PK_RETRY_BATTLE;
        return 0;
    }
    r->search = r->last_battle;
    if (r->search.reserved[PKR_SRCH_TOTAL]) r->search.srch_left = (int32_t)r->search.reserved[PKR_SRCH_TOTAL];
    r->has_search = 1;
    r->mode = PK_RETRY_SEARCH;
    PkSave n = r->search;
    keep(&n, cur);
    n.reserved[PKR_RUN_ALCOHOL] = cur->reserved[PKR_RUN_ALCOHOL];
    n.endings_run = cur->endings_run;
    *cur = n;
    return 1;
}

void pk_run_retry_battle(PkRetry *r) { r->mode = PK_RETRY_BATTLE; }

void pk_run_challenge(PkSave *out, const PkSave *base)
{
    PkSave b = *base;
    pk_save_default(out);
    keep(out, &b);
    out->difficulty = 1;
    out->coins = CHALLENGE_COINS;
    out->game_level = 5;
    out->fam_won_once = 1;
}

int pk_run_reset(PkRetry *r, PkSave *cur, int challenge)
{
    int mode = r->mode, from;
    PkSave n;
    r->mode = PK_RETRY_NONE;
    if (challenge) {
        pk_run_challenge(&n, cur);
        from = PK_FROM_NONE;
    } else if ((mode == PK_RETRY_SEARCH && r->has_search) || (mode == PK_RETRY_BATTLE && r->has_battle)) {
        n = mode == PK_RETRY_SEARCH ? r->search : r->last_battle;
        keep(&n, cur);
        if (mode == PK_RETRY_BATTLE) n.srch_on = 0;
        from = mode == PK_RETRY_SEARCH ? PK_FROM_CONTINUE : PK_FROM_NONE;
    } else {
        pk_save_default(&n);
        keep(&n, cur);
        n.coins = cur->coins;
        from = PK_FROM_NEWGAME;
    }
    n.reserved[PKR_RUN_ALCOHOL] = 0;
    *cur = n;
    return from;
}
