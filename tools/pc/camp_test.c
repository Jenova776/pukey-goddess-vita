/* camp_test <utoc> <global.utoc> <schema.bin> <dir do save> <semente> <minutos> [opcoes]: joga sozinho, sem desenhar.
 * Espelha as regras do main.c (partida, busca, almas, coelhos, finais, titulo, Continuar) com teclas sorteadas, sem andar: a busca usa
 * direto um ponto ativo. Para com codigo 2 se nada muda por 5 min de jogo; a cada gravacao confere o save (limites e ida e volta).
 * opcoes: nivel=N xp=N finais=<mascara> desafio vitoria=<%> derrota=<%> (alcool ajustado no inicio da partida) sair=<%>
 * dt=<fps>. Log do jogo em stderr; resumo "[CAMP]" em stdout. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_trophy.h"
#include "pk_chobi.h"
#include "pk_glass.h"
#include "pk_growth.h"
#include "pk_hud.h"
#include "pk_interact.h"
#include "pk_maingame.h"
#include "pk_smesh.h"
#include "pk_mgext.h"
#include "pk_progress.h"
#include "pk_resume.h"
#include "pk_run.h"
#include "pk_save.h"
#include "pk_scenefx.h"
#include "pk_scene.h"
#include "pk_searchui.h"
#include "pk_settings.h"
#include "pk_trick.h"

static PkIoStore ios, g;
static PkSchema  schema;
static PkText    text;
static PkScene   scene;
static PkChobi   ch;
static PkSave    save;
static PkRetry   retry;
static PkProgress prog;
static char      f_norm[300], f_chal[300];
static int       challenge, bad, nsave, after_retry;
static unsigned  rs = 1;
static double    now;
static unsigned rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs >> 3; }
static int pct(int p) { return (int)(rnd() % 100) < p; }

static struct {
    PkMainGame *mg;
    PkGlassSys *gs;
    PkHud      *hud;
    PkInteract  it;
    PkSceneFx   sfx;
    int search, event, won, resumed, main_game, pending, lose, control, in_room, soul_state, soul, soul_pt, cur, nrab;
    float ext_t;
    struct { int pt, spot, memo, found; } rab[PK_RABBIT_MAX];
} w;

static int st_battle, st_win, st_lose, st_draw, st_souls, st_rab, st_quit, st_retry, st_title, st_over, st_pts;

static void measure(void *u, const char *font, float pt, const char *s, float *wd, float *lh, float *bl)
{
    (void)u; (void)font;
    *wd = (float)strlen(s) * pt * 0.6f;
    *lh = pt * 1.9f;
    *bl = pt * 1.4f;
}
static void die(const char *s) { printf("[CAMP] ERRO %s t=%.0f\n", s, now); bad++; }

static int a_play(void *u, const char *p, float v, int l, int b)
{
    (void)u; (void)v; (void)l; (void)b;
    if (pk_ios_find(&ios, p) < 0) printf("[CAMP] som ausente %s\n", p);
    return 5;
}
static int a_playing(void *u, int v) { (void)u; (void)v; return 0; }
static void a_vol(void *u, int v, float x) { (void)u; (void)v; (void)x; }
static void a_stop(void *u, int v) { (void)u; (void)v; }

static int mg_ready(void);
static uint32_t paintings(void)
{
    return w.mg ? pk_painting_open(w.mg->paintings_mask, w.mg->endings_mask) : pk_painting_open(save.paintings_mask, save.endings_mask);
}
static void export_save(void)
{
    if (!w.mg) return;
    pk_maingame_export_save(w.mg, &save);
    if (w.search && !w.event) {
        PkResume r = { w.won, w.it.searches, w.mg->fam_alcohol_carry, w.nrab, { { 0, 0 } }, { 0 } };
        for (int i = 0; i < w.nrab; i++) { r.rab[i].spot = w.rab[i].spot; r.rab[i].memo = w.rab[i].memo; r.found[i] = (uint8_t)w.rab[i].found; }
        pk_resume_export(&save, &w.mg->soul, &r);
    }
}
static void write_save(void)
{
    PkSave b;
    char m[200];
    const char *f = challenge ? f_chal : f_norm;
    nsave++;
    if (pk_save_write(&save, f) != 0 || pk_save_load(&b, f) != 0) { die("save nao gravou/leu"); return; }
    PkSave a = save;
    a.magic = b.magic; a.version = b.version;
    if (memcmp((char *)&a, (char *)&b, offsetof(PkSave, reserved) + sizeof(a.reserved))) die("save lido diferente");
    if (b.game_level < 1 || b.game_level > 5 || b.coins < 0 || b.coins > 999 || b.nhand < 0 || b.nhand > PK_SAVE_MAX_HAND || b.lp1 < 0 ||
        b.lp1 > 12 || b.cleared_round < 0 || b.total_xp < 0) {
        snprintf(m, sizeof(m), "save fora dos limites: lv %d rodada %d moedas %d mao %d lp1 %d xp %d", b.game_level, b.cleared_round, b.coins, b.nhand, b.lp1, b.total_xp);
        die(m);
    }
    prog.total_xp = save.total_xp;
}
static void on_save(void *u) { (void)u; if (w.mg) { export_save(); write_save(); } }

static void soul_close(void) { pk_chobi_choice_remove(&ch); if (ch.sui) pk_searchui_dialogue_close(ch.sui); if (w.hud) pk_hud_coin_end(w.hud); w.soul_state = 0; }

static int c_warp(void *u, const char *p) { (void)u; return pk_scene_find_tag(&scene, p) < 0 ? -1 : 0; }
static void c_control(void *u, int on) { (void)u; w.control = on; }
static void c_search(void *u, int win, int event)
{
    (void)u;
    if (!event) w.won = win;
    w.event = event;
    if (event) w.resumed = 0;
    w.search = 1;
    w.main_game = 0;
    if (event) { pk_interact_deactivate(&w.it); w.nrab = 0; return; }
    if (!mg_ready()) { die("busca sem jogo principal"); return; }
    int searches;
    PkResume r = { 0 };
    int res = w.resumed && pk_resume_apply(&save, &w.mg->soul, &r) == 0;
    if (res) { searches = r.left; w.mg->fam_alcohol = w.mg->fam_alcohol_carry = r.fam_alcohol; }
    else { w.resumed = 0; searches = pk_maingame_search_count(w.mg); w.mg->save_res[PKR_SRCH_TOTAL] = (uint32_t)searches; pk_maingame_soul_draw(w.mg, win); }
    w.soul_state = 0;
    pk_interact_activate(&w.it, win, w.mg->soul.assign, pk_maingame_key_spots(w.mg), searches, paintings());
    PkRabbitDraw d[PK_RABBIT_MAX];
    uint8_t present[PK_RABBIT_SPOTS] = { 0 };
    for (int i = 0; i < w.it.npt; i++) if (w.it.pt[i].rabbit && w.it.pt[i].spot < PK_RABBIT_SPOTS) present[w.it.pt[i].spot] = 1;
    int n = 0;
    if (res) { for (int i = 0; i < r.nrab; i++) if (present[r.rab[i].spot]) { r.found[n] = r.found[i]; d[n++] = r.rab[i]; } }
    else n = pk_maingame_rabbit_draw(w.mg, win, present, d);
    pk_interact_set_rabbits(&w.it, win, d, n, pk_maingame_key_spots(w.mg));
    for (int i = 0; i < n; i++) {
        w.rab[i].pt = pk_interact_find(&w.it, d[i].spot); w.rab[i].spot = d[i].spot; w.rab[i].memo = d[i].memo;
        w.rab[i].found = res ? r.found[i] : 0;
        if (w.rab[i].found) w.it.pt[w.rab[i].pt].active = 0;
    }
    w.nrab = n;
    w.cur = -1;
    if (win) st_win++; else st_lose++;
    printf("[CAMP] t=%.0f busca %s%s lv %d rodada %d lp %d moedas %d buscas %d coelhos %d\n", now, win ? "vitoria" : "derrota", res ? " (retomada)" : "",
           w.mg->game_level, w.mg->cleared_round, w.mg->lp, w.mg->coins, searches, n);
    if (!res) pk_maingame_search_start(w.mg, win);
    if (!win && !res) w.lose = 1;
}
static void c_sub(void *u, const char *l, int s) { (void)u; (void)l; (void)s; }
static void c_guide(void *u, const char *t, int h) { (void)u; (void)t; (void)h; }
static void c_main(void *u, int start, int event)
{
    (void)u;
    if (start && !event) { export_save(); pk_run_battle(&retry, &save); }
    w.main_game = start;
    if (start) { w.soul_state = 0; pk_interact_set_focus(&w.it, -1, 0); pk_interact_deactivate(&w.it); w.nrab = w.in_room = w.resumed = w.search = 0; w.cur = -1; }
    if (start && !event) w.pending = 1;
}
static void c_off(void *u, const float *l, const float *r, float d, int e) { (void)u; (void)l; (void)r; (void)d; (void)e; }
static void c_board(void *u, int s, float v) { (void)u; (void)s; (void)v; }
static void c_movie(void *u, const char *s, int l) { (void)u; (void)s; (void)l; }
static void c_flip(void *u, const char *f, const char *b, int l) { (void)u; (void)f; (void)b; (void)l; }
static int one(void *u) { (void)u; return 1; }
static int c_get(void *u, int ctx, const char *p, double *o)
{
    (void)u;
    int memo = w.cur >= 0 ? w.rab[w.cur].memo : -1, got = memo >= 0 && w.mg && (w.mg->tips_mask >> memo & 1u);
    if (!strcmp(p, "RabbitMemo")) { *o = memo; return 0; }
    if (!strcmp(p, "SelectedDrinkID") && w.gs && w.gs->picked >= 0 && w.gs->picked < w.gs->n) { *o = w.gs->g[w.gs->picked].drink_id; return 0; }
    if (!strcmp(p, "RabbitHasMemo")) { *o = memo >= 0 && !got; return 0; }
    if (!strcmp(p, "RabbitMemoAcquired")) { *o = got; return 0; }
    if (!strcmp(p, "CanResumeSearch")) { *o = save.srch_on != 0; return 0; }
    if (!strcmp(p, "SearchResumed")) { *o = w.resumed; return 0; }
    if (!strcmp(p, "LoseSearch")) { *o = !w.event && !w.won; return 0; }
    if (w.mg && w.mg->ok && pk_maingame_ctx_get(w.mg, ctx, p, o) == 0) return 0;
    if (!strcmp(p, "SeenFirstPlayHelp")) *o = (save.reserved[PKR_FLAGS] & PKR_F_FIRST_HELP) != 0;
    else if (!strcmp(p, "CurrentGameLevel")) *o = 1;
    else if (!strcmp(p, "AlcoholCurrent") || !strcmp(p, "bIsMultipleOfTenRound")) *o = 0;
    else return -1;
    return 0;
}
static void c_set(void *u, int ctx, const char *p, double v)
{
    if (!strcmp(p, "ResumeSearchMode")) { w.resumed = 1; c_search(u, save.srch_win != 0, 0); w.lose = 2; return; }
    if (!strncmp(p, "RetryFrom", 9)) {
        export_save();
        if (p[9] == 'S') pk_run_retry_search(&retry, &save);
        else if (p[9] == 'L') pk_run_retry_battle(&retry);
        else pk_run_retry_previous(&retry, &save);
        return;
    }
    if (!strcmp(p, "PlayerInFamRoom")) { w.in_room = v != 0.0; return; }
    if (!strcmp(p, "UseBarDrink") && (!w.search || w.event)) return;
    if (w.mg && w.mg->ok) pk_maingame_ctx_set(w.mg, ctx, p, v);
}
static void c_gadd(void *u, int d, int p) { (void)u; if (mg_ready()) pk_glass_add(w.gs, d, p); }
static void c_gsel(void *u) { (void)u; if (w.gs) pk_glass_wait_script(w.gs, w.mg && (w.mg->state == PKM_SELECT_GLASS_PLAYER || w.mg->state == PKM_SELECT_GLASS_BARTENDER)); }
static int c_gseld(void *u) { (void)u; return !w.gs || (!w.gs->waiting && w.gs->picked >= 0) || w.gs->n == 0; }
static void c_grem(void *u) { (void)u; if (w.gs) pk_glass_remove_all(w.gs); }
static void c_sfam(void *u, int s) { (void)u; (void)s; }
static int c_sact(void *u) { (void)u; return w.search; }
static void c_place(void *u, const float *l, const float *r) { (void)u; (void)l; (void)r; }
static void c_full(void *u, const char *s, int k, int c) { (void)u; (void)s; (void)k; (void)c; }
static void c_call(void *u, const char *n)
{
    (void)u;
    if (strcmp(n, "ShowChoiseWidget") || !w.soul_state) return;
    const PkSoulDef *d = &w.mg->soul.def[w.soul];
    int can = pk_soul_can_acquire(&w.mg->soul, w.soul, w.mg->coins);
    pk_chobi_choice_open_soul(&ch, pk_text_get(&text, d->no[0] ? d->no : "SYS_05BTN_DRK_SOUL_010"),
                              can ? pk_text_get(&text, d->yes[0] ? d->yes : "SYS_05BTN_DRK_SOUL_000") : NULL, pk_soul_cost(&w.mg->soul, w.soul));
}
static const char *c_stext(void *u, int k) { (void)u; return w.mg && w.soul_state ? pk_maingame_soul_text(w.mg, w.soul, k) : ""; }
static int c_sres(void *u, PkSoulResult *r) { (void)u; return pk_maingame_soul_result(w.mg, r); }
static void c_key(void *u, int h) { (void)u; (void)h; }
static void c_label(void *u, int d, const char *t) { (void)u; if (w.gs) pk_glass_label(w.gs, d, t); }
static void c_face(void *u, int o) { (void)u; (void)o; }
static void c_fov(void *u, float f) { (void)u; (void)f; }
static void c_fx(void *u, int c, const char *t, float v, float d, const float *q) { (void)u; (void)c; (void)t; (void)v; (void)d; (void)q; }
static int c_ext(void *u, const PkChobiCmd *k, int phase, float t, int next)
{
    (void)u;
    const char *n = k->cls + 17;
    if (!strcmp(n, "PauseMovie") || !strcmp(n, "TiltBoard") || !strcmp(n, "SetGoddessFragmentDisplayHidden")) return 1;
    if (!strcmp(n, "PlaySequence")) return t > 9.0f;
    int rc = pk_scenefx_cmd(&w.sfx, k, phase, w.gs, &schema, &ios);
    return rc >= 0 ? rc : mg_ready() ? pk_mgext_cmd(w.mg, k, phase, t, next) : -1;
}

static void h_fade(void *u, float a, float b, float d) { (void)u; ch.fade = ch.fade_from = a; ch.fade_to = b; ch.fade_t = 0; ch.fade_dur = d; if (d <= 0) ch.fade = b; }
static void h_se(void *u, const char *n) { (void)u; char p[160], ip[256]; snprintf(p, sizeof(p), "/Game/Bacchus/Audio/SE/%s", n); pk_game_path_to_ios(p, ip, sizeof(ip)); a_play(NULL, ip, 1, 0, 0); }
static void h_vid(void *u, const char *s) { (void)u; (void)s; }
static int h_nega(void *u, float s, float v) { (void)u; (void)s; (void)v; return 0; }

static int mg_ready(void)
{
    if (w.mg) return w.mg->ok;
    int h = pk_scene_find_class(&scene, "BP_GrassPlacementHandler"), b = pk_scene_find_class(&scene, "BP_DrinkBoard");
    w.gs = calloc(1, sizeof(*w.gs));
    w.mg = calloc(1, sizeof(*w.mg));
    w.hud = calloc(1, sizeof(*w.hud));
    if (h < 0 || b < 0 || pk_glass_init(w.gs, &ios, &schema, &scene.actors[h].m[12], scene.actors[h].vec) || pk_glass_board_init(w.gs, &scene.actors[b].m[12])) { die("copos"); exit(1); }
    PkMainGameHost hh = { &w, h_fade, h_se, c_sub, h_vid, one, on_save, h_nega };
    PkWHost wh = { NULL, measure };
    w.mg->rng = rnd();
    if (pk_maingame_init(w.mg, &schema, &ios, &text, &ch, w.gs, &hh)) { die("jogo principal"); exit(1); }
    pk_maingame_apply_save(w.mg, &save, &prog);
    w.mg->after_retry = after_retry;
    after_retry = 0;
    pk_maingame_set_ui_host(w.mg, &wh);
    PkHudHost hu = { &w, h_se };
    if (pk_hud_init(w.hud, &schema, &ios, &text, &wh, &hu, w.mg->coins) == 0) w.mg->hud = w.hud;
    return w.mg->ok;
}

static void leave(void)   /* sw_leave */
{
    pk_scenefx_reset(&w.sfx);
    pk_chobi_stop_voice(&ch);
    pk_chobi_stop_bgm(&ch, 0);
    pk_chobi_free(&ch);
    if (w.mg) { pk_maingame_free(w.mg); free(w.mg); }
    if (w.hud) { pk_hud_free(w.hud); free(w.hud); }
    if (w.gs) { pk_glass_free(w.gs); free(w.gs); }
    PkInteract it = w.it;
    memset(&w, 0, sizeof(w));
    w.it = it;
    w.cur = -1;
    pk_interact_deactivate(&w.it);
    ch.fade = ch.fade_to = ch.fade_dur = 0;
}
static void enter(int cont)
{
    ch.fade = 1; ch.fade_dur = 0; ch.bgm = ch.bgm_to = 1;
    const char *s = "/Game/Bacchus/EventScript/Event/EVENT_000/CS_EVENT_000_00";
    printf("[CAMP] t=%.0f entra: %s lv %d rodada %d moedas %d lp1 %d busca %d\n", now, cont ? "Continuar" : "Novo jogo", save.game_level, save.cleared_round,
           save.coins, save.lp1, save.srch_on);
    if (cont && !save.srch_on) { ch.fade = 0; c_main(NULL, 1, 0); return; }
    if (cont) s = "/Game/Bacchus/EventScript/Search/CS_Search_Continue";
    if (pk_chobi_run(&ch, s)) die("script de entrada");
}
static void reload(void)   /* sai para o titulo e escolhe Continuar */
{
    st_quit++;
    leave();
    if (pk_save_load(&save, challenge ? f_chal : f_norm)) { die("Continuar sem save"); return; }
    prog.total_xp = save.total_xp;
    enter(1);
}

