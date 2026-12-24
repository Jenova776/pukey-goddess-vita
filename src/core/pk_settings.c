/* Configuracoes do usuario e menu WB_Setting: ver pk_settings.h. */
#include "pk_settings.h"
#include "pk_file.h"
#include "pk_check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define ST_LOG pk_logf
#else
#define ST_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define SETTING_UI "/Game/Bacchus/Art/UI/Setting/WB_Setting"
#define LANG_BUTTON_UI "/Game/Bacchus/Art/UI/Setting/WB_Setting_ChoiceButtonLang"
#define LAYOUT_W 1920.0f
#define LAYOUT_H 1080.0f
#define LANG_COLUMNS 5   /* SizeBox 1500 / botao 300 (a funcao do C++ que preenche a grade esta inlinada) */

/* DefaultGame.ini: [/Script/Bacchus.BCS_DeveloperSettings_UserSettings] SupportedLanguages */
static const char *const k_cultures[PK_LANG_COUNT] = {
    "en", "ja", "zh-Hans", "zh-Hant", "ko", "ru", "fr", "de", "es-ES", "es-419", "it", "pt-BR", "pl", "tr", "th"
};
/* escritas com fonte no Vita (Oswald: latim + cirilico); CJK e tailandes = subconjuntos do conversor (pk_uifonts.h) */
static unsigned char k_lang_ok[PK_LANG_COUNT] = { 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0 };

const char *pk_settings_culture(int lang) { return lang >= 0 && lang < PK_LANG_COUNT ? k_cultures[lang] : k_cultures[PK_LANG_DEFAULT]; }
int pk_settings_lang_supported(int lang) { return lang >= 0 && lang < PK_LANG_COUNT && k_lang_ok[lang]; }
void pk_settings_set_lang_supported(int lang, int ok) { if (lang >= 0 && lang < PK_LANG_COUNT) k_lang_ok[lang] = ok != 0; }

/* --------------------------------------------------------------- itens */

typedef struct {
    const char *row;     /* widget no WB_Setting */
    int         tab;
    int         slider;  /* 1 = WB_Setting_VolumeRow */
    int         nopt;    /* opcoes (OptionRow) */
    const char *keys[4]; /* GetOptionTexts */
    int         mn, mx, step;   /* slider: Min/Max/Interval (instancia; padrao da classe 0..100 passo 5) */
    int         scale;   /* valor guardado = slider / scale (LookSensitivity 1..10 -> 10..100) */
    int         vita_fx; /* 0 = sem efeito no Vita (logado) */
} Item;

static const Item k_items[PK_SET_COUNT] = {
    [PK_SET_QUALITY]     = { "Row_Quality", 0, 0, 3, { "SYS_05BTN_SET_075", "SYS_05BTN_SET_076", "SYS_05BTN_SET_077" }, 0, 0, 0, 1, 0 },
    [PK_SET_WINDOW_MODE] = { "Row_WindowMode", 0, 0, 3, { "SYS_05BTN_SET_078", "SYS_05BTN_SET_079", "SYS_05BTN_SET_080" }, 0, 0, 0, 1, 0 },
    [PK_SET_RESOLUTION]  = { "Row_Resolution", 0, 0, 2, { NULL }, 0, 0, 0, 1, 1 },
    /* so 30 e 60: a 3a opcao do PC (SET_083) passa da taxa da tela do Vita */
    [PK_SET_FRAME_RATE]  = { "Row_FrameRate", 0, 0, 2, { "SYS_05BTN_SET_081", "SYS_05BTN_SET_082" }, 0, 0, 0, 1, 1 },
    [PK_SET_TEXT_SPEED]  = { "Row_TextSpeed", 0, 0, 4, { "SYS_05BTN_SET_084", "SYS_05BTN_SET_085", "SYS_05BTN_SET_086", "SYS_05BTN_SET_087" }, 0, 0, 0, 1, 1 },
    [PK_SET_VOL_MASTER]  = { "Row_VolumeMaster", 1, 1, 0, { NULL }, 0, 100, 5, 1, 1 },
    [PK_SET_VOL_BGM]     = { "Row_VolumeBGM", 1, 1, 0, { NULL }, 0, 100, 5, 1, 1 },
    [PK_SET_VOL_SE]      = { "Row_VolumeSE", 1, 1, 0, { NULL }, 0, 100, 5, 1, 1 },
    [PK_SET_VOL_VOICE]   = { "Row_VolumeVoice", 1, 1, 0, { NULL }, 0, 100, 5, 1, 1 },
    [PK_SET_LANGUAGE]    = { NULL, 2, 0, PK_LANG_COUNT, { NULL }, 0, 0, 0, 1, 1 },
    [PK_SET_LOOK_SENS]   = { "Row_LookSensitivity", 0, 1, 0, { NULL }, 10, 100, 10, 10, 1 },
    [PK_SET_LOOK_INVERT] = { "Row_LookInvert", 0, 0, 2, { "SYS_05BTN_SET_038", "SYS_05BTN_SET_037" }, 0, 0, 0, 1, 1 },
    [PK_SET_KEYBOARD]    = { "Row_KeyboardLayout", 0, 0, 4, { "SYS_05BTN_SET_071", "SYS_05BTN_SET_072", "SYS_05BTN_SET_073", "SYS_05BTN_SET_074" }, 0, 0, 0, 1, 0 },
    [PK_SET_SPECIAL_FX]  = { "Row_SpecialScreenEffect", 0, 0, 2, { "SYS_05BTN_SET_038", "SYS_05BTN_SET_037" }, 0, 0, 0, 1, 1 },
    [PK_SET_FOV]         = { "Row_SearchFieldOfView", 0, 1, 0, { NULL }, 70, 110, 5, 1, 1 },
    [PK_SET_MOVE_SPEED]  = { "Row_SearchMoveSpeed", 0, 1, 0, { NULL }, 50, 130, 10, 1, 1 },
};

