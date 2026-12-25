/* Almas recentes e "?" da alma: ver pk_soulrow.h */
#include "pk_soulrow.h"

#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define SR_LOG pk_logf
#else
#define SR_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define BUTTON_UI "/Game/Bacchus/Art/UI/GameMenu/WB_GameMenu_SoulButton"
#define HELP_UI   "/Game/Bacchus/Art/UI/SeachMode/WB_SoulTrickHelpDialog"
#define PANEL_UI  "/Game/Bacchus/Art/UI/GameMenu/WB_TrickList_RankPanel"

static const char *loc(const PkMainGame *m, const char *key)
{
    const char *t = key[0] && m->text ? pk_text_get(m->text, key) : NULL;
    return t ? t : "";
}

static void show_frame(PkSoulRow *r, PkWidgetSys *ws, int i, int f)
{
    const PkSprite *sp = &r->fb[i].spr[r->fb[i].frame[f]];
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
    for (int v = 0; v < 6; v++)
        for (int k = 0; k < 2; k++) {
            if (sp->v[v][2 + k] < lo[k]) lo[k] = sp->v[v][2 + k];
            if (sp->v[v][2 + k] > hi[k]) hi[k] = sp->v[v][2 + k];
        }
    PkWBrush *b = &r->im[i]->brush;
    if (!b->res || strcmp(b->res, sp->tex)) pk_widget_set_brush_texture(ws, r->im[i], sp->tex, 96.0f, 108.0f);
    b->uv[0] = lo[0];
    b->uv[1] = lo[1];
    b->uv[2] = hi[0];
    b->uv[3] = hi[1];
    b->has_uv = 1;
    r->cur[i] = f;
}

int pk_soulrow_open(PkSoulRow *r, PkWidgetSys *ws, PkMainGame *mg)
{
    memset(r, 0, sizeof(*r));
    r->focus = -1;
    r->popup = pk_widget_find(ws, "SoulPopup");
    if (r->popup) r->popup->vis = 1;
    PkWNode *panel = pk_widget_find(ws, "SoulPanel");
    for (int i = 0; panel && mg && i < mg->soul.nrecent && r->n < PK_SOUL_RECENT; i++) {
        const PkSoulDef *d = &mg->soul.def[mg->soul.recent[i]];
        const char *path = d->menu_icon[0] ? d->menu_icon : d->icon;
        PkFlipbook *fb = &r->fb[r->n];
        if (pk_flipbook_load(ws->s, ws->ios, path, fb) != 0 || fb->nframes <= 0 || fb->nspr <= 0) {
            SR_LOG("[ALMAS] icone nao carregou: %s", path);
            pk_flipbook_free(fb);
            continue;
        }
        PkWNode *n = pk_widget_instantiate(ws, BUTTON_UI);
        if (!n || pk_widget_add_child(ws, panel, n, 0, 0) != 0) { pk_flipbook_free(fb); break; }
        r->btn[r->n] = pk_widget_find_in(n, "NavButton");
        r->im[r->n] = pk_widget_find_in(n, "SoulIcon");
        if (!r->btn[r->n] || !r->im[r->n]) { pk_flipbook_free(fb); break; }
        r->soul[r->n] = mg->soul.recent[i];
        show_frame(r, ws, r->n++, 0);
    }
    return r->n;
}

void pk_soulrow_free(PkSoulRow *r)
{
    for (int i = 0; i < r->n; i++) pk_flipbook_free(&r->fb[i]);
    memset(r, 0, sizeof(*r));
    r->focus = -1;
}

int pk_soulrow_tick(PkSoulRow *r, PkWidgetSys *ws, float dt)
{
    int ch = 0;
    r->t += dt;
    for (int i = 0; i < r->n; i++) {
        int f = (int)(r->t * (r->fb[i].fps > 0.0f ? r->fb[i].fps : 15.0f)) % r->fb[i].nframes;
        if (f == r->cur[i]) continue;
        if (r->fb[i].frame[f] != r->fb[i].frame[r->cur[i]]) { show_frame(r, ws, i, f); ch = 1; }
        r->cur[i] = f;
    }
    return ch;
}

void pk_soulrow_focus(PkSoulRow *r, PkWidgetSys *ws, const PkMainGame *mg, int i)
{
    if (i >= r->n) i = -1;
    r->focus = i;
    for (int k = 0; k < r->n; k++) r->btn[k]->hovered = (uint8_t)(k == i);
    if (r->popup) r->popup->vis = i < 0 ? 1 : 3;
    if (i < 0) return;
    PkWNode *a = pk_widget_find(ws, "SoulPopupNameText"), *b = pk_widget_find(ws, "SoulPopupDescriptionText");
    if (a) pk_widget_set_text(ws, a, loc(mg, mg->soul.def[r->soul[i]].name));
    if (b) pk_widget_set_text(ws, b, loc(mg, mg->soul.def[r->soul[i]].sub));
}

