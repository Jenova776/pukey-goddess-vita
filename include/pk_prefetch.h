#ifndef PK_PREFETCH_H
#define PK_PREFETCH_H

/* Leitura adiantada numa thread propria (Vita), para o cartao nao parar a thread do jogo. Guarda na RAM dados que vao ser pedidos logo
 * (chunks do IoStore ja descomprimidos, texturas prontas do smalltex.bin, .pktx, luz por vertice); quem carrega continua chamando as
 * mesmas funcoes de sempre: se o dado ja esta aqui, sai da memoria; se esta sendo lido agora, espera acabar; senao le como antes.
 * O resultado e sempre o mesmo, so muda de onde vem. Alem disso guarda os chunks pequenos lidos ha pouco (sons, scripts).
 * PC: sem thread; com a variavel PK_PF=1 cada pedido e atendido na hora (os testes conferem que nada muda). */

#include <stddef.h>
#include <stdint.h>

#include "pk_iostore.h"

#define PK_PF_BUDGET (20u << 20)   /* adiantados: os menos usados saem (os fixos nao) */
#define PK_PF_SMALL  (3u << 20)    /* chunks pequenos ja lidos */

typedef void (*PkPfFn)(const char *path, int arg);   /* roda na thread de leitura */

int  pk_pf_start(PkIoStore *ios);
void pk_pf_stop(void);
/* pede um trabalho; chave != 0 = quem precisar dela espera por ele (pk_pf_wait). Repetido ou ja pronto: ignorado. */
void pk_pf_job(uint64_t key, PkPfFn fn, const char *path, int arg);
/* chunk inteiro do IoStore pelo caminho sem mount point; max_bytes > 0 = so se couber */
void pk_pf_chunk(const char *ios_path, uint32_t max_bytes);
/* som: .uasset + .ubulk (falas e efeitos; trilhas ficam de fora pelo tamanho) */
void pk_pf_sound(const char *ios_path);

/* pacotes pequenos que a criacao da partida le; devolve quantos pediu */
int  pk_pf_main_game(void);
/* textura da interface ou do quadrinho pelo caminho /Game/...: quem sabe ler e o pk_texture.c (main.c registra) */
extern void (*pk_pf_texture_fn)(const char *game_path);
void pk_pf_texture(const char *game_path);
/* dentro de um trabalho: guarda o comeco de um chunk grande (o cabecalho e lido varias vezes) */
void pk_pf_head(uint32_t toc, uint32_t bytes);

/* na fila: tira (quem chamou vai ler sozinho); lendo agora: espera */
void  pk_pf_wait(uint64_t key);
/* guarda um buffer do malloc (passa a ser daqui). fixo = nunca sai */
void  pk_pf_put(uint64_t key, void *data, size_t size, int fixed);
/* devolve o buffer (passa a ser de quem chamou: free) ou NULL */
void *pk_pf_take(uint64_t key, size_t *size);
/* buffer fixo: continua aqui */
const void *pk_pf_peek(uint64_t key, size_t *size);
int   pk_pf_has(uint64_t key);
uint64_t pk_pf_key(const char *path, int arg);

/* para os trabalhos: le em fatias de 128 KB, para uma leitura da thread do jogo nao esperar varios MB */
int pk_pf_read_file(PkFile *f, int64_t off, void *dst, size_t len);

/* ganchos do pk_ios_read */
int  pk_pf_ios_get(const PkIoStore *ios, uint32_t toc, uint64_t off, void *dst, size_t len);
void pk_pf_ios_done(const PkIoStore *ios, uint32_t toc, uint64_t off, const void *src, size_t len);

void pk_pf_stats(void);   /* linha de resumo no log se houve movimento desde a ultima */

#endif /* PK_PREFETCH_H */
