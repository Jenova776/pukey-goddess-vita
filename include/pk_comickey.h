#ifndef PK_COMICKEY_H
#define PK_COMICKEY_H

/* Camada KeyLayer do WB_ComicEvent (BCS_ComicEventWidget), sem GL: comandos ShowComicChromaKey e ShowComicFlipbook.
 *
 * Origem (executavel):
 *  - ShowComicChromaKey: ctor 0x144d84600 (Backdrop 0), Execute 0x144d84820 -> 0x144d966c0(Backdrop, BackdropImage) e
 *    depois KeyMovieImage = imagem com o material de chroma key, KeyLayer visivel.
 *    0x144d966c0: BK HitTestInvisible se Backdrop != 0, senao Collapsed; Image Collapsed; ImageFull so com Backdrop 2 e
 *    imagem; KeyLevelBackdrop so com Backdrop 0, com a opacidade do BK.
 *  - ShowComicFlipbook: ctor 0x144d84f60 (FadeSeconds 0,3; Center 50,50; Height 0; Angle 0), Execute 0x144d84fc0 ->
 *    0x144d977a0/0x144d975b0: so com o KeyLayer visivel; KeyCardImage = sprite do quadro atual, em loop, com
 *    opacidade 0 -> 1 em FadeSeconds. 0x144d98150: ancora 0, alinhamento (0,5 0,5), AutoSize falso, posicao = Center % e
 *    altura = Height % do KeyCanvas (1920x1080), largura = altura x proporcao do sprite, RenderTransformAngle = Angle.
 * APROXIMACAO: o KeyLayer some no proximo ChangeComicImage (o original tambem espera o video novo). */

#include "pk_glass.h"
#include "pk_widget.h"

typedef struct {
    PkWNode   *card;
    PkFlipbook fb;
    PkWBrush  *br;              /* brush pronto de cada sprite (a troca de quadro nao aloca) */
    float      asp0;            /* largura/altura do 1o quadro */
    int        on, sprite;      /* sprite = o que esta no brush (-1 nenhum) */
    float      t, fade;
} PkComicKey;

/* image/backdrop_img = '/Game/...'; media = a imagem e a MediaTexture do quadrinho */
int  pk_comickey_chroma(PkComicKey *k, PkWidgetSys *ws, const char *image, int media, int backdrop, const char *backdrop_img,
                        float bw, float bh);
int  pk_comickey_flipbook(PkComicKey *k, PkWidgetSys *ws, const char *path, float cx, float cy, float height, float angle,
                          float fade);
void pk_comickey_hide(PkComicKey *k, PkWidgetSys *ws);
/* 1 = mudou algo (refazer o layout) */
int  pk_comickey_tick(PkComicKey *k, float dt);
void pk_comickey_free(PkComicKey *k);
/* brush de um PaperSprite (textura + UV); *aspect = largura/altura */
void pk_sprite_brush(PkWidgetSys *ws, PkWNode *im, const PkSprite *sp, float w, float h, float *aspect);

#endif /* PK_COMICKEY_H */
