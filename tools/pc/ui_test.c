/* Teste do pk_widget no PC: monta um WidgetBlueprint, faz o layout em 1920x1080 e grava um PPM.
 * ui_test <utoc> <global.utoc> <schema.bin> <dir_fontes> /Game/Bacchus/Art/UI/Title/WB_Title out.ppm
 * Brushes com textura viram caixas (contorno + preenchimento claro); texto e desenhado com a fonte real. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_credits.h"
#include "pk_cardburn.h"
#include "pk_font.h"
#include "pk_uifonts.h"
#include "pk_trophy.h"
#include "pk_trophyui.h"
#include "pk_iostore.h"
#include "pk_text.h"
#include "pk_uprops.h"
#include "pk_widget.h"
#include "pk_difficulty.h"
#include "pk_confirm.h"
#include "pk_settings.h"
#include "pk_progress.h"
#include "pk_chobi.h"
#include "pk_glass.h"
#include "pk_growth.h"
#include "pk_mgext.h"
#include "pk_run.h"
#include "pk_maingame.h"
#include "pk_help.h"
#include "pk_hud.h"
#include "pk_gamemenu.h"
#include "pk_scene.h"
#include "pk_texture.h"
#include "pk_uiw.h"
#include "glsoft.h"
#include "pk_light.h"
#include <vitaGL.h>   /* tools/pc/glstub */

#define W 1920
#define H 1080

static PkUiFonts g_fonts;
static int g_tap;
static float g_tapx, g_tapy;
static PkGlyphCache g_gc;   /* so as medidas */
static uint8_t *g_img;

static const PkUiFamily *family(const char *font) { return font && strstr(font, "Font_Heading") ? &g_fonts.head : &g_fonts.main; }

static float glyph_step(const PkUiFamily *fam, PkThai *th, const char **s, float pt, const PkGlyphMetr **m, const PkFont **face, uint32_t *prev)
{
    float k = 0;
    uint32_t cp = pk_thai_shape(th, pk_utf8_next(s), *s);
    *m = pk_glyph_metric(&g_gc, fam, cp);
    if (!(*m)->face) { printf("sem glifo U+%04X\n", cp); *prev = 0; return 0; }
    if ((*m)->face != *face) *prev = 0;
    *face = (*m)->face;
    if (*prev) k = pk_glyph_kern(&g_gc, *face, *prev, (*m)->gi) * pk_font_scale_for_points(*face, pt);
    *prev = (*m)->gi;
    return k;
}

static void measure(void *u, const char *font, float size_pt, const char *s, float *w, float *lh, float *bl)
{
    (void)u;
    const PkUiFamily *fam = family(font);
    const PkGlyphMetr *m;
    const PkFont *face = NULL, *f = fam->faces[fam->metric];
    PkThai th = { 0, 0, 0 };
    float x = 0, sc = pk_font_scale_for_points(f, size_pt);
    uint32_t prev = 0;
    while (*s) {
        x += glyph_step(fam, &th, &s, size_pt, &m, &face, &prev);
        if (m->face) x += m->adv * pk_font_scale_for_points(m->face, size_pt);
    }
    *w = x;
    *lh = (float)(f->ascent - f->descent + f->line_gap) * sc;
    *bl = *lh + (float)f->descent * sc;
}

static void blend(int x, int y, const uint8_t c[4], float a)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    a *= c[3] / 255.0f;
    uint8_t *p = g_img + 3 * ((size_t)y * W + (size_t)x);
    for (int k = 0; k < 3; k++) p[k] = (uint8_t)(p[k] * (1 - a) + c[k] * a + 0.5f);
}

static void fill(float x, float y, float w, float h, const uint8_t c[4], float a)
{
    for (int j = (int)floorf(y); j < (int)ceilf(y + h); j++)
        for (int i = (int)floorf(x); i < (int)ceilf(x + w); i++) blend(i, j, c, a);
}

static void text(const char *font, float x, float y, float size_pt, const char *s, const uint8_t c[4], float ls)
{
    const PkGlyphMetr *m;
    const PkFont *face = NULL;
    PkThai th = { 0, 0, 0 };
    uint32_t prev = 0;
    while (*s) {
        x += glyph_step(family(font), &th, &s, size_pt, &m, &face, &prev);
        if (!m->face) continue;
        PkGlyph g;
        if (pk_font_glyph_gi(face, m->gi, pk_font_scale_for_points(face, size_pt), &g) == 0) {
            for (int j = 0; j < g.h; j++)
                for (int i = 0; i < g.w; i++)
                    blend((int)floorf(x + 0.5f) + g.xoff + i, (int)floorf(y + 0.5f) + g.yoff + j, c,
                          g.bitmap[j * g.w + i] / 255.0f);
            x += g.advance + ls;
            pk_font_glyph_free(&g);
        }
    }
}

static void dump(const PkWNode *n, int d)
{
    printf("%*s%s [%d] vis=%d op=%.2f esc=%.2fx%.2f t=%.1f,%.1f desired=%.1fx%.1f", d * 2, "", n->name, n->kind, n->vis, n->opacity, n->rt_s[0], n->rt_s[1], n->rt_t[0], n->rt_t[1], n->dw, n->dh);
    if (n->text) printf(" text=\"%s\" %.1fpt", n->text, n->font_size);
    if (n->brush.res) printf(" res=%s(%d)", n->brush.res, n->brush.res_kind);
    if (n->bstyle[0].res) printf(" style=%s", n->bstyle[0].res);
    printf("\n");
    for (int i = 0; i < n->nkids; i++) dump(n->kids[i], d + 1);
}

/* audio simulado: a voz "toca" por 2 s */
static int g_vt;
static int fake_play(void *u, const char *path, float vol, int loop, int bus)
{
    (void)u;
    fprintf(stderr, "[TESTE] som %s vol %.2f loop %d bus %d\n", path, (double)vol, loop, bus);
    return bus == 3 ? (g_vt = 0, 7) : 1;
}
static int fake_playing(void *u, int v) { (void)u; return v == 7 && g_vt < 120; }
static void fake_setvol(void *u, int v, float vol) { (void)u; (void)v; (void)vol; }
static void fake_stop(void *u, int v) { (void)u; fprintf(stderr, "[SOM] para voz %d\n", v); }
static void fake_vfx(void *u, int on, float fade) { (void)u; fprintf(stderr, "[SOM] efeito de voz %d fade %.2f\n", on, (double)fade); }

