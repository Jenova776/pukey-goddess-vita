/* Telas pequenas das cartas de truque (sem GL):
 *  - WB_CoinFlip / WB_CoinFlipResult (carta 8). DefaultGame.ini [BCS_CoinFlipAssetSettings]: velocidade 100 ->
 *    PF_COINFLIP_A_1212_0, 50 -> _1, 25 -> _2, outra -> _3; resultado T_COINFLIP_I_TYPEA (cara) / TYPEB. IsCurrentFront? =
 *    quadro 0..5 ou >= 15. WB_CoinFlipResult: animacao "Start".
 *  - PlayCardUseAnim (exe 0x144d40310/0x144d40640/0x144d40bb0/0x144d42110), ~0,3 s: a carta usada estica, gira e some; as
 *    outras descem 120 e somem.
 *  - WB_Common_TrickCancelButton (DA_MainGameRule.TrickCancelButtonOffset = (-190,-170)); O ou toque cancela.
 *    APROXIMACAO: ancora e alinhamento no canto inferior direito (a funcao que o poe na tela nao foi lida). */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pk_mg_int.h"

#define COIN_PKG   "/Game/Bacchus/Art/UI/MainGame/CoinFlip/WB_CoinFlip"
#define COINR_PKG  "/Game/Bacchus/Art/UI/MainGame/CoinFlip/WB_CoinFlipResult"
#define COIN_FB    "/Game/Bacchus/Art/Prop/CoinFlip/Animation/PF_COINFLIP_A_1212_"
#define COIN_TEX   "/Game/Bacchus/Art/Prop/CoinFlip/Texture/T_COINFLIP_I_1212/T_COINFLIP_I_TYPE"
#define CANCEL_PKG "/Game/Bacchus/Art/UI/Common/WB_Common_TrickCancelButton"

struct PkTrickFx {
    PkWidgetSys ws;          /* moeda ou botao Cancelar */
    int         kind;        /* 0 nada, 1 moeda, 2 resultado, 3 Cancelar */
    PkWNode    *img;
    PkFlipbook  fb;
    float       t;
    int         frame;
    PkWAnim     an;
    int         has_an;
    int         no_ui;       /* sem host de tela (testes) */
    int         use_card;
    float       use_t, base_op[PKM_MAX_HAND], base_ty[PKM_MAX_HAND], base_a[PKM_MAX_HAND], base_s[PKM_MAX_HAND][2];
};

static PkTrickFx *fx_get(PkMainGame *m)
{
    if (!m->tr.fx) m->tr.fx = (PkTrickFx *)calloc(1, sizeof(PkTrickFx));
    return m->tr.fx;
}

static void ws_close(PkTrickFx *f)
{
    if (!f) return;
    if (f->kind) pk_widget_free(&f->ws);
    memset(&f->ws, 0, sizeof(f->ws));
    f->kind = 0;
    f->img = NULL;
    f->has_an = 0;
}

static int ws_open(PkMainGame *m, PkTrickFx *f, const char *pkg, int kind)
{
    ws_close(f);
    if (!m->has_whost) return -1;
    if (pk_widget_init(&f->ws, m->s, m->ios, m->text, &m->whost) != 0 || pk_widget_load(&f->ws, pkg) != 0) {
        MG_LOG("[TRICK] %s nao carregou", pkg);
        pk_widget_free(&f->ws);
        return -1;
    }
    f->kind = kind;
    return 0;
}

void pkt_ui_free(PkMainGame *m)
{
    if (!m->tr.fx) return;
    ws_close(m->tr.fx);
    pk_flipbook_free(&m->tr.fx->fb);
    free(m->tr.fx);
    m->tr.fx = NULL;
}

PkWidgetSys *pkt_coin_view(const PkMainGame *m)
{
    return m->tr.fx && m->tr.fx->kind ? &m->tr.fx->ws : NULL;
}

/* ---- moeda */
static void coin_frame(PkTrickFx *f)
{
    int n = f->fb.nframes;
    f->frame = n > 0 ? (int)(f->t * f->fb.fps) % n : 0;
    if (n <= 0 || !f->img) return;
    const PkSprite *sp = &f->fb.spr[f->fb.frame[f->frame]];
    float u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
    for (int i = 0; i < 6; i++) {
        if (sp->v[i][2] < u0) u0 = sp->v[i][2];
        if (sp->v[i][2] > u1) u1 = sp->v[i][2];
        if (sp->v[i][3] < v0) v0 = sp->v[i][3];
        if (sp->v[i][3] > v1) v1 = sp->v[i][3];
    }
    pk_widget_set_brush_texture(&f->ws, f->img, sp->tex, 512.0f, 512.0f);
    f->img->brush.draw_as = 3;
    f->img->brush.uv[0] = u0;
    f->img->brush.uv[1] = v0;
    f->img->brush.uv[2] = u1;
    f->img->brush.uv[3] = v1;
    f->img->brush.has_uv = 1;
}

