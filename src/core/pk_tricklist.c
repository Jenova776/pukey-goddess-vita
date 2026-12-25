/* Lista de truques ebrios WB_TrickList: ver pk_tricklist.h. */
#include "pk_tricklist.h"
#include "pk_check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define TL_LOG pk_logf
#else
#define TL_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define LIST_UI   "/Game/Bacchus/Art/UI/GameMenu/WB_TrickList"
#define SOUL_UI   "/Game/Bacchus/Art/UI/SeachMode/WB_SoulTrickResult"
#define CARD_UI   "/Game/Bacchus/Art/UI/GameMenu/WB_TrickList_Card"        /* CDO CardClass */
#define PANEL_UI  "/Game/Bacchus/Art/UI/GameMenu/WB_TrickList_RankPanel"   /* CDO RankPanelClass */
#define CARD_BACK "/Game/Bacchus/Art/Prop/Card/T_CARD_I_99_Background"     /* CDO CardBackTexture */
#define SE_RETURN "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/SE/CancelSelected.uasset"   /* CDO ReturnSound */
#define SE_BUS    2       /* PK_AUDIO_BUS_SE */

/* padroes do ctor 0x144e62540 (o CDO nao muda) */
#define MIN_ID        1
#define MAX_ID        10
#define TOP_COUNT     3
#define IMG_SIZE      720.0f
#define FOCUS_SCALE   1.1f
#define GROW_TIME     0.14f
#define GROW_OVER     0.1f
#define SHRINK_TIME   0.09f
#define SHRINK_EXP    2.0f
#define SOUL_FADE     0.2f   /* 0x144e810e0 */

enum { VIS_VISIBLE = 0, VIS_COLLAPSED = 1, VIS_HIDDEN = 2, VIS_HTI = 3 };

static const char *loc(const PkTrickList *m, const char *key)
{
    const char *t = m->text && key[0] ? pk_text_get(m->text, key) : NULL;
    return t ? t : key;
}

/* 0x144e63520: entrada do SkillDataMap (ActiveSkill, senao BuffDebuff) */
static const PkSkillMapEntry *entry_of(const PkSkillItem *it)
{
    return it->active.present ? &it->active : it->buff.present ? &it->buff : NULL;
}

/* 0x144e64eb0: over > 0 = "back out" com o s que da esse excesso (bisseccao em [0,20]); senao 1 - (1-t)^exp */
static float ease(float t, float exp, float over)
{
    if (over <= 0.0f) return 1.0f - powf(1.0f - t, exp > 1.0f ? exp : 1.0f);
    float lo = 0.0f, hi = 20.0f;
    for (int i = 0; i < 32; i++) {
        float s = (lo + hi) * 0.5f;
        if (over <= s * s * s * 4.0f / ((s + 1.0f) * 27.0f * (s + 1.0f))) hi = s;
        else lo = s;
    }
    float s = (lo + hi) * 0.5f, u = t - 1.0f;
    return ((s + 1.0f) * u + s) * u * u + 1.0f;
}

/* 0x144e656f0 */
static void card_scale(PkTrickCard *c, int focused, float dt)
{
    float to = focused ? FOCUS_SCALE : 1.0f;
    if (to != c->to) { c->from = c->cur; c->to = to; c->t = 0.0f; }
    if (c->cur == c->to) return;
    int grow = c->to > c->from;
    float dur = grow ? GROW_TIME : SHRINK_TIME;
    c->t += dt;
    if (c->t >= dur) c->cur = c->to;
    else c->cur = c->from + (c->to - c->from) * ease(c->t / dur, SHRINK_EXP, grow ? GROW_OVER : 0.0f);
    c->root->rt_s[0] = c->root->rt_s[1] = c->cur;
}

static void set_focus(PkTrickList *m, int f)
{
    m->focus = f;
    if (f < m->ncards) m->last_card = f;
    for (int i = 0; i < m->ncards; i++)
        if (m->card[i].nav) m->card[i].nav->hovered = (uint8_t)(i == f);
    if (m->back) m->back->hovered = (uint8_t)(f == m->ncards);
    if (m->ok) m->ok->hovered = (uint8_t)(f == m->ncards);
}

