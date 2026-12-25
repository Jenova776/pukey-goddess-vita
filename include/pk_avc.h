#ifndef PK_AVC_INC
#define PK_AVC_INC

/* Decodificador H.264 proprio (sceAvcdec) para os clipes curtos e mudos: Fam, quadrinho, truques, titulo.
 * Por que nao o AvPlayer: no Vita real metade das aberturas dos clipes em loop da Fam nunca entregava quadro (log de
 * 2026-12-23) e cada troca de clipe custava fechar e abrir o player. Aqui o decodificador fica vivo entre os clipes, uma
 * thread le o arquivo e decodifica adiantado, o loop nao tem emenda e o ultimo quadro do clipe anterior fica na tela ate o
 * 1o do novo. Usado por dentro do pk_video.c; se algo falhar, ele volta ao AvPlayer. */

#define PK_AVC_NBUF 6
#define PK_AVC_W 960
#define PK_AVC_H 544

typedef void *(*PkAvcAlloc)(unsigned align, unsigned size);   /* memoria mapeada na GPU */
typedef void (*PkAvcFree)(void *p);
typedef void (*PkAvcLog)(const char *fmt, ...);

int  pk_avc_start(PkAvcAlloc a, PkAvcFree f, PkAvcLog log);   /* cria decodificador e thread; 0 ou < 0 */
void pk_avc_stop(void);                                       /* a GPU nao pode mais estar lendo os quadros */
int  pk_avc_running(void);
int  pk_avc_error_is_file(void);   /* depois de pk_avc_frame < 0: o arquivo nao abriu ou nao serve (nao e o decodificador) */
void pk_avc_play(const char *path, int loop);
/* Quadro a mostrar agora. *buf = memoria NV12 (960x544) ou NULL se ainda nao houve nenhum. Retorna 1 tocando, 0 o clipe
 * terminou (sem loop), < 0 erro neste clipe. *fresh = 1 se o quadro ja e do clipe pedido. */
float pk_avc_length(void);                                    /* duracao do clipe pedido (s); 0 = ainda nao lido */
int  pk_avc_frame(const void **buf, int *fresh);
/* 1 = prende o quadro que esta na tela (o decodificador nao o reusa) e devolve a memoria dele; 0 = solta */
const void *pk_avc_keep(int on);
int  pk_avc_index(void);   /* quadro do clipe pedido que esta na tela; -1 = nenhum ainda */

#endif /* PK_AVC_INC */