/* ordem da coluna esquerda/direita de cada aba (arvore do WB_Setting) */
static const int k_tab_rows[2][12] = {
    { PK_SET_RESOLUTION, PK_SET_FRAME_RATE, PK_SET_SPECIAL_FX, PK_SET_TEXT_SPEED,
      PK_SET_LOOK_SENS, PK_SET_LOOK_INVERT, PK_SET_FOV, PK_SET_MOVE_SPEED, -1 },
    { PK_SET_VOL_MASTER, PK_SET_VOL_BGM, PK_SET_VOL_SE, PK_SET_VOL_VOICE, -1 },
};

/* linhas do PC sem funcao no Vita: escondidas do menu e sempre no padrao */
static const int k_pc_only[] = { PK_SET_QUALITY, PK_SET_WINDOW_MODE, PK_SET_KEYBOARD };
#define N_PC_ONLY ((int)(sizeof(k_pc_only) / sizeof(k_pc_only[0])))

void pk_settings_defaults(PkUserSettings *u)
{
    memset(u, 0, sizeof(*u));
    u->v[PK_SET_QUALITY] = 2;        /* sem benchmark no Vita: ALTA */
    u->v[PK_SET_WINDOW_MODE] = 1;    /* TELA CHEIA */
    u->v[PK_SET_RESOLUTION] = 1;     /* cena 3D: 0 = 960x544, 1 = 720x408 (padrao: 30 FPS no Vita real) */
    u->v[PK_SET_FRAME_RATE] = 1;     /* 0 = 30, 1 = 60 FPS (frame_wait no main.c) */
    u->v[PK_SET_TEXT_SPEED] = 1;
    u->v[PK_SET_VOL_MASTER] = u->v[PK_SET_VOL_BGM] = u->v[PK_SET_VOL_SE] = u->v[PK_SET_VOL_VOICE] = 100;
    u->v[PK_SET_LANGUAGE] = PK_LANG_DEFAULT;
    u->v[PK_SET_LOOK_SENS] = 5;
    u->v[PK_SET_LOOK_INVERT] = 0;
    u->v[PK_SET_KEYBOARD] = 0;       /* WASD = QWERTY */
    u->v[PK_SET_SPECIAL_FX] = 1;
    u->v[PK_SET_FOV] = 80;
    u->v[PK_SET_MOVE_SPEED] = 100;
}

/* "FrameLimit" e nao "FrameRate": enquanto a opcao nao fazia nada, o arquivo guardou valores que ninguem escolheu */
static const char *const k_save_names[PK_SET_COUNT] = {
    "Quality", "WindowMode", "Resolution", "FrameLimit", "TextSpeed", "VolumeMaster", "VolumeBGM", "VolumeSE",
    "VolumeVoice", "Language", "LookSensitivity", "LookInvert", "KeyboardLayout", "SpecialScreenEffect",
    "SearchFieldOfView", "SearchMoveSpeed"
};