/* mundo de teste do CHOBI: Fam (video so no log, acaba na hora) e contexto da ChooserTable (nivel 1, sem alcool) */
static void pc_fam_anim(void *u, const char *src, int loop) { (void)u; fprintf(stderr, "[TESTE] video da Fam: %s (loop %d)\n", src, loop); }
static int pc_fam_done(void *u) { (void)u; return 1; }
/* PK_LOSE=1 no ambiente: o jogador estoura na 1a bebida (derrota -> StartSearchMode Win 0 -> LP) */
static void pc_search_mode(void *u, int win, int event_scene)
{
    if (!event_scene) pk_maingame_search_start((PkMainGame *)u, win);
}

/* almas: PK_SOUL = indice da alma do ponto (padrao 0), com 100 moedas */
static PkSoulSys g_soul;
static PkChobi *g_soul_ch;
static int soul_idx(void)
{
    const char *e = getenv("PK_SOUL");
    for (int k = 0; e && k < g_soul.ndef; k++) if (strstr(g_soul.def[k].asset, e)) return k;   /* tambem pelo nome */
    int i = e ? atoi(e) : 0; return i < g_soul.ndef ? i : 0;
}
static const char *pc_soul_text(void *u, int w)
{
    (void)u;
    const PkSoulDef *d = &g_soul.def[soul_idx()];
    return w == 0 ? d->name : w == 1 ? d->sub : w == 2 ? d->desc : d->accept;
}
static void pc_call(void *u, const char *n)
{
    const PkText *t = u;
    const PkSoulDef *d = &g_soul.def[soul_idx()];
    if (!strcmp(n, "ShowChoiseWidget"))
        pk_chobi_choice_open_soul(g_soul_ch, pk_text_get(t, d->no[0] ? d->no : "SYS_05BTN_DRK_SOUL_010"),
                                  pk_text_get(t, d->yes[0] ? d->yes : "SYS_05BTN_DRK_SOUL_000"), pk_soul_cost(&g_soul, soul_idx()));
    else fprintf(stderr, "[TESTE] CallFunction %s\n", n);
}
static PkMainGame g_smg;   /* PK_SOUL: o jogo principal so para a alma (999 moedas, tudo do comeco) */
static int g_smg_ok;
static int pc_soul_result(void *u, PkSoulResult *r)
{
    (void)u;
    if (g_smg_ok) {
        g_smg.coins = 999;
        fprintf(stderr, "[TESTE] acquire %s = %d\n", g_smg.soul.def[soul_idx()].asset, pk_maingame_soul_acquire(&g_smg, soul_idx()));
        return pk_maingame_soul_result(&g_smg, r);
    }
    r->alc = 18; r->alc_bonus = 3; r->lp = 2; r->limit = 3; r->limit_bonus = 1; r->nicon = 2;
    r->icon[0] = r->icon[1] = g_soul.def[soul_idx()].icon;
    return 0;
}
static void pc_full(void *u, const char *s, int k, int c) { (void)u; fprintf(stderr, "[TESTE] tela cheia: %s (keep %d chroma %d)\n", s ? s : "-", k, c); }
static int pc_full_done(void *u) { (void)u; return 1; }

static int g_smg_run;      /* PK_MG="nivel,alcool,xp,moedas,finais": jogo principal ligado ao script (crescimento, finais) */
static int pc_ext(void *u, const PkChobiCmd *k, int phase, float t, int next)
{
    (void)u;
    return g_smg_run ? pk_mgext_cmd(&g_smg, k, phase, t, next) : -1;
}

static void pc_ctx_set(void *u, int ctx, const char *prop, double v)
{
    (void)u;
    if (g_smg_run && strncmp(prop, "Retry", 5)) pk_maingame_ctx_set(&g_smg, ctx, prop, v);
    fprintf(stderr, "[TESTE] ctx_set %s = %g\n", prop, v);
}
static int g_mode_main;   /* so no modo MAIN o "user" do mundo e o PkMainGame */
static int pc_ctx_get(void *u, int ctx, const char *prop, double *out)
{
    (void)u;
    if (g_mode_main && pk_maingame_ctx_get((PkMainGame *)u, ctx, prop, out) == 0) return 0;   /* modo MAIN */
    if (g_smg_run && pk_maingame_ctx_get(&g_smg, ctx, prop, out) == 0) return 0;
    if (!strcmp(prop, "TipsMask") || !strcmp(prop, "TipsSeen")) {   /* PK_TIPS / PK_SEEN = mascaras */
        const char *e = getenv(prop[4] == 'M' ? "PK_TIPS" : "PK_SEEN");
        *out = e ? (double)strtoul(e, NULL, 0) : 0.0;
        return 0;
    }
    if (!strcmp(prop, "RabbitHasMemo")) { *out = getenv("PK_MEMO") != NULL; return 0; }
    if (!strcmp(prop, "RabbitMemo")) { *out = getenv("PK_MEMO") ? atoi(getenv("PK_MEMO")) : -1; return 0; }
    if (!strcmp(prop, "CurrentGameLevel")) *out = 1.0;
    else if (!strcmp(prop, "AlcoholCurrent") || !strcmp(prop, "bIsMultipleOfTenRound")) *out = 0.0;
    else return -1;
    return 0;
}

static PkHelp g_help;
#include "uimask.h"

/* PK_GLR=<out.ppm>: desenha com o codigo do jogo (pk_ui/pk_uiw/pk_texture) sobre o GL por software (glsoft.c), em 960x544, todas as
 * camadas da tela na ordem do draw_world_ui, e conta o que a GPU sombreia. PK_GLV=1 lista os lotes. */
