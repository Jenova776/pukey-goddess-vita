/* Menu de pausa WB_GameMenu: ver pk_gamemenu.h. */
#include "pk_gamemenu.h"
#include "pk_check.h"

#include <stdio.h>
#include <string.h>

#include "pk_progress.h"

#ifdef __vita__
#include "pk_log.h"
#define GM_LOG pk_logf
#else
#define GM_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define MENU_UI   "/Game/Bacchus/Art/UI/GameMenu/WB_GameMenu"
#define QUIT_UI   "/Game/Bacchus/Art/UI/GameMenu/WB_GameMenu_QuitDialogue"   /* CDO QuitDialogueWidgetClass */
#define CS_POSE   "/Game/Bacchus/EventScript/Battle/CS_Battle_Pose"          /* bytecode do Construct */
#define CS_QUIT   "/Game/Bacchus/EventScript/Menu/CS_Menu_Exit"              /* CDO QuitScript */
#define SE_OPEN   "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/SE/OpenMenu.uasset"
#define SE_DIALOG "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/SE/Opendialog.uasset"   /* OpenSound do WB_Setting_Confirm */
#define EXIT_MAX  20.0f   /* seguranca: sai mesmo se o script nao terminar */
#define SE_BUS    2       /* PK_AUDIO_BUS_SE */

enum { VIS_VISIBLE = 0, VIS_COLLAPSED = 1, VIS_HIDDEN = 2, VIS_HTI = 3 };
enum { A_IN = 0, A_OUT, A_EXIT };

static const char *const k_btn[PK_GMENU_NFOCUS] = { "TrickListButton", "SettingButton", "TitleButton", "QuitButton",
                                                     "BackButton" };

int pk_gamemenu_can_open(const PkMainGame *mg, const PkChobi *chobi)
{
    if (chobi && (chobi->comic || chobi->choice)) return 1;
    if (!mg || !mg->ok) return 7;
    if (mg->state == PKM_PLAY_DRINK) return 8;
    if (mg->state != PKM_SELECT_GLASS_PLAYER || !mg->gs || !mg->gs->waiting) return 9;
    return 0;
}

static void put(PkGameMenu *m, const char *name, const char *txt)
{
    PkWNode *n = pk_widget_find(&m->ws, name);
    if (n) pk_widget_set_text(&m->ws, n, txt);
    else GM_LOG("[MENU] widget %s ausente", name);
}

static void put_int(PkGameMenu *m, const char *name, int v)
{
    char b[16];
    snprintf(b, sizeof(b), "%d", v);
    put(m, name, b);
}

/* "(+{0})", Hidden quando 0 */
static void put_bonus(PkGameMenu *m, const char *name, int v)
{
    char b[24];
    snprintf(b, sizeof(b), "(+%d)", v);
    put(m, name, b);
    PkWNode *n = pk_widget_find(&m->ws, name);
    if (n) n->vis = v > 0 ? VIS_HTI : VIS_HIDDEN;
}

static void fmt0(const PkGameMenu *m, const char *key, int v, char *out, size_t max)
{
    const char *t = m->text ? pk_text_get(m->text, key) : NULL;
    const char *p = t ? strstr(t, "{0}") : NULL;
    if (p) snprintf(out, max, "%.*s%d%s", (int)(p - t), t, v, p + 3);
    else snprintf(out, max, "%s %d", t ? t : key, v);
}

/* selo Novo do botao: HasAnyNewSkillItem ? Visible : Hidden (0x144e605ed / 0x144e60ed3) */
static void refresh_badge(PkGameMenu *m)
{
    PkWNode *n = pk_widget_find(&m->ws, "TrickNewBadge");
    if (n) n->vis = pk_maingame_any_new_skill(m->mg) ? VIS_VISIBLE : VIS_HIDDEN;
}

