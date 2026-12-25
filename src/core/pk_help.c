/* Ajuda "?" do jogo principal: ver pk_help.h */
#include "pk_help.h"
#include "pk_soulrow.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define HE_LOG pk_logf
#else
#define HE_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define RULE_HELP "/Game/Bacchus/Art/UI/MainGame/FamRule/WB_MainGame_FamTrickHelpDialog"
#define FADE_IN   0.2f

void pk_help_init(PkHelp *h)
{
    memset(h, 0, sizeof(*h));
    h->focus = h->back = h->bottle = h->tap_bottle = -1;
}

void pk_help_free(PkHelp *h)
{
    if (h->dlg_on) pk_widget_free(&h->dlg);
    pk_help_init(h);
}

static void add(PkHelp *h, PkWidgetSys *ws, PkWNode *n, int kind, int idx, int show)
{
    if (!n) return;
    int v = show ? 4 : 1;
    if (n->vis != v) { n->vis = (uint8_t)v; n->hovered = 0; pk_widget_layout(ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H); }
    if (!show || h->n >= PK_HELP_MAX || n->aw <= 0.0f) return;
    h->ws[h->n] = ws;
    h->node[h->n] = n;
    h->kind[h->n] = (uint8_t)kind;
    h->idx[h->n++] = (uint8_t)idx;
}

static void rule_buttons(PkHelp *h, const PkMainGame *m, PkWidgetSys *ws, PkWNode *rule)
{
    int on = rule && rule->vis != 1;
    if (!rule) return;
    add(h, ws, pk_widget_find_in(rule, "WB_Guide_Button"), 5, 0, on && m->tr.fam[0] >= 0);
    add(h, ws, pk_widget_find_in(rule, "HelpButton_ActiveFamTrick2"), 5, 1, on && m->tr.fam[1] >= 0);
}

static void collect(PkHelp *h, PkMainGame *m, PkHud *hud, PkChobi *c)
{
    PkWNode *old = h->focus >= 0 && h->focus < h->n ? h->node[h->focus] : NULL;
    int ch = c->choice && c->choice->ext, deck = m->state == PKM_PLAY_DRINK && ch, sug = m->state == PKM_SUGGEST_RULES && ch;
    PkTrickUi *t = m->trick && m->trick->has_ws && !m->trick->has_run ? m->trick : NULL;
    h->n = 0;
    if (hud && hud->ok) {
        if (hud->rtc) add(h, &hud->ws, pk_widget_find_in(hud->rtc, "HelpButton"), 2, 0, deck);
        if (hud->coin) add(h, &hud->ws, pk_widget_find_in(hud->coin, "HelpButton"), 3, 0, (deck || sug) && hud->coin_shown);
        rule_buttons(h, m, &hud->ws, hud->rule);
        for (int i = 0; i < 2; i++)
            if (hud->bonus[i].used) add(h, &hud->bonus[i].ws, pk_widget_find(&hud->bonus[i].ws, "HelpButton"), 0, 0, deck && !hud->bonus[i].closing);
    }
    if (m->suggest_ui) add(h, &m->suggest_ui->ws, pk_widget_find(&m->suggest_ui->ws, "HelpButton_FamTrick"), 1, 0, sug);
    if (t) {
        if (t->dlg) add(h, &t->ws, pk_widget_find_in(t->dlg, "HelpButton_DrunkTrick"), 4, 0, t->dlg->vis != 1 && !t->disc);
        rule_buttons(h, m, &t->ws, pk_widget_find(&t->ws, "CurrentFamRule"));
    }
    if (c->sui && c->sui->dlg) {
        int sk[4], rk[4];
        if (h->soul != h->soul_seen) { h->soul_seen = h->soul; h->soul_ok = pk_soul_tricks(m, h->soul - 1, sk, rk, 4); }
        add(h, c->sui->dlg, pk_widget_find(c->sui->dlg, "SoulTrickHelpButton"), 9, 0, h->soul_ok > 0);
    }
    int f = -1;
    for (int i = 0; old && i < h->n; i++) if (h->node[i] == old) f = i;
    h->focus = f;
}

