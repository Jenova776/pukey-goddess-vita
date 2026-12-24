#ifndef PK_UEBA_H
#define PK_UEBA_H

/* Stream de um USoundWave em Bink Audio da UE5 ("UEBA"), lido direto do IoStore.
 * bulk[0] (inline, 28 B) = cabecalho "ABEU": u8 ver, u8 canais, u16, u32 rate, u32 amostras, ...
 * bulk[1..] = blocos de streaming (inline ou no .ubulk), cada um: tabela opcional "SEEK"
 *   ("SEEK", u8 0, u16 amostras/quadro, u32 amostra inicial, u16 n, u16 0, u16[n]) = 15 + 2n bytes,
 *   e depois a cadeia de quadros: u16 0x9999, u16 tamanho (0xFFFF -> u16 tamanho real + u16 duracao), payload. */

#include <stddef.h>
#include <stdint.h>

#include "pk_binka.h"
#include "pk_iostore.h"

typedef struct {
    int64_t offset;   /* absoluto no .uasset (inline) ou no .ubulk */
    int64_t size;
    int     in_ubulk;
} PkUebaChunk;

typedef struct {
    PkIoStore   *ios;
    uint8_t     *pkg;          /* .uasset inteiro (pequeno; guarda os blocos inline) */
    size_t       pkg_size;
    int          ubulk_idx;    /* indice no TOC do .ubulk ou -1 */
    int          chunk_count;
    PkUebaChunk *chunks;
    int          channels, rate;
    uint32_t     total_samples;
    PkBinka      dec;
    uint8_t     *cbuf;         /* bloco atual */
    size_t       ccap, clen, cpos;
    int          cur_chunk;    /* proximo bloco a carregar */
    int          loop;         /* depois do ultimo bloco, pre-carrega o bloco 0 */
    /* prefetch: outra thread chama pk_ueba_prefetch; o leitor so toca em nbuf quando next_idx >= 0 */
    uint8_t     *nbuf;
    size_t       nlen;
    volatile int next_idx;     /* bloco pronto em nbuf, ou -1 (vazio: a thread de prefetch pode escrever) */
    volatile int want_idx;     /* bloco que o leitor vai pedir em seguida, ou -1 */
    unsigned     sync_loads;   /* cargas sincronas (prefetch nao chegou a tempo) */
    float       *pcm;          /* intercalado */
    int          pcm_cap, pcm_len, pcm_pos;   /* em amostras por canal */
    uint32_t     produced;     /* amostras por canal ja entregues */
    int          error;
} PkUeba;

/* uasset_path: caminho do .uasset no IoStore (sem mount point). 0 ok, <0 erro. */
int  pk_ueba_open(PkUeba *s, PkIoStore *ios, const char *uasset_path);
/* Le ate 'frames' amostras por canal (float intercalado). Retorna lidas; 0 = fim; <0 = erro. */
int  pk_ueba_read(PkUeba *s, float *out, int frames);
void pk_ueba_rewind(PkUeba *s);
/* Vai para a amostra (por canal) antes do 1o read/prefetch, com a precisao de um quadro. 0 ok. */
int  pk_ueba_seek(PkUeba *s, uint32_t sample);
/* Carrega em nbuf o proximo bloco que o leitor vai precisar (thread de streaming). 1 carregou, 0 nada, <0 erro. */
int  pk_ueba_prefetch(PkUeba *s);
void pk_ueba_close(PkUeba *s);

#endif /* PK_UEBA_H */