/* RefreshStats 0x144e60f20 (status 0x144e61fa0) */
static void refresh_stats(PkGameMenu *m)
{
    const PkMainGame *g = m->mg;
    char a[64], b[64], c[140];
    put_int(m, "CoinText", g->coins);
    int level = 1, max_level = 1, xp = 1, need = 1, hand = 0, base_alc = g->player_alcohol_max;
    if (g->prog && g->prog->nrows > 0) {
        int32_t cum[PK_PROGRESS_MAX_ROWS];
        int n = pk_progress_cumulative(g->prog, g->hard, cum, PK_PROGRESS_MAX_ROWS);
        max_level = pk_progress_max_level(g->prog);
        level = pk_progress_level_for_xp(g->prog, g->total_xp, g->hard);
        if (level > n) level = n;
        if (level >= max_level) {   /* 0x144e0b9b0: no nivel maximo, XP = necessario = XP do ultimo nivel (min. 1) */
            need = n > 1 ? cum[n - 1] - cum[n - 2] : cum[0];
            if (need < 1) need = 1;
            xp = need;
        } else {
            need = cum[level] - cum[level - 1];
            xp = g->total_xp - cum[level - 1];
            if (xp < 0) xp = 0;
        }
        const PkLevelRow *r = &g->prog->rows[level - 1];
        hand = r->trick_count;
        base_alc = r->alcohol_max;
    }
    put_int(m, "PlayerLevelText", level);
    snprintf(a, sizeof(a), "/%d", max_level);
    put(m, "PlayerLevelMaxText", a);
    snprintf(a, sizeof(a), "%d/%d", xp, need);
    put(m, "XPText", a);
    PkWNode *bar = pk_widget_find(&m->ws, "XPBar");
    if (bar) bar->percent = need > 0 ? (float)xp / (float)need : 1.0f;
    fmt0(m, g->game_level == 5 ? "SYS_DIALOGUE_99inHELL_TITLE" : "SYS_05BTN_TURN_000", g->game_level, a, sizeof(a));          /* GetLevelLabelText 0x144e75120 */
    fmt0(m, "SYS_05BTN_TURN_010", g->level_wins + 1, b, sizeof(b));
    snprintf(c, sizeof(c), "%s %s", a, b);
    put(m, "GameLevelRoundText", c);
    fmt0(m, "SYS_05BTN_TURN_020", g->current_turn + 1, a, sizeof(a));
    put(m, "TurnText", a);
    put_int(m, "AlcoholMaxValueText", g->player_alcohol_max);
    put_bonus(m, "AlcoholMaxBonusText", g->player_alcohol_max - base_alc);
    put_int(m, "LPValueText", g->lp);
    put_bonus(m, "LPBonusText", 0);   /* sempre Hidden */
    put_int(m, "InitialHandValueText", hand < 0 ? 0 : hand > 5 ? 5 : hand);   /* clamp 0..5 */
    put_bonus(m, "InitialHandBonusText", 0);   /* +0x27c: nenhuma alma muda a mao inicial */
    put_int(m, "HandLimitValueText", g->hand_limit);
    put_bonus(m, "HandLimitBonusText", g->hand_limit - g->base_hand_limit);   /* +0x250 */
}

static void set_focus(PkGameMenu *m, int f)
{
    m->focus = f;
    for (int i = 0; i < PK_GMENU_NFOCUS; i++) {
        PkWNode *n = pk_widget_find(&m->ws, k_btn[i]);
        if (n) n->hovered = (uint8_t)(i == f && m->row.focus < 0);
    }
}

static void play(PkGameMenu *m, int a)
{
    m->playing = m->has[a] ? a : -1;
    m->t = 0.0f;
    if (m->has[a]) pk_widget_anim_apply(&m->anim[a], 0.0f);
}

static void se(PkGameMenu *m, const char *path)
{
    const PkChobiAudio *a = &m->chobi.audio;
    if (a->play) a->play(a->user, path, 1.0f, 0, SE_BUS);
}

static void stop_script(PkGameMenu *m)
{
    pk_chobi_abort(&m->chobi);
    pk_chobi_stop_voice(&m->chobi);
}

