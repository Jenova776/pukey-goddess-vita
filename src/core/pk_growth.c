/* WB_GameOver (crescimento), ShowLevelUp e WB_Ending: ver pk_growth.h. */
#include "pk_growth.h"

#include "pk_audio.h"
#include "pk_run.h"
#include "pk_smesh.h"   /* pk_game_path_to_ios */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define GR_LOG pk_logf
#else
#define GR_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define UI_DIR      "/Game/Bacchus/Art/UI/"
#define GROWTH_UI   UI_DIR "GameOver/WB_GameOver"
#define GAUGE_UI    UI_DIR "GameOver/WB_GameOver_Gauge"
#define STATUS_UI   UI_DIR "GameOver/WB_GameOver_StatusUp"
#define OK_UI       UI_DIR "GameOver/WB_LevelUpOk"
#define ENDING_UI   UI_DIR "Ending/WB_Ending"
#define XP_TICK     0.05f   /* timer do gauge */
#define NSTATUS     4

enum { ST_FADE_IN, ST_DELAY, ST_XP, ST_DONE_DELAY, ST_HELP, ST_CHOICE, ST_FADE_OUT, ST_CHOICE_OUT, ST_OK, ST_HOLD, ST_END };

typedef struct {
    PkWNode *root, *old, *nw, *arrow;
    PkWAnim  in;
    uint8_t  has_in;
    float    t;
} StRow;

typedef struct PkGrowth PkGrowth;
typedef struct PkEnding PkEnding;

struct PkGrowth {
    PkWidgetSys ws, ok_ws;
    int         kind, has_ok, st, result, hidden;
    char        retry[64];
    PkWNode    *lv_txt, *max_txt, *cur_txt, *next_txt, *bar, *skip, *rows_root;
    PkWAnim     fade_in, fade_out, up;
    uint8_t     has_in, has_out, has_up, up_on, leveled;
    float       up_t, t, acc;
    int32_t     need[PK_PROGRESS_MAX_ROWS];
    int         nneed, max_lv, lv, xp;
    int         loop_voice, picked;
    StRow       row[NSTATUS];
};

static const char *txt(const PkMainGame *m, const char *key)
{
    const char *t = m->text ? pk_text_get(m->text, key) : NULL;
    if (!t) GR_LOG("[GROWTH] texto %s nao encontrado", key);
    return t ? t : "";
}

static void put_num(PkWidgetSys *ws, PkWNode *n, int v, const char *fmt)
{
    char b[16];
    snprintf(b, sizeof(b), fmt, v);
    if (n) pk_widget_set_text(ws, n, b);
}

static int se_play(PkMainGame *m, const char *name, int loop)
{
    PkChobi *c = m->chobi;
    char p[160], ip[256];
    if (!c || !c->audio.play) return -1;
    snprintf(p, sizeof(p), "/Game/Bacchus/Audio/SE/%s", name);
    pk_game_path_to_ios(p, ip, sizeof(ip));
    return c->audio.play(c->audio.user, ip, 1.0f, loop, PK_AUDIO_BUS_SE);
}

/* DT_PlayerLevelStatus na ordem da tabela 0x14793c9e0 */
static int param(const PkMainGame *m, int lv, int k)
{
    if (!m->prog || m->prog->nrows <= 0) return 0;
    if (lv > m->prog->nrows) lv = m->prog->nrows;
    if (lv < 1) lv = 1;
    const PkLevelRow *r = &m->prog->rows[lv - 1];
    return k == 0 ? r->alcohol_max : k == 1 ? r->trick_count : k == 2 ? r->hand_limit : r->lp;
}

/* Update Text */
static void gauge_text(PkGrowth *g)
{
    int i = g->lv < g->nneed ? g->lv : g->nneed - 1;
    int next = g->nneed <= 0 ? 0 : i > 0 ? g->need[i] - g->need[i - 1] : g->need[0];
    int base = g->nneed > 0 && g->lv > 0 ? g->need[(g->lv < g->nneed ? g->lv : g->nneed) - 1] : 0;
    int cur = g->xp - base;
    if (g->lv >= g->max_lv || cur > next) cur = next;   /* Min; no nivel maximo o medidor fica cheio */
    if (cur < 0) cur = 0;
    put_num(&g->ws, g->cur_txt, cur, "%d");
    put_num(&g->ws, g->next_txt, next, "%d");
    put_num(&g->ws, g->lv_txt, g->lv, "%d");
    put_num(&g->ws, g->max_txt, g->max_lv, "%d");
    if (g->bar) g->bar->percent = next > 0 ? (float)cur / (float)next : 1.0f;
}