static void put(PkTrickList *m, PkWNode *panel, const char *name, const char *txt)
{
    PkWNode *n = panel ? pk_widget_find_in(panel, name) : NULL;
    if (!n) return;
    pk_widget_set_text(&m->ws, n, txt);
    n->vis = txt[0] ? VIS_VISIBLE : VIS_COLLAPSED;   /* 0x144e65440 */
}

/* 0x144e81610 */
static void soul_buttons(PkTrickList *m)
{
    if (!m->soul) return;
    if (m->ok) m->ok->vis = m->dialog ? VIS_COLLAPSED : VIS_VISIBLE;
    if (m->back) m->back->vis = m->dialog ? VIS_VISIBLE : VIS_COLLAPSED;
}

static void close_dialog(PkTrickList *m)
{
    m->dialog = 0;
    soul_buttons(m);
    if (m->popup) m->popup->vis = VIS_COLLAPSED;
    if (m->image) m->image->vis = VIS_COLLAPSED;
    if (m->dim) m->dim->vis = VIS_COLLAPSED;
}

static void set_image(PkTrickList *m, const PkSkillItem *it)
{
    if (!m->image) return;
    float w = 0.0f, h = 0.0f;
    m->image->vis = VIS_COLLAPSED;
    if (!it->desc_image[0]) return;
    if (pk_chobi_tex_size(m->ws.ios, it->desc_image, &w, &h) != 0 || w <= 0.0f || h <= 0.0f) {
        TL_LOG("[TRUQUES] imagem %s nao carregou", it->desc_image);
        return;
    }
    float box = IMG_SIZE * (it->desc_scale > 0.0f ? it->desc_scale : 0.0f);
    float k = box / w < box / h ? box / w : box / h;
    pk_widget_set_brush_texture(&m->ws, m->image, it->desc_image, w * k, h * k);
    m->image->vis = VIS_HTI;
}

/* 0x144e645a0 */
static void open_dialog(PkTrickList *m, int ci)
{
    static const char *const k_rk[4] = { "SYS_00TRK_00_01", "SYS_00TRK_00_02", "SYS_00TRK_00_03", "SYS_00TRK_00_04" };
    int si = m->card[ci].skill;
    const PkSkillItem *it = &m->mg->skills[si];
    const PkSkillMapEntry *e = entry_of(it);
    int rank = pk_maingame_skill_rank(m->mg, si), req[4];
    pk_maingame_skill_rank_reqs(m->mg, si, req);
    for (int r = 0; r < 4; r++) {
        PkWNode *p = m->panel[r];
        if (!p) continue;
        int isnew = 0;
        if (e && r <= rank) {
            char a[192], b[96];
            snprintf(a, sizeof(a), "%s %s", loc(m, e->skill_name[0] ? e->skill_name : it->item_name), loc(m, k_rk[r]));
            pk_text_fmt1(b, sizeof(b), loc(m, "SYS_05BTN_MNU_051"), req[r]);   /* RequiredAlcoholFormat (CDO) */
            put(m, p, "NameText", a);
            put(m, p, "DescriptionText", loc(m, e->desc[r]));
            put(m, p, "RequiredAlcoholText", b);
            isnew = pk_maingame_skill_rank_new(m->mg, si, r);
        } else {
            put(m, p, "NameText", loc(m, "SYS_05BTN_MNU_050"));
            put(m, p, "DescriptionText", "");
            put(m, p, "RequiredAlcoholText", "");
        }
        PkWNode *n = pk_widget_find_in(p, "NewBadge");
        if (n) n->vis = isnew ? VIS_VISIBLE : VIS_HIDDEN;
    }
    set_image(m, it);
    if (m->popup) m->popup->vis = VIS_VISIBLE;
    if (m->dim) m->dim->vis = VIS_VISIBLE;
    pk_maingame_skill_mark_seen(m->mg, si);
    if (m->card[ci].badge) m->card[ci].badge->vis = pk_maingame_skill_new(m->mg, si) ? VIS_VISIBLE : VIS_HIDDEN;
    m->dialog = 1;
    soul_buttons(m);
    m->dialog_card = ci;
    set_focus(m, m->ncards);
    TL_LOG("[TRUQUES] carta %d: nivel %d/4, imagem %s", it->id, rank + 1, it->desc_image[0] ? it->desc_image : "-");
}