int pk_gamemenu_open(PkGameMenu *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host, const PkChobi *world,
                     PkMainGame *mg, const PkUserSettings *user)
{
    static const char *const an[3] = { "In", "Out", "Exit" };
    memset(m, 0, sizeof(*m));
    m->s = s;
    m->ios = ios;
    m->text = text;
    m->host = *host;
    m->mg = mg;
    m->user = user;
    m->playing = -1;
    pk_widget_init(&m->ws, s, ios, text, host);
    if (pk_widget_load(&m->ws, MENU_UI) != 0) { pk_widget_free(&m->ws); return -1; }
    for (int i = 0; i < 3; i++) {
        m->has[i] = pk_widget_anim_load(&m->ws, an[i], &m->anim[i]) == 0;
        if (!m->has[i]) GM_LOG("[MENU] animacao %s ausente", an[i]);
    }
    GM_LOG("[MENU] %d almas", pk_soulrow_open(&m->row, &m->ws, mg));
    refresh_badge(m);
    PkWNode *n = pk_widget_find(&m->ws, "BackGuideGlyph");
    pk_glyph_set(&m->ws, n, PK_GLYPH_BACK);
    refresh_stats(m);
    set_focus(m, PK_GMENU_F_TRICK);
    play(m, A_IN);
    pk_chobi_init(&m->chobi, s, ios, text, &world->audio);
    pk_chobi_set_ui_host(&m->chobi, host);
    pk_chobi_set_world(&m->chobi, &world->world);
    m->chobi.rng = world->rng ^ (uint32_t)mg->coins ^ 0x5bd1e995u;
    if (pk_chobi_add_view(&m->chobi, &m->ws) != 0) GM_LOG("[MENU] sem WB_MainGame_DialogueText");
    if (pk_gamemenu_can_open(mg, world) == 0 && pk_chobi_run(&m->chobi, CS_POSE) != 0) GM_LOG("[MENU] CS_Battle_Pose nao carregou");
    se(m, SE_OPEN);
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    GM_LOG("[MENU] aberto: %d widgets, %d comandos", m->ws.nnodes, m->ws.ndraws);
    return 0;
}

void pk_gamemenu_close(PkGameMenu *m)
{
    if (m->conf_open) pk_confirm_close(&m->conf);
    if (m->set_open) pk_settings_menu_close(&m->set);
    if (m->tl_open) pk_tricklist_close(&m->tl);
    pk_chobi_stop_voice(&m->chobi);
    pk_chobi_free(&m->chobi);
    if (m->has_quit) pk_widget_free(&m->quit_ws);
    pk_soulrow_free(&m->row);
    pk_widget_free(&m->ws);
    m->conf_open = m->set_open = m->tl_open = m->has_quit = 0;
}

