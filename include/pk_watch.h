#ifndef PK_WATCH_H
#define PK_WATCH_H
/* Vigia de travamento (so Vita): PK_AT marca o ponto em que a thread principal esta (custo: gravar um ponteiro). Se o quadro nao andar
 * por 15 s, uma thread propria escreve "[TRAVOU]" com o ponto no log.txt. Comeca no 1o pk_watch_beat. */
extern const char *volatile g_pk_at;
#define PK_AT(s) (g_pk_at = (s))
void pk_watch_beat(void);      /* uma vez por quadro */
void pk_watch_stop(void);      /* saida do jogo */
#endif