static int open_ui(PkTrickList *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                   const PkChobiAudio *audio, PkMainGame *mg, int soul)
{
    memset(m, 0, sizeof(*m));
    m->mg = mg;
    m->soul = soul;
    m->text = text;
    m->audio = *audio;
    pk_widget_init(&m->ws, s, ios, text, host);
    if (pk_widget_load(&m->ws, soul ? SOUL_UI : LIST_UI) != 0) { pk_widget_free(&m->ws); return -1; }
    PkWNode *top = pk_widget_find(&m->ws, "TopRow"), *bottom = pk_widget_find(&m->ws, "BottomRow");
    m->popup = pk_widget_find(&m->ws, "RankPopupOnRight");
    m->dim = pk_widget_find(&m->ws, "RankDialogDim");
    m->image = pk_widget_find(&m->ws, "TrickImageOnRight");
    m->back = pk_widget_find(&m->ws, "BackButton");
    if (soul) {
        m->ok = pk_widget_find(&m->ws, "OkButton");
        if (m->ws.root) m->ws.root->opacity = 0.0f;
    }
    PkWNode *n = pk_widget_find(&m->ws, "BackGuideGlyph");
    pk_glyph_set(&m->ws, n, PK_GLYPH_BACK);
    int known = 0;
    for (int i = 0; i < mg->nskills && m->ncards < PK_TRICKLIST_MAX; i++) {   /* skills[] ja esta por ID */
        const PkSkillItem *it = &mg->skills[i];
        if (!it->can_select || it->id < MIN_ID || it->id > MAX_ID) continue;
        PkTrickCard *c = &m->card[m->ncards];
        c->root = pk_widget_instantiate(&m->ws, CARD_UI);
        if (!c->root) { TL_LOG("[TRUQUES] WB_TrickList_Card nao carregou"); break; }
        c->nav = pk_widget_find_in(c->root, "NavButton");
        c->img = pk_widget_find_in(c->root, "CardImage");
        c->badge = pk_widget_find_in(c->root, "NewBadge");
        c->skill = i;
        c->from = c->to = c->cur = 1.0f;
        const char *tex = CARD_BACK;
        if (pk_maingame_skill_unlocked(mg, i)) {
            const PkSkillMapEntry *e = entry_of(it);
            tex = it->icon;
            for (int r = pk_maingame_skill_rank(mg, i); e && r >= 0; r--)
                if (e->icons[r][0]) { tex = e->icons[r]; break; }
            known++;
        }
        pk_widget_set_brush_texture(&m->ws, c->img, tex, 0.0f, 0.0f);
        if (c->badge) c->badge->vis = pk_maingame_skill_new(mg, i) ? VIS_VISIBLE : VIS_HIDDEN;
        pk_widget_add_child(&m->ws, m->ncards < TOP_COUNT ? top : bottom, c->root, 0, 0);
        m->ncards++;
    }
    for (int r = 0; r < 4; r++) {
        m->panel[r] = pk_widget_instantiate(&m->ws, PANEL_UI);
        if (m->panel[r]) pk_widget_add_child(&m->ws, m->popup, m->panel[r], 0, 0);
        else TL_LOG("[TRUQUES] WB_TrickList_RankPanel nao carregou");
    }
    close_dialog(m);
    /* foco inicial 0x144e63a60 */
    int f = m->ncards ? 0 : m->ncards;
    for (int i = 0; i < m->ncards; i++)
        if (pk_maingame_skill_new(mg, m->card[i].skill)) { f = i; break; }
    set_focus(m, f);
    m->prev_focus = -1;
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    TL_LOG("[TRUQUES] %s: %d cartas, %d descobertas, foco %d", soul ? "WB_SoulTrickResult" : "WB_TrickList", m->ncards, known, f);
    return 0;
}

int pk_tricklist_open(PkTrickList *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                      const PkChobiAudio *audio, PkMainGame *mg)
{
    return open_ui(m, s, ios, text, host, audio, mg, 0);
}

int pk_tricklist_open_soul(PkTrickList *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                           const PkChobiAudio *audio, PkMainGame *mg, int skill_id)
{
    if (open_ui(m, s, ios, text, host, audio, mg, 1) != 0) return -1;
    for (int i = 0; i < m->ncards; i++)
        if (mg->skills[m->card[i].skill].id == skill_id) { set_focus(m, i); break; }
    return 0;
}

