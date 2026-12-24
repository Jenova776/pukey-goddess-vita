#ifndef PK_TRICK_H
#define PK_TRICK_H

/* Cartas de truque (DA_SkillItemV2_*) e regras da Fam (DA_FamSkillItem_*), sem GL: efeitos lidos dos assets
 * (BP_SkillEffect_* por rank, BCS_FamSkillAbility_*) e aplicados como no executavel. Origem e enderecos no cabecalho de
 * src/core/pk_trick.c. A maquina de estados da tela fica em pk_maingame.c. */

#include <stdint.h>

#include "pk_uprops.h"
#include "pk_widget.h"
#include "pk_zen.h"

struct PkMainGame;

/* BP_SkillEffect_* usados pelas cartas */
enum {
    PKT_NONE = 0, PKT_CHECK, PKT_TWICE_PLAYER, PKT_TWICE_FAM, PKT_MULT_GLASS, PKT_REMOVE_GLASS, PKT_COIN_FLIP,
    PKT_REDUCE_RESULT, PKT_ADD_ALCOHOL, PKT_ADD_ALCOHOL_MAX, PKT_ADD_DRAW, PKT_ADD_DRAW_ALCOH, PKT_GIVE_DELTA,
    PKT_CLEAR_CARDS, PKT_CHANGE_OTHERS, PKT_OFFSET_RESULT, PKT_KIND_COUNT
};
#define PKT_MAX_EFF 4
typedef struct {
    uint8_t kind;
    uint8_t after;          /* bActivateAfterSkillMovie */
    uint8_t intermediate;   /* AddDrawCard.Intermediate: direto na mao */
    uint8_t ncard;
    int16_t value;          /* Value / RotateSpeedPercent */
    int16_t pct;            /* RandomPercent / RandomAdditionlalChance (padrao 100 / 0) */
    float   mult;           /* AlcoholMultiplier / Multiply */
    int16_t card[3];        /* SkillItemID das cartas citadas */
} PkTrickEff;

/* BCS_FamSkillAbility_* */
enum {
    PKFR_NONE = 0, PKFR_GLASS_ALC, PKFR_COIN, PKFR_DRAW_MOD, PKFR_RESTRICT, PKFR_LOCK_TYPE, PKFR_SEAL_RANDOM, PKFR_CHANGE_ALL,
    PKFR_REPLACE_RANDOM, PKFR_FAM_INVERT, PKFR_OVERKILL_ONLY, PKFR_PLAYER_MAX_DOWN, PKFR_ASTAKILA, PKFR_UNKNOWN
};
#define PKFR_MAX_EFF 4
#define PKFR_MAX_RULES 4
#define PKFR_MAX_LIST 8
typedef struct {
    uint8_t kind;
    float   mag;                         /* EventMagnitude */
    /* BCS_DrinkDrawModifier */
    float   special_mult;
    uint8_t ignore_min_rate, nrules, nallow, ntemp, nrepl;
    struct { uint8_t src_type, src_strong, require_unlocked; int src, dst, rate; } rule[PKFR_MAX_RULES];
    int16_t allow[PKFR_MAX_LIST], temp[PKFR_MAX_LIST];
    /* BCS_TrickUseRestriction */
    uint8_t below_fam, lock_first;
    float   req_mult;
    int     coin_cost, req_add;
    int16_t repl[PKFR_MAX_LIST];          /* ReplacementCandidates (SkillItemID) */
} PkFamEff;

typedef struct { uint8_t random_pair, scaling; int a, b; float weight; int cost; } PkFamCombo;   /* a, b = indices */
#define PKT_MAX_COMBOS 16

/* DiscardMode / PlayCardUseAnim / moeda: telas (src/core/pk_trickui.c) */
typedef struct PkTrickFx PkTrickFx;

typedef struct {
    /* tags de efeito e efeitos pendentes do turno */
    uint8_t  twice_player, twice_fam, skip_player;
    uint8_t  nres;                       /* DrinkResultEffects do jogador, na ordem */
    struct { uint8_t kind; float mult; int16_t skill; } res[4];
    int16_t  doping[4];                  /* SkillItemID: 1 carta por copo no proximo gole */
    uint8_t  ndoping, ndraw;
    struct { uint8_t replace, n; int16_t card[6]; } draw[8];   /* DrawCardEffects */
    int      alc_max_add;                /* PlayerProgress +0x240 */
    int      max_down;                   /* MainGameSubsystem +0x644 */
    uint8_t  max_down_done;              /* regra 17: ja avaliada no turno */
    uint8_t  after_cheer_done;
    uint8_t  used_rank[256];             /* rank com que cada SkillItemID foi usado (+0x328) */
    uint8_t  used_count[256];
    int      use_rank;                   /* rank da carta em uso */
    /* copo escolhido por uma carta (antes do video; efeito no fim dele) */
    uint8_t  sel_kind;                   /* PKT_CHECK/MULT_GLASS/REMOVE_GLASS/COIN_FLIP ou 0 */
    int      sel_glass;
    const PkTrickEff *sel_eff;
    float    fx_t;
    int      fx_step;
    int      coin_front;                 /* -1 ainda girando */
    /* regras da Fam ativas: indices em fam_skills[] */
    int      fam[2], sug[2];
    int      sug_cost;                   /* -1 = custo da tabela */
    int      changes;                    /* trocas nesta sugestao */
    int      gauge_excess, gauge_mult;
    float    gain_mult;
    int      astakila;                   /* 1 = DA_Drink com bAlcoholFollowsBartender segue a Fam */
    int      astakila_alc;
    uint8_t  invert, overkill_only, sealed_on_cheer;
    int      lock_type;                  /* SkillItemID liberado ou -1 */
    int      req_add;
    float    req_mult;
    int      raw_alc[32];                /* Alcohol original de gs->drinks[] */
    uint8_t  raw_ok;
    uint32_t bad;                        /* bits de tipos ja avisados */
    PkTrickFx *fx;
} PkTrickState;

