#ifndef PK_PROOF_H
#define PK_PROOF_H

/* Conferencia dos recursos durante o teste automatico (pk_tour.h). O jogo ja anuncia no log tudo o que faz; aqui cada linha e
 * comparada com uma tabela: recurso visto = OK, linha de erro = FALHOU. As linhas de falha (e as UNIMPLEMENTED) sao guardadas
 * sem repetir. Uma contagem por resolucao. Sem GL e sem log proprio (e chamado de dentro do pk_logf, com a fila travada). */
#include <stdio.h>

#define PK_PROOF_PASSES 2

enum { PK_PF_NOTSEEN = 0, PK_PF_OK, PK_PF_BAD, PK_PF_BEFORE /* so aparece 1x por sessao: visto na outra passada */ };

void pk_proof_start(void);
void pk_proof_stop(void);
void pk_proof_pass(int pass);
void pk_proof_line(const char *line);                 /* uma linha do log */
int  pk_proof_count(void);
const char *pk_proof_name(int i, int *is_new);
int  pk_proof_state(int i, int pass);
/* tabela + lista de falhas; devolve quantos itens nao estao OK nas passadas feitas (1 ou 2) */
int  pk_proof_report(FILE *f, int passes);

#endif