static void status_set(PkMainGame *m, PkGrowth *g, int k, int old, int nw)
{
    static const char *const key[NSTATUS] = { "SYS_05BTN_MNU_020", "SYS_05BTN_MNU_022", "SYS_05BTN_MNU_023", "SYS_05BTN_MNU_021" };
    StRow *r = &g->row[k];
    if (!r->root) {
        if (!g->rows_root || !(r->root = pk_widget_instantiate(&g->ws, STATUS_UI))) return;
        pk_widget_add_child(&g->ws, g->rows_root, r->root, 0, 0);
        PkWNode *cat = pk_widget_find_in(r->root, "Text_Category");
        if (cat) pk_widget_set_text(&g->ws, cat, txt(m, key[k]));
        r->old = pk_widget_find_in(r->root, "Text_Old");
        r->nw = pk_widget_find_in(r->root, "Text_New");
        r->arrow = pk_widget_find_in(r->root, "Image_Arrow");
        r->has_in = pk_widget_anim_load_in(&g->ws, STATUS_UI, r->root, "FadeIn", &r->in) == 0;
        if (r->has_in) pk_widget_anim_apply(&r->in, 0.0f);
    }
    put_num(&g->ws, r->old, old, "%02d");
    put_num(&g->ws, r->nw, nw, "%02d");
    if (r->nw) r->nw->vis = old == nw ? 2 : 0;
    if (r->arrow) r->arrow->vis = old == nw ? 2 : 0;
}

static void level_up(PkMainGame *m, PkGrowth *g, int from, int to)
{
    for (int k = 0; k < NSTATUS; k++)
        if (param(m, from, k) != param(m, to, k)) status_set(m, g, k, param(m, from, k), param(m, to, k));
    g->up_on = g->has_up;
    g->up_t = 0.0f;
    g->leveled = 1;
    se_play(m, "LevelUp", 0);
    se_play(m, "LevelCountUp", 0);
    GR_LOG("[GROWTH] nivel %d -> %d", from, to);
}

static void loop_stop(PkMainGame *m, PkGrowth *g)
{
    if (g->loop_voice >= 0 && m->chobi && m->chobi->audio.stop) m->chobi->audio.stop(m->chobi->audio.user, g->loop_voice);
    g->loop_voice = -1;
}

static void skip_set(PkGrowth *g, int on)
{
    if (g->skip) g->skip->vis = on ? 0 : 1;
}

