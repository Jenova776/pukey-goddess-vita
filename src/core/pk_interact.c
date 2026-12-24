#include "pk_interact.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_bpclass.h"
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define IT_LOG pk_logf
#else
#define IT_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define POINT_DIR "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Gameplay/MainGame/InteractPoint/DA_InteractPoint_"
#define SOUL_SCRIPT "/Game/Bacchus/EventScript/Search/CS_Search_InteractSoul"   /* BP_InteractObjectReward 1802 */
#define RABBIT_SCRIPT "/Game/Bacchus/EventScript/Search/CS_Search_Rabbit"   /* CDO do BP_InteractObject_Rabbit */
#define BUTTON_UI "/Game/Bacchus/Art/UI/SeachMode/WB_InteractInputButton"
/* BCS_DeveloperSettings_ButtonGuide ctor 0x144e4acd0: Glyphs[3].PlayStation = U+21E3 (KeyGlyph.Action = 3) */
#define GLYPH_INTERACT "\xE2\x87\xA3"
/* ShowInputGuide.Action: padrao 4 (ctor 0x144d87725), Glyphs[4].PlayStation = U+21F1 (0x144e4b498), analogico esquerdo; o unico
 * script que usa o comando (CS_EVENT_000_00, "Mover") nao muda o padrao */
#define GLYPH_MOVE     "\xE2\x87\xB1"
#define GLYPH_FONT     "/Game/Bacchus/Gameplay/Font/promptfont_Font"

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int load_point(PkInteract *it, PkSchema *s, PkIoStore *ios, uint32_t toc)
{
    uint8_t *b = NULL;
    size_t n = 0;
    if (pk_ios_read_all(ios, toc, &b, &n) != 0) return -1;
    PkZenPackage z;
    int rc = -2;
    if (pk_zen_parse(&z, b, n) == 0) {
        for (uint32_t e = 0; e < z.export_count && rc != 0; e++) {
            const PkZenExport *x = &z.exports[e];
            const char *cls = PK_ZEN_IMPORT_TYPE(x->class_index) == 1 ? pk_schema_script_name(s, x->class_index) : NULL;
            if (!cls || strcmp(cls, "BCS_InteractPointDataAsset")) continue;
            PkPropVal v[32];
            const PkPropVal *q;
            int cnt = 0;
            const char *err = NULL;
            const uint8_t *p = b + z.header_size + x->serial_offset;
            if (!pk_uprops_read(s, pk_schema_find(s, cls, 0), p, p + x->serial_size, v, 32, &cnt, &err)) continue;
            PkInteractPoint *pt = &it->pt[it->npt];
            memset(pt, 0, sizeof(*pt));
            pt->actor = -1;
            pt->enabled = (q = pk_uprops_find(v, cnt, "bIsEnabled")) ? pk_prop_bool(q) : 1;
            pt->spot = (q = pk_uprops_find(v, cnt, "SpotID")) && !q->zero ? q->data[0] : 0;
            pt->appear = (q = pk_uprops_find(v, cnt, "AppearOn")) ? (q->zero ? 0 : q->data[0]) : 2;
            q = pk_uprops_find(v, cnt, "Script");
            if (q && !q->zero && q->size >= 16) {
                /* SoftObjectPath: FName do pacote (indice, numero) */
                uint32_t ni = rd32(q->data), num = rd32(q->data + 4);
                if (ni < z.name_count) {
                    if (num) snprintf(pt->script, sizeof(pt->script), "%.140s_%u", z.names[ni], num - 1);
                    else snprintf(pt->script, sizeof(pt->script), "%.150s", z.names[ni]);
                }
            }
            rc = 0;
        }
        pk_zen_free(&z);
    }
    free(b);
    return rc;
}

