#ifndef PK_SHLAB_H
#define PK_SHLAB_H

/* Diagnostico do custo dos shaders. ux0:data/pukey/shlab/list.txt: uma linha por teste
 * "<arquivo.cg> <v|f> <opt 0..4> <fastmath> <fastprecision> <fastint>" -> compila e loga "[SHLAB]" com as instrucoes. */
int  pk_shlab_run(void);                               /* 1 = rodou (o jogo deve sair) */
void pk_shlab_note(unsigned shader, const char *name); /* loga um shader do jogo, so com ux0:data/pukey/shlab_note */

#endif /* PK_SHLAB_H */