int pk_growth_open(PkMainGame *m, int kind, const char *retry_key)
{
    pk_growth_close(m);
    if (!m->has_whost) return -1;
    PkGrowth *g = (PkGrowth *)calloc(1, sizeof(*g));
    if (!g) return -2;
    if (pk_widget_init(&g->ws, m->s, m->ios, m->text, &m->whost) != 0 || pk_widget_load(&g->ws, GROWTH_UI) != 0) {
        GR_LOG("[GROWTH] WB_GameOver nao carregou");
        pk_widget_free(&g->ws);
        free(g);
        return -3;
    }
    m->growth = g;
    g->kind = kind;
    g->loop_voice = -1;
    snprintf(g->retry, sizeof(g->retry), "%s", retry_key ? retry_key : "");
    g->lv_txt = pk_widget_find(&g->ws, "Text_CurrentLevel");
    g->max_txt = pk_widget_find(&g->ws, "Text_MaxLevel");
    g->cur_txt = pk_widget_find(&g->ws, "Text_CurrentXP");
    g->next_txt = pk_widget_find(&g->ws, "Text_NextXP");
    g->bar = pk_widget_find(&g->ws, "ProgressBar");
    g->skip = pk_widget_find(&g->ws, "SkipButton");
    g->rows_root = pk_widget_find(&g->ws, "VerticalBox_StatusUpRoot");
    PkWNode *lb = g->skip ? pk_widget_find_in(g->skip, "LabelText") : NULL;
    if (lb) pk_widget_set_text(&g->ws, lb, txt(m, "SYS_05BTN_EVT_000"));
    skip_set(g, 0);
    g->has_in = pk_widget_anim_load(&g->ws, "FadeIn", &g->fade_in) == 0;
    g->has_out = pk_widget_anim_load(&g->ws, "FadeOut", &g->fade_out) == 0;
    PkWNode *ga = pk_widget_find(&g->ws, "WB_GameOver_Gauge");
    g->has_up = ga && pk_widget_anim_load_in(&g->ws, GAUGE_UI, ga, "LevelUp", &g->up) == 0;
    if (kind == PKGR_CHOICE_ONLY) {   /* bChallengeChoiceOnly */
        PkWNode *vb = pk_widget_find(&g->ws, "VerticalBox");
        if (vb) vb->vis = 1;
        g->st = ST_DONE_DELAY;
    } else {
        g->xp = m->total_xp;
        if (m->prog && m->prog->nrows > 0) {
            g->nneed = pk_progress_cumulative(m->prog, m->hard, g->need, PK_PROGRESS_MAX_ROWS);
            g->max_lv = pk_progress_max_level(m->prog);
            g->lv = pk_progress_level_for_xp(m->prog, m->total_xp, m->hard);
        } else GR_LOG("[GROWTH] sem DT_PlayerLevelStatus");
        gauge_text(g);
        g->st = kind != PKGR_GAME_OVER && g->has_in ? ST_FADE_IN : ST_DELAY;   /* GA GameOver: bPlayFadeIn = false */
        if (g->has_in) pk_widget_anim_apply(&g->fade_in, g->st == ST_FADE_IN ? 0.0f : g->fade_in.length);
    }
    pk_widget_layout(&g->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    GR_LOG("[GROWTH] WB_GameOver aberto (tipo %d): nivel %d, xp %d + %d", kind, g->lv, g->xp, m->run_alcohol_consumed);
    return 0;
}

void pk_growth_close(PkMainGame *m)
{
    PkGrowth *g = m ? m->growth : NULL;
    if (!g) return;
    loop_stop(m, g);
    if (g->picked && m->chobi) pk_chobi_choice_remove(m->chobi);
    pk_widget_free(&g->ws);
    if (g->has_ok) pk_widget_free(&g->ok_ws);
    free(g);
    m->growth = NULL;
}

static void go(PkGrowth *g, int st)
{
    g->st = st;
    g->t = 0.0f;
}

static void ok_open(PkMainGame *m, PkGrowth *g)
{
    if (pk_widget_init(&g->ok_ws, m->s, m->ios, m->text, &m->whost) == 0 && pk_widget_load(&g->ok_ws, OK_UI) == 0) {
        g->has_ok = 1;
        PkWNode *b = pk_widget_find(&g->ok_ws, "OkButton");
        if (b) b->hovered = 1;
        pk_widget_layout(&g->ok_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    } else {
        pk_widget_free(&g->ok_ws);
        GR_LOG("[GROWTH] WB_LevelUpOk nao carregou");
    }
}

int pk_growth_update(PkMainGame *m, float dt)
{
    PkGrowth *g = m ? m->growth : NULL;
    if (!g) return PKGR_FINISHED;
    if (g->result) return g->result;
    int confirm = m->in_confirm || (m->in_tap && g->st == ST_XP && pk_widget_hit(&g->ws, "SkipButton", m->in_tx, m->in_ty));
    g->t += dt;
    switch (g->st) {
    case ST_FADE_IN:
        pk_widget_anim_apply(&g->fade_in, g->t < g->fade_in.length ? g->t : g->fade_in.length);
        if (g->t >= g->fade_in.length) go(g, ST_DELAY);
        break;
    case ST_DELAY:
        if (g->t < 0.2f) break;
        for (int k = 0; k < NSTATUS; k++) status_set(m, g, k, param(m, g->lv, k), param(m, g->lv, k));
        pk_maingame_add_battle_xp(m);
        if (m->host.on_save) m->host.on_save(m->host.user);
        g->loop_voice = g->xp < m->total_xp ? se_play(m, "ExpGauge_Loop", 1) : -1;
        g->acc = 0.0f;
        skip_set(g, 1);
        go(g, ST_XP);
        break;
    case ST_XP: {
        if (confirm && g->xp < m->total_xp) {   /* SkipToEnd */
            int from = g->lv;
            g->xp = m->total_xp;
            if (m->prog && g->nneed > 0) g->lv = pk_progress_level_for_xp(m->prog, m->total_xp, m->hard);
            if (g->lv != from) level_up(m, g, from, g->lv);
            gauge_text(g);
        }
        int moved = 0;
        for (g->acc += dt; g->acc >= XP_TICK && g->xp < m->total_xp; g->acc -= XP_TICK) {
            g->xp++;
            moved = 1;
            if (g->lv < g->nneed && g->lv < g->max_lv && g->xp == g->need[g->lv]) {
                g->lv++;
                level_up(m, g, g->lv - 1, g->lv);
            }
        }
        if (moved) gauge_text(g);
        if (g->xp < m->total_xp || (g->up_on && g->has_up)) break;
        loop_stop(m, g);
        se_play(m, "ExpGauge_Stop", 0);
        skip_set(g, 0);
        go(g, ST_DONE_DELAY);
        break;
    }
    case ST_DONE_DELAY:
        if (g->t < 0.2f) break;
        /* HELP_060 na 1a subida de nivel (SeenLevelHelp, save +0x17b) */
        if (g->leveled && !(m->save_res[PKR_FLAGS] & PKR_F_LEVEL_HELP) && m->chobi && pk_chobi_tutorial(m->chobi, "HELP_060_TITLE", "HELP_060_TEXT") == 0) {
            pk_maingame_mark(m, PKR_F_LEVEL_HELP);
            go(g, ST_HELP);
            break;
        }
        go(g, ST_HELP);
        break;
    case ST_HELP:
        if (m->chobi && pk_chobi_modal_open(m->chobi)) break;
        if (g->kind == PKGR_LEVEL_UP) {
            ok_open(m, g);
            go(g, ST_OK);
            break;
        }
        if (pk_chobi_choice_open_soul(m->chobi, txt(m, "SYS_05BTN_END_000"),
                                      g->kind == PKGR_LEFT_ONLY ? NULL : txt(m, g->retry[0] ? g->retry : "SYS_05BTN_TTL_000"), 0) != 0) {
            GR_LOG("[GROWTH] escolha nao abriu: volta ao titulo");
            g->result = PKGR_TITLE;
        }
        g->picked = 1;
        go(g, ST_CHOICE);
        break;
    case ST_CHOICE: {
        int ev = pk_chobi_choice_poll(m->chobi);
        if (!(ev & (PKC_CHEV_LEFT_FAST | PKC_CHEV_RIGHT_FAST | PKC_CHEV_LEFT | PKC_CHEV_RIGHT))) break;
        g->picked = ev & (PKC_CHEV_RIGHT_FAST | PKC_CHEV_RIGHT) ? 2 : 1;
        go(g, ST_FADE_OUT);
        break;
    }
    case ST_FADE_OUT: {   /* FadeOut a 0,5x */
        float at = g->t * 0.5f;
        if (g->has_out) pk_widget_anim_apply(&g->fade_out, at < g->fade_out.length ? at : g->fade_out.length);
        if (g->has_out && at < g->fade_out.length) break;
        pk_chobi_choice_fade_out(m->chobi);
        go(g, ST_CHOICE_OUT);
        break;
    }
    case ST_CHOICE_OUT:
        if (g->t < 0.6f) break;
        g->result = g->picked == 2 ? PKGR_RETRY : PKGR_TITLE;
        break;
    case ST_OK:
        if (g->has_ok && !m->in_confirm && !(m->in_tap && pk_widget_hit(&g->ok_ws, "OkButton", m->in_tx, m->in_ty))) break;
        if (g->has_ok) { pk_widget_free(&g->ok_ws); g->has_ok = 0; }
        se_play(m, "ClickButton", 0);
        g->hidden = 1;
        go(g, ST_HOLD);
        break;
    case ST_HOLD:
        if (g->t >= 0.5f) g->result = PKGR_FINISHED;
        break;
    default: break;
    }
    for (int k = 0; k < NSTATUS; k++) {
        StRow *r = &g->row[k];
        if (!r->root || !r->has_in || r->t >= r->in.length) continue;
        r->t += dt;
        pk_widget_anim_apply(&r->in, r->t < r->in.length ? r->t : r->in.length);
    }
    if (g->up_on) {
        g->up_t += dt * 0.5f;
        pk_widget_anim_apply(&g->up, g->up_t < g->up.length ? g->up_t : g->up.length);
        if (g->up_t >= g->up.length) g->up_on = 0;
    }
    pk_widget_layout(&g->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return g->result;
}

PkWidgetSys *pk_growth_ws(PkMainGame *m) { return m && m->growth && !m->growth->hidden ? &m->growth->ws : NULL; }
PkWidgetSys *pk_growth_ok_ws(PkMainGame *m) { return m && m->growth && m->growth->has_ok ? &m->growth->ok_ws : NULL; }

/* ---------------------------------------------------------------- WB_Ending */

struct PkEnding {
    PkWidgetSys ws;
    PkWNode    *part[8];      /* tudo menos o BK (0x144d99a50) */
    int         npart;
    int         st;           /* 0 parado, 1 aparecendo, 2 sumindo (sem KeepBack), 3 sumindo, 4 so o fundo preto */
    float       a, from, t, dur, keep;
};

static void ending_alpha(struct PkEnding *e, float a)
{
    e->a = a;
    if (e->st == 2) { if (e->ws.root) e->ws.root->opacity = a; }
    else for (int i = 0; i < e->npart; i++) e->part[i]->opacity = a;
    pk_widget_layout(&e->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

void pk_ending_close(PkMainGame *m)
{
    if (!m->ending) return;
    pk_widget_free(&m->ending->ws);
    free(m->ending);
    m->ending = NULL;
}

/* 0x144d99b30: zoom limitado a 1..8; a regiao de lado 1/zoom fica centrada no foco sem sair da imagem */
static void ending_picture(PkMainGame *m, struct PkEnding *e, PkWNode *im, const PkEndingArgs *a)
{
    float w = 0.0f, h = 0.0f, z = a->zoom < 1.0f ? 1.0f : a->zoom > 8.0f ? 8.0f : a->zoom, c[2];
    if (!im || !a->image[0]) return;
    if (pk_chobi_tex_size(m->ios, a->image, &w, &h) != 0) { GR_LOG("[ENDING] imagem %s nao encontrada", a->image); return; }
    pk_widget_set_brush_texture(&e->ws, im, a->image, w / z, h / z);
    float half = 0.5f / z;
    for (int k = 0; k < 2; k++) c[k] = a->focus[k] < half ? half : a->focus[k] > 1.0f - half ? 1.0f - half : a->focus[k];
    if (z > 1.0f) {
        im->brush.uv[0] = c[0] - half;
        im->brush.uv[1] = c[1] - half;
        im->brush.uv[2] = c[0] + half;
        im->brush.uv[3] = c[1] + half;
        im->brush.has_uv = 1;
    }
}

int pk_ending_show(PkMainGame *m, const PkEndingArgs *a)
{
    pk_ending_close(m);
    if (!m->has_whost) return -1;
    struct PkEnding *e = (struct PkEnding *)calloc(1, sizeof(*e));
    if (!e) return -2;
    if (pk_widget_init(&e->ws, m->s, m->ios, m->text, &m->whost) != 0 || pk_widget_load(&e->ws, ENDING_UI) != 0) {
        GR_LOG("[ENDING] WB_Ending nao carregou");
        pk_widget_free(&e->ws);
        free(e);
        return -3;
    }
    m->ending = e;
    static const char *const names[8] = { "PictureSizeBox", "FullPictureScaleBox", "FullPictureImage", "FullVoiceBand", "FullVoiceText",
                                          "FullNameBand", "NameText", "CommonFrame" };
    PkWNode *n[8];
    for (int i = 0; i < 8; i++) {
        n[i] = pk_widget_find(&e->ws, names[i]);
        if (!n[i]) GR_LOG("[ENDING] widget %s ausente", names[i]);
        else if (i != 2) e->part[e->npart++] = n[i];
    }
    int full = a->full && n[1] && n[2], voice = a->voice[0] != 0;
    if (n[1]) n[1]->vis = full ? 3 : 1;
    if (n[3]) n[3]->vis = full && voice ? 3 : 1;
    if (n[5]) n[5]->vis = full ? 3 : 1;
    if (n[0]) n[0]->vis = full ? 1 : 4;
    PkEndingArgs b = *a;
    if (!full) { b.zoom = 1.0f; b.focus[0] = b.focus[1] = 0.5f; }
    ending_picture(m, e, full ? n[2] : pk_widget_find(&e->ws, "PictureImage"), &b);
    /* CommonFrame.SetHeading(Heading, Full ? "" : Voice) 0x144e375e0 */
    PkWNode *hr = pk_widget_find(&e->ws, "HeadingRoot"), *ht = pk_widget_find(&e->ws, "HeadingTextBlock");
    PkWNode *hs = pk_widget_find(&e->ws, "HeadingSerifTextBlock"), *hi = pk_widget_find(&e->ws, "HeadingFrameImage");
    int serif = !full && voice;
    if (hr) hr->vis = a->heading[0] ? 3 : 1;
    if (ht) pk_widget_set_text(&e->ws, ht, a->heading[0] ? txt(m, a->heading) : "");
    if (hs) { pk_widget_set_text(&e->ws, hs, serif ? txt(m, a->voice) : ""); hs->vis = serif ? 3 : 1; }
    if (hi) {   /* HeadingFrameTexture / HeadingSerifFrameTexture do CDO do WB_Common_Frame */
        const char *tex = serif ? UI_DIR "Common/Texture/FRAME_HEADING_SERIF" : UI_DIR "Common/Texture/FRAME_HEADING_NORMAL";
        pk_widget_set_brush_texture(&e->ws, hi, tex, 0.0f, 0.0f);   /* 0x143d9cb70 troca so o recurso: ImageSize fica 883x226 */
    }
    if (n[4]) { pk_widget_set_text(&e->ws, n[4], full && voice ? txt(m, a->voice) : ""); n[4]->vis = full ? 3 : 1; }
    if (n[6]) pk_widget_set_text(&e->ws, n[6], a->name[0] ? txt(m, a->name) : "");
    if (voice && m->chobi && m->chobi->audio.play) {   /* DialogueVoiceDirectory/<chave>, 2D */
        char p[160], ip[256];
        snprintf(p, sizeof(p), "/Game/Bacchus/Audio/Voice/%s", a->voice);
        pk_game_path_to_ios(p, ip, sizeof(ip));
        pk_chobi_stop_voice(m->chobi);
        m->chobi->voice = m->chobi->audio.play(m->chobi->audio.user, ip, 1.0f, 0, PK_AUDIO_BUS_VOICE);
    }
    e->st = 1;
    e->dur = a->fade > 0.0f ? a->fade : 0.0f;
    ending_alpha(e, e->dur > 0.0f ? 0.0f : 1.0f);
    if (e->dur <= 0.0f) e->st = 0;
    GR_LOG("[ENDING] %s / %s (%s), fade %.2f", a->name, a->heading, full ? "tela cheia" : "moldura", (double)e->dur);
    return 0;
}

void pk_ending_hide(PkMainGame *m, float fade, float keep_back)
{
    struct PkEnding *e = m->ending;
    if (!e) return;
    e->from = e->a;
    e->dur = fade > 0.0f ? fade : 0.0f;
    e->keep = keep_back > 0.0f ? keep_back : 0.0f;
    e->st = e->keep > 0.0f ? 3 : 2;
    e->t = 0.0f;
}

int pk_ending_busy(PkMainGame *m) { return m->ending && m->ending->st != 0; }

void pk_ending_update(PkMainGame *m, float dt)
{
    struct PkEnding *e = m->ending;
    if (!e || !e->st) return;
    e->t += dt;
    if (e->st == 4) {
        if (e->t >= e->keep) pk_ending_close(m);
        return;
    }
    float k = e->dur > 0.0f && e->t < e->dur ? e->t / e->dur : 1.0f;
    ending_alpha(e, e->st == 1 ? k : e->from * (1.0f - k));
    if (k < 1.0f) return;
    if (e->st == 1) e->st = 0;
    else if (e->st == 2) pk_ending_close(m);
    else { e->st = 4; e->t = 0.0f; }
}

PkWidgetSys *pk_ending_ws(PkMainGame *m) { return m && m->ending ? &m->ending->ws : NULL; }