static void ui_layout(PkInteract *it)
{
    if (it->ui_ok) pk_widget_layout(&it->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* os nomes tem sufixo do editor (TextBlock_55, Overlay_NN) */
static PkWNode *find_prefix(PkWNode *n, const char *pre)
{
    if (!n) return NULL;
    if (!strncmp(n->name, pre, strlen(pre))) return n;
    for (int i = 0; i < n->nkids; i++) {
        PkWNode *r = find_prefix(n->kids[i], pre);
        if (r) return r;
    }
    return NULL;
}

static void ui_init(PkInteract *it, PkSchema *s, PkIoStore *ios, const PkWHost *whost)
{
    if (pk_widget_init(&it->ws, s, ios, it->text, whost) != 0 || pk_widget_load(&it->ws, BUTTON_UI) != 0) {
        pk_widget_free(&it->ws);
        IT_LOG("[INTERACT] WB_InteractInputButton nao carregou");
        return;
    }
    it->label = find_prefix(it->ws.root, "TextBlock");
    PkWNode *g = pk_widget_find(&it->ws, "KeyGlyph");
    it->box = find_prefix(it->ws.root, "Overlay");   /* CanvasPanel -> Overlay -> DialogueBox + HorizontalBox */
    it->glyph = g;
    if (g) {
        g->font = GLYPH_FONT;
        pk_widget_set_text(&it->ws, g, GLYPH_INTERACT);
    }
    int a = pk_widget_anim_load(&it->ws, "FadeIn", &it->in), b = pk_widget_anim_load(&it->ws, "FadeOut", &it->out);
    if (!it->label || !it->box || !g || a || b)
        IT_LOG("[INTERACT] WB_InteractInputButton incompleto (texto %d caixa %d icone %d anim %d/%d)", it->label != NULL,
               it->box != NULL, g != NULL, a, b);
    it->ui_ok = it->label && it->box;
    if (it->box) it->box->vis = 1;
    ui_layout(it);
}

int pk_interact_init(PkInteract *it, PkSchema *s, PkIoStore *ios, const PkText *text, const PkScene *sc,
                     const PkWHost *whost, const PkInteractHost *host)
{
    memset(it, 0, sizeof(*it));
    it->scene = sc;
    it->text = text;
    it->focus = it->used = -1;
    if (host) it->host = *host;
    for (uint32_t i = 0; i < ios->file_count && it->npt < PK_INTERACT_MAX; i++)
        if (!strncmp(ios->files[i].path + (strncmp(ios->files[i].path, "../../../", 9) ? 0 : 9), POINT_DIR,
                     sizeof(POINT_DIR) - 1) && load_point(it, s, ios, ios->files[i].toc_index) == 0)
            it->npt++;
    int linked = 0, souls = 0, rabbits = 0;
    for (int a = 0; a < sc->nactors; a++) {
        if (!sc->actors[a].interact_id) continue;
        int k = pk_interact_find(it, sc->actors[a].interact_id);
        if (k >= 0) { it->pt[k].actor = a; linked++; }
        else if (it->npt < PK_INTERACT_MAX) {
            PkInteractPoint *p = &it->pt[it->npt++];
            memset(p, 0, sizeof(*p));
            p->spot = sc->actors[a].interact_id;
            p->actor = a;
            p->enabled = 1;
            p->appear = 2;
            p->rabbit = !strcmp(sc->actors[a].cls, "BP_InteractObject_Rabbit");
            p->soul_pt = !p->rabbit;
            snprintf(p->script, sizeof(p->script), "%s", p->rabbit ? RABBIT_SCRIPT : SOUL_SCRIPT);
            if (p->rabbit) rabbits++; else souls++;
        } else IT_LOG("[INTERACT] limite de %d pontos", PK_INTERACT_MAX);
    }
    IT_LOG("[INTERACT] %d pontos (DA), %d ligados a atores, %d pontos de alma, %d de coelho", it->npt - souls - rabbits, linked,
           souls, rabbits);
    if (whost) ui_init(it, s, ios, whost);
    return it->npt ? 0 : -1;
}

void pk_interact_free(PkInteract *it)
{
    if (it->ws.root) pk_widget_free(&it->ws);
    memset(it, 0, sizeof(*it));
    it->focus = it->used = -1;
}

int pk_interact_find(const PkInteract *it, int spot)
{
    for (int i = 0; i < it->npt; i++)
        if (it->pt[i].spot == spot) return i;
    return -1;
}

void pk_interact_deactivate(PkInteract *it)
{
    for (int i = 0; i < it->npt; i++) it->pt[i].active = 0;
}

void pk_interact_activate(PkInteract *it, int win, const int *assign, uint32_t key_spots, int searches,
                          uint32_t paintings)
{
    int n = 0, locked = 0, ns = 0;
    it->searches = searches;
    for (int i = 0; i < it->npt; i++) {
        PkInteractPoint *p = &it->pt[i];
        const PkSceneActor *a = p->actor >= 0 ? &it->scene->actors[p->actor] : NULL;
        p->soul = 0;
        if (p->soul_pt) {
            p->soul = assign && a ? assign[p->spot] : 0;
            p->active = p->soul && searches > 0 && (win || a->interact_lose);
            n += p->active;
            ns += p->active;
            continue;
        }
        /* chaves expostas no balcao (16 prata, 17 ouro, 18 fragmento) */
        if (p->spot >= 16 && p->spot <= 18 && !(key_spots >> p->spot & 1u)) { p->active = 0; continue; }
        if (p->rabbit) { p->active = 0; continue; }
        /* quadros especiais ainda cobertos (HiddenPaintingMaterial, 0x144e1c1b0) */
        int pb = pk_painting_bit(p->spot);
        if (pb >= 0 && !(paintings >> pb & 1u)) { p->active = 0; locked++; continue; }
        p->active = a && p->enabled && p->spot && (p->appear == 2 || p->appear == (win ? 0 : 1)) &&
                    (win || a->interact_lose);
        n += p->active;
    }
    IT_LOG("[INTERACT] ativados por %s: %d pontos (%d almas), %d buscas", win ? "vitoria" : "derrota", n, ns, searches);
    if (locked) IT_LOG("[INTERACT] %d quadro(s) especial(is) ainda coberto(s)", locked);
}

void pk_interact_set_rabbits(PkInteract *it, int win, const PkRabbitDraw *r, int n, uint32_t key_spots)
{
    for (int i = 0; i < n; i++) {
        int k = pk_interact_find(it, r[i].spot);
        if (k < 0 || !it->pt[k].rabbit) continue;
        const PkSceneActor *a = &it->scene->actors[it->pt[k].actor];
        it->pt[k].active = (win || a->interact_lose) && (r[i].spot != 28 || (key_spots >> 18 & 1u));   /* RequiredKeyItemID */
    }
}

/* esfera varrida x caixa orientada (caixa inflada pelo raio): distancia de entrada ou -1 */
static float hit_box(const PkSceneActor *a, const float o[3], const float d[3])
{
    float t0 = 0.0f, t1 = PK_INTERACT_REACH;
    for (int k = 0; k < 3; k++) {
        const float *ax = &a->box_m[k * 4];
        float l = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        if (l < 1e-6f) return -1.0f;
        float h = a->box_ext[k] * l + PK_INTERACT_RADIUS, p = 0.0f, v = 0.0f;
        for (int j = 0; j < 3; j++) {
            p += (o[j] - a->box_m[12 + j]) * ax[j] / l;
            v += d[j] * ax[j] / l;
        }
        if (fabsf(v) < 1e-6f) {
            if (fabsf(p) > h) return -1.0f;
            continue;
        }
        float ta = (-h - p) / v, tb = (h - p) / v;
        if (ta > tb) { float x = ta; ta = tb; tb = x; }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) return -1.0f;
    }
    return t0;
}

/* 0x144dc94a0: so pela frente (yaw do ator + InteractFrontYawOffset) */
static int side_ok(const PkSceneActor *a, const float pos[3])
{
    if (!a->interact_front) return 1;
    float x = pos[0] - a->m[12], y = pos[1] - a->m[13];
    if (x * x + y * y < 1e-8f) return 1;
    float r = a->interact_yaw * 3.14159265358979f / 180.0f, c = cosf(r), s = sinf(r);
    float fx = a->m[0] * c - a->m[1] * s, fy = a->m[0] * s + a->m[1] * c;
    return fx * x + fy * y > 0.0f;
}

int pk_interact_target(const PkInteract *it, const PkCollide *col, const float pos[3], float yaw, float pitch,
                       int player_in_room)
{
    const float r = 3.14159265358979f / 180.0f;
    float o[3] = { pos[0], pos[1], pos[2] + PK_INTERACT_UP };
    float d[3] = { cosf(pitch * r) * cosf(yaw * r), cosf(pitch * r) * sinf(yaw * r), sinf(pitch * r) };
    int best = -1;
    float bt = 1e30f;
    for (int i = 0; i < it->npt; i++) {
        const PkInteractPoint *p = &it->pt[i];
        if (!p->active) continue;
        const PkSceneActor *a = &it->scene->actors[p->actor];
        if (!a->has_box || !a->interact_inside != !player_in_room || !side_ok(a, pos)) continue;
        float t = hit_box(a, o, d);
        if (t < 0.0f || t >= bt) continue;
        float e[3] = { o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t };
        if (t > 0.0f && pk_collide_segment(col, o, e)) continue;   /* Occluded */
        best = i;
        bt = t;
    }
    return best;
}

static void ui_play(PkInteract *it, int anim)
{
    it->anim = anim;
    it->anim_t = 0.0f;
    pk_widget_anim_apply(anim == 1 ? &it->in : &it->out, 0.0f);
    ui_layout(it);
}

static void ui_end(PkInteract *it)
{
    if (!it->ui_ok || !it->visible) return;
    it->visible = 0;
    ui_play(it, 2);
}

static void ui_start(PkInteract *it, const char *key, const char *glyph)
{
    const char *t = it->text && key[0] ? pk_text_get(it->text, key) : NULL;
    if (!it->ui_ok) return;
    pk_widget_set_text(&it->ws, it->label, t ? t : key);
    if (it->glyph) pk_widget_set_text(&it->ws, it->glyph, glyph);
    it->box->vis = 4;
    it->visible = 1;
    ui_play(it, 1);
}

void pk_interact_guide(PkInteract *it, const char *key)
{
    if (key && key[0]) { it->guide = 1; ui_start(it, key, GLYPH_MOVE); }
    else if (it->guide) { it->guide = 0; ui_end(it); }
}

void pk_interact_set_focus(PkInteract *it, int point, int fam_in_room)
{
    if (point == it->focus) return;
    it->focus = point;
    if (point < 0) { ui_end(it); return; }
    const PkSceneActor *a = &it->scene->actors[it->pt[point].actor];
    const char *key = fam_in_room && a->interact_text_fam[0] ? a->interact_text_fam : a->interact_text;
    IT_LOG("[INTERACT] foco no ponto %d (%s)", it->pt[point].spot, key);
    if (it->host.se) it->host.se(it->host.user, "SearchFocus");
    ui_start(it, key, GLYPH_INTERACT);
}

const char *pk_interact_use(PkInteract *it)
{
    if (it->focus < 0) return NULL;
    const PkInteractPoint *p = &it->pt[it->focus];
    IT_LOG("[INTERACT] ponto %d -> %s", p->spot, p->script);
    if (it->host.se) it->host.se(it->host.user, "CheckButton");
    it->used = it->focus;
    it->focus = -1;
    ui_end(it);
    return p->script[0] ? p->script : NULL;
}

void pk_interact_update(PkInteract *it, float dt)
{
    if (!it->anim) return;
    const PkWAnim *a = it->anim == 1 ? &it->in : &it->out;
    it->anim_t += dt;
    int end = it->anim_t >= a->length;
    pk_widget_anim_apply(a, end ? a->length : it->anim_t);
    if (end) {
        if (it->anim == 2 && it->box) it->box->vis = 1;
        it->anim = 0;
    }
    ui_layout(it);
}