static void state_line(const char *h)
{
    PkMainGame *m = w.mg;
    printf("[CAMP] %s t=%.0f lv %d rodada %d turno %d estado %d.%d alc %d/%d fam %d/%d lp %d mao %d moedas %d | script %s run %d cmd %d %s | busca %d ev %d ctl %d lose %d alma %d ui%s%s%s%s%s%s\n",
           h, now, m ? m->game_level : 0, m ? m->cleared_round : 0, m ? m->current_turn : 0, m ? m->state : 0, m ? m->step : 0, m ? m->player_alcohol : 0,
           m ? m->player_alcohol_max : 0, m ? m->fam_alcohol : 0, m ? m->fam_alcohol_max : 0, m ? m->lp : 0, m ? m->nhand : 0, m ? m->coins : 0, ch.name, ch.running,
           ch.r.cur, ch.running && ch.r.cur >= 0 && ch.scs[ch.r.cur_sc] ? ch.scs[ch.r.cur_sc]->cmd[ch.r.cur].cls : "", w.search, w.event, w.control, w.lose, w.soul_state,
           ch.choice ? " escolha" : "", ch.list ? " lista" : "", pk_chobi_modal_open(&ch) ? " modal" : "", ch.cfm ? " confirma" : "",
           w.gs && w.gs->waiting ? " copo" : "", m && pk_growth_ws(m) ? " crescimento" : "");
}

