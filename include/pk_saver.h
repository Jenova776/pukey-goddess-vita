#ifndef PK_SAVER_H
#define PK_SAVER_H

#include "pk_save.h"

/* Gravacao do save em thread propria: gravar com conferencia e copia anterior sao ~8 operacoes no cartao (cada abrir/fechar custa ~20 ms no
 * Vita real), que parariam o jogo. O pedido copia o save; um pedido novo para o mesmo arquivo substitui o que ainda nao foi gravado. */
void pk_saver_write(const PkSave *sv, const char *path);
/* espera tudo ir para o cartao: antes de ler, apagar ou sair */
void pk_saver_wait(void);
/* erro da ultima gravacao desde a consulta anterior (0 = nenhum; valores do pk_file_replace) */
int  pk_saver_error(void);
/* quantas gravacoes deram certo ate agora */
int  pk_saver_done(void);

#endif
