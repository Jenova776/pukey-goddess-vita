#ifndef PK_TEXPACK_H
#define PK_TEXPACK_H

/* Texturas e materiais do cenario prontos para a GPU (conv/worldtex.bin, gerado por "light_bake ... <saida> TEXPACK <data_out>").
 * Ler do pacote do jogo e refazer isto no Vita (Oodle, reducao, swizzle) era a maior parte da carga do mundo.
 * Arquivo: cabecalho de 24 B (magica, versao, lado maximo, texturas, materiais, sizeof(PkTexPackMat)), as entradas das texturas,
 * os materiais ja resolvidos (pk_mat_resolve) e os dados (alinhados a 64).
 * A escolha do nivel e a reducao repetem pk_texture_load_ex: mudou la, mudar em tools/pc/texpack.h e subir a versao. */

#include <stdint.h>
#include <string.h>

#include "pk_material.h"

#define PK_TEXPACK_MAGIC   0x58544B57u   /* "WKTX" */
#define PK_TEXPACK_VERSION 2u
#define PK_TEXPACK_HEADER  24

/* conv/smalltex.bin ("light_bake ... <saida> TEXSMALL <data_out>"): mesmo formato, com lado maximo 0 e sem materiais. Tem todas as
 * texturas DXT do jogo sem mip menor que o motor reduz ao carregar (copos, garrafas, Fam em quadros, telas) e as fatias dos
 * Texture2DArray (maos do jogador, numeros). A chave leva o lado maximo pedido: "<caminho>@<lado>" e "<caminho>#<fatia>@<lado>".
 * Tambem os quadros dos fantasmas (1024x1024) e dos efeitos de truque (512x512) com swizzle pronto, e a caixa de fala BGRA8 reduzida.
 * Lados usados no motor: 512 (pk_world), 1024 (pk_uiw, pk_look), 960 (fatias DXT), 256 (fatias BGRA8). */
#define PK_TEXSMALL_WORLD 512
#define PK_TEXSMALL_UI    1024
#define PK_TEXSMALL_FAM2K 1280   /* quadros da Fam de 2560x1440 (nome com _2K), no lugar do lado UI */
#define PK_TEXSMALL_ARR   960
#define PK_TEXSMALL_NUM   256

typedef struct {
    uint32_t hash;        /* pk_light_hash do caminho .uasset */
    uint32_t offset, size;
    uint16_t w, h;
    uint16_t levels;      /* 0 = um nivel em linhas (lado nao potencia de 2); senao cadeia de mips com swizzle */
    uint16_t dxt1;        /* 1 = DXT1, 0 = DXT5, 2 = RGBA8 */
    char     fmt[12];     /* PkTexture.pixel_format */
} PkTexPackEntry;

typedef struct {
    uint32_t   hash;      /* pk_light_hash do caminho do jogo */
    PkMaterial m;
} PkTexPackMat;

static inline uint32_t pk_spread_bits(uint32_t v)
{
    v &= 0xFFFF;
    v = (v | (v << 8)) & 0x00FF00FFu;
    v = (v | (v << 4)) & 0x0F0F0F0Fu;
    v = (v | (v << 2)) & 0x33333333u;
    v = (v | (v << 1)) & 0x55555555u;
    return v;
}

/* Swizzle de textura GXM (DXT: cada bloco 4x4 e um elemento de bs bytes). bw x bh em blocos, potencias de 2.
 * O quadrado min(bw,bh) e percorrido em ordem Morton; quadrados repetidos ao longo do lado maior.
 * yfirst escolhe qual coordenada vai no bit par (1 = igual ao vitaGL, validado no autoteste do pk_texture.c). */
static inline void pk_swizzle_blocks(uint8_t *dst, const uint8_t *src, unsigned bw, unsigned bh, unsigned bs, int yfirst)
{
    unsigned m = bw < bh ? bw : bh, k = 0;
    while ((1u << k) < m) k++;
    for (unsigned y = 0; y < bh; y++)
        for (unsigned x = 0; x < bw; x++) {
            unsigned lx = x & (m - 1), ly = y & (m - 1);
            uint32_t mort = yfirst ? (pk_spread_bits(ly) | (pk_spread_bits(lx) << 1)) : (pk_spread_bits(lx) | (pk_spread_bits(ly) << 1));
            uint32_t tile = bw > bh ? (x >> k) : (y >> k);
            size_t di = (size_t)tile * m * m + mort;
            memcpy(dst + di * bs, src + ((size_t)y * bw + x) * bs, bs);
        }
}

#endif /* PK_TEXPACK_H */