int main(int argc, char **argv)
{
    if (argc < 7) return 1;
    int level = 1, xp = 0, win = 60, lose = 25, key9 = 0, k9 = 0, over = 0, ov = 0, cards = 0, quit = 0, fps = 30;
    unsigned ends = 0;
    for (int i = 7; i < argc; i++) {
        const char *a = argv[i], *v = strchr(a, '=') ? strchr(a, '=') + 1 : "";
        if (!strncmp(a, "nivel", 5)) level = atoi(v);
        else if (!strncmp(a, "xp", 2)) xp = atoi(v);
        else if (!strncmp(a, "finais", 6)) ends = (unsigned)strtoul(v, NULL, 0);
        else if (!strncmp(a, "desafio", 7)) challenge = 1;
        else if (!strncmp(a, "vitoria", 7)) win = atoi(v);
        else if (!strncmp(a, "derrota", 7)) lose = atoi(v);
        else if (!strncmp(a, "carta9", 6)) key9 = atoi(v);   /* % das vitorias com a carta 9 no turno (fragmento da deusa) */
        else if (!strncmp(a, "excesso", 7)) over = atoi(v);   /* % das vitorias com alcool da Fam >= limite + 10 */
        else if (!strncmp(a, "cartas", 6)) cards = atoi(v);    /* % dos turnos em que entra uma carta qualquer na mao */
        else if (!strncmp(a, "sair", 4)) quit = atoi(v);
        else if (!strncmp(a, "dt", 2)) fps = atoi(v);
    }
    setvbuf(stdout, NULL, _IOLBF, 1 << 12);
    rs = (unsigned)atoi(argv[5]) * 2654435761u | 1u;
    if (pk_ios_open(&ios, argv[1]) || pk_ios_open(&g, argv[2]) || pk_schema_load(&schema, argv[3], &g) || pk_text_load(&text, &ios, "pt-BR")) return 1;
    pk_trophy_open("");   /* conquistas so na memoria */
    snprintf(f_norm, sizeof(f_norm), "%s/camp_%s.dat", argv[4], argv[5]);
    snprintf(f_chal, sizeof(f_chal), "%s/camp_%s_d.dat", argv[4], argv[5]);
    pk_progress_load(&prog, &schema, &ios);
    PkChobiAudio au = { NULL, a_play, a_playing, a_vol, a_stop, NULL, NULL };
    PkWHost wh = { NULL, measure };
    pk_chobi_init(&ch, &schema, &ios, &text, &au);
    pk_chobi_set_ui_host(&ch, &wh);
    PkChobiWorld cw = { &w, c_warp, c_control, c_search, c_sub, c_guide, c_main, c_off, c_board, c_movie, c_movie, c_flip, one, c_get, c_set, c_gadd, c_gsel,
                        c_gseld, c_grem, c_sfam, c_sact, c_place, c_full, one, c_call, c_stext, c_sres, c_key, c_label, c_face, c_fov, c_fx, c_ext };
    pk_chobi_set_world(&ch, &cw);
    static PkWidgetSys dlg;
    pk_widget_init(&dlg, &schema, &ios, &text, &wh);
    if (pk_widget_load(&dlg, "/Game/Bacchus/Art/UI/Common/WB_SharedDialogue") || pk_chobi_add_view(&ch, &dlg)) return 1;
    pk_scene_add_level(&scene, &ios, &schema, "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame", PK_SCENE_ALWAYS_LOADED);
    pk_scene_add_level(&scene, &ios, &schema, "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_SearchMode_Fam", PK_SCENE_ALWAYS_LOADED);
    PkInteractHost ih = { &w, h_se };
    pk_interact_init(&w.it, &schema, &ios, &text, &scene, &wh, &ih);
    w.cur = -1;
    pk_save_default(&save);
    save.total_xp = xp;
    save.endings_mask = ends;
    prog.total_xp = xp;
    if (challenge) { PkSave n; write_save(); pk_run_challenge(&n, &save); save = n; }
    else if (level > 1) { save.game_level = level; save.fam_won_once = 1; }
    write_save();
    enter(challenge || level > 1);
    const float dt = 1.0f / (float)fps;
    const double end = atof(argv[6]) * 60.0;
    unsigned long long sig = 0, prev = 0;
    double still = 0;
    int last_state = 0, forced = 0, evt_t = 0, last_lv = save.game_level;
    int seen_end = 0;
    for (long f = 0; now < end && bad < 5; f++, now += dt) {
        PkMainGame *m = w.mg;
        /* assinatura do andamento */
        sig = (unsigned long long)ch.r.cur * 31 + (unsigned)ch.r.cur_sc * 7 + (unsigned)ch.running + (unsigned)(ch.r.sp * 131);
        for (const char *c = ch.name; *c; c++) sig = sig * 33 + (unsigned char)*c;
        if (m) sig = sig * 1000003ull + (unsigned)(m->state * 64 + m->step + m->coins * 4096 + m->nhand * 77 + m->player_alcohol * 991 + m->fam_alcohol * 787 + m->total_xp * 13);
        sig = sig * 31 + (unsigned)(w.search * 2 + w.soul_state * 4 + w.it.searches * 16);
        if (sig != prev) { prev = sig; still = now; }
        if (now - still > 300.0) { state_line("PRESO"); bad = 100; break; }
        if (m && m->game_level != last_lv) { printf("[CAMP] t=%.0f NIVEL %d -> %d\n", now, last_lv, m->game_level); last_lv = m->game_level; }
        if (m && m->endings_mask & ~(unsigned)seen_end) { printf("[CAMP] t=%.0f finais %x\n", now, m->endings_mask); seen_end |= (int)m->endings_mask; }
        /* resultado da partida */
        if (m && m->state != last_state) {
            if (m->state == PKM_START) { st_battle++; k9 = pct(key9); ov = pct(over); forced = pct(win) ? 1 : pct(lose * 100 / (101 - win)) ? 2 : 0; }
            if (m->state == PKM_BUST_BOTH) st_draw++;
            if (m->state == PKM_GAME_OVER) { st_over++; state_line("fim de jogo"); }
            if (m->state == PKM_SELECT_TRICK && pct(cards) && m->nskills > 0) pk_maingame_add_card(m, m->skills[rnd() % (unsigned)m->nskills].id);
            if (m->state == PKM_SELECT_GLASS_PLAYER && cards && rnd() % 400 == 0) m->player_alcohol_max = 0;   /* final 06 */
            last_state = m->state;
        }
        if (m && m->state == PKM_SHUFFLE && forced && m->fam_alcohol_max > 0) {
            if (forced == 1) { m->fam_alcohol = m->fam_alcohol_max + (ov ? 12 : -1); m->player_alcohol = 0; }
            else m->player_alcohol = m->player_alcohol_max - 1;
        }
        if (m && k9 && m->state >= PKM_SHUFFLE && m->state <= PKM_BUST_BOTH) m->turn_tricks |= 1u << 9;
        /* teclas */
        int key = rnd() % (unsigned)(fps / 2) == 0, dir = key ? (int)(rnd() % 5) : 0, ok = key && pct(50), cancel = key && !ok && pct(ch.tips ? 60 : 8);
        int nx = f % (fps / 2) == 0;
        if (w.gs && w.gs->waiting) { pk_glass_input(w.gs, dir == 3 ? -1 : dir == 4, ok); if (w.gs->skill_sel && cancel) pk_maingame_input(m, 0, 0, 1, 0, 0, 0); dir = nx = ok = 0; }
        if (m && (pk_growth_ws(m) || pk_growth_ok_ws(m)) && !ch.choice && !pk_chobi_modal_open(&ch)) { pk_maingame_input(m, dir, ok, cancel, 0, 0, 0); ok = nx = 0; }
        if (key && m && m->trick && m->trick->has_ws && pct(50)) dir = 4;   /* sai de maos grandes */
        if (m && ((m->trick && (m->trick->has_ws || m->trick->has_run)) || pkt_coin_view(m))) {
            pk_maingame_input(m, dir, ok, cancel, 0, 0, 0);
            dir = ok = 0;
            if (!ch.waiting_next) nx = 0;
        }
        if (ch.choice || ch.list || ch.cfm || pk_chobi_modal_open(&ch)) nx = ok;
        else if (pk_chobi_can_skip(&ch) && pct(1) && pct(20)) pk_chobi_ask_skip(&ch);
        pk_chobi_input(&ch, dir, nx, 0, 0, 0);
        if (cancel) pk_chobi_input_cancel(&ch);
        pk_chobi_update(&ch, dt, nx);
        if (w.lose && !ch.running) {
            if (w.lose == 1) { w.lose = 2; if (pk_chobi_run(&ch, "/Game/Bacchus/EventScript/Search/CS_Search_StartFromLose")) die("StartFromLose"); }
            else { w.lose = 0; w.control = 1; }
        }
        if (w.pending && !ch.running) { w.pending = 0; if (mg_ready()) pk_maingame_start(w.mg); }
        m = w.mg;
        if (m) {
            pk_maingame_update(m, dt);
            if (m->ok && !w.pending && !(w.main_game && (m->fam_busted || m->player_busted))) pk_mgext_bgm(m, w.main_game ? 0 : !w.search ? -1 : w.won || w.event ? 1 : 2);
            pk_hud_update(w.hud, dt);
        }
        pk_scenefx_tick(&w.sfx, dt);
        if (w.gs) pk_glass_update(w.gs, dt);
        if (w.search && w.event && w.control && ++evt_t % (fps * 3) == 0) pk_chobi_send_event(&ch, "Bacchus.Event.Script.Event010.00");
        /* almas */
        if (w.soul_state == 1) {
            int e = pk_chobi_choice_poll(&ch);
            if (e & PKC_CHEV_RIGHT) {
                pk_chobi_clear_dialogue(&ch);
                pk_chobi_choice_remove(&ch);
                if (pk_maingame_soul_acquire(m, w.soul) == 0) {
                    const char *sc = m->soul.def[w.soul].script;
                    w.soul_state = 2;
                    st_souls++;
                    if (pk_chobi_run(&ch, sc[0] ? sc : "/Game/Bacchus/EventScript/Search/CS_Search_AcquireSoul")) die("AcquireScript");
                } else { die("AcquireSoul falhou"); soul_close(); }
            } else if ((e & PKC_CHEV_LEFT) || (!ch.running && !ch.choice)) { pk_chobi_clear_dialogue(&ch); soul_close(); }
        } else if (w.soul_state == 2 && !ch.running) {
            w.it.pt[w.soul_pt].active = 0;
            if (--w.it.searches <= 0) for (int i = 0; i < w.it.npt; i++) if (w.it.pt[i].soul_pt) w.it.pt[i].active = 0;
            soul_close();
        }
        if (w.cur >= 0 && !ch.running) { w.rab[w.cur].found = 1; w.it.pt[w.rab[w.cur].pt].active = 0; w.cur = -1; st_rab++; on_save(NULL); }
        /* pontos de interacao: um ativo qualquer do lado certo (quarto/bar) */
        if (w.search && !w.event && !ch.running && !w.lose && !w.pending && !w.soul_state && m && rnd() % (unsigned)(fps * 2) == 0) {
            int c[PK_INTERACT_MAX], n = 0;
            for (int i = 0; i < w.it.npt; i++)
                if (w.it.pt[i].active && w.it.pt[i].actor >= 0 && scene.actors[w.it.pt[i].actor].interact_inside == w.in_room) c[n++] = i;
            if (!n) { if (now - still > 60) { state_line("sem pontos ativos"); die("busca sem saida"); } }
            else if (!w.control) { if (now - still > 60) { state_line("sem controle"); die("busca sem controle"); } }
            else {
                int p = c[rnd() % (unsigned)n];
                pk_interact_set_focus(&w.it, p, m->fam_in_room);
                const char *sp = pk_interact_use(&w.it);
                st_pts++;
                if (w.it.pt[p].soul) { w.soul = w.it.pt[p].soul - 1; w.soul_pt = p; w.soul_state = 1; }
                for (int i = 0; i < w.nrab; i++) if (w.rab[i].pt == p) w.cur = i;
                if (!sp || pk_chobi_run(&ch, sp)) { printf("[CAMP] ponto %d sem script\n", w.it.pt[p].spot); die("script do ponto"); }
            }
        }
        if (m && (m->want_title || m->want_retry)) {
            int re = m->want_retry;
            export_save();
            int from = pk_run_reset(&retry, &save, challenge);
            write_save();
            printf("[CAMP] t=%.0f %s de %d: lv %d rodada %d moedas %d finais %x xp %d\n", now, re ? "RETENTAR" : "TITULO", from, save.game_level, save.cleared_round, save.coins, save.endings_mask, save.total_xp);
            if (re) st_retry++; else st_title++;
            leave();
            after_retry = re;
            if (!re && challenge) { from = PK_FROM_CONTINUE; }
            if (!re && !challenge && pct(50)) { save.game_level = 1; pk_save_new_run(&save, pct(50)); write_save(); from = PK_FROM_NEWGAME; }
            last_state = 0;
            enter(from != PK_FROM_NEWGAME);
            continue;
        }
        if (quit && rnd() % (unsigned)(fps * 60) == 0 && pct(quit) && w.mg) { state_line("sai e continua"); reload(); last_state = 0; }
    }
    state_line("fim");
    printf("[CAMP] resumo semente %s: %.0f min, partidas %d, vitorias %d, derrotas %d, empates %d, fim de jogo %d, retentativas %d, titulo %d, sair/continuar %d, pontos %d, almas %d, "
           "coelhos %d, saves %d, erros %d\n", argv[5], now / 60, st_battle, st_win, st_lose, st_draw, st_over, st_retry, st_title, st_quit, st_pts, st_souls, st_rab, nsave, bad);
    printf("[CAMP] conquistas:");
    for (int i = 1; i <= PK_TROPHIES; i++) if (pk_trophy_has(i)) printf(" %d", i);
    printf("\n");
    return bad ? 2 : 0;
}