static const PkWidgetSys *g_lay[24], *g_board;
static int g_nlay;
static void lay(const PkWidgetSys *w) { if (w && w->ndraws && g_nlay < 24) g_lay[g_nlay++] = w; }
static void layers_world(const PkWidgetSys *shared, PkChobi *c, const PkHud *hud, PkMainGame *mg)
{
    if (mg && mg->board_ui) g_board = &mg->board_ui->ws;
    if (shared && !(mg && pk_maingame_has_dialogue_ui(mg))) lay(shared);
    if (hud && hud->ok) {
        lay(&hud->ws);
        for (int i = 0; i < 2; i++) if (hud->bonus[i].used) lay(&hud->bonus[i].ws);
    }
    if (mg && mg->trick) {
        if (mg->trick->has_frame) lay(&mg->trick->frame_ws);
        if (mg->trick->has_run) lay(&mg->trick->run_ws);
        if (mg->trick->has_ws) lay(&mg->trick->ws);
        lay(pkt_coin_view(mg));
    }
    if (mg && mg->drink_res) lay(&mg->drink_res->ws);
    if (mg && mg->draw_card) lay(&mg->draw_card->ws);
    if (mg && mg->suggest_ui) lay(&mg->suggest_ui->ws);
    if (c->panim) lay(&c->panim->ws);
    if (c->comic) lay(&c->comic->ws);
    if (mg) { lay(pk_ending_ws(mg)); lay(pk_growth_ws(mg)); lay(pk_growth_ok_ws(mg)); }
    if (c->ov) lay(&c->ov->ws);
    if (c->sui) lay(c->sui->dlg);
    if (c->choice) lay(&c->choice->ws);
    if (c->list) lay(&c->list->ws);
    if (c->tips) lay(&c->tips->ws);
    if (c->msg) lay(&c->msg->ws);
    if (c->cfm) lay(&c->cfm->ws);
}
static void gl_frame(unsigned vid)
{
    for (int y = 0; y < 544; y++)
        for (int x = 0; x < 960; x++) {
            uint8_t *p = glsoft_fb + (y * 960 + x) * 3;
            p[0] = (uint8_t)(x / 4 + 8); p[1] = (uint8_t)(y / 3 + 20); p[2] = (uint8_t)((x * 7 + y * 13) & 127);
        }
    memset(glsoft_stat, 0, sizeof(glsoft_stat));
    if (g_board) {   /* o placar visto da camera Far, de leve em perspectiva */
        const float m[9] = { 0.62f, 0.02f, 0.00002f, 0.03f, 0.62f, 0.00001f, 1180.0f, 160.0f, 1.0f };
        pk_uiw_draw_persp(g_board, m, 0.62f);
    }
    for (int i = 0; i < g_nlay; i++) pk_uiw_draw(g_lay[i], vid, 1.0f, 540.0f / 544.0f);
}
static void gl_render(const char *what)
{
    static uint8_t v[64 * 64 * 4];   /* "video": metade verde, metade figura */
    for (int i = 0; i < 64 * 64; i++) { int x = i % 64, y = i / 64, d = (x - 32) * (x - 32) + (y - 32) * (y - 32) < 400; v[4 * i] = d ? (uint8_t)(x * 4) : 0; v[4 * i + 1] = d ? 60 : 255; v[4 * i + 2] = d ? (uint8_t)(y * 4) : 0; v[4 * i + 3] = 255; }
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, v);
    gl_frame(t);   /* aquece o atlas e as texturas */
    gl_frame(t);
    glsoft_report(what);
    FILE *f = fopen(getenv("PK_GLR"), "wb");
    if (f) { fprintf(f, "P6\n960 544\n255\n"); fwrite(glsoft_fb, 3, 960 * 544, f); fclose(f); }
}