static int clamp_item(int item, int v)
{
    const Item *it = &k_items[item];
    if (it->slider) {
        int mn = it->mn / it->scale, mx = it->mx / it->scale;
        return v < mn ? mn : v > mx ? mx : v;
    }
    return v < 0 ? 0 : v >= it->nopt ? it->nopt - 1 : v;
}

int pk_settings_load(PkUserSettings *u, const char *path)
{
    pk_settings_defaults(u);
    char tmp[256];
    FILE *f = fopen(path, "rb");
    if (!f) {   /* troca interrompida (pk_file_replace) */
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        f = fopen(tmp, "rb");
    }
    if (!f) return -1;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        for (int i = 0; i < PK_SET_COUNT; i++)
            if (!strcmp(line, k_save_names[i])) u->v[i] = clamp_item(i, atoi(eq + 1));
    }
    fclose(f);
    PkUserSettings d;
    pk_settings_defaults(&d);
    for (int i = 0; i < N_PC_ONLY; i++) u->v[k_pc_only[i]] = d.v[k_pc_only[i]];
    return 0;
}

int pk_settings_save(const PkUserSettings *u, const char *path)
{
    char b[1024];
    size_t n = (size_t)snprintf(b, sizeof(b), "[PukeyVita]\n");
    for (int i = 0; i < PK_SET_COUNT && n < sizeof(b); i++) n += (size_t)snprintf(b + n, sizeof(b) - n, "%s=%d\n", k_save_names[i], u->v[i]);
    int r = n < sizeof(b) ? pk_file_replace(path, b, n, NULL) : -1;
    if (r != 0) ST_LOG("[SETTINGS] nao gravou %s (%d)", path, r);
    return r;
}

/* --------------------------------------------------------------- menu */

static void set_text(PkSettingsMenu *m, PkWNode *n, const char *utf8)
{
    if (n && utf8) pk_widget_set_text(&m->ws, n, utf8);
}

static const char *loc(const PkSettingsMenu *m, const char *key)
{
    const char *t = m->text && key ? pk_text_get(m->text, key) : NULL;
    return t ? t : key;
}

static PkWNode *row_node(PkSettingsMenu *m, int item)
{
    return k_items[item].row ? pk_widget_find(&m->ws, k_items[item].row) : NULL;
}

/* valor mostrado na linha: OptionRow -> ValueText; VolumeRow -> NavText + Slider */
static void refresh_item(PkSettingsMenu *m, int item)
{
    PkWNode *r = row_node(m, item);
    if (!r || !r->nkids) return;
    const Item *it = &k_items[item];
    int v = m->edit.v[item];
    char b[32];
    if (it->slider) {
        int sv = v * it->scale;
        snprintf(b, sizeof(b), "%d", sv);   /* MaxDecimalDigits 0 */
        set_text(m, pk_widget_find_in(r->kids[0], "NavText"), b);
        PkWNode *sl = pk_widget_find_in(r->kids[0], "Slider");
        if (sl) sl->percent = it->mx > it->mn ? (float)(sv - it->mn) / (float)(it->mx - it->mn) : 0.0f;
    } else {
        const char *t;
        if (item == PK_SET_RESOLUTION) {
            snprintf(b, sizeof(b), "%d\xC3\x97%d", v ? 720 : 960, v ? 408 : 544);   /* "%d×%d"; so a cena 3D */
            t = b;
        } else {
            t = loc(m, it->keys[v < it->nopt ? v : 0]);
        }
        set_text(m, pk_widget_find_in(r->kids[0], "ValueText"), t);
    }
}

static void refresh_lang(PkSettingsMenu *m)
{
    for (int i = 0; i < PK_LANG_COUNT; i++) {
        PkWNode *b = m->lang_btn[i];
        if (!b || !b->nkids) continue;
        PkWNode *sel = pk_widget_find_in(b->kids[0], "SelectedImage");
        if (sel) sel->vis = i == m->edit.v[PK_SET_LANGUAGE] ? 3 : 1;
    }
}