int pk_soulrow_hit(const PkSoulRow *r, float tx, float ty)
{
    for (int i = 0; i < r->n; i++) {
        const PkWNode *n = r->btn[i];
        if (n->aw > 0.0f && tx >= n->ax && tx <= n->ax + n->aw && ty >= n->ay && ty <= n->ay + n->ah) return i;
    }
    return -1;
}

static int put_trick(const PkMainGame *mg, int si, int rk, int *skill, int *rank, int n, int max)
{
    if (mg->skills[si].id < 1 || mg->skills[si].id > 10) return n;
    for (int i = 0; i < n; i++) if (skill[i] == si) { if (rk > rank[i]) rank[i] = rk; return n; }
    if (n >= max) return n;
    skill[n] = si;
    rank[n] = rk;
    return n + 1;
}

int pk_soul_tricks(const PkMainGame *mg, int soul, int *skill, int *rank, int max)
{
    if (!mg || soul < 0 || soul >= mg->soul.ndef || !mg->gs) return 0;
    const PkSoulDef *d = &mg->soul.def[soul];
    int n = 0;
    for (int k = 0; k < d->ndrink; k++)
        for (int q = 0; q < mg->gs->ndrinks; q++) {
            const PkDrinkInfo *dr = &mg->gs->drinks[q];
            if (dr->id != d->drink[k]) continue;
            for (int si = 0; si < mg->nskills; si++) {
                int has = !strcmp(dr->add_special, mg->skills[si].path);
                for (int a = 0; a < dr->n_add_skill; a++) has |= !strcmp(dr->add_skill[a], mg->skills[si].path);
                if (has && !pk_maingame_skill_unlocked(mg, si)) n = put_trick(mg, si, pk_maingame_skill_rank(mg, si), skill, rank, n, max);
            }
        }
    for (int k = 0; k < d->nskill; k++)
        for (int si = 0; si < mg->nskills; si++) {
            if (mg->skills[si].id != d->skill[k]) continue;
            int cur = pk_maingame_skill_rank(mg, si), rk = d->rank_to > cur ? d->rank_to : cur, in = 0;
            if (rk > 3) rk = 3;
            for (int i = 0; i < n; i++) in |= skill[i] == si;
            if (rk > cur && (in || pk_maingame_skill_unlocked(mg, si))) n = put_trick(mg, si, rk, skill, rank, n, max);
        }
    return n;
}

int pk_soulhelp_open(PkWidgetSys *ws, PkMainGame *mg, int soul)
{
    static const char *const k_rk[4] = { "SYS_00TRK_00_01", "SYS_00TRK_00_02", "SYS_00TRK_00_03", "SYS_00TRK_00_04" };
    int skill[4], rank[4], n = pk_soul_tricks(mg, soul, skill, rank, 4);
    if (n <= 0) return -1;
    if (pk_widget_init(ws, mg->s, mg->ios, mg->text, &mg->whost) != 0 || pk_widget_load(ws, HELP_UI) != 0) {
        SR_LOG("[ALMAS] WB_SoulTrickHelpDialog nao carregou");
        pk_widget_free(ws);
        return -1;
    }
    PkWNode *box = pk_widget_find(ws, "RankPanelBox"), *ok = pk_widget_find(ws, "OkButton");
    for (int i = 0; box && i < n; i++) {
        const PkSkillItem *it = &mg->skills[skill[i]];
        const PkSkillMapEntry *e = it->active.present ? &it->active : &it->buff;
        PkWNode *p = pk_widget_instantiate(ws, PANEL_UI);
        if (!p || pk_widget_add_child(ws, box, p, 0, 0) != 0) break;
        p->pad[3] = 8.0f;   /* SetPadding (0x14793f920: 0, 0, 0, 8) */
        int req[4];
        char a[192], b[96];
        pk_maingame_skill_rank_reqs(mg, skill[i], req);
        snprintf(a, sizeof(a), "%s %s", loc(mg, e->skill_name[0] ? e->skill_name : it->item_name), loc(mg, k_rk[rank[i]]));
        pk_text_fmt1(b, sizeof(b), loc(mg, "SYS_05BTN_MNU_051"), req[rank[i]]);   /* RequiredAlcoholFormat (CDO) */
        pk_widget_set_text(ws, pk_widget_find_in(p, "NameText"), a);
        pk_widget_set_text(ws, pk_widget_find_in(p, "DescriptionText"), loc(mg, e->desc[rank[i]]));
        pk_widget_set_text(ws, pk_widget_find_in(p, "RequiredAlcoholText"), b);
        PkWNode *nb = pk_widget_find_in(p, "NewBadge");
        if (nb) nb->vis = 1;
        SR_LOG("[ALMAS] '?' truque %d nivel %d", it->id, rank[i] + 1);
    }
    if (ok) ok->hovered = 1;
    return 0;
}