int main(int argc, char **argv)
{
    if (argc < 7) { fprintf(stderr, "uso: ui_test <utoc> <global.utoc> <schema.bin> <dir_fontes> /Game/... out.ppm\n"); return 1; }
    PkIoStore ios, g;
    if (pk_ios_open(&ios, argv[1]) != 0 || pk_ios_open(&g, argv[2]) != 0) return 1;
    PkSchema s;
    if (pk_schema_load(&s, argv[3], &g) != 0) return 1;
    const char *lang = getenv("PK_LANG") ? getenv("PK_LANG") : "pt-BR";   /* idioma; fontes em <dir_fontes>/Lang */
    if (pk_uifonts_init(&g_fonts, NULL, argv[4]) != 0) { fprintf(stderr, "fonte\n"); return 1; }
    pk_uifonts_set_lang(&g_fonts, lang);
    for (int i = 0; i < PK_LANG_COUNT; i++)
        pk_settings_set_lang_supported(i, pk_uifonts_available(&g_fonts, pk_settings_culture(i)));
    PkText txt;
    if (pk_text_load(&txt, &ios, lang) != 0) { fprintf(stderr, "texto\n"); return 1; }
    static PkWidgetSys wsys;
    PkWidgetSys *wsp = &wsys;
    PkWHost host = { NULL, measure };
    if (getenv("PK_GLR")) {
        glsoft_fb = (uint8_t *)calloc(960 * 544, 3);
        char small[600];   /* PK_CONV = pasta convertida (padrao data_out) */
        snprintf(small, sizeof(small), "%s/smalltex.bin", getenv("PK_CONV") ? getenv("PK_CONV") : "data_out");
        pk_texture_small_open(small);
        if (!strcmp(argv[5], "UIMASK")) return uimask_file(&ios, argv[6]);
        if (getenv("PK_UIMASK")) fprintf(stderr, "[UIMASK] %d texturas\n", pk_uimask_open(getenv("PK_UIMASK")));
        pk_ui_init(960, 544);
        pk_uiw_init(&ios, &g_fonts.main, &g_fonts.head);
        host = pk_uiw_host();
    }
    if (!strcmp(argv[5], "TROPHY")) {   /* PK_GLR=1: lista (argv[7] = desce n) com algumas liberadas, e o aviso; precisa de sce_sys/trophy.bin */
        int li = 0;
        for (int i = 0; i < PK_LANG_COUNT; i++) if (!strcmp(pk_settings_culture(i), lang)) li = i;
        if (pk_trophyui_init("sce_sys/trophy.bin") != 0) return 1;
        pk_trophyui_set_lang(li);
        pk_trophy_open("build/t/trophies_test.dat");
        static const uint8_t k_on[] = { 1, 2, 4, 5, 9, 20, 30, 31 };
        for (unsigned i = 0; i < sizeof(k_on); i++) pk_trophy_unlock(k_on[i]);
        if (!getenv("PK_NOTE")) {
            pk_trophyui_open();
            PkTrophyIn in = { 0 };
            pk_trophyui_input(&in, 0.016f);
            in.down = 1;
            for (int n = argc >= 8 ? atoi(argv[7]) : 0; n > 0; n--) pk_trophyui_input(&in, 0.016f);
        } else while (pk_trophy_notice_pop() != 4) {}
        for (int i = 0; i < 40; i++) {
            memset(glsoft_fb, 60, 960 * 544 * 3);
            pk_trophyui_draw(&g_fonts.main, &g_fonts.head, getenv("PK_NOTE") ? 0.02f : 0.0f);
        }
        pk_trophyui_hint(&g_fonts.main, 944.0f, 532.0f);
        FILE *f = fopen(argv[6], "wb");
        if (f) { fprintf(f, "P6\n960 544\n255\n"); fwrite(glsoft_fb, 3, 960 * 544, f); fclose(f); }
        return 0;
    }
    static PkDifficultyDlg dlg;
    static PkProgress prog;
    static PkConfirmDlg cdlg;
    static PkSettingsMenu smenu;
    if (!strcmp(argv[5], "SETTINGS")) {
        /* menu de configuracoes; argv[7] = sequencia de teclas: u d l r (direcoes), L R (abas), x (X), o (O) */
        PkUserSettings us;
        pk_settings_defaults(&us);
        if (pk_settings_menu_open(&smenu, &s, &ios, &txt, &host, &us, 0) != 0) { fprintf(stderr, "settings\n"); return 1; }
        for (const char *k = argc >= 8 ? argv[7] : ""; *k; k++) {
            int dir = *k == 'u' ? 1 : *k == 'd' ? 2 : *k == 'l' ? 3 : *k == 'r' ? 4 : 0;
            int r = pk_settings_menu_input(&smenu, 1.0f, dir, *k == 'L' ? -1 : *k == 'R' ? 1 : 0, *k == 'x', *k == 'o', 0, 0, 0);
            fprintf(stderr, "[TESTE] '%c' -> foco %s, r=%d%s\n", *k, smenu.focus_nodes[smenu.focus]->name, r,
                    smenu.conf_open ? " (confirmacao)" : "");
        }
        wsp = smenu.conf_open ? &smenu.conf.ws : &smenu.ws;
    } else if (!strcmp(argv[5], "CHOBI")) {
        /* script no WB_Title: argv[7] = /Game/... do script, argv[8] = segundos simulados (60 Hz), argv[9] = "next"
         * aperta "proxima" a cada 3 s */
        static PkChobi ch;
        PkChobiAudio au = { NULL, fake_play, fake_playing, fake_setvol, fake_stop, NULL, fake_vfx };
        pk_widget_init(wsp, &s, &ios, &txt, &host);
        if (pk_widget_load(wsp, "/Game/Bacchus/Art/UI/Title/WB_Title") != 0) { fprintf(stderr, "titulo\n"); return 1; }
        pk_chobi_init(&ch, &s, &ios, &txt, &au);
        pk_chobi_set_ui_host(&ch, &host);
        PkChobiWorld cw = { 0 };
        cw.fam_anim = pc_fam_anim;
        cw.fam_anim_done = pc_fam_done;
        cw.ctx_get = pc_ctx_get;
        if (pk_soul_init(&g_soul, &s, &ios, NULL) != 0) fprintf(stderr, "almas\n");
        g_soul_ch = &ch;
        cw.user = &txt;
        cw.soul_text = pc_soul_text;
        cw.ctx_set = pc_ctx_set;
        cw.call_function = pc_call;
        cw.soul_result = pc_soul_result;
        cw.fullscreen = pc_full;
        cw.fullscreen_done = pc_full_done;
        cw.ext = pc_ext;
        pk_chobi_set_world(&ch, &cw);
        if (getenv("PK_SOUL")) {
            static PkGlassSys sgs;
            float zp[3] = { 0 }, zo[3] = { 26.0f, 0, 0 };
            g_smg_ok = pk_glass_init(&sgs, &ios, &s, zp, zo) == 0 && pk_maingame_init(&g_smg, &s, &ios, &txt, &ch, &sgs, NULL) == 0;
            pk_maingame_set_ui_host(&g_smg, &host);
            pk_help_init(&g_help);
            g_help.soul = atoi(getenv("PK_SOUL")) + 1;
        }
        if (getenv("PK_MG")) {
            static PkGlassSys sgs;
            float zp[3] = { 0 }, zo[3] = { 26.0f, 0, 0 };
            PkSave sv;
            pk_save_default(&sv);
            int alc = 0;
            sscanf(getenv("PK_MG"), "%d,%d,%d,%d,%i", &sv.game_level, &alc, &sv.total_xp, &sv.coins, (int *)&sv.endings_mask);
            sv.reserved[PKR_RUN_ALCOHOL] = (uint32_t)alc;
            pk_progress_load(&prog, &s, &ios);
            g_smg_run = pk_glass_init(&sgs, &ios, &s, zp, zo) == 0 && pk_maingame_init(&g_smg, &s, &ios, &txt, &ch, &sgs, NULL) == 0;
            pk_maingame_set_ui_host(&g_smg, &host);
            pk_maingame_apply_save(&g_smg, &sv, &prog);
            if (getenv("PK_FLAGS")) g_smg.save_res[0] = (uint32_t)atoi(getenv("PK_FLAGS"));   /* PKR_FLAGS */
        }
        if (pk_chobi_add_view(&ch, wsp) != 0) { fprintf(stderr, "vista\n"); return 1; }
        if (pk_chobi_run(&ch, argv[7]) != 0) { fprintf(stderr, "script\n"); return 1; }
        int frames = (int)(atof(argc >= 9 ? argv[8] : "3") * 60.0);
        for (int f = 0; f < frames; f++) {
            g_vt++;
            int nx = argc >= 10 && f % 180 == 179;
            int cdir = 0;
            static int s_nchoice;
            if (argc >= 10 && ch.choice && ch.choice->pressed < 0 && f % 180 == 90) cdir = s_nchoice++ == 0 ? 3 : 4;
            /* PK_KEYS: teclas u d l r x o . (0,5 s cada) enquanto a lista de escolhas/recados estiver aberta */
            static const char *s_keys;
            static int s_kt;
            if (!s_keys) s_keys = getenv("PK_KEYS") ? getenv("PK_KEYS") : "";
            int keyed = getenv("PK_KEYS") && (ch.list || ch.tips || (ch.sui && ch.sui->tl));
            if (keyed) {
                nx = 0;
                if (++s_kt % 30 == 0) {
                    if (!*s_keys) break;
                    char q = *s_keys++;
                    cdir = q == 'u' ? 1 : q == 'd' ? 2 : q == 'l' ? 3 : q == 'r' ? 4 : 0;
                    nx = q == 'x';
                    if (q == 'o') pk_chobi_input_cancel(&ch);
                    fprintf(stderr, "[TESTE] tecla '%c'\n", q);
                }
            }
            if (g_smg_run) {
                if (getenv("PK_SKIP") && f % 60 == 30) pk_chobi_ask_skip(&ch);
                if (!ch.choice && !pk_chobi_modal_open(&ch)) pk_maingame_input(&g_smg, cdir, nx, 0, 0, 0.0f, 0.0f);
                pk_maingame_update(&g_smg, 1.0f / 60.0f);
                if (g_smg.want_title || g_smg.want_retry) {
                    fprintf(stderr, "[TESTE] t=%.2f sai do mundo: %s\n", f / 60.0, g_smg.want_retry ? "continuar" : "titulo");
                    break;
                }
            }
            if (ch.cfm_skip) { cdir = f % 60 == 40; nx = f % 60 == 50; }
            if (getenv("PK_SOUL") && getenv("PK_HELP") && ch.choice) {   /* "?" da alma: teclas de PK_HELP, uma por 0,5 s */
                static const char *hk;
                static int hf;
                if (!hk) hk = getenv("PK_HELP");
                char q = *hk && ++hf > 90 && hf % 30 == 0 ? *hk++ : 0;
                cdir = nx = 0;
                pk_help_tick(&g_help, &g_smg, NULL, &ch, 1.0f / 60.0f, q == 'u' ? 1 : q == 'd' ? 2 : q == 'l' ? 3 : q == 'r' ? 4 : 0, q == 'x', q == 'o', 0, 0, 0);
                if (!*hk && ++hf > 100000 + 40) break;
                if (!*hk && hf < 100000) hf = 100000;
            }
            pk_chobi_input(&ch, cdir, nx, 0, 0.0f, 0.0f);
            int r = pk_chobi_update(&ch, 1.0f / 60.0f, nx);
            if (keyed && s_kt % 30 == 0)
                fprintf(stderr, "[TESTE]   foco %d%s modal %d\n", ch.list ? ch.list->focus : ch.tips ? ch.tips->focus : -1,
                        ch.list && ch.list->on_help ? " (?)" : "", ch.sui && ch.sui->modal);
            if (f % 30 == 0 || !r)
                fprintf(stderr, "[TESTE] t=%.2f roda=%d cmd=%d mostrado=%d/%d anim=%d fade=%.2f bgm=%.2f\n", f / 60.0, r,
                        ch.r.cur, ch.shown, ch.goal_len, ch.anim_done, (double)ch.fade, (double)ch.bgm);
            if (!r && !ch.choice && !(ch.sui && ch.sui->modal)) break;
            if (getenv("PK_HOLD") && ch.sui && ch.sui->modal && ch.sui->modal_t > 0.3f) break;   /* fotografa o modal */
        }
        if (ch.panim) wsp = &ch.panim->ws;   /* maos do jogador (abaixo do quadrinho) */
        if (ch.comic) wsp = &ch.comic->ws;   /* quadrinhos abertos: desenha eles */
        if (ch.ov && ch.ov->ws.ndraws && !getenv("PK_NOOV")) wsp = &ch.ov->ws;
        if (g_smg_run && pk_ending_ws(&g_smg)) wsp = pk_ending_ws(&g_smg);
        if (g_smg_run && pk_growth_ws(&g_smg)) wsp = pk_growth_ws(&g_smg);
        if (g_smg_run && pk_growth_ok_ws(&g_smg)) wsp = pk_growth_ok_ws(&g_smg);
        if (ch.cfm) wsp = &ch.cfm->ws;
        if (ch.choice && !getenv("PK_UNDER")) wsp = &ch.choice->ws; /* escolha aberta */
        if (getenv("PK_HELP") && ch.sui && ch.sui->dlg) wsp = g_help.dlg_on ? &g_help.dlg : ch.sui->dlg;
        if (ch.list) wsp = &ch.list->ws;     /* WB_ChoiseSimple */
        if (ch.tips) wsp = &ch.tips->ws;     /* lista de recados */
        if (ch.msg) wsp = &ch.msg->ws;
        if (ch.sui && getenv("PK_DLG") && ch.sui->dlg) wsp = ch.sui->dlg;
        if (ch.sui && ch.sui->scr.ndraws) wsp = &ch.sui->scr;
        if (ch.sui && ch.sui->modal) wsp = ch.sui->modal;
        if (getenv("PK_GLR")) {
            layers_world(&wsys, &ch, NULL, g_smg_run ? &g_smg : NULL);
            if (ch.sui) { lay(&ch.sui->scr); lay(&ch.sui->white); lay(ch.sui->modal); }
        }
    } else if (!strcmp(argv[5], "MAIN")) {
        /* jogo principal (pk_maingame): Start -> PlayDrinkToBoard; argv[7] = segundos, argv[8] = teclas da escolha
         * (l = troca, r = aceita), uma a cada 3 s depois de aberta */
        static PkChobi ch;
        static PkScene sc;
        static PkGlassSys gs;
        static PkMainGame mg;
        static PkHud hud;
        PkChobiAudio au = { NULL, fake_play, fake_playing, fake_setvol, fake_stop, NULL, fake_vfx };
        pk_widget_init(wsp, &s, &ios, &txt, &host);
        if (pk_widget_load(wsp, "/Game/Bacchus/Art/UI/Common/WB_SharedDialogue") != 0) { fprintf(stderr, "fala\n"); return 1; }
        pk_chobi_init(&ch, &s, &ios, &txt, &au);
        pk_chobi_set_ui_host(&ch, &host);
        PkChobiWorld cw = { 0 };
        cw.fam_anim = pc_fam_anim;
        cw.fam_anim_done = pc_fam_done;
        cw.ctx_get = pc_ctx_get;
        cw.user = &mg;
        g_mode_main = 1;
        pk_chobi_set_world(&ch, &cw);
        pk_chobi_add_view(&ch, wsp);
        pk_scene_add_level(&sc, &ios, &s, "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame", PK_SCENE_ALWAYS_LOADED);
        int h = pk_scene_find_class(&sc, "BP_GrassPlacementHandler"), b = pk_scene_find_class(&sc, "BP_DrinkBoard");
        if (h < 0 || b < 0) { fprintf(stderr, "cena\n"); return 1; }
        float hp[3] = { sc.actors[h].m[12], sc.actors[h].m[13], sc.actors[h].m[14] };
        float bp[3] = { sc.actors[b].m[12], sc.actors[b].m[13], sc.actors[b].m[14] };
        if (pk_glass_init(&gs, &ios, &s, hp, sc.actors[h].vec) != 0 || pk_glass_board_init(&gs, bp) != 0) { fprintf(stderr, "copos\n"); return 1; }
        mg.rng = 12345;
        if (pk_maingame_init(&mg, &s, &ios, &txt, &ch, &gs, NULL) != 0) { fprintf(stderr, "maingame\n"); return 1; }
        pk_maingame_set_ui_host(&mg, &host);
        if (pk_hud_init(&hud, &s, &ios, &txt, &host, NULL, mg.coins) == 0) mg.hud = &hud;
        int test_trick = argc >= 10 && !strncmp(argv[9], "trick", 5);
        if (test_trick) {
            pk_maingame_add_card(&mg, 1);     /* Check (req 1) */
            pk_maingame_add_card(&mg, 2);     /* Twohand (req 2 -> insuficiente com alcool 1) */
            pk_maingame_add_card(&mg, 101);   /* Demonliver (bCanSelect = 0) */
        }
        if (getenv("PK_GL")) mg.game_level = atoi(getenv("PK_GL"));
        pk_maingame_start(&mg);
        if (getenv("PK_LOSE")) {
            PkChobiWorld lw = ch.world;
            lw.user = &mg;   /* os outros callbacks deste teste nao usam o user */
            lw.search_mode = pc_search_mode;
            pk_chobi_set_world(&ch, &lw);
            mg.base_alcohol_max = mg.player_alcohol_max = 1;
            mg.lp = mg.lp_max = 3;
        }
        if (test_trick) mg.player_alcohol = 1;   /* aplicado apos st_start step 0 se redefinido no loop */
        int frames = (int)(atof(argc >= 8 ? argv[7] : "20") * 60.0), open_f = -1, tk_f = -1;
        const char *keys = argc >= 9 ? argv[8] : "r";
        const char *tkeys = argc >= 11 ? argv[10] : "";
        for (int f = 0; f < frames; f++) {
            g_vt++;
            if (test_trick && mg.state == PKM_PLAY_DRINK) {
                mg.player_alcohol = getenv("PK_ALC") ? atoi(getenv("PK_ALC")) : 1;
                /* PK_CARDS="4,6,8" (mao), PK_RANK=0..3, PK_GAUGE=<medidor da regra> */
                const char *pc = getenv("PK_CARDS");
                static int s_once;
                if (!s_once++) {
                    if (getenv("PK_RANK")) for (int i = 0; i < mg.nskills; i++) mg.skill_ranks[i] = atoi(getenv("PK_RANK"));
                    if (getenv("PK_FAM")) mg.fam_alcohol = atoi(getenv("PK_FAM"));
                    if (getenv("PK_GAUGE")) mg.fam_rule_gauge = atoi(getenv("PK_GAUGE"));
                    if (pc) mg.nhand = 0;
                    for (; pc && *pc; pc = strchr(pc, ',') ? strchr(pc, ',') + 1 : NULL) pk_maingame_add_card(&mg, atoi(pc));
                }
                if (mg.player_alcohol >= mg.player_alcohol_max) { mg.tr.alc_max_add = 60; mg.player_alcohol_max = mg.player_alcohol + 45; }
                if (getenv("PK_ALCMAX")) { mg.tr.alc_max_add = 60; mg.player_alcohol_max = atoi(getenv("PK_ALCMAX")); mg.base_alcohol_max = mg.player_alcohol_max - 60; }
            }
            if (getenv("PK_STOP2") && mg.tr.fam[1] >= 0 && mg.state == PKM_PLAY_DRINK && mg.step >= 3) break;   /* HUD com regra dupla */
            if (getenv("PK_BURN") && mg.trick && mg.trick->has_ws) {   /* descarta sozinho e fotografa a queima em PK_BURN s */
                PkTrickUi *tu = mg.trick;
                if (tu->burning && tu->burn_t >= (float)atof(getenv("PK_BURN"))) { wsp = &tu->ws; break; }
                if (tu->disc && f % 40 == 0) {
                    int go = tu->disc_ok ? tu->focus == tu->ncards : tu->focus >= 0 && tu->focus < tu->ncards && !tu->disc_sel[tu->focus];
                    pk_maingame_input(&mg, go ? 0 : 4, go, 0, 0, 0.0f, 0.0f);
                }
            }
            if (getenv("PK_CUTIN") && ch.ov && ch.ov->it[PK_OV_FLIP].on && ch.ov->it[PK_OV_FLIP].t > 0.5f) { wsp = &ch.ov->ws; break; }
            if (getenv("PK_STOP") && mg.suggest_ui && mg.step == 3 && mg.t > 1.0f) break;   /* fotografa a regra sugerida */
            if (pkt_coin_view(&mg) && !gs.waiting && f % 180 == 0) pk_maingame_input(&mg, 0, 1, 0, 0, 0.0f, 0.0f);
            int cdir = 0, ok = 0;
            if (ch.choice && ch.choice->pressed < 0) {
                if (open_f < 0) open_f = f;
                if (*keys && f - open_f == 180) { cdir = *keys == 'l' ? 3 : 4; }
                if (*keys && f - open_f == 200) { ok = 1; keys++; open_f = -1; }
            } else open_f = -1;
            if (mg.trick && mg.trick->has_ws && !mg.trick->hand_pressed && mg.trick->ev_selected < 0 &&
                (!mg.trick->view || mg.trick->disc)) {
                if (tk_f < 0) tk_f = f;
                if (*tkeys && f - tk_f == 60) {
                    int td = *tkeys == 'l' ? 3 : *tkeys == 'r' ? 4 : 0;
                    int tx = *tkeys == 'x', to = *tkeys == 'o';
                    pk_maingame_input(&mg, td, tx, to, 0, 0.0f, 0.0f);
                    tkeys++;
                    tk_f = f;
                }
            } else tk_f = -1;
            {   /* WaitSelectGlass: 1 s depois de liberado, direita e X */
                static int gw = -1;
                static int s_cancel;
                if (gs.waiting && gs.skill_sel && getenv("PK_CANCEL") && !s_cancel++) pk_maingame_input(&mg, 0, 0, 1, 0, 0.0f, 0.0f);
                if (gs.waiting && !gs.sh_active) {
                    if (gw < 0) gw = f;
                    if (f - gw == 60) pk_glass_input(&gs, 1, 0);
                    if (f - gw == 90) { pk_glass_input(&gs, 0, 1); gw = -1; }
                } else gw = -1;
            }
            {   /* PK_HELP (toques: b = 1a garrafa, c = mao esquerda, t = lugar vazio): teclas u d l r x o para os botoes "?", uma por 0,5 s com uma escolha ou as cartas na tela; para no fim delas */
                static const char *hk;
                static int hf;
                if (!hk) { hk = getenv("PK_HELP") ? getenv("PK_HELP") : ""; pk_help_init(&g_help); }
                int up = (ch.choice && ch.choice->ext && ch.choice->pressed < 0) || (mg.trick && mg.trick->has_ws) || pk_chobi_modal_open(&ch);
                char q = *hk && up && ++hf > 60 && hf % 30 == 0 ? *hk++ : 0;
                if (*hk || q) cdir = ok = 0;
                int tp = q == 'b' || q == 'c' || q == 't';   /* como no main.c: o toque tambem chega como confirmar */
                g_help.tap_bottle = q == 'b' ? 0 : -1;
                g_tapx = q == 'c' ? 150.0f : 960.0f; g_tapy = q == 'c' ? 900.0f : 250.0f;
                g_tap = tp;
                int used = pk_help_tick(&g_help, &mg, &hud, &ch, 1.0f / 60.0f, q == 'u' ? 1 : q == 'd' ? 2 : q == 'l' ? 3 : q == 'r' ? 4 : 0, q == 'x', q == 'o', tp, g_tapx, g_tapy);
                if (tp) printf("[TOQUE] %c%s, mao com foco %d\n", q, used ? " usado pela garrafa" : "", ch.choice ? ch.choice->focus : -9);
                if (used) g_tap = 0; else if (tp) ok = 1;
                if (getenv("PK_HELP") && !getenv("PK_HELPGO") && !*hk && ++hf > 100000 + 40) break;
                if (getenv("PK_HELP") && !*hk && hf < 100000) hf = 100000;
            }
            pk_chobi_input(&ch, cdir, ok, g_tap, g_tapx, g_tapy);
            g_tap = 0;
            if (getenv("PK_HANDCHK") && f == (int)(atof(argv[7]) * 60.0) - 90) pk_maingame_hand_check(&mg, 1);   /* "Ver mao" 1,5 s antes do fim */
            pk_chobi_update(&ch, 1.0f / 60.0f, f % 180 == 179);
            pk_maingame_update(&mg, 1.0f / 60.0f);
            pk_glass_update(&gs, 1.0f / 60.0f);
            pk_hud_update(&hud, 1.0f / 60.0f);
            if (f % 30 == 0 && hud.ok)
                fprintf(stderr, "[TESTE] t=%.1f HUD moeda vis %d '%s' cv vis %d '%s' rodada vis %d '%s' '%s' turno '%s' bonus %d/%d\n",
                        f / 60.0, hud.coin->vis, hud.money->text, hud.money_cv->vis, hud.money_cv->text, hud.rtc->vis,
                        hud.t_level->text, hud.t_round->text, hud.t_turn->text, hud.bonus[0].used, hud.bonus[1].used);
            if (f % 60 == 0)
                fprintf(stderr, "[TESTE] t=%.0f estado %d passo %d cam %d mao %d moedas %d custo %d prateleira z %.1f copos %d\n", f / 60.0,
                        mg.state, mg.step, pk_maingame_camera_mode(&mg), mg.nhand, mg.coins, mg.reroll_cost,
                        (double)pk_glass_board_offset(&gs), gs.n);
        }
        PkGlassQuad q[32];
        int nq = pk_glass_draw_list(&gs, q, 32);
        fprintf(stderr, "[TESTE] %d quads; 1o %s\n", nq, nq ? (q[0].tex ? q[0].tex : "(numero)") : "-");
        if (ch.choice) wsp = &ch.choice->ws;
        if (mg.trick && mg.trick->has_run) wsp = &mg.trick->run_ws;
        if (mg.trick && mg.trick->has_ws) wsp = &mg.trick->ws;
        if (mg.drink_res) wsp = &mg.drink_res->ws;
        if (mg.draw_card) wsp = &mg.draw_card->ws;
        if (mg.suggest_ui) wsp = &mg.suggest_ui->ws;
        if (pkt_coin_view(&mg)) wsp = pkt_coin_view(&mg);
        if (getenv("PK_HELP")) wsp = g_help.dlg_on ? &g_help.dlg : pk_chobi_modal_open(&ch) ? ch.sui->modal : wsp;
        if (getenv("PK_BURN") && mg.trick) wsp = &mg.trick->ws;
        if (getenv("PK_CUTIN") && ch.ov) wsp = &ch.ov->ws;
        static PkGameMenu gm;
        if (argc >= 10 && !strcmp(argv[9], "menu")) {
            /* menu de pausa; argv[10] = teclas u d l r L R x o, uma a cada 0,5 s ("." = so espera) */
            static PkUserSettings us;
            pk_settings_defaults(&us);
            fprintf(stderr, "[TESTE] CanOpen = %d (estado %d)\n", pk_gamemenu_can_open(&mg, &ch), mg.state);
            pk_progress_load(&prog, &s, &ios);
            PkSave sv;
            pk_save_default(&sv);
            sv.total_xp = 40;
            pk_maingame_apply_save(&mg, &sv, &prog);
            for (const char *e = getenv("PK_RECENT"); e && *e && mg.soul.nrecent < 5; e = strchr(e, ',') ? strchr(e, ',') + 1 : NULL) mg.soul.recent[mg.soul.nrecent++] = atoi(e);
            if (pk_gamemenu_open(&gm, &s, &ios, &txt, &host, &ch, &mg, &us) != 0) { fprintf(stderr, "menu\n"); return 1; }
            const char *k = argc >= 11 ? argv[10] : "";
            int r = 0;
            for (int f = 0; r != PK_GMENU_CLOSED && r != PK_GMENU_TITLE && r != PK_GMENU_QUIT && (*k || f % 30); f++) {
                char c = f % 30 == 29 ? *k++ : 0;
                g_vt++;
                r = pk_gamemenu_input(&gm, 1.0f / 60.0f, c == 'u' ? 1 : c == 'd' ? 2 : c == 'l' ? 3 : c == 'r' ? 4 : 0,
                                      c == 'L' ? -1 : c == 'R' ? 1 : 0, c == 'x', c == 'o', 0, 0, 0);
                if (r) fprintf(stderr, "[TESTE] menu f=%d resultado %d\n", f, r);
            }
            const PkWidgetSys *ly[4];
            int nl = pk_gamemenu_layers(&gm, ly);
            fprintf(stderr, "[TESTE] menu: %d camadas, foco %d, saida %d, fade %.2f bgm %.2f\n", nl, gm.focus, gm.exiting,
                    (double)gm.chobi.fade, (double)gm.chobi.bgm);
            wsp = (PkWidgetSys *)ly[nl - 1];
            for (int i = 0; i < nl; i++) lay(ly[i]);
        }
        if (getenv("PK_GLR") && !(argc >= 10 && !strcmp(argv[9], "menu"))) layers_world(&wsys, &ch, &hud, &mg);
        /* argv[9]: "hud" desenha o WB_MainGame, "bonus" o painel de bonus, "trick" a mao WB_MainGame_BeforeStart_V2 */
        if (hud.ok && (getenv("PK_HUD") || (argc >= 10 && !strcmp(argv[9], "hud")))) wsp = &hud.ws;
        if (argc >= 10 && !strcmp(argv[9], "bonus")) {
            for (int i = 0; i < 2; i++) if (hud.bonus[i].used) wsp = &hud.bonus[i].ws;
        }
        if (getenv("PK_RELANG")) {   /* troca o idioma das telas abertas */
            static PkText t2;
            if (pk_text_load(&t2, &ios, getenv("PK_RELANG")) != 0) { fprintf(stderr, "idioma\n"); return 1; }
            fprintf(stderr, "[TESTE] idioma: %d textos trocados\n", pk_widget_translate(wsp, &txt, &t2));
        }
    } else if (!strcmp(argv[5], "CREDITS")) {   /* creditos do titulo; argv[7] = segundos descendo; PK_ROLL=1 so as linhas */
        static PkCredits cr;
        if (pk_credits_open(&cr, &s, &ios, &txt, &host) != 0) { fprintf(stderr, "creditos\n"); return 1; }
        for (float t = argc >= 8 ? (float)atof(argv[7]) : 0.0f; t > 0.0f; t -= 0.05f) pk_credits_input(&cr, 0.05f, 1.0f, 0, 0, 0, 0, 0, 0);
        wsp = getenv("PK_ROLL") ? &cr.roll->ws : &cr.ws;
    } else if (!strcmp(argv[5], "CONFIRM")) {
        /* dialogo Sim/Nao (pk_confirm) com a mensagem de sair; argv[7] = "yes"/"no" seleciona; fim do FadeIn */
        if (pk_confirm_open(&cdlg, &s, &ios, &txt, &host, "SYS_05BTN_TTL_090", "Exit") != 0) { fprintf(stderr, "confirm\n"); return 1; }
        if (argc >= 8) pk_confirm_input(&cdlg, 0.0f, !strcmp(argv[7], "no") ? 2 : 1, 0, 0, 0, 0, 0);
        if (argc >= 8 && !strcmp(argv[7], "no")) pk_confirm_input(&cdlg, 0.0f, 2, 0, 0, 0, 0, 0);
        pk_confirm_input(&cdlg, 5.0f, 0, 0, 0, 0, 0, 0);
        wsp = &cdlg.ws;
    } else if (!strcmp(argv[5], "DIFF")) {
        /* dialogo de dificuldade real (pk_difficulty); argv[7] = "hard" simula descer para o card Dificil */
        pk_progress_load(&prog, &s, &ios);
        if (pk_difficulty_open(&dlg, &s, &ios, &txt, &host, &prog) != 0) { fprintf(stderr, "dificuldade\n"); return 1; }
        if (argc >= 8 && !strcmp(argv[7], "hard")) pk_difficulty_input(&dlg, 2, 0, 0, 0, 0, 0);
        if (argc >= 8 && !strcmp(argv[7], "yes")) pk_difficulty_input(&dlg, 0, 1, 0, 0, 0, 0);
        wsp = &dlg.ws;
    } else {
        pk_widget_init(wsp, &s, &ios, &txt, &host);
        if (pk_widget_load(wsp, argv[5]) != 0) { fprintf(stderr, "pk_widget_load falhou\n"); return 1; }
        /* opcional: argv[7] = animacao, argv[8] = tempo (s) */
        static PkWAnim anim;
        if (argc >= 9 && pk_widget_anim_load(wsp, argv[7], &anim) == 0) pk_widget_anim_apply(&anim, (float)atof(argv[8]));
    }
#define ws (*wsp)
    if (ws.root) pk_widget_layout(&ws, W, H);
    if (getenv("PK_GLR")) {
        if (!g_nlay) lay(wsp);
        gl_render(argv[6]);
        return 0;
    }
    if (ws.root) dump(ws.root, 0);
    g_img = (uint8_t *)calloc((size_t)W * H, 3);
    for (int i = 0; i < W * H; i++) { g_img[3 * i] = 40; g_img[3 * i + 1] = 40; g_img[3 * i + 2] = 48; }
    for (int i = 0; i < ws.ndraws; i++) {
        const PkWDraw *d = &ws.draws[i];
        if (d->kind == 0) {
            printf("brush %6.1f %6.1f %6.1f x %6.1f  rgba %02x%02x%02x%02x as=%d %s\n", d->x, d->y, d->w, d->h, d->rgba[0],
                   d->rgba[1], d->rgba[2], d->rgba[3], d->draw_as, d->res ? d->res : "-");
            if (d->px) {   /* chuvisco (L8) ou carta queimando sobre uma cor lisa */
                for (int y = 0; y < (int)d->h; y++)
                    for (int x = 0; x < (int)d->w; x++) {
                        float u = ((float)x + 0.5f) / d->w, v = ((float)y + 0.5f) / d->h, qx = d->x + (float)x, qy = d->y + (float)y, X = qx, Y = qy;
                        const uint8_t *t = d->px + (d->burn_on ? 4 : 1) * ((int)(v * d->px_h) * d->px_w + (int)(u * d->px_w));
                        if (d->has_rot) {
                            float r4 = d->has_rot == 1 ? -d->rot[1] : d->rot[4], r5 = d->has_rot == 1 ? d->rot[0] : d->rot[5];
                            X = d->rot[0] * qx + r4 * qy + d->rot[2];
                            Y = d->rot[1] * qx + r5 * qy + d->rot[3];
                        }
                        uint8_t o[4] = { t[0], t[0], t[0], d->rgba[3] };
                        if (d->burn_on) {
                            float c[4] = { 0.75f, 0.7f, 0.6f, 1.0f }, p[3] = { t[0] / 255.0f, t[1] / 255.0f, t[2] / 255.0f };
                            pk_cardburn_shade(c, p, u, v, d->burn[0], d->burn[1], d->burn[2]);
                            for (int k = 0; k < 4; k++) o[k] = (uint8_t)(fminf(c[k], 1.0f) * 255.0f);
                        }
                        fill(X, Y, 1.5f, 1.5f, o, 1.0f);
                    }
            } else if (!d->res) fill(d->x, d->y, d->w, d->h, d->rgba, 1.0f);
            else {
                fill(d->x, d->y, d->w, d->h, d->rgba, 0.25f);
                const uint8_t o[4] = { 255, 220, 0, 255 };
                fill(d->x, d->y, d->w, 2, o, 1); fill(d->x, d->y + d->h - 2, d->w, 2, o, 1);
                fill(d->x, d->y, 2, d->h, o, 1); fill(d->x + d->w - 2, d->y, 2, d->h, o, 1);
            }
        } else {
            printf("text  %6.1f %6.1f %6.1f x %6.1f  %.1fpt rgba %02x%02x%02x%02x \"%s\"\n", d->x, d->y, d->w, d->h,
                   d->size_pt, d->rgba[0], d->rgba[1], d->rgba[2], d->rgba[3], d->text);
            if (d->shadow_rgba[3]) text(d->font, d->x + d->shadow[0], d->y + d->baseline + d->shadow[1], d->size_pt, d->text, d->shadow_rgba, d->ls);
            text(d->font, d->x, d->y + d->baseline, d->size_pt, d->text, d->rgba, d->ls);
        }
    }
    FILE *f = fopen(argv[6], "wb");
    if (f) { fprintf(f, "P6\n%d %d\n255\n", W, H); fwrite(g_img, 3, (size_t)W * H, f); fclose(f); }
    printf("%d comandos, %d widgets\n", ws.ndraws, ws.nnodes);
    if (ws.draws_cap) pk_widget_free(&ws);   /* a camada avulsa usa um vetor fixo */
#undef ws
    return 0;
}