/* BCS_SettingTabButton::SetTabSelected (0x144e7ca80): SelectedImage visivel (3) ou recolhida (1) */
static void set_tab(PkSettingsMenu *m, int tab)
{
    static const char *tabs[3] = { "TabBasic", "TabSound", "TabLanguage" };
    m->tab = tab;
    for (int i = 0; i < 3; i++) {
        PkWNode *t = pk_widget_find(&m->ws, tabs[i]);
        PkWNode *sel = t && t->nkids ? pk_widget_find_in(t->kids[0], "SelectedImage") : NULL;
        if (sel) sel->vis = i == tab ? 3 : 1;
    }
    PkWNode *sw = pk_widget_find(&m->ws, "UINavSwitcher");
    if (sw) sw->active = tab;
    /* TabDescriptions (CDO do WB_Setting): SYS_05BTN_SET_020..022 */
    static const char *desc[3] = { "SYS_05BTN_SET_020", "SYS_05BTN_SET_021", "SYS_05BTN_SET_022" };
    set_text(m, pk_widget_find(&m->ws, "DescriptionText"), loc(m, desc[tab]));
    /* foco: itens da aba, depois Padrao, Confirmar, Voltar */
    m->nfocus = 0;
    if (tab < 2) {
        for (int i = 0; k_tab_rows[tab][i] >= 0; i++) {
            PkWNode *r = row_node(m, k_tab_rows[tab][i]);
            if (!r) continue;
            m->focus_nodes[m->nfocus] = r;
            m->focus_item[m->nfocus++] = k_tab_rows[tab][i];
        }
    } else {
        for (int i = 0; i < PK_LANG_COUNT; i++)
            if (m->lang_btn[i]) {
                m->focus_nodes[m->nfocus] = m->lang_btn[i];
                m->focus_item[m->nfocus++] = 100 + i;
            }
    }
    static const char *btns[3] = { "DefaultButton", "DecideButton", "BackButton" };
    for (int i = 0; i < 3; i++) {
        PkWNode *b = pk_widget_find(&m->ws, btns[i]);
        if (b && m->nfocus < PK_SETMENU_MAX_FOCUS) {
            m->focus_nodes[m->nfocus] = b;
            m->focus_item[m->nfocus++] = -1 - i;
        }
    }
    m->focus = 0;
}

static void apply_hover(PkSettingsMenu *m)
{
    for (int i = 0; i < m->nfocus; i++) {
        PkWNode *n = m->focus_nodes[i];
        n->hovered = (uint8_t)(i == m->focus);
        int it = m->focus_item[i];
        if (it >= 0 && it < PK_SET_COUNT && k_items[it].slider && n->nkids) {
            /* UINavSlider no foco: HandleHoverColor (0.3,1,0.65) / BarHoverColor 0.75 (CDO do WB_Setting_VolumeRow) */
            PkWNode *sl = pk_widget_find_in(n->kids[0], "Slider");
            if (sl) {
                static const float hh[4] = { 0.3f, 1.0f, 0.65f, 1.0f }, bh[4] = { 0.75f, 0.75f, 0.75f, 1.0f };
                static const float w[4] = { 1, 1, 1, 1 };
                memcpy(sl->hover_col, i == m->focus ? hh : w, sizeof(w));
                memcpy(sl->color, i == m->focus ? bh : w, sizeof(w));
            }
        }
    }
}

static void build_language_buttons(PkSettingsMenu *m)
{
    PkWNode *grid = pk_widget_find(&m->ws, "LanguageButtonPanel");
    if (!grid) return;
    for (int i = 0; i < PK_LANG_COUNT; i++) {
        PkWNode *b = pk_widget_instantiate(&m->ws, LANG_BUTTON_UI);
        if (!b) break;
        snprintf(b->name, sizeof(b->name), "Lang_%s", k_cultures[i]);
        char key[32];
        snprintf(key, sizeof(key), "SYS_05BTN_LNG_%03d", i * 10);
        PkWNode *t = b->nkids ? pk_widget_find_in(b->kids[0], "NavText") : NULL;
        set_text(m, t, loc(m, key));
        if (!k_lang_ok[i]) b->disabled = 1;
        pk_widget_add_child(&m->ws, grid, b, i / LANG_COLUMNS, i % LANG_COLUMNS);
        m->lang_btn[i] = b;
    }
}

