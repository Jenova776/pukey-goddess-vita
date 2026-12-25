#ifndef PK_TROPHY_H
#define PK_TROPHY_H

/* As 35 conquistas do jogo (as mesmas da Steam). Sem GL e sem API do Vita: quem fala com o sistema e o pk_trophy_np.c.
 * O registro e do aparelho, em arquivo proprio: novo jogo, Modo Desafio e "Excluir dados salvos" nao o apagam, como na Steam.
 *
 * Regras lidas do executavel (BCS_AchievementSubsystem: AddStat 0x144dd9de0, SetStatMax 0x144ddb730, avaliacao 0x144dda350; os limites
 * vem do DefaultGame.ini, [BCS_DeveloperSettings_Achievement], todos 1 menos MAX_LEVEL). Quem chama cada uma:
 *   1      script (CS_EVENT_000_01, comando Unlock)
 *   2      GA_MainGameState_BustBartender (FAM_WIN)
 *   3, 26  NotifyTrickUsed 0x144dfa010 (TRICK_0001..0010; TRICK_0009)
 *   4, 15..23  bebida tomada pelo jogador 0x144df30b0 (DRINK_nnnn)
 *   5..14  final registrado 0x144ddae50
 *   24, 34 nivel do jogo 5 e 4: 0x144df8240, 0x144e12940
 *   25     carta da mao trocada por uma Bebedeira Pesada (201..204) 0x144e0f570
 *   27     RecordOneNight 0x144e0f100
 *   28     copo de 99 ou mais no balcao ao beber 0x144dc5d10
 *   29..31 chaves 0x144e2e240          32  coelho 0x144e1b010
 *   33     busca depois de uma derrota 0x144e200f0
 *   35     moedas de > 0 para 0: 0x144e12820 */

#include <stdint.h>

#include "pk_save.h"

#define PK_TROPHIES 35

/* le o registro (ausente ou estragado: comeca vazio) */
void     pk_trophy_open(const char *path);
/* 0: nada e registrado (medicoes jogam sozinhas) */
void     pk_trophy_enable(int on);
/* 1 = acabou de ser liberada. So da thread principal */
int      pk_trophy_unlock(int id);
int      pk_trophy_has(int id);
int      pk_trophy_total(void);
uint32_t pk_trophy_date(int id);   /* ano << 16 | mes << 8 | dia; 1 = sem data (veio de um save ou do sistema) */
/* o que um save antigo prova que ja foi feito; sem aviso. Devolve quantas */
int      pk_trophy_from_save(const PkSave *sv);

/* contadores do jogo */
void     pk_trophy_drink(int drink_id);
void     pk_trophy_trick(int skill_id);
void     pk_trophy_ending(int id);
void     pk_trophy_level(int game_level);
void     pk_trophy_key(const char *key_id);
void     pk_trophy_coins(int before, int after);
void     pk_trophy_hand_card(int skill_id);

/* avisos do port, um por vez (0 = nenhum) */
int      pk_trophy_notice_pop(void);

/* para o pk_trophy_np.c: hook = chamado a cada mudanca (acorda a thread que grava); np = 1: o aviso e do sistema */
void     pk_trophy_set_hook(void (*hook)(void), int np);
void     pk_trophy_import(int id);        /* liberada no sistema e ausente aqui */
void     pk_trophy_notice_push(int id);   /* o sistema recusou: aviso do port */
int      pk_trophy_store(void);           /* grava se mudou; 0 ok */

#endif /* PK_TROPHY_H */