static void set_sel(PkHelp *h, PkMainGame *m, PkChobi *c, int f, int b)
{
    if (f == h->focus && b == h->bottle) return;
    if (m->gs && b != h->bottle) pk_glass_board_focus(m->gs, b);
    int was = h->focus >= 0 || h->bottle >= 0, on = f >= 0 || b >= 0;
    h->bottle = b;
    if (!was && c->choice) { h->back = c->choice->focus; pk_chobi_choice_set_focus(c, -1); }
    if (!on && c->choice && h->back >= 0) pk_chobi_choice_set_focus(c, h->back);
    if (!on) h->back = -1;
    if (f != h->focus) for (int k = 0; k < 2; k++) {
        int i = k ? f : h->focus;
        if (i < 0) continue;
        h->node[i]->hovered = (uint8_t)k;   /* SetProxyHighlighted 0x144e69a60 */
        pk_widget_layout(h->ws[i], PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    }
    h->focus = f;
}

static void set_focus(PkHelp *h, PkMainGame *m, PkChobi *c, int f) { set_sel(h, m, c, f, -1); }

static float mid_y(const PkWNode *n) { return n->ay + n->ah * 0.5f; }

/* fila da escolha das bebidas (0x144e50610). 1 = a direcao foi usada */
static int chain_nav(PkHelp *h, PkMainGame *m, PkChobi *c, int dir, int nb)
{
    enum { ROW = -2 };
    int ch[PK_HELP_MAX + 1], n = 0, at = -1, coin = -1, round = -1;
    for (int i = 0; i < h->n; i++) {   /* de baixo para cima */
        int k = n++;
        while (k > 0 && mid_y(h->node[ch[k - 1]]) < mid_y(h->node[i])) { ch[k] = ch[k - 1]; k--; }
        ch[k] = i;
        if (h->kind[i] == 3) coin = i;
        if (h->kind[i] == 2) round = i;
    }
    int r = 0;
    for (int i = 0; i < n; i++) if (h->kind[ch[i]] == 0) r = i + 1;
    memmove(ch + r + 1, ch + r, sizeof(ch[0]) * (size_t)(n - r));
    ch[r] = ROW;
    n++;
    for (int i = 0; i < n; i++) if (h->bottle >= 0 ? ch[i] == ROW : ch[i] == h->focus) at = i;
    if (dir == 1 || dir == 2) {
        if (at < 0 && dir == 2) return 0;
        int to = dir == 1 ? at + 1 : at - 1;
        if (to >= n) return 1;
        if (to < 0) set_sel(h, m, c, -1, -1);
        else if (ch[to] == ROW) set_sel(h, m, c, -1, m->gs->b_last >= 0 && m->gs->b_last < nb ? m->gs->b_last : nb / 2);
        else set_sel(h, m, c, ch[to], -1);
        return 1;
    }
    if (at < 0) return 0;   /* esquerda/direita trocam de mao */
    if (h->bottle >= 0) {
        int b = h->bottle + (dir == 3 ? -1 : 1), q = dir == 3 ? coin : round;
        if (b >= 0 && b < nb) set_sel(h, m, c, -1, b);
        else if (q >= 0) set_sel(h, m, c, q, -1);
    } else if (h->focus == coin && dir == 4) set_sel(h, m, c, -1, 0);
    else if (h->focus == round && dir == 3) set_sel(h, m, c, -1, nb - 1);
    return 1;
}

static int neighbor(const PkHelp *h, float x, float y, int dir, int skip)
{
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < h->n; i++) {
        const PkWNode *n = h->node[i];
        if (i == skip) continue;
        float dx = n->ax + n->aw * 0.5f - x, dy = n->ay + n->ah * 0.5f - y;
        float a = dir == 1 ? -dy : dir == 2 ? dy : dir == 3 ? -dx : dx, b = dir < 3 ? fabsf(dx) : fabsf(dy);
        if (a <= 1.0f && dir) continue;
        float d = a + b * 2.0f;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static int dlg_show(PkHelp *h)
{
    h->dlg_on = 1;
    h->dlg_t = 0.0f;
    if (h->dlg.root) h->dlg.root->opacity = 0.0f;
    pk_widget_layout(&h->dlg, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return 0;
}

static int open_rule(PkHelp *h, PkMainGame *m, int idx)
{
    int r = m->tr.fam[idx];
    if (r < 0) return -1;
    if (pk_widget_init(&h->dlg, m->s, m->ios, m->text, &m->whost) != 0 || pk_widget_load(&h->dlg, RULE_HELP) != 0) {
        HE_LOG("[AJUDA] WB_MainGame_FamTrickHelpDialog nao carregou");
        pk_widget_free(&h->dlg);
        return -1;
    }
    PkWNode *d = pk_widget_find(&h->dlg, "Dialogue"), *ok = pk_widget_find(&h->dlg, "OkButton");
    if (d) pk_maingame_rule_dialogue(m, &h->dlg, d, r);
    if (ok) ok->hovered = 1;
    return dlg_show(h);
}

static void open_help(PkHelp *h, PkMainGame *m, PkChobi *c, int i)
{
    static const char *const key[10] = { "HELP_010", "HELP_040", "HELP_000", "HELP_030", "HELP_020", 0, 0, "HELP_050", "HELP_060", 0 };
    int k = h->kind[i], r;
    char t[48], b[48];
    pk_chobi_ui_se(c, "/Game/Bacchus/Audio/SE/ClickButton");
    if (k == 5) r = open_rule(h, m, h->idx[i]);
    else if (k == 9) r = pk_soulhelp_open(&h->dlg, m, h->soul - 1) == 0 ? dlg_show(h) : -1;
    else {
        const char *p = k == 2 && m->game_level >= 5 ?   /* DA_GameLevel_05 = Modo Desafio */ "SYS_DIALOGUE_99inHELL" : key[k];
        snprintf(t, sizeof(t), "%s_TITLE", p);
        snprintf(b, sizeof(b), "%s_TEXT", p);
        r = pk_chobi_tutorial(c, t, b);
    }
    HE_LOG("[AJUDA] '?' tipo %d%s", k, r == 0 ? "" : ": NAO abriu");
}

int pk_help_tick(PkHelp *h, PkMainGame *m, PkHud *hud, PkChobi *c, float dt, int dir, int ok, int cancel, int tap, float tx, float ty)
{
    if (h->dlg_on) {
        h->dlg_t += dt;
        float a = h->dlg_t < FADE_IN ? h->dlg_t / FADE_IN : 1.0f;
        if (h->dlg.root && h->dlg.root->opacity != a) {
            h->dlg.root->opacity = a;
            pk_widget_layout(&h->dlg, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        }
        if (a >= 1.0f && (ok || cancel || (tap && pk_widget_hit(&h->dlg, "OkButton", tx, ty)))) {
            pk_widget_free(&h->dlg);
            h->dlg_on = 0;
            pk_chobi_ui_se(c, "/Game/Bacchus/Audio/SE/ClickButton");
        }
        return 1;
    }
    if (!m) return 0;
    collect(h, m, hud, c);
    int nb = m->state == PKM_PLAY_DRINK && c->choice && c->choice->ext && m->gs ? pk_glass_board_count(m->gs) : 0;
    if (h->bottle >= nb) set_sel(h, m, c, h->focus, -1);
    if (h->focus < 0 && h->bottle < 0) h->back = -1;
    if (pk_chobi_modal_open(c)) return 0;   /* o WB_TutorialDialog trata a propria entrada */
    PkTrickUi *t = m->trick && m->trick->has_ws && !m->trick->has_run && !m->trick->hand_pressed ? m->trick : NULL;
    int idle = (c->choice && (c->choice->ext || (c->sui && c->sui->dlg)) && c->choice->pressed < 0 && !c->choice->closing) || (t && !t->disc);
    if (!idle || (!h->n && !nb)) { set_focus(h, m, c, -1); return 0; }
    if (tap)
        for (int i = 0; i < h->n; i++) {
            const PkWNode *n = h->node[i];
            /* alvo minimo de 90 x 90 (24 pixels no toque do Vita) */
            float gx = fmaxf(0.0f, 45.0f - n->aw * 0.5f), gy = fmaxf(0.0f, 45.0f - n->ah * 0.5f);
            if (tx >= n->ax - gx && tx <= n->ax + n->aw + gx && ty >= n->ay - gy && ty <= n->ay + n->ah + gy) { open_help(h, m, c, i); return 1; }
        }
    if (nb) {
        if (tap) {
            if (h->tap_bottle >= 0 && h->tap_bottle < nb) { set_sel(h, m, c, -1, h->tap_bottle); return 1; }
            if (h->bottle >= 0) { set_sel(h, m, c, -1, -1); return 0; }
        }
        if (dir) return chain_nav(h, m, c, dir, nb);
        if (h->bottle >= 0) {
            if (cancel) set_sel(h, m, c, -1, -1);
            return cancel || ok;
        }
    }
    if (h->focus < 0) {
        if (dir != 1) return 0;
        int f = neighbor(h, 960.0f, 1080.0f, 1, -1);
        if (f < 0) return 0;
        set_focus(h, m, c, f);
        return 1;
    }
    const PkWNode *n = h->node[h->focus];
    if (dir) {
        int f = neighbor(h, n->ax + n->aw * 0.5f, n->ay + n->ah * 0.5f, dir, h->focus);
        if (f >= 0) set_focus(h, m, c, f);
        else if (dir == 2) set_focus(h, m, c, -1);
    } else if (cancel) set_focus(h, m, c, -1);
    else if (ok) open_help(h, m, c, h->focus);
    return dir || cancel || ok || tap;
}