int pk_settings_menu_open(PkSettingsMenu *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                          const PkUserSettings *cur, int tab)
{
    memset(m, 0, sizeof(*m));
    m->s = s;
    m->ios = ios;
    m->text = text;
    if (host) m->host = *host;
    m->cur = m->edit = *cur;   /* BeginEdit */
    pk_widget_init(&m->ws, s, ios, text, host);
    if (pk_widget_load(&m->ws, SETTING_UI) != 0) return -1;
    build_language_buttons(m);
    for (int i = 0; i < N_PC_ONLY; i++) {
        PkWNode *r = row_node(m, k_pc_only[i]);
        if (r) r->vis = 1;   /* Collapsed */
    }
    for (int i = 0; i < PK_SET_COUNT; i++) refresh_item(m, i);
    refresh_lang(m);
    pk_glyph_set(&m->ws, pk_widget_find(&m->ws, "BackGuideGlyph"), PK_GLYPH_BACK);
    static int s_warned;
    if (!s_warned++) {
        ST_LOG("[UNIMPLEMENTED] configuracoes: "
               "lista suspensa BCS_SettingOptionList (o valor muda com esquerda/direita)");
        ST_LOG("[SETTINGS] linhas so do PC escondidas: qualidade, modo de tela, teclado");
    }
    set_tab(m, tab >= 0 && tab < 3 ? tab : 0);
    apply_hover(m);
    pk_widget_layout(&m->ws, LAYOUT_W, LAYOUT_H);
    return 0;
}

void pk_settings_menu_close(PkSettingsMenu *m)
{
    if (m->conf_open) pk_confirm_close(&m->conf);
    m->conf_open = 0;
    pk_widget_free(&m->ws);
}

/* navegacao do Slate: varre na direcao a faixa do widget atual; o mais proximo que cruza a faixa */
static int nav_sweep(const PkSettingsMenu *m, int dir)
{
    const PkWNode *c = m->focus_nodes[m->focus];
    float cx0 = c->ax, cy0 = c->ay, cx1 = c->ax + c->aw, cy1 = c->ay + c->ah;
    int best = -1;
    float bd = 1e9f, bp = 1e9f;
    for (int i = 0; i < m->nfocus; i++) {
        if (i == m->focus) continue;
        const PkWNode *k = m->focus_nodes[i];
        if (k->aw <= 0 || k->disabled) continue;
        float x0 = k->ax, y0 = k->ay, x1 = k->ax + k->aw, y1 = k->ay + k->ah;
        float d, p;
        if (dir == 1 || dir == 2) {
            if (x1 <= cx0 || x0 >= cx1) continue;
            d = dir == 1 ? cy0 - y1 : y0 - cy1;
            p = fabsf((x0 + x1) - (cx0 + cx1));
        } else {
            if (y1 <= cy0 || y0 >= cy1) continue;
            d = dir == 3 ? cx0 - x1 : x0 - cx1;
            p = fabsf((y0 + y1) - (cy0 + cy1));
        }
        if (d < -1.0f) continue;
        if (d < bd - 0.5f || (fabsf(d - bd) <= 0.5f && p < bp)) { bd = d; bp = p; best = i; }
    }
    return best;
}

static int find_focus_item(const PkSettingsMenu *m, int item)
{
    for (int i = 0; i < m->nfocus; i++)
        if (m->focus_item[i] == item) return i;
    return -1;
}

static int pending(const PkSettingsMenu *m) { return memcmp(&m->cur, &m->edit, sizeof(m->cur)) != 0; }

static void commit(PkSettingsMenu *m)
{
    for (int i = 0; i < PK_SET_COUNT; i++)
        if (m->cur.v[i] != m->edit.v[i] && !k_items[i].vita_fx)
            ST_LOG("[UNIMPLEMENTED] configuracao %s=%d guardada, sem efeito no Vita ainda", k_save_names[i], m->edit.v[i]);
    m->cur = m->edit;
}

/* ResetTabToDefaults (exec 0x144d27340) */
static void reset_tab(PkSettingsMenu *m)
{
    PkUserSettings d;
    pk_settings_defaults(&d);
    for (int i = 0; i < PK_SET_COUNT; i++)
        if (k_items[i].tab == m->tab) { m->edit.v[i] = d.v[i]; refresh_item(m, i); }
    refresh_lang(m);
}

static void step_item(PkSettingsMenu *m, int item, int delta)
{
    const Item *it = &k_items[item];
    int v = m->edit.v[item];
    if (it->slider) v = clamp_item(item, (v * it->scale + delta * it->step) / it->scale);
    else v = clamp_item(item, v + delta);   /* bLoopOptions = false */
    if (v != m->edit.v[item]) {
        m->edit.v[item] = v;
        refresh_item(m, item);
    }
}