void pkt_coin_open(PkMainGame *m, int speed)
{
    PkTrickFx *f = fx_get(m);
    if (!f) return;
    char p[128];
    snprintf(p, sizeof(p), "%s%d", COIN_FB, speed == 100 ? 0 : speed == 50 ? 1 : speed == 25 ? 2 : 3);
    pk_flipbook_free(&f->fb);
    memset(&f->fb, 0, sizeof(f->fb));
    if (pk_flipbook_load(m->s, m->ios, p, &f->fb) != 0) MG_LOG("[TRICK] %s nao carregou", p);
    f->t = 0.0f;
    f->no_ui = ws_open(m, f, COIN_PKG, 1) != 0;
    if (!f->no_ui) {
        f->img = pk_widget_find(&f->ws, "Image_Flipbook");
        coin_frame(f);
        pk_widget_layout(&f->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    }
    MG_LOG("[TRICK] WB_CoinFlip: velocidade %d%% (%.0f quadros/s)", speed, (double)f->fb.fps);
}

int pkt_coin_tick(PkMainGame *m, float dt, int confirm)
{
    PkTrickFx *f = m->tr.fx;
    if (!f) return 1;
    f->t += dt;
    if (f->kind == 2) {
        if (f->has_an) pk_widget_anim_apply(&f->an, f->t < f->an.length ? f->t : f->an.length);
        pk_widget_layout(&f->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        return -1;
    }
    int old = f->frame;
    coin_frame(f);
    if (f->kind == 1 && f->frame != old) pk_widget_layout(&f->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return confirm ? f->frame <= 5 || f->frame >= 15 : -1;
}

void pkt_coin_result(PkMainGame *m, int front)
{
    PkTrickFx *f = fx_get(m);
    if (!f || ws_open(m, f, COINR_PKG, 2) != 0) return;
    char p[128];
    snprintf(p, sizeof(p), "%s%c", COIN_TEX, front ? 'A' : 'B');
    f->t = 0.0f;
    f->img = pk_widget_find(&f->ws, "Image_Coin");
    pk_widget_set_brush_texture(&f->ws, f->img, p, 512.0f, 512.0f);
    f->has_an = pk_widget_anim_load(&f->ws, "Start", &f->an) == 0;
    if (f->has_an) pk_widget_anim_apply(&f->an, 0.0f);
    pk_widget_layout(&f->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

void pkt_coin_close(PkMainGame *m) { ws_close(m->tr.fx); }

/* ---- Cancelar */
void pkt_cancel_open(PkMainGame *m)
{
    PkTrickFx *f = fx_get(m);
    if (!f || ws_open(m, f, CANCEL_PKG, 3) != 0 || !f->ws.root) return;
    f->ws.root->rt_t[0] = PK_W_LAYOUT_W - 190.0f - 220.0f;
    f->ws.root->rt_t[1] = PK_W_LAYOUT_H - 170.0f - 60.0f;
    f->img = pk_widget_find(&f->ws, "SkipButton");
    pk_widget_layout(&f->ws, 220.0f, 60.0f);
}

int pkt_cancel_tick(PkMainGame *m, float dt)
{
    PkTrickFx *f = m->tr.fx;
    (void)dt;
    if (m->in_cancel) return 1;
    if (!f || f->kind != 3 || !f->img || !m->in_tap) return 0;
    return m->in_tx >= f->img->ax && m->in_tx <= f->img->ax + f->img->aw && m->in_ty >= f->img->ay &&
           m->in_ty <= f->img->ay + f->img->ah;
}

void pkt_cancel_close(PkMainGame *m)
{
    if (m->tr.fx && m->tr.fx->kind == 3) ws_close(m->tr.fx);
}

/* ---- PlayCardUseAnim */
void pkt_use_begin(PkMainGame *m, int card)
{
    PkTrickFx *f = fx_get(m);
    PkTrickUi *u = m->trick;
    if (!f) return;
    f->use_card = card;
    f->use_t = 0.0f;
    for (int i = 0; u && u->has_ws && i < u->ncards; i++) {
        if (!u->card[i]) continue;
        f->base_op[i] = u->card[i]->opacity;
        f->base_ty[i] = u->card[i]->rt_t[1];
        f->base_a[i] = u->card[i]->rt_angle;
        f->base_s[i][0] = u->card[i]->rt_s[0];
        f->base_s[i][1] = u->card[i]->rt_s[1];
    }
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

int pkt_use_tick(PkMainGame *m, float dt)
{
    PkTrickFx *f = m->tr.fx;
    PkTrickUi *u = m->trick;
    if (!f) return 1;
    f->use_t += dt;
    if (u && u->has_ws) {
        float t = f->use_t, uo = clamp01(t * 7.0f);
        uo = uo * uo * uo;
        for (int i = 0; i < u->ncards; i++) {
            PkWNode *c = u->card[i];
            if (!c) continue;
            if (i != f->use_card) {
                c->rt_t[1] = f->base_ty[i] + 120.0f * uo;
                c->opacity = f->base_op[i] * (1.0f - uo);
                continue;
            }
            float sx, sy, a, op = 1.0f;
            if (t <= 0.047857f) {
                float k = t * 20.8955f;
                k = k * k * k;
                sx = 1.0f + 0.09f * k;
                sy = 1.0f - 0.09f * k;
                a = 9.0f * k;
            } else {
                float q = 1.0f - clamp01((t - 0.047857f) * 4.946996f), v = 1.0f - q * q, w = clamp01((t - 0.047857f) * 3.966f);
                sx = 1.09f + (0.91f - 1.09f) * v;
                sy = 0.91f + (1.05f - 0.91f) * v;
                a = 9.0f - 115.0f * v;
                op = (1.0f - w) * (1.0f - w);
            }
            c->rt_s[0] = f->base_s[i][0] * sx;
            c->rt_s[1] = f->base_s[i][1] * sy;
            c->rt_angle = f->base_a[i] + a;
            c->opacity = f->base_op[i] * op;
        }
        if (u->dlg) u->dlg->opacity = 1.0f - uo;
        if (u->hand_item) u->hand_item->opacity = 1.0f - uo;
        pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    }
    return f->use_t >= 0.3f;
}

/* TrickOveruse 0x144df0120: a carta 3 (SelfDestructTrick) zerou o AlcoholMax do jogador (final 06) */
int pkt_overuse(const PkMainGame *m) { return m->player_alcohol_max < 1; }
