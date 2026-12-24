/* Chroma key e flipbook dos quadrinhos: ver pk_comickey.h. */
#include "pk_comickey.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define CK_LOG pk_logf
#else
#define CK_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

enum { VIS_COLLAPSED = 1, VIS_HTI = 3 };

static PkWNode *show(PkWidgetSys *ws, const char *name, int on)
{
    PkWNode *n = pk_widget_find(ws, name);
    if (n) n->vis = on ? VIS_HTI : VIS_COLLAPSED;
    return n;
}

void pk_sprite_brush(PkWidgetSys *ws, PkWNode *im, const PkSprite *sp, float w, float h, float *aspect)
{
    float lo[4] = { 1e9f, 1e9f, 1e9f, 1e9f }, hi[4] = { -1e9f, -1e9f, -1e9f, -1e9f };
    for (int v = 0; v < 6; v++)
        for (int k = 0; k < 4; k++) {
            if (sp->v[v][k] < lo[k]) lo[k] = sp->v[v][k];
            if (sp->v[v][k] > hi[k]) hi[k] = sp->v[v][k];
        }
    pk_widget_set_brush_texture(ws, im, sp->tex, w, h);
    im->brush.uv[0] = lo[2];
    im->brush.uv[1] = lo[3];
    im->brush.uv[2] = hi[2];
    im->brush.uv[3] = hi[3];
    im->brush.has_uv = 1;
    if (aspect) *aspect = hi[1] > lo[1] ? (hi[0] - lo[0]) / (hi[1] - lo[1]) : 1.0f;
}

static void fb_drop(PkComicKey *k)
{
    pk_flipbook_free(&k->fb);
    free(k->br);
    k->br = NULL;
    k->card = NULL;
}

void pk_comickey_free(PkComicKey *k)
{
    fb_drop(k);
    memset(k, 0, sizeof(*k));
}

void pk_comickey_hide(PkComicKey *k, PkWidgetSys *ws)
{
    if (!k->on) return;
    show(ws, "KeyLayer", 0);
    show(ws, "KeyLevelBackdrop", 0);
    show(ws, "BK", 1);
    pk_comickey_free(k);
}

int pk_comickey_chroma(PkComicKey *k, PkWidgetSys *ws, const char *image, int media, int backdrop, const char *backdrop_img,
                       float bw, float bh)
{
    PkWNode *mv = pk_widget_find(ws, "KeyMovieImage"), *layer = pk_widget_find(ws, "KeyLayer");
    if (!mv || !layer || !image[0]) { CK_LOG("[CHOBI] ShowComicChromaKey: KeyLayer ou imagem ausente"); return -1; }
    int bimg = backdrop == 2 && backdrop_img[0];
    show(ws, "BK", backdrop != 0);
    show(ws, "Image", 0);
    PkWNode *full = show(ws, "ImageFull", bimg);
    if (bimg && full) {
        pk_widget_set_brush_texture(ws, full, backdrop_img, bw, bh);
        full->brush.draw_as = 3;
    }
    show(ws, "KeyLevelBackdrop", backdrop == 0);
    if (media) {   /* o "ChromaKey" no nome faz o pk_uiw recortar o fundo verde do video */
        pk_widget_set_brush_texture(ws, mv, "/Game/Bacchus/Movie/MT_Comic_Movie_ChromaKey", 0.0f, 0.0f);
        mv->brush.res_kind = PKW_RES_MEDIA;
    } else pk_widget_set_brush_texture(ws, mv, image, 0.0f, 0.0f);
    mv->brush.draw_as = 3;
    mv->vis = layer->vis = VIS_HTI;
    k->on = 1;
    return 0;
}

int pk_comickey_flipbook(PkComicKey *k, PkWidgetSys *ws, const char *path, float cx, float cy, float height, float angle,
                         float fade)
{
    if (!k->on) { CK_LOG("[CHOBI] ShowComicFlipbook sem o KeyLayer: sem efeito"); return -1; }   /* IsVisible */
    fb_drop(k);
    k->card = pk_widget_find(ws, "KeyCardImage");
    k->sprite = -1;
    if (!k->card || pk_flipbook_load(ws->s, ws->ios, path, &k->fb) != 0 || k->fb.nframes <= 0) {
        CK_LOG("[CHOBI] ShowComicFlipbook: %s nao carregou", path);
        fb_drop(k);
        return -2;
    }
    PkWNode *n = k->card;
    n->brush.draw_as = 3;
    k->br = (PkWBrush *)malloc((size_t)k->fb.nspr * sizeof(PkWBrush));
    if (!k->br) { fb_drop(k); return -3; }
    for (int i = 0; i < k->fb.nspr; i++) {
        float a;
        pk_sprite_brush(ws, n, &k->fb.spr[i], 0.0f, 0.0f, &a);
        k->br[i] = n->brush;
        if (i == k->fb.frame[0]) k->asp0 = a;   /* a proporcao e a do 1o quadro (0x144d977a0) */
    }
    memset(n->anc, 0, sizeof(n->anc));
    n->align[0] = n->align[1] = 0.5f;
    n->autosize = 0;
    n->off[0] = cx * 0.01f * PK_W_LAYOUT_W;
    n->off[1] = cy * 0.01f * PK_W_LAYOUT_H;
    n->off[3] = height * 0.01f * PK_W_LAYOUT_H;
    n->off[2] = n->off[3] * k->asp0;
    n->rt_angle = angle;
    n->vis = VIS_HTI;
    k->t = 0.0f;
    k->fade = fade > 0.0f ? fade : 0.0f;
    pk_comickey_tick(k, 0.0f);
    CK_LOG("[CHOBI] ShowComicFlipbook %s: %d quadros, %.0fx%.0f", path, k->fb.nframes, (double)n->off[2], (double)n->off[3]);
    return 0;
}

int pk_comickey_tick(PkComicKey *k, float dt)
{
    if (!k->on || !k->card || k->fb.nframes <= 0) return 0;
    int dirty = 0;
    k->t += dt;
    float op = k->fade > 0.0f && k->t < k->fade ? k->t / k->fade : 1.0f;
    if (k->card->opacity != op) { k->card->opacity = op; dirty = 1; }
    int si = k->fb.frame[(int)(k->t * (k->fb.fps > 0.0f ? k->fb.fps : 15.0f)) % k->fb.nframes];
    if (si >= 0 && si != k->sprite) {
        k->card->brush = k->br[si];
        k->sprite = si;
        dirty = 1;
    }
    return dirty;
}
