#ifndef PK_TEXTURE_H
#define PK_TEXTURE_H

#include <stdint.h>

#include "pk_iostore.h"
#include "pk_material.h"

typedef struct {
    unsigned int gl_id;
    int32_t      w, h;
    char         pixel_format[32];
    void        *chain;   /* cadeia de mips propria (vglMemalign) ou NULL */
    int          levels;  /* niveis de mip na GPU */
} PkTexture;

/* Carrega um UTexture2D do IoStore (caminho do .uasset sem mount point) e sobe para a GPU.
 * max_dim: pula mips maiores que isso (economia de VRAM). Formatos nativos: DXT1/DXT5/BGRA8/G8.
 * Retorna 0 ou <0 (formato nao suportado e logado como UNIMPLEMENTED). */
int  pk_texture_load(PkIoStore *ios, const char *uasset_path, int max_dim, PkTexture *out);
/* mips != 0: sobe tambem os mips menores (ate 4x4) e usa filtro com mipmap */
int  pk_texture_load_ex(PkIoStore *ios, const char *uasset_path, int max_dim, int mips, PkTexture *out);
void pk_texture_free(PkTexture *t);
extern unsigned int g_pk_texture_gen;   /* sobe a cada textura liberada: o mesmo numero GL pode passar a ser outra imagem */
/* conv/worldtex.bin (pk_texpack.h): enquanto aberto, pk_texture_load_ex com mips e o mesmo max_dim le dele */
void pk_texture_pack_open(const char *path);
void pk_texture_pack_close(void);
/* conv/smalltex.bin: texturas ja reduzidas; fica aberto o jogo todo (pk_texture_load_ex e pk_texture_load_array leem dele) */
void pk_texture_small_open(const char *path);
/* conv/texlz.bin (pk_texlz.h): os mesmos bytes comprimidos; quando existe, vale antes dos outros */
void pk_texture_lz_open(const char *path);
int  pk_texture_lz_on(void);
/* material ja resolvido do mesmo arquivo; NULL = nao tem (usar pk_mat_resolve) */
const PkMaterial *pk_texture_pack_mat(const char *game_path);
/* UTexture2DArray DXT1/DXT5 (ex. T2DArray_Choise_*: quadros 1920x1080 com fundo verde): cada fatia vira uma
 * textura GL, reduzida por amostragem de blocos 4x4 ate caber em max_dim. BGRA8 (T2DA_Number): media de caixa,
 * sobe RGBA. Retorna o numero de fatias ou <0. */
/* BC5 (normal map) lido do jogo e aberto em RGBA8 (r, g, 255, 255), nivel 0, com repeticao: o .pktx dele e DXT1 (5-6
 * bits por canal), grosso demais para deslocar uv */
int  pk_texture_load_bc5(PkIoStore *ios, const char *uasset_path, PkTexture *out);
/* nivel 0 cru, como esta no pacote (malloc; o chamador libera) ou NULL */
#include "pk_lookdata.h"   /* pk_texture_read_raw */
/* leitura adiantada (pk_prefetch.h): os proximos pk_texture_load_ex/_array com os mesmos parametros nao esperam o cartao */
void pk_texture_prefetch(PkIoStore *ios, const char *uasset_path, int max_dim);
/* 1 = a leitura adiantada dela ja esta na memoria */
int  pk_texture_ready(const char *uasset_path, int max_dim);
void pk_texture_prefetch_array(PkIoStore *ios, const char *uasset_path, int max_dim, int max_slices);
int  pk_texture_load_array(PkIoStore *ios, const char *uasset_path, int max_dim, PkTexture *out, int max_slices);
/* diagnostico: compara o swizzle proprio de DXT com o do vitaGL; retorna a variante que bate ou -1 */
int  pk_texture_swizzle_selftest(void);

#endif /* PK_TEXTURE_H */
