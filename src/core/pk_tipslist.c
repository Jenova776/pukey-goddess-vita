/* Lista de recados WB_TipsList: ver pk_tipslist.h. */
#include "pk_tipslist.h"
#include "pk_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_rabbit.h"
#include "pk_uprops.h"

#ifdef __vita__
#include "pk_log.h"
#define TP_LOG(...) pk_logf(__VA_ARGS__)
#else
#define TP_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define LIST_UI  "/Game/Bacchus/Art/UI/Tips/WB_TipsList"
#define ENTRY_UI "/Game/Bacchus/Art/UI/Tips/WB_TipsList_Entry"
#define TIPS_DA  "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Gameplay/MainGame/Tips/DA_Tips.uasset"
#define UNKNOWN_TEXT "\xEF\xBC\x9F\xEF\xBC\x9F\xEF\xBC\x9F\xEF\xBC\x9F\xEF\xBC\x9F"   /* 5x U+FF1F, ctor 0x144e930a0 */

static const float k_white[4]  = { 1.0f, 1.0f, 1.0f, 1.0f };
static const float k_locked[4] = { 0.21586f, 0.21586f, 0.21586f, 1.0f };   /* 0x144e93230 */

/* DA_Tips.Entries: ID, na ordem do asset (a TextKey sai de pk_tip_key) */
static int load_entries(PkTipsList *t, PkSchema *s, PkIoStore *ios)
{
    uint8_t *b = NULL;
    size_t n = 0;
    int toc = pk_ios_find(ios, "../../../" TIPS_DA);
    if (toc < 0) toc = pk_ios_find(ios, TIPS_DA);
    if (toc < 0 || pk_ios_read_all(ios, (uint32_t)toc, &b, &n) != 0) return -1;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); return -2; }
    for (uint32_t e = 0; e < z.export_count; e++) {
        const PkZenExport *x = &z.exports[e];
        const char *cls = PK_ZEN_IMPORT_TYPE(x->class_index) == 1 ? pk_schema_script_name(s, x->class_index) : NULL;
        if (!cls || strcmp(cls, "BCS_TipsDataAsset")) continue;
        PkPropVal v[8];
        const char *err = NULL;
        int cnt = 0;
        const uint8_t *p = b + z.header_size + x->serial_offset, *el[PK_TL_MAX];
        if (!pk_uprops_read(s, pk_schema_find(s, cls, 0), p, p + x->serial_size, v, 8, &cnt, &err)) continue;
        const PkPropVal *a = pk_uprops_find(v, cnt, "Entries");
        int ne = a ? pk_prop_array(s, a, el, PK_TL_MAX) : 0;
        if (ne > PK_TL_MAX) { TP_LOG("[DICAS] DA_Tips com %d entradas (limite %d)", ne, PK_TL_MAX); ne = PK_TL_MAX; }
        for (int i = 0; i < ne; i++) {
            PkPropVal iv[12];
            char nb[64];
            int in = 0;
            if (!pk_uprops_read(s, a->p->kids[0].stype, el[i], a->data + a->size, iv, 12, &in, &err)) break;
            const PkPropVal *id = pk_uprops_find(iv, in, "ID"), *ov = pk_uprops_find(iv, in, "bOverrideListText");
            int tip = id ? pk_tip_find(pk_prop_name(id, &z, nb, sizeof(nb))) : -1;
            if (tip < 0) { TP_LOG("[DICAS] entrada %d do DA_Tips desconhecida", i); continue; }
            if (ov && pk_prop_bool(ov)) TP_LOG("[UNIMPLEMENTED] WB_TipsList: ListText da entrada %d", i);
            t->tip[t->n++] = tip;
        }
    }
    pk_zen_free(&z);
    free(b);
    return t->n > 0 ? 0 : -3;
}

static const char *loc(const PkTipsList *t, const char *key)
{
    const char *x = t->ws.text ? pk_text_get(t->ws.text, key) : NULL;
    if (!x) TP_LOG("[DICAS] texto %s nao encontrado", key);
    return x ? x : key;
}

static int tip_at(const PkTipsList *t, int i) { return t->tip[t->page * PK_TL_PAGE + i]; }

