#ifndef PK_TROPHY_NP_H
#define PK_TROPHY_NP_H

/* Troféu do proprio Vita (sceNpTrophy) e a thread que grava o registro do pk_trophy.
 * O pacote sce_sys/trophy/PUKE00001_00/TROPHY.TRP nao tem assinatura da Sony: num Vita desbloqueado o sistema so o aceita com o plugin
 * NoTrpDrm. Sem ele, tudo continua valendo com o aviso e a lista do port. */

/* antes do vitaGL. 1 = o conjunto ainda nao esta registrado: deixar livre a memoria das janelas do sistema e chamar pk_trophy_np_open */
int  pk_trophy_np_check(void);
/* logo depois do vitaGL: mostra a janela do sistema que registra o conjunto (nada a fazer se o check deu 0) */
void pk_trophy_np_open(void);
/* com o registro do port ja lido: junta o que o sistema tem e liga a thread que grava e envia */
void pk_trophy_np_start(void);
/* 1 = o sistema mostra os avisos */
int  pk_trophy_np_on(void);
/* antes de sair: grava o que faltar */
void pk_trophy_np_finish(void);

#endif
