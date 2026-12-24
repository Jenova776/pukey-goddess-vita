/* Escolha de dificuldade: ver pk_difficulty.h. */
#include "pk_difficulty.h"
#include "pk_check.h"

#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define DF_LOG pk_logf
#else
#define DF_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define DIFF_UI "/Game/Bacchus/Art/UI/Title/WB_DifficultySelect"
#define LAYOUT_W 1920.0f
#define LAYOUT_H 1080.0f

static const char *k_focus_names[4] = { "Card_Normal", "Card_Hard", "YesButton", "NoButton" };

/* BCS_DifficultyCard (ctor 0x144cefb80): BandColorSelected branco, BandColorUnselected 0,35,
 * UnselectedContentOpacity 0,55 */
static void card_set_selected(PkWidgetSys *ws, const char *card, int sel)
{
    PkWNode *c = pk_widget_find(ws, card);
    if (!c || !c->nkids) return;
    PkWNode *root = c->kids[0];
    PkWNode *chk = pk_widget_find_in(root, "Image_Check");
    PkWNode *band = pk_widget_find_in(root, "Image_Band");
    PkWNode *content = pk_widget_find_in(root, "CardContent");
    if (chk) chk->vis = sel ? 4 : 2;
    if (band) {
        float v = sel ? 1.0f : 0.35f;
        band->color[0] = band->color[1] = band->color[2] = v;
        band->color[3] = 1.0f;
    }
    if (content) content->opacity = sel ? 1.0f : 0.55f;
}

/* NativePreConstruct do card (0x144e5cf70): Text_Title = TitleText, Text_Description = DescriptionText.
 * As propriedades ficam na instancia (Card_Normal/Card_Hard); o hook do widget nao as conhece -> lidas aqui
 * pelo pk_text com as chaves da arvore (conferidas em tools/widget_tree.py). */
static void card_texts(PkDifficultyDlg *d, const char *card, const char *title_key, const char *desc_key)
{
    PkWNode *c = pk_widget_find(&d->ws, card);
    if (!c || !c->nkids || !d->ws.text) return;
    const char *t = pk_text_get(d->ws.text, title_key), *x = pk_text_get(d->ws.text, desc_key);
    if (t) pk_widget_set_text(&d->ws, pk_widget_find_in(c->kids[0], "Text_Title"), t);
    if (x) pk_widget_set_text(&d->ws, pk_widget_find_in(c->kids[0], "Text_Description"), x);
}

static void set_num(PkWidgetSys *ws, PkWNode *root, const char *name, int v)
{
    char b[32];
    snprintf(b, sizeof(b), "%d", v);
    PkWNode *n = root ? pk_widget_find_in(root, name) : pk_widget_find(ws, name);
    if (n) pk_widget_set_text(ws, n, b);
}

/* 0x144e5d600: "%d (+%d)" quando ha bonus, senao so o numero */
static void set_stat(PkWidgetSys *ws, const char *name, int v, int bonus)
{
    char b[48];
    if (bonus > 0) snprintf(b, sizeof(b), "%d (+%d)", v, bonus);
    else snprintf(b, sizeof(b), "%d", v);
    PkWNode *n = pk_widget_find(ws, name);
    if (n) pk_widget_set_text(ws, n, b);
}

/* WB_GameOver_Gauge (bytecode): SetXPTableDifficulty + Init(EffectiveTotalXP, Level) -> Update Text:
 * Next = Need[L] - Need[L-1]; atual = min(XP - Need[L-1], Next); barra = atual/Next; nivel e nivel maximo */
static void gauge(PkDifficultyDlg *d, const PkDifficultyPreview *pv)
{
    PkWNode *g = pk_widget_find(&d->ws, "WB_GameOver_Gauge");
    if (!g || !g->nkids) return;
    PkWNode *r = g->kids[0];
    int32_t need[PK_PROGRESS_MAX_ROWS];
    int n = pk_progress_cumulative(d->prog, d->selected, need, PK_PROGRESS_MAX_ROWS);
    int L = pv->level, last = n - 1;
    int li = L < last ? L : last;
    int next = 0, cur = pv->effective_xp;
    if (n > 0) {
        if (L == 0) next = need[0];
        else next = li >= 1 ? need[li] - need[li - 1] : need[0];
        int base = li >= 1 ? need[li - 1] : 0;
        cur = L == 0 ? pv->effective_xp : pv->effective_xp - base;
        if (cur > next) cur = next;
    }
    set_num(&d->ws, r, "Text_CurrentXP", cur);
    set_num(&d->ws, r, "Text_NextXP", next);
    set_num(&d->ws, r, "Text_CurrentLevel", L);
    set_num(&d->ws, r, "Text_MaxLevel", pv->max_level);
    PkWNode *pb = pk_widget_find_in(r, "ProgressBar");
    if (pb) pb->percent = next > 0 ? (float)cur / (float)next : 0.0f;
}