int pk_settings_menu_input(PkSettingsMenu *m, float dt, int dir, int tab_dir, int confirm, int cancel, int tap,
                           float tx, float ty)
{
    int r = PK_SETMENU_NONE;
    if (m->conf_open) {
        int c = pk_confirm_input(&m->conf, dt, dir, confirm, cancel, tap, tx, ty);
        if (c != PK_DLG_NONE) {
            /* 0x144e78080: Sim -> Commit, Nao -> Discard; fecha o menu */
            pk_confirm_close(&m->conf);
            m->conf_open = 0;
            if (c == PK_DLG_CONFIRM) commit(m);
            else m->edit = m->cur;
            return PK_SETMENU_CLOSED;
        }
        return PK_SETMENU_NONE;
    }
    if (tap) {
        static const char *tabs[3] = { "TabBasic", "TabSound", "TabLanguage" };
        for (int i = 0; i < 3; i++)
            if (i != m->tab && pk_widget_hit(&m->ws, tabs[i], tx, ty)) { tab_dir = 0; set_tab(m, i); tap = 0; }
        for (int i = 0; tap && i < m->nfocus; i++)
            if (pk_widget_hit(&m->ws, m->focus_nodes[i]->name, tx, ty) && !m->focus_nodes[i]->disabled) {
                m->focus = i;
                int it = m->focus_item[i];
                if (it < 0 || it >= 100) confirm = 1;   /* botoes: clique */
                else if (!k_items[it].slider) step_item(m, it, 1);
                else {   /* toque na linha do slider: metade esquerda diminui, direita aumenta */
                    const PkWNode *n = m->focus_nodes[i];
                    step_item(m, it, tx < n->ax + n->aw * 0.5f ? -1 : 1);
                }
                break;
            }
    }
    if (tab_dir) set_tab(m, (m->tab + 3 + tab_dir) % 3);   /* UINav sections: L/R com volta */
    int item = m->nfocus ? m->focus_item[m->focus] : -1;
    if ((dir == 3 || dir == 4) && item >= 0 && item < PK_SET_COUNT) {
        step_item(m, item, dir == 3 ? -1 : 1);   /* UINavHorizontalComponent: esquerda/direita muda o valor */
    } else if (dir && m->nfocus) {
        int nf = -1;
        /* navegacao explicita (WidgetNavigation do WB_Setting): Row_Quality/Row_VolumeMaster ^ DefaultButton (aqui a 1a linha e
         * a Resolucao);
         * DefaultButton ^ Stop */
        if (dir == 1 && (item == PK_SET_RESOLUTION || item == PK_SET_VOL_MASTER)) nf = find_focus_item(m, -1);
        else if (dir == 1 && item == -1) nf = -1;
        else nf = nav_sweep(m, dir);
        if (nf >= 0) m->focus = nf;
    }
    item = m->nfocus ? m->focus_item[m->focus] : -1;
    if (confirm) {
        if (item >= 100) {
            int lang = item - 100;
            if (k_lang_ok[lang]) { m->edit.v[PK_SET_LANGUAGE] = lang; refresh_lang(m); }
            else ST_LOG("[UNIMPLEMENTED] idioma %s: falta a fonte da escrita no Vita", k_cultures[lang]);
        } else if (item == -1) {
            reset_tab(m);
        } else if (item == -2) {   /* Decide = Commit */
            if (pending(m)) { commit(m); r = PK_SETMENU_APPLIED; }
        } else if (item == -3) {
            cancel = 1;
        } else if (item >= 0 && !k_items[item].slider) {
            step_item(m, item, 1);   /* X na linha de opcao: avanca (a lista suspensa nao foi portada) */
        }
    }
    if (cancel) {   /* RequestClose */
        if (pending(m)) {
            if (pk_confirm_open(&m->conf, m->s, m->ios, m->text, &m->host, "SYS_05BTN_SET_060", "ApplySettings") == 0)
                m->conf_open = 1;
            else { m->edit = m->cur; r = PK_SETMENU_CLOSED; }
        } else {
            r = PK_SETMENU_CLOSED;
        }
    }
    apply_hover(m);
    pk_widget_layout(&m->ws, LAYOUT_W, LAYOUT_H);
    return r;
}
