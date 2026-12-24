#ifndef PK_PROGRESS_H
#define PK_PROGRESS_H
/* Progresso do jogador (BCS_PlayerProgressSubsystem): tabela de niveis DT_PlayerLevelStatus, XP cumulativo,
 * nivel maximo e a previa de status mostrada na escolha de dificuldade. Funcoes conferidas no executavel:
 *   GetCumulativeXPTable 0x144e0a7b0, GetMaxPlayerLevel 0x144e0b670, FindRow(nivel) 0x144e0b130,
 *   previa da dificuldade 0x144e0abb0, XP efetivo 0x144e07f00, nivel pelo XP 0x144e07fb0. */
#include <stdint.h>

#include "pk_iostore.h"
#include "pk_uprops.h"

#define PK_PROGRESS_MAX_ROWS 64

enum { PK_DIFF_NORMAL = 0, PK_DIFF_HARD = 1 };   /* EBCS_Difficulty */

/* BCS_PlayerLevelTableRow (linha "1", "2", ... do DataTable) */
typedef struct {
    int32_t xp, xp_hard;        /* XPToThisLevel, XPToThisLevelHard (<0 no Hard = usa o Normal) */
    int32_t alcohol_max;        /* AlcoholMax */
    int32_t trick_count;        /* TrickCount (cartas iniciais na mao) */
    int32_t hand_limit;         /* HandLimit */
    int32_t lp;                 /* LP (vidas / velas) */
    int32_t soul_capacity, soul_variety;
} PkLevelRow;

typedef struct {
    PkLevelRow rows[PK_PROGRESS_MAX_ROWS];   /* rows[0] = nivel 1 */
    int        nrows;
    int32_t    total_xp;        /* save (+0x250) */
    int32_t    coin;
    int        difficulty;
} PkProgress;

/* FBCS_DifficultyPreview (saida de 0x144e0abb0) */
typedef struct {
    int32_t level, max_level, effective_xp, raw_xp;
    int32_t alcohol_max, lp, initial_hand, hand_limit;               /* valor no nivel */
    int32_t alcohol_bonus, lp_bonus, initial_hand_bonus, hand_limit_bonus;   /* - valor do nivel 1 */
} PkDifficultyPreview;

int  pk_progress_load(PkProgress *p, const PkSchema *s, PkIoStore *ios);
int  pk_progress_max_level(const PkProgress *p);
/* XP cumulativo por nivel (out[0] = nivel 1). Retorna o numero de niveis. */
int  pk_progress_cumulative(const PkProgress *p, int difficulty, int32_t *out, int max);
int  pk_progress_level_for_xp(const PkProgress *p, int32_t xp, int difficulty);
void pk_progress_preview(const PkProgress *p, int difficulty, PkDifficultyPreview *out);

#endif
