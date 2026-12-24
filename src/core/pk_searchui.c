#include "pk_searchui.h"
#include "pk_soulrow.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_glass.h"
#include "pk_tricklist.h"

#ifdef __vita__
#include "pk_log.h"
#define SU_LOG(...) pk_logf(__VA_ARGS__)
#else
#define SU_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define DIALOGUE_UI  "/Game/Bacchus/Art/UI/Common/WB_CommonDialogue_ForSearch"
#define ITEM_UI      "/Game/Bacchus/Art/UI/SeachMode/WB_ItemGet"
#define SOUL_UI      "/Game/Bacchus/Art/UI/SeachMode/WB_SoulResult"
#define TUTORIAL_UI  "/Game/Bacchus/Art/UI/Common/WB_TutorialDialog"
#define ITEM_FADE    0.2f    /* 0x144d9a570 */

int pk_chobi_tex_size(PkIoStore *ios, const char *game_path, float *w, float *h);

static PkWidgetSys *ui_open(PkSearchUi *u, const char *path)
{
    PkWidgetSys *ws = (PkWidgetSys *)calloc(1, sizeof(*ws));
    if (!ws) return NULL;
    if (pk_widget_init(ws, u->s, u->ios, u->text, &u->host) == 0 && pk_widget_load(ws, path) == 0) return ws;
    SU_LOG("[BUSCA] %s nao carregou", path);
    pk_widget_free(ws);
    free(ws);
    return NULL;
}

static void ui_close(PkWidgetSys **ws)
{
    if (!*ws) return;
    pk_widget_free(*ws);
    free(*ws);
    *ws = NULL;
}

static void modal_free(PkSearchUi *u)
{
    if (u->row) {
        pk_soulrow_free(u->row);
        free(u->row);
        u->row = NULL;
    }
    if (u->tl) {              /* modal = &tl->ws */
        pk_tricklist_close(u->tl);
        free(u->tl);
        u->tl = NULL;
        u->modal = NULL;
    }
    ui_close(&u->modal);
}

static void put(PkSearchUi *u, PkWidgetSys *ws, const char *name, const char *key)
{
    PkWNode *n = pk_widget_find(ws, name);
    const char *t = key && key[0] && u->text ? pk_text_get(u->text, key) : NULL;
    if (!n) { SU_LOG("[BUSCA] widget %s ausente", name); return; }
    if (key && key[0] && !t) SU_LOG("[BUSCA] texto %s nao encontrado", key);
    pk_widget_set_text(ws, n, t ? t : "");
}

static void put_int(PkWidgetSys *ws, const char *name, int v)
{
    PkWNode *n = pk_widget_find(ws, name);
    char b[16];
    snprintf(b, sizeof(b), "%d", v);
    if (n) pk_widget_set_text(ws, n, b);
}

static void put_bonus(PkWidgetSys *ws, const char *name, int v)
{
    PkWNode *n = pk_widget_find(ws, name);
    char b[24];
    snprintf(b, sizeof(b), "(+%d)", v);
    if (!n) return;
    pk_widget_set_text(ws, n, b);
    n->vis = v > 0 ? 3 : 2;
}

static void hide(PkWidgetSys *ws, const char *name)
{
    PkWNode *n = pk_widget_find(ws, name);
    if (n) n->vis = 1;
}

void pk_searchui_init(PkSearchUi *u, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host)
{
    memset(u, 0, sizeof(*u));
    u->s = s;
    u->ios = ios;
    u->text = text;
    if (host) u->host = *host;
    u->scr.draws = &u->scr_d;
    u->white.draws = &u->white_d;
}

void pk_searchui_free(PkSearchUi *u)
{
    ui_close(&u->dlg);
    modal_free(u);
    u->scr.ndraws = u->white.ndraws = 0;
    u->modal_kind = PKS_MODAL_NONE;
}