static void refresh(PkTipsList *t)
{
    for (int i = 0; i < t->on_page; i++) {
        uint32_t bit = 1u << tip_at(t, i);
        int got = (t->have & bit) != 0;
        memcpy(t->ent[i]->color, got ? k_white : k_locked, sizeof(k_white));
        t->ent[i]->hovered = (uint8_t)(i == t->focus);
        t->badge[i]->vis = got && !(t->seen & bit) ? 3 : 1;
    }
    t->back->hovered = (uint8_t)(t->focus == t->on_page);
    pk_widget_layout(&t->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static void show_page(PkTipsList *t, int page)
{
    static const char *const nav[3] = { "PageText", "PreviousPageButton", "NextPageButton" };
    char b[48];
    t->page = page;
    t->on_page = t->n - page * PK_TL_PAGE;
    if (t->on_page > PK_TL_PAGE) t->on_page = PK_TL_PAGE;
    for (int i = 0; i < PK_TL_PAGE; i++) {
        if (!t->ent[i]) continue;
        t->ent[i]->vis = i < t->on_page ? 0 : 1;
        if (i >= t->on_page) continue;
        if (t->have >> tip_at(t, i) & 1u) {
            char key[32];
            pk_tip_key(tip_at(t, i), key, sizeof(key));
            snprintf(b, sizeof(b), "%s_TITLE", key);
            pk_widget_set_text(&t->ws, t->txt[i], loc(t, b));
        } else {
            pk_widget_set_text(&t->ws, t->txt[i], UNKNOWN_TEXT);
        }
    }
    for (int k = 0; k < 3; k++) {
        PkWNode *n = pk_widget_find(&t->ws, nav[k]);
        if (!n) continue;
        n->vis = t->pages < 2 ? 1 : k ? 0 : 3;
        if (k) n->disabled = (uint8_t)(k == 1 ? page <= 0 : page + 1 >= t->pages);
        else {
            snprintf(b, sizeof(b), "%d / %d", page + 1, t->pages);
            pk_widget_set_text(&t->ws, n, b);
        }
    }
    t->focus = 0;
    refresh(t);
}

int pk_tipslist_open(PkTipsList *t, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host, uint32_t have,
                     uint32_t seen)
{
    memset(t, 0, sizeof(*t));
    t->have = have;
    t->seen = seen;
    int rc = load_entries(t, s, ios);
    if (rc != 0) { TP_LOG("[DICAS] DA_Tips nao carregou (%d)", rc); return rc; }
    PkWNode *grid = NULL;
    if (pk_widget_init(&t->ws, s, ios, text, host) == 0 && pk_widget_load(&t->ws, LIST_UI) == 0) {
        grid = pk_widget_find(&t->ws, "EntryGrid");
        t->back = pk_widget_find(&t->ws, "BackButton");
    }
    if (!grid || !t->back) { TP_LOG("[DICAS] WB_TipsList nao carregou"); pk_widget_free(&t->ws); return -4; }
    for (int i = 0; i < t->n && i < PK_TL_PAGE; i++) {
        PkWNode *e = pk_widget_instantiate(&t->ws, ENTRY_UI);
        if (e) { t->txt[i] = pk_widget_find_in(e, "EntryText"); t->badge[i] = pk_widget_find_in(e, "NewBadge"); }
        if (!e || !t->txt[i] || !t->badge[i]) { TP_LOG("[DICAS] WB_TipsList_Entry nao carregou"); pk_widget_free(&t->ws); return -5; }
        pk_widget_add_child(&t->ws, grid, e, i / PK_TL_COLS, i % PK_TL_COLS);
        e->pad[0] = e->pad[2] = 24.0f;   /* EntryGrid.SlotPadding */
        e->pad[1] = e->pad[3] = 8.0f;
        t->txt[i]->has_hover_col = 1;    /* OnNavigatedTo: branco */
        memcpy(t->txt[i]->hover_col, k_white, sizeof(k_white));
        t->ent[i] = e;
    }
    pk_glyph_set(&t->ws, pk_widget_find(&t->ws, "BackGuideGlyph"), PK_GLYPH_BACK);
    t->pages = (t->n + PK_TL_PAGE - 1) / PK_TL_PAGE;
    show_page(t, 0);
    TP_LOG("[DICAS] WB_TipsList: %d recados, obtidos 0x%x, vistos 0x%x, %d pagina(s)", t->n, (unsigned)have, (unsigned)seen, t->pages);
    return 0;
}

void pk_tipslist_close(PkTipsList *t)
{
    pk_widget_free(&t->ws);
    memset(t, 0, sizeof(*t));
}

static int in_node(const PkWNode *n, float x, float y)
{
    return n && n->vis != 1 && n->aw > 0 && x >= n->ax && x < n->ax + n->aw && y >= n->ay && y < n->ay + n->ah;
}

int pk_tipslist_input(PkTipsList *t, int dir, int confirm, int cancel, int tap, float tx, float ty, int *entry)
{
    if (t->age++ == 0) return PK_TL_NONE;   /* o 1o quadro ainda tem o botao que abriu a lista */
    int f = t->focus, on = t->on_page, col = f % PK_TL_COLS;
    if (cancel) return PK_TL_CLOSE;
    if (tap) {
        confirm = 0;
        for (int i = 0; i < on; i++)
            if (in_node(t->ent[i], tx, ty)) { f = i; confirm = 1; }
        if (in_node(t->back, tx, ty)) return PK_TL_CLOSE;
        if (t->pages > 1)
            for (int k = 0; k < 2; k++) {
                int to = t->page + (k ? 1 : -1);
                if (to < 0 || to >= t->pages) continue;
                if (in_node(pk_widget_find(&t->ws, k ? "NextPageButton" : "PreviousPageButton"), tx, ty)) {
                    show_page(t, to);
                    return PK_TL_MOVED;
                }
            }
    } else if (f == on) {
        if (dir == 1) {
            int full = on / PK_TL_COLS * PK_TL_COLS;
            f = full ? full - 1 : on - 1;
        }
    } else if (dir == 1) {
        if (f >= PK_TL_COLS) f -= PK_TL_COLS;
    } else if (dir == 2) {
        f = f + PK_TL_COLS < on ? f + PK_TL_COLS : on;
    } else if (dir == 3) {
        if (col > 0) f--;
        else if (t->page > 0) { show_page(t, t->page - 1); return PK_TL_MOVED; }
    } else if (dir == 4) {
        if (col < PK_TL_COLS - 1 && f + 1 < on) f++;
        else if (t->page + 1 < t->pages) { show_page(t, t->page + 1); return PK_TL_MOVED; }
        else if (col < PK_TL_COLS - 1) f = on;
    }
    int moved = f != t->focus;
    t->focus = f;
    if (confirm) {
        if (f == on) return PK_TL_CLOSE;
        if (t->have >> tip_at(t, f) & 1u) {
            *entry = tip_at(t, f);
            t->seen |= 1u << *entry;
            refresh(t);
            return PK_TL_OPEN;
        }
    }
    if (moved) refresh(t);
    return moved ? PK_TL_MOVED : PK_TL_NONE;
}