static void begin_exit(PkGameMenu *m)
{
    m->exiting = 1;
    m->exit_t = 0.0f;
    play(m, A_EXIT);
    pk_chobi_stop_voice(&m->chobi);
    pk_widget_init(&m->quit_ws, m->s, m->ios, m->text, &m->host);
    if (pk_widget_load(&m->quit_ws, QUIT_UI) == 0) {
        m->has_quit = 1;
        pk_chobi_remove_view(&m->chobi, &m->ws);
        pk_chobi_add_view(&m->chobi, &m->quit_ws);
        pk_widget_layout(&m->quit_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    } else {
        pk_widget_free(&m->quit_ws);
        GM_LOG("[MENU] WB_GameMenu_QuitDialogue nao carregou");
    }
    if (pk_chobi_run(&m->chobi, CS_QUIT) != 0) GM_LOG("[MENU] CS_Menu_Exit nao carregou");
}

static void open_confirm(PkGameMenu *m, int pending)
{
    if (pk_confirm_open(&m->conf, m->s, m->ios, m->text, &m->host,
                        pending == 1 ? "SYS_05BTN_MNU_040" : "SYS_05BTN_MNU_041", pending == 1 ? "Title" : "Quit") != 0) {
        GM_LOG("[MENU] confirmacao nao carregou");
        return;
    }
    m->pending = pending;
    m->conf_open = 1;
    se(m, SE_DIALOG);
}

static void press(PkGameMenu *m)
{
    switch (m->focus) {
    case PK_GMENU_F_TRICK:
        if (pk_tricklist_open(&m->tl, m->s, m->ios, m->text, &m->host, &m->chobi.audio, m->mg) == 0) m->tl_open = 1;
        else GM_LOG("[MENU] WB_TrickList nao carregou");
        break;
    case PK_GMENU_F_SETTING:
        if (pk_settings_menu_open(&m->set, m->s, m->ios, m->text, &m->host, m->user, 0) == 0) m->set_open = 1;
        else GM_LOG("[MENU] configuracoes nao carregaram");
        break;
    case PK_GMENU_F_TITLE: open_confirm(m, 1); break;
    case PK_GMENU_F_QUIT: open_confirm(m, 2); break;
    default:
        m->closing = 1;
        stop_script(m);
        play(m, A_OUT);
        break;
    }
}

int pk_gamemenu_input(PkGameMenu *m, float dt, int dir, int tab_dir, int confirm, int cancel, int tap, float tx, float ty)
{
    int r = PK_GMENU_NONE;
    if (m->exiting) {
        m->exit_t += dt;
    } else if (m->conf_open) {
        int c = pk_confirm_input(&m->conf, dt, dir, confirm, cancel, tap, tx, ty);
        if (c != PK_DLG_NONE) {
            GM_LOG("[MENU] confirmacao %s: %s", m->conf.request, c == PK_DLG_CONFIRM ? "sim" : "nao");
            pk_confirm_close(&m->conf);
            m->conf_open = 0;
            if (c == PK_DLG_CONFIRM) begin_exit(m);
            else m->pending = 0;
        }
    } else if (m->tl_open) {
        if (pk_tricklist_input(&m->tl, dt, dir, confirm, cancel, tap, tx, ty) == PK_TRICKLIST_CLOSED) {
            pk_tricklist_close(&m->tl);
            m->tl_open = 0;
            refresh_badge(m);
        }
    } else if (m->set_open) {
        int c = pk_settings_menu_input(&m->set, dt, dir, tab_dir, confirm, cancel, tap, tx, ty);
        if (c != PK_SETMENU_NONE && memcmp(&m->set.cur, m->user, sizeof(*m->user)) != 0) r = PK_GMENU_SETTINGS;
        if (c == PK_SETMENU_CLOSED) {
            pk_settings_menu_close(&m->set);   /* set.cur continua valido para o host */
            m->set_open = 0;
        }
    } else if (!m->closing) {
        /* almas a esquerda dos botoes: esquerda entra na ultima, direita volta */
        int sf = m->row.focus, sh = tap ? pk_soulrow_hit(&m->row, tx, ty) : -1;
        if (sh >= 0) { sf = sh; tap = 0; }
        else if (dir == 3) sf = sf < 0 ? m->row.n - 1 : sf > 0 ? sf - 1 : 0;
        else if (dir == 4 && sf >= 0) sf = sf < m->row.n - 1 ? sf + 1 : -1;
        else if (tap) sf = -1;
        if (sf != m->row.focus) {
            pk_soulrow_focus(&m->row, &m->ws, m->mg, sf);
            set_focus(m, m->focus);
        }
        if (sf >= 0) dir = confirm = 0;
        if (tap)
            for (int i = 0; i < PK_GMENU_NFOCUS; i++)
                if (pk_widget_hit(&m->ws, k_btn[i], tx, ty)) { set_focus(m, i); confirm = 1; break; }
        if (dir == 1 && m->focus > 0) set_focus(m, m->focus - 1);
        else if (dir == 2 && m->focus < PK_GMENU_NFOCUS - 1) set_focus(m, m->focus + 1);
        if (cancel) { m->focus = PK_GMENU_F_BACK; press(m); }
        else if (confirm) press(m);
    }
    pk_chobi_update(&m->chobi, dt, 0);
    if (m->playing >= 0) {
        const PkWAnim *a = &m->anim[m->playing];
        m->t += dt;
        pk_widget_anim_apply(a, m->t < a->length ? m->t : a->length);
        if (m->t >= a->length) m->playing = -1;
    }
    pk_soulrow_tick(&m->row, &m->ws, dt);
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    if (m->closing && m->playing < 0) return PK_GMENU_CLOSED;
    if (m->exiting && ((!m->chobi.running && m->playing < 0) || m->exit_t > EXIT_MAX))
        return m->pending == 1 ? PK_GMENU_TITLE : PK_GMENU_QUIT;
    return r;
}

int pk_gamemenu_layers(const PkGameMenu *m, const PkWidgetSys *out[4])
{
    int n = 0;
    if (m->set_open) {   /* menu com opacidade 0 enquanto as configuracoes estao abertas */
        out[n++] = &m->set.ws;
        if (m->set.conf_open) out[n++] = &m->set.conf.ws;
        return n;
    }
    if (m->tl_open) {    /* idem com a lista de truques (ZOrder 95) */
        out[n++] = &m->tl.ws;
        return n;
    }
    out[n++] = &m->ws;
    if (m->conf_open) out[n++] = &m->conf.ws;
    if (m->has_quit) out[n++] = &m->quit_ws;
    return n;
}
