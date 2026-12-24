#ifndef PK_SOUL_H
#define PK_SOUL_H

/* Almas e chaves da exploracao (BCS_SoulSubsystem + DA_Soul_* / DA_KeyItem_*), sem GL.
 *
 * Origem (executavel):
 *  - padroes do DA: ctor 0x144d11fa0 (Category 1 Common, DrawWeight 1, AppearOn 0, MinGameLevel 1, CoinGained x1);
 *  - elegibilidade 0x144e2f600; sorteio 0x144e2a3f0 -> 0x144e2c080 (FRandomStream; series 0x144e2f820);
 *  - custo 0x144e2d9e0; AcquireSoul 0x144e293e0; GrantKeyItem 0x144e2e240; passivos 0x144e32490 (efeito x contagem,
 *    menos as almas citadas em SupersedesSoulIDs de outra ja obtida); BeginRound 0x144e29b90 (NextRoundEffect das
 *    pendentes, 0x144e36190); ResetRunState 0x144e344b0;
 *  - avanco de nivel 0x144e35b20/0x144e2e820; KeyItemsReturnedOnWin 0x144e2b060; KeyItemSpitOnWin 0x144e35de0. */

#include <stdint.h>

#include "pk_iostore.h"
#include "pk_uprops.h"

#define PK_SOUL_MAX    64
#define PK_SOUL_REFS   6
#define PK_SOUL_PEND   8
#define PK_SOUL_RECENT 5
#define PK_SOUL_SPOTS  34       /* EBCS_SearchModeInteractPointID 0..33 */
#define PK_KEY_MAX     4

enum { PK_SOUL_UNIQUE = 0, PK_SOUL_COMMON = 1, PK_SOUL_SPECIAL = 2 };
enum { PK_REF_DRINK = 0, PK_REF_SKILL = 1 };

typedef struct {
    char     id[32], series[32], tip[24], asset[40];   /* asset = "DA_Soul_Unique_Ice01" */
    uint32_t hash;                                  /* FNV-1a do SoulID (chave no save) */
    char     name[48], desc[48], sub[48], accept[48], yes[48], no[48];   /* chaves de texto */
    char     icon[112], menu_icon[112], script[112];
    uint8_t  enabled, category, appear, guaranteed;
    int      coin, weight, min_level, wins, special_drinks, rank_to;
    uint8_t  level[8], nlevel, fixed[8], nfixed;
    char     req[PK_SOUL_REFS][32], sup[PK_SOUL_REFS][32];
    int      nreq, nsup;
    int      drink[PK_SOUL_REFS], ndrink, skill[PK_SOUL_REFS], nskill, key[PK_KEY_MAX], nkey;
    int      p_alc, p_free, p_hand;                 /* PassiveEffect */
    float    n_coin;                                /* NextRoundEffect */
    int      n_free, n_alc, n_off, n_draw;
    int      card[PK_SOUL_REFS], card_w[PK_SOUL_REFS], ncard;
    int      boost[PK_SOUL_REFS], nboost;
    float    boost_x[PK_SOUL_REFS];
} PkSoulDef;

typedef struct {
    char id[32], name[48], desc[48], icon[112], path[112];
    int  enabled, spot, drink[PK_SOUL_REFS], ndrink, grant_skill;
} PkKeyDef;

typedef struct {
    void *user;
    int  (*ref)(void *user, int kind, const char *path);        /* '/Game/...' -> DrinkID / SkillItemID ou -1 */
    void (*unlock_drink)(void *user, int drink_id);             /* 0x144e136c0 */
    void (*rank_up)(void *user, int skill_id, int rank);        /* 0x144e12b50: max(atual, rank) */
} PkSoulHost;

/* dados do nivel/progresso usados no sorteio */
typedef struct {
    int     level, level_wins, special_drinks;
    int     drop_count, unique_rate;
    uint8_t spot[8];
    int     nspot;
    uint32_t tips;              /* AcquiredTipIDs (bits de pk_tip_find), para RequiredTipID */
} PkSoulCtx;

typedef struct {
    PkSoulHost host;
    PkSoulDef  *def;            /* PK_SOUL_MAX */
    int         ndef;
    PkKeyDef    key[PK_KEY_MAX];
    int         nkey;
    uint32_t    ld_file;   /* carga em partes (pk_soul_init_step) */
    int         ld_keys;
    /* estado da partida */
    int         count[PK_SOUL_MAX];
    uint32_t    owned, ever;    /* bit = indice em key[] */
    uint32_t    returned_now, spit_now;     /* +0xe8 / +0xf8: chaves dadas pela vitoria atual */
    int         approved;       /* +0x31a ApproveLevelAdvance */
    int         recent[PK_SOUL_RECENT], nrecent;    /* mais nova no fim */
    int         pend[PK_SOUL_PEND], npend;
    int         assign[PK_SOUL_SPOTS];      /* alma + 1 por ponto */
    /* totais */
    int         p_alc, p_free, p_hand;
    int         r_alc, r_free, r_off;
    float       r_coin;
    int         rboost[PK_SOUL_PEND], nrboost;
    float       rboost_x[PK_SOUL_PEND];
} PkSoulSys;

int  pk_soul_init_begin(PkSoulSys *ss, const PkSoulHost *host);
int  pk_soul_init_step(PkSoulSys *ss, PkSchema *s, PkIoStore *ios, int max);   /* 1 = falta, 0 = pronto, < 0 = erro */
int  pk_soul_init(PkSoulSys *ss, PkSchema *s, PkIoStore *ios, const PkSoulHost *host);
void pk_soul_free(PkSoulSys *ss);
void pk_soul_reset(PkSoulSys *ss);                          /* ResetRunState */
int  pk_soul_find(const PkSoulSys *ss, const char *id);
int  pk_soul_find_hash(const PkSoulSys *ss, uint32_t hash);
int  pk_soul_find_asset(const PkSoulSys *ss, const char *path);   /* "/Game/.../DA_Soul_*" */
int  pk_soul_find_key(const PkSoulSys *ss, const char *id);
int  pk_soul_key_by_path(const PkSoulSys *ss, const char *path);
int  pk_soul_eligible(PkSoulSys *ss, int i, const PkSoulCtx *c);
void pk_soul_draw(PkSoulSys *ss, const PkSoulCtx *c, int win, uint32_t seed);
int  pk_soul_cost(const PkSoulSys *ss, int i);
int  pk_soul_can_acquire(const PkSoulSys *ss, int i, int coins);
void pk_soul_acquire(PkSoulSys *ss, int i);                 /* as moedas saem no host */
void pk_soul_grant_key(PkSoulSys *ss, int k);
void pk_soul_recalc(PkSoulSys *ss);
void pk_soul_begin_round(PkSoulSys *ss);                    /* totais da rodada; as pendentes ficam para as cartas */
int  pk_soul_free_changes(const PkSoulSys *ss);             /* 0x144e2da80 */
float pk_soul_drink_mult(const PkSoulSys *ss, int drink_id);  /* 0x144e2e120 */

#endif /* PK_SOUL_H */