void pk_tricklist_close(PkTrickList *m)
{
    pk_widget_free(&m->ws);
}

static int do_return(PkTrickList *m)
{
    if (m->soul && !m->dialog) return PK_TRICKLIST_NONE;
    if (m->audio.play) m->audio.play(m->audio.user, SE_RETURN, 1.0f, 0, SE_BUS);
    if (!m->dialog) return PK_TRICKLIST_CLOSED;
    close_dialog(m);
    set_focus(m, m->dialog_card);
    return PK_TRICKLIST_NONE;
}

static float center_x(const PkTrickCard *c) { return c->root->ax + c->root->aw * 0.5f; }

/* carta de [a,b) com o centro mais proximo do da carta 'from' (0x144e632d0) */
static int nearest(const PkTrickList *m, int from, int a, int b)
{
    int best = -1;
    float bd = 0.0f;
    for (int i = a; i < b; i++) {
        float d = fabsf(center_x(&m->card[i]) - center_x(&m->card[from]));
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return best;
}

/* carta de baixo que se sobrepoe na horizontal (0x144e630a0) */
static int overlap(const PkWNode *a, const PkWNode *b) { return a->ax < b->ax + b->aw && b->ax < a->ax + a->aw; }

static void navigate(PkTrickList *m, int dir)
{
    int ntop = m->ncards < TOP_COUNT ? m->ncards : TOP_COUNT, f = m->focus;
    if (f >= m->ncards) {
        if (dir == 1 && m->ncards) set_focus(m, m->last_card);
        return;
    }
    int is_top = f < ntop, a = is_top ? 0 : ntop, b = is_top ? ntop : m->ncards;
    if (dir == 3) set_focus(m, f > a ? f - 1 : b - 1);
    else if (dir == 4) set_focus(m, f < b - 1 ? f + 1 : a);
    else if (dir == 1 && !is_top) set_focus(m, nearest(m, f, 0, ntop));
    else if (dir == 2) {
        int g = is_top ? nearest(m, f, ntop, m->ncards) : -1;
        if (g >= 0 && overlap(m->card[f].root, m->card[g].root)) set_focus(m, g);
        else set_focus(m, m->ncards);
    }
}

int pk_tricklist_input(PkTrickList *m, float dt, int dir, int confirm, int cancel, int tap, float tx, float ty)
{
    int r = PK_TRICKLIST_NONE, soul_ok = 0;
    if (m->soul && m->age < SOUL_FADE) {
        m->age += dt;
        if (m->ws.root) m->ws.root->opacity = m->age >= SOUL_FADE ? 1.0f : m->age / SOUL_FADE;
        dir = confirm = cancel = tap = 0;
    }
    if (tap && m->dialog) {
        cancel = 1;   /* clique em qualquer lugar fecha o dialogo (0x144e640f0) */
    } else if (tap) {
        for (int i = 0; i < m->ncards; i++) {
            const PkWNode *n = m->card[i].nav ? m->card[i].nav : m->card[i].root;
            if (n->aw > 0 && tx >= n->ax && tx < n->ax + n->aw && ty >= n->ay && ty < n->ay + n->ah) {
                set_focus(m, i);
                confirm = 1;
                break;
            }
        }
        if (pk_widget_hit(&m->ws, "BackButton", tx, ty)) cancel = 1;
        if (m->soul && pk_widget_hit(&m->ws, "OkButton", tx, ty)) soul_ok = 1;
    }
    if (dir && !m->dialog) navigate(m, dir);
    if (m->soul && !m->dialog && confirm && m->focus >= m->ncards) soul_ok = 1;
    if (soul_ok) r = PK_TRICKLIST_CLOSED;
    else if (cancel || (confirm && m->focus >= m->ncards)) r = do_return(m);
    else if (confirm && pk_maingame_skill_unlocked(m->mg, m->card[m->focus].skill)) open_dialog(m, m->focus);
    /* 0x144e64220: a escala segue o foco que se manteve de um quadro para o outro */
    for (int i = 0; i < m->ncards; i++) card_scale(&m->card[i], i == m->focus && i == m->prev_focus, dt);
    m->prev_focus = m->focus;
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return r;
}