/* ---- leitura */
int  pkt_eff_load(struct PkMainGame *m, const PkZenPackage *z, int export_index, PkTrickEff *out);
int  pkt_fam_eff_load(struct PkMainGame *m, const PkZenPackage *z, uint32_t export_index, PkFamEff *out);

/* ---- rodada e turno */
void pkt_reset_round(struct PkMainGame *m);          /* GA Start / RestartMainGame */
void pkt_end_turn(struct PkMainGame *m);             /* Event.Turn.End + AddCurrentTurn */
int  pkt_raw_alcohol(const struct PkMainGame *m, int drink_index);

/* ---- uso de uma carta (indice no catalogo, rank efetivo). phase 0 = ao usar, 1 = depois do video. Retorna 1 se
 * precisa escolher um copo antes do video (sel_kind). */
int  pkt_activate(struct PkMainGame *m, int skill_idx, int rank, int phase);
int  pkt_glass_ok(const struct PkMainGame *m, int glass);   /* copo que a carta pendente aceita */
int  pkt_glass_begin(struct PkMainGame *m);                 /* 0 = nenhum copo serve */
/* efeito no copo escolhido, depois do video: chamar a cada quadro ate devolver 1 */
int  pkt_glass_tick(struct PkMainGame *m, float dt, int confirm);

/* moeda (WB_CoinFlip / WB_CoinFlipResult). tick: -1 girando, 0 coroa, 1 cara (com confirm) */
void pkt_coin_open(struct PkMainGame *m, int speed_pct);
int  pkt_coin_tick(struct PkMainGame *m, float dt, int confirm);
void pkt_coin_result(struct PkMainGame *m, int front);
void pkt_coin_close(struct PkMainGame *m);
PkWidgetSys *pkt_coin_view(const struct PkMainGame *m);   /* tela aberta ou NULL */

/* PlayCardUseAnim 0x144d40310 (0,3 s) sobre a tela de cartas aberta; WB_Common_TrickCancelButton (1 = cancelar) */
void pkt_use_begin(struct PkMainGame *m, int card);
int  pkt_use_tick(struct PkMainGame *m, float dt);
void pkt_cancel_open(struct PkMainGame *m);
int  pkt_cancel_tick(struct PkMainGame *m, float dt);
void pkt_cancel_close(struct PkMainGame *m);
int  pkt_overuse(const struct PkMainGame *m);   /* TrickOveruse 0x144df0120 */
void pkt_ui_free(struct PkMainGame *m);

/* ---- mao */
int  pkt_add_card(struct PkMainGame *m, int skill_id, int over_limit);   /* 0 ok */
void pkt_change_all(struct PkMainGame *m);           /* 0x144e082f0 */
int  pkt_drink_skill(struct PkMainGame *m, int drink_index);   /* 0x144dc3400: indice em skills[] ou -1 */
/* cartas do DrawCard (indice em skills[] + DrinkID de origem ou -1); troca a mao se houver ReplaceHand */
int  pkt_draw_list(struct PkMainGame *m, int *skills, int *drinks, int max, int *replaced);

/* ---- brinde (0x144da9b50) */
int  pkt_drink_player(struct PkMainGame *m, const int *alc, int n, int commit);   /* soma final; commit aplica tudo */
int  pkt_drink_fam(struct PkMainGame *m, const int *alc, int n, int commit);
int  pkt_would_bust_player(struct PkMainGame *m, const int *alc, int n);
void pkt_after_both_drank(struct PkMainGame *m, int player_sum, int fam_sum);     /* regra 17 */
const char *pkt_after_cheer_script(struct PkMainGame *m, int *rank);              /* 0x144df4360: 1x por turno */

/* ---- regras da Fam */
int  pkt_fam_pick(struct PkMainGame *m);             /* 0x144df6c00: preenche tr.sug/sug_cost; <0 nada */
int  pkt_fam_cost(const struct PkMainGame *m);       /* 0x144df1400 */
void pkt_fam_apply(struct PkMainGame *m);            /* 0x144deb9c0 */
void pkt_fam_clear(struct PkMainGame *m);
void pkt_fam_deck_mod(struct PkMainGame *m);         /* recalcula Alcohol das bebidas e dos copos na mesa */
void pkt_gauge_add(struct PkMainGame *m, int drinks);
void pkt_gauge_reset(struct PkMainGame *m);
int  pkt_fam_compatible(const struct PkMainGame *m, int a, int b);
int  pkt_fam_available(const struct PkMainGame *m, int i);
const PkFamEff *pkt_fam_eff(const struct PkMainGame *m, int kind);   /* efeito ativo desse tipo ou NULL */
int  pkt_cutin(const struct PkMainGame *m);

#endif /* PK_TRICK_H */
