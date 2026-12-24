#ifndef PK_SAVE_H
#define PK_SAVE_H

/* Save persistente do jogador (BCS_PlayerProgressSubsystem -> ux0:data/pukey/save.dat).
 * Formato binario versionado (magic "PKSV", v1, checksum FNV-1a) sem dependencia de plataforma (stdio). */

#include <stdint.h>

#define PK_SAVE_MAGIC   0x56534B50u   /* "PKSV" */
#define PK_SAVE_VERSION 7u          /* v2 (128 B) = v1 (112 B) + skill_seen; v3 (132 B) = v2 + lp1;
                                     * v4 = v3 + almas, chaves, ranks, bebidas e level_wins; v5 = v4 + dicas, quadros,
                                     * bebida do bar e FamInRoom; v6 = v5 + tips_seen; v7 = v6 + quarto da Fam, busca em
                                     * andamento e reserva; v1 a v6 sao lidos */
#define PK_SAVE_MAX_HAND 16
#define PK_SAVE_MAX_SEEN 16
#define PK_SAVE_MAX_SOULS 64
#define PK_SAVE_MAX_DRINKS 40
#define PK_SAVE_MAX_PEND 8
#define PK_SAVE_MAX_RECENT 5
#define PK_SAVE_MAX_SPOTS 34    /* = PK_SOUL_SPOTS */
#define PK_SAVE_MAX_RAB 8       /* = PK_RABBIT_MAX */
#define PK_SAVE_RESERVED 31

typedef struct {
    uint32_t magic;
    uint32_t version;
    int32_t  total_xp;
    int32_t  coins;
    int32_t  difficulty;       /* 0 Normal, 1 Hard */
    int32_t  game_level;       /* 1..N */
    int32_t  cleared_round;    /* 0..N (proxima rodada = cleared_round + 1) */
    int32_t  fam_won_once;
    int32_t  fam_rule_seen;
    uint32_t endings_mask;     /* bit i = EndingID i alcancado (1..31) */
    int32_t  nhand;
    int32_t  hand_ids[PK_SAVE_MAX_HAND];
    uint8_t  skill_seen[PK_SAVE_MAX_SEEN];   /* SeenSkillRanks por SkillItemID: rank visto + 1; 0 = nunca */
    int32_t  lp1;              /* CurrentLP + 1; 0 = nao gravado (usa o maximo do nivel) */
    int32_t  level_wins;       /* LevelWinCount; v1 a v3: = cleared_round */
    int32_t  level_approved;
    uint32_t keys_owned, keys_ever;          /* bit 0 prata, 1 ouro, 2 fragmento da deusa */
    uint32_t soul_hash[PK_SAVE_MAX_SOULS];   /* FNV-1a do SoulID */
    uint8_t  soul_count[PK_SAVE_MAX_SOULS];
    uint32_t pend_hash[PK_SAVE_MAX_PEND];    /* NextRoundEffect ainda nao usado */
    uint32_t recent_hash[PK_SAVE_MAX_RECENT];
    uint8_t  skill_ranks[PK_SAVE_MAX_SEEN];  /* por SkillItemID */
    int32_t  nunlocked;
    int32_t  unlocked_ids[PK_SAVE_MAX_DRINKS];
    uint32_t tips_mask;        /* AcquiredTipIDs: bits de pk_tip_find (pk_rabbit.h) */
    uint32_t paintings_mask;   /* SeenPaintingIDs: bit 0 quarto (32), 1 banheiro (19), 2 bar (31) */
    int32_t  bar_pending;      /* bBarDrinkBonusPending (+0x1e0) */
    int32_t  bar_used;         /* bBarDrinkUsed (+0x212) */
    int32_t  fam_in_room;      /* bFamInRoom (+0x210) */
    uint32_t tips_seen;        /* SeenTipIDs (+0x190); v6 */
    /* --- v7 --- */
    int32_t  morning_talk;     /* bFamRoomMorningTalkPending (+0x25d) */
    int32_t  one_night;        /* OneNightCount (+0x260) */
    uint32_t endings_run;      /* EndingIDsReachedThisRun: bit i */
    /* BCS_SearchSaveState: busca em andamento (CanResumeSearch / ResumeSearchMode) */
    int32_t  srch_on, srch_win, srch_left, srch_fam_alc;
    int32_t  srch_docs;        /* bFamRoomDocumentsRead (busca +0x211) */
    uint32_t srch_soul[PK_SAVE_MAX_SPOTS];   /* FNV-1a do SoulID por SpotID; 0 = sem alma */
    int32_t  srch_nrab;
    int8_t   srch_rab_spot[PK_SAVE_MAX_RAB], srch_rab_memo[PK_SAVE_MAX_RAB];
    uint8_t  srch_rab_found[PK_SAVE_MAX_RAB];
    int32_t  alc_bonus;        /* PersistentAlcoholMaxBonus (PlayerProgress+0x240, tambem no BCS_SaveGame; carta 3) */
    uint32_t reserved[PK_SAVE_RESERVED];     /* zeros; campo novo sem mudar o tamanho: tirar daqui (0 = padrao) */
    uint32_t checksum;
} PkSave;

void pk_save_default(PkSave *sv);
/* StartNewGameWithDifficulty (0x144e134b0 -> ResetProgressForNewGame 0x144e08ae0): zera a partida e mantem o que fica no
 * SaveGame entre partidas: XP, finais, recados (obtidos e vistos), quadros, niveis de truque vistos e OneNightCount */
void pk_save_new_run(PkSave *sv, int difficulty);
/* 0 = carregou e checksum ok; <0 = nao existe ou corrompido (sv preenchido com padroes) */
int  pk_save_load(PkSave *sv, const char *path);
/* 0 = gravado; <0 = erro de I/O */
int  pk_save_write(const PkSave *sv, const char *path);
/* pk_save_load tenta path, path.tmp (troca interrompida) e path.bak (o save anterior): de onde veio o ultimo (0, 1, 2) */
int  pk_save_source(void);
void pk_save_delete(const char *path);   /* o save e as copias dele */

#endif /* PK_SAVE_H */