int pk_searchui_dialogue(PkSearchUi *u, const char *title, const char *sub)
{
    ui_close(&u->dlg);
    if (!(u->dlg = ui_open(u, DIALOGUE_UI))) return -1;
    put(u, u->dlg, "Text_Heading", title);
    put(u, u->dlg, "Text_Sub", sub);
    hide(u->dlg, "SoulTrickHelpButton");   /* pk_help mostra */
    pk_widget_layout(u->dlg, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return 0;
}

void pk_searchui_dialogue_close(PkSearchUi *u) { ui_close(&u->dlg); }

void pk_searchui_modal_close(PkSearchUi *u)
{
    modal_free(u);
    u->modal_kind = PKS_MODAL_NONE;
}

static void modal_ok(PkSearchUi *u, int kind)
{
    PkWNode *ok = pk_widget_find(u->modal, "OkButton");
    if (ok) ok->hovered = 1;   /* foco inicial */
    u->modal_kind = kind;
    u->modal_t = 0.0f;
    if (kind == PKS_MODAL_ITEM && u->modal->root) u->modal->root->opacity = 0.0f;
    pk_widget_layout(u->modal, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

int pk_searchui_item(PkSearchUi *u, const char *title, const char *desc, const char *image)
{
    modal_free(u);
    if (!(u->modal = ui_open(u, ITEM_UI))) return -1;
    put(u, u->modal, "Text_Heading", title);
    put(u, u->modal, "Text_Sub", desc);
    hide(u->modal, "SoulTrickHelpButton");   /* chaves nao tem alma: 0x144e2fff0 vazio */
    float w = 0.0f, h = 0.0f;
    PkWNode *im = pk_widget_find(u->modal, "Image_Item");
    if (im && image[0] && pk_chobi_tex_size(u->ios, image, &w, &h) == 0) pk_widget_set_brush_texture(u->modal, im, image, w, h);
    else SU_LOG("[BUSCA] WB_ItemGet sem imagem (%s)", image);
    modal_ok(u, PKS_MODAL_ITEM);
    SU_LOG("[BUSCA] WB_ItemGet: %s (%.0fx%.0f)", title, (double)w, (double)h);
    return 0;
}

int pk_searchui_tutorial(PkSearchUi *u, const char *title, const char *body)
{
    modal_free(u);
    if (!(u->modal = ui_open(u, TUTORIAL_UI))) return -1;
    put(u, u->modal, "Text_Title", title);
    put(u, u->modal, "Text_Body", body);
    hide(u->modal, "Text_SubTitle");
    PkWNode *p = pk_widget_find(u->modal, "TitlePanel");
    if (p) p->vis = title[0] ? 3 : 1;
    modal_ok(u, PKS_MODAL_TUTORIAL);
    SU_LOG("[BUSCA] WB_TutorialDialog: %s / %s", title, body);
    return 0;
}

int pk_searchui_soul(PkSearchUi *u, const PkSoulResult *r)
{
    modal_free(u);
    if (r->skill && r->mg && u->audio && (u->tl = (PkTrickList *)calloc(1, sizeof(PkTrickList))) != NULL) {
        if (pk_tricklist_open_soul(u->tl, u->s, u->ios, u->text, &u->host, u->audio, (PkMainGame *)r->mg, r->skill) == 0) {
            u->modal = &u->tl->ws;
            u->modal_kind = PKS_MODAL_SOULTRICK;
            u->modal_t = 0.0f;
            return 0;
        }
        free(u->tl);
        u->tl = NULL;
        SU_LOG("[BUSCA] WB_SoulTrickResult nao abriu: usando o WB_SoulResult");
    }
    if (!(u->modal = ui_open(u, SOUL_UI))) return -1;
    PkWidgetSys *ws = u->modal;
    put_int(ws, "AlcoholMaxValueText", r->alc);
    put_bonus(ws, "AlcoholMaxBonusText", r->alc_bonus);
    put_int(ws, "LPValueText", r->lp);
    put_bonus(ws, "LPBonusText", 0);
    put_int(ws, "InitialHandValueText", r->hand);
    put_bonus(ws, "InitialHandBonusText", 0);
    put_int(ws, "HandLimitValueText", r->limit);
    put_bonus(ws, "HandLimitBonusText", r->limit_bonus);
    u->mg = r->mg;
    if ((u->row = (PkSoulRow *)calloc(1, sizeof(*u->row))) != NULL) {
        SU_LOG("[BUSCA] WB_SoulResult: %d almas", pk_soulrow_open(u->row, ws, (PkMainGame *)r->mg));
        u->row->in_on = pk_widget_anim_load(ws, "In", &u->row->in) == 0;
        if (u->row->in_on) pk_widget_anim_apply(&u->row->in, 0.0f);
    }
    modal_ok(u, PKS_MODAL_SOUL);
    return 0;
}

static void fade_start(PkSFade *f, float to, float dur)
{
    f->from = f->v;
    f->to = to;
    f->t = 0.0f;
    f->dur = dur > 0.0f ? dur : 0.0f;
    if (f->dur <= 0.0f) f->v = to;
}

static void fade_tick(PkSFade *f, float dt)
{
    if (f->t >= f->dur) return;
    f->t += dt;
    float k = f->t >= f->dur ? 1.0f : f->t / f->dur;
    f->v = f->from + (f->to - f->from) * k;
}

void pk_searchui_image(PkSearchUi *u, const char *image, float px, float py, float height, float angle, float fade)
{
    PkWDraw *d = &u->scr_d;
    float w = 0.0f, h = 0.0f;
    memset(d, 0, sizeof(*d));
    u->scr.ndraws = 0;
    if (!image[0] || pk_chobi_tex_size(u->ios, image, &w, &h) != 0 || h <= 0.0f) {
        SU_LOG("[BUSCA] ShowScreenImage: %s nao encontrada", image);
        return;
    }
    snprintf(u->scr_path, sizeof(u->scr_path), "%s", image);
    float dh = height * 0.01f * PK_W_LAYOUT_H, dw = dh * w / h;
    float cx = px * 0.01f * PK_W_LAYOUT_W, cy = py * 0.01f * PK_W_LAYOUT_H;
    d->res = u->scr_path;
    d->res_kind = PKW_RES_TEXTURE;
    d->draw_as = 3;
    d->x = cx - dw * 0.5f;
    d->y = cy - dh * 0.5f;
    d->w = d->img[0] = dw;
    d->h = d->img[1] = dh;
    d->uv[2] = d->uv[3] = 1.0f;
    memset(d->rgba, 255, 4);
    if (angle != 0.0f) {
        float a = angle * 0.0174532925f, c = cosf(a), s = sinf(a);
        d->has_rot = 1;
        d->rot[0] = c;
        d->rot[1] = s;
        d->rot[2] = cx - (c * cx - s * cy);
        d->rot[3] = cy - (s * cx + c * cy);
    }
    u->scr_f.v = 0.0f;
    fade_start(&u->scr_f, 1.0f, fade);
    SU_LOG("[BUSCA] ShowScreenImage %s (%.0fx%.0f em %.0f,%.0f, %.0f graus)", image, (double)dw, (double)dh, (double)cx,
           (double)cy, (double)angle);
}

void pk_searchui_image_hide(PkSearchUi *u, float fade) { fade_start(&u->scr_f, 0.0f, fade); }

void pk_searchui_white(PkSearchUi *u, const uint8_t rgb[3], float to, float dur)
{
    PkWDraw *d = &u->white_d;
    if (rgb) memcpy(d->rgba, rgb, 3);
    d->draw_as = 3;
    d->res_kind = PKW_RES_NONE;
    d->w = PK_W_LAYOUT_W;
    d->y = -8.0f;   /* o layout tem 540 linhas na tela de 544: cobre a sobra */
    d->h = PK_W_LAYOUT_H + 16.0f;
    fade_start(&u->white_f, to, dur);
}

int pk_searchui_update(PkSearchUi *u, float dt, int confirm, int tap, float tx, float ty)
{
    fade_tick(&u->scr_f, dt);
    fade_tick(&u->white_f, dt);
    u->scr_d.rgba[3] = (uint8_t)(u->scr_f.v * 255.0f + 0.5f);
    u->white_d.rgba[3] = (uint8_t)(u->white_f.v * 255.0f + 0.5f);
    u->scr.ndraws = u->scr_d.res && u->scr_d.rgba[3];
    u->white.ndraws = u->white_d.rgba[3] != 0;
    if (!u->modal) return 0;
    float t0 = u->modal_t;
    u->modal_t += dt;
    if (u->modal_kind == PKS_MODAL_ITEM && t0 < ITEM_FADE && u->modal->root) {
        u->modal->root->opacity = u->modal_t >= ITEM_FADE ? 1.0f : u->modal_t / ITEM_FADE;
        pk_widget_layout(u->modal, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    }
    if (u->modal_kind == PKS_MODAL_SOULTRICK) {
        if (pk_tricklist_input(u->tl, dt, u->in_dir, confirm && !tap, u->in_cancel, tap, tx, ty) != PK_TRICKLIST_CLOSED) return 0;
        pk_searchui_modal_close(u);
        return 1;
    }
    if (u->row) {   /* almas em cima, OK embaixo */
        PkSoulRow *q = u->row;
        int f = q->focus, h = tap ? pk_soulrow_hit(q, tx, ty) : -1;
        if (h >= 0) f = h;
        else if (u->in_dir == 1 && f < 0) f = q->n - 1;
        else if (u->in_dir == 2) f = -1;
        else if (u->in_dir == 3 && f > 0) f--;
        else if (u->in_dir == 4 && f >= 0 && f < q->n - 1) f++;
        int ch = pk_soulrow_tick(q, u->modal, dt);
        if (f != q->focus) {
            pk_soulrow_focus(q, u->modal, (const PkMainGame *)u->mg, f);
            PkWNode *ok = pk_widget_find(u->modal, "OkButton");
            if (ok) ok->hovered = (uint8_t)(f < 0);
            ch = 1;
        }
        if (q->in_on) {
            q->in_t += dt;
            if (q->in_t >= q->in.length) { q->in_t = q->in.length; q->in_on = 0; }
            pk_widget_anim_apply(&q->in, q->in_t);
            ch = 1;
        }
        if (ch) pk_widget_layout(u->modal, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        if (q->focus >= 0 && !tap) confirm = 0;
    }
    /* WB_SoulResult nao tem espera no C++: 1 quadro para nao reusar o X anterior */
    if (u->modal_kind == PKS_MODAL_ITEM ? t0 < ITEM_FADE : t0 <= 0.0f) return 0;
    if (tap) confirm = pk_widget_hit(u->modal, "OkButton", tx, ty);
    if (!confirm) return 0;
    modal_free(u);
    u->modal_kind = PKS_MODAL_NONE;
    return 1;
}