static void select_difficulty(PkDifficultyDlg *d, int diff)
{
    d->selected = diff == PK_DIFF_HARD ? PK_DIFF_HARD : PK_DIFF_NORMAL;
    card_set_selected(&d->ws, "Card_Normal", d->selected != PK_DIFF_HARD);
    card_set_selected(&d->ws, "Card_Hard", d->selected == PK_DIFF_HARD);
    PkDifficultyPreview pv;
    pk_progress_preview(d->prog, d->selected, &pv);
    set_stat(&d->ws, "Text_AlcoholMax", pv.alcohol_max, pv.alcohol_bonus);
    set_stat(&d->ws, "Text_LP", pv.lp, pv.lp_bonus);
    set_stat(&d->ws, "Text_InitialHandCount", pv.initial_hand, pv.initial_hand_bonus);
    set_stat(&d->ws, "Text_HandLimit", pv.hand_limit, pv.hand_limit_bonus);
    gauge(d, &pv);   /* OnPreviewChanged (BP) */
}

static void set_focus(PkDifficultyDlg *d, int f)
{
    d->focus = f;
    for (int i = 0; i < 4; i++) {
        PkWNode *n = pk_widget_find(&d->ws, k_focus_names[i]);
        if (n) n->hovered = (uint8_t)(i == f);
    }
    if (f == PK_DIFF_FOCUS_NORMAL || f == PK_DIFF_FOCUS_HARD) select_difficulty(d, f);
}

int pk_difficulty_open(PkDifficultyDlg *d, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                       const PkProgress *prog)
{
    memset(d, 0, sizeof(*d));
    d->prog = prog;
    pk_widget_init(&d->ws, s, ios, text, host);
    if (pk_widget_load(&d->ws, DIFF_UI) != 0) return -1;
    card_texts(d, "Card_Normal", "SYS_SELECT_DIFFICULTY_01_TITLE", "SYS_SELECT_DIFFICULTY_01_TEXT");
    card_texts(d, "Card_Hard", "SYS_SELECT_DIFFICULTY_02_TITLE", "SYS_SELECT_DIFFICULTY_02_TEXT");
    /* moedas (WB_Coin: Sync Coin = GetCoin) */
    PkWNode *coin = pk_widget_find(&d->ws, "WB_Coin");
    if (coin && coin->nkids) set_num(&d->ws, coin->kids[0], "Money_text", prog->coin);
    pk_glyph_set(&d->ws, pk_widget_find(&d->ws, "BackGuideGlyph"), PK_GLYPH_BACK);
    /* foco inicial = card selecionado (slot 157 0x144e5d680) */
    set_focus(d, PK_DIFF_FOCUS_NORMAL);
    static int s_warned;
    if (!s_warned++)
        DF_LOG("[UNIMPLEMENTED] dificuldade: grade de navegacao do UINav aproximada (cards em coluna, Sim/Nao embaixo)");
    pk_widget_layout(&d->ws, LAYOUT_W, LAYOUT_H);
    return 0;
}

void pk_difficulty_close(PkDifficultyDlg *d)
{
    pk_widget_free(&d->ws);
}

int pk_difficulty_input(PkDifficultyDlg *d, int dir, int confirm, int cancel, int tap, float tx, float ty)
{
    int r = PK_DLG_NONE, f = d->focus;
    if (tap) {
        for (int i = 0; i < 4; i++)
            if (pk_widget_hit(&d->ws, k_focus_names[i], tx, ty)) {
                if (i <= PK_DIFF_FOCUS_HARD) {   /* clique no card: so seleciona (com mouse nao muda o foco) */
                    set_focus(d, i);
                } else {
                    set_focus(d, i);
                    confirm = 1;
                }
                break;
            }
    }
    switch (dir) {
    case 1: f = f == PK_DIFF_FOCUS_HARD ? PK_DIFF_FOCUS_NORMAL : f >= PK_DIFF_FOCUS_YES ? PK_DIFF_FOCUS_HARD : f; break;
    case 2: f = f == PK_DIFF_FOCUS_NORMAL ? PK_DIFF_FOCUS_HARD : f == PK_DIFF_FOCUS_HARD ? PK_DIFF_FOCUS_YES : f; break;
    case 3: if (f == PK_DIFF_FOCUS_NO) f = PK_DIFF_FOCUS_YES; break;
    case 4: if (f == PK_DIFF_FOCUS_YES) f = PK_DIFF_FOCUS_NO; break;
    default: break;
    }
    if (f != d->focus) set_focus(d, f);
    if (cancel) r = PK_DLG_CANCEL;
    else if (confirm) {
        if (d->focus <= PK_DIFF_FOCUS_HARD) set_focus(d, PK_DIFF_FOCUS_YES);   /* 0x144e5d6a0 */
        else r = d->focus == PK_DIFF_FOCUS_YES ? PK_DLG_CONFIRM : PK_DLG_CANCEL;
    }
    pk_widget_layout(&d->ws, LAYOUT_W, LAYOUT_H);
    return r;
}
