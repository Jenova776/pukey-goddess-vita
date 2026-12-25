/* Avisos curtos: regras e enderecos no pk_notice.h */
#include "pk_notice.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "pk_player.h"
#if defined(__vita__)
#include "pk_log.h"
#define NO_LOG(...) pk_logf(__VA_ARGS__)
#else
#define NO_LOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#endif

#define TOAST_UI "/Game/Bacchus/Art/UI/Common/WB_AutoSaveToast"
#define DISPLAY_SECONDS 2.5f
#define FADE 0.2f

int pk_toast_init(PkToast *t, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host)
{
    memset(t, 0, sizeof(*t));
    if (pk_widget_init(&t->ws, s, ios, text, host) != 0 || pk_widget_load(&t->ws, TOAST_UI) != 0 ||
        pk_widget_anim_load(&t->ws, "In", &t->in) != 0 || pk_widget_anim_load(&t->ws, "Out", &t->out) != 0) {
        NO_LOG("[AVISO] WB_AutoSaveToast nao carregou");
        pk_widget_free(&t->ws);
        return -1;
    }
    t->ok = 1;
    return 0;
}

void pk_toast_free(PkToast *t)
{
    if (t->ok) pk_widget_free(&t->ws);
    memset(t, 0, sizeof(*t));
}

void pk_toast_show(PkToast *t)
{
    if (!t->ok) return;
    if (t->st != 1) { t->st = 1; t->t = 0.0f; }
    t->left = DISPLAY_SECONDS;
}

int pk_toast_tick(PkToast *t, float dt)
{
    if (!t->ok || !t->st) return 0;
    const PkWAnim *a = t->st == 1 ? &t->in : &t->out;
    int moving = t->t <= a->length;
    pk_widget_anim_apply(a, t->t < a->length ? t->t : a->length);
    if (moving || !t->ws.ndraws) pk_widget_layout(&t->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    t->t += dt;
    if (t->st == 1) {
        t->left -= dt;
        if (t->left <= 0.0f) { t->st = 2; t->t = 0.0f; }
    } else if (!moving) {
        t->st = 0;
        return 0;
    }
    return 1;
}

static int inside(const PkSceneActor *a, const float pos[3])
{
    const float *m = a->box_m;
    for (int k = 0; k < 3; k++) {
        const float *ax = m + k * 4;
        float l = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        if (l <= 0.0f) return 0;
        float p = ((pos[0] - m[12]) * ax[0] + (pos[1] - m[13]) * ax[1] + (pos[2] - m[14]) * ax[2]) / l;
        if (fabsf(p) > a->box_ext[k] * l + (k == 2 ? PK_PLAYER_HALF_HEIGHT : PK_PLAYER_RADIUS)) return 0;
    }
    return 1;
}

static int facing(const PkSceneActor *a, const PkApproachIn *in)
{
    float dx = a->m[12] - in->eye[0], dy = a->m[13] - in->eye[1], d = sqrtf(dx * dx + dy * dy);
    float f = sqrtf(in->fwd[0] * in->fwd[0] + in->fwd[1] * in->fwd[1]);
    if (d < 0.01f || f < 1e-4f) return 1;
    return (dx * in->fwd[0] + dy * in->fwd[1]) / (d * f) >= 0.5f;   /* cos 60 */
}

int pk_approach_pick(const PkScene *sc, const PkApproachIn *in, const char **key, int *speech)
{
    *key = NULL;
    *speech = 0;
    for (int i = 0; i < sc->nactors; i++) {
        const PkSceneActor *a = &sc->actors[i];
        int door = !strcmp(a->cls, "BP_Event000_DoorMessage");
        if (!door && strcmp(a->cls, "BP_ApproachMessage")) continue;
        if (!a->has_box || !inside(a, in->pos) || !facing(a, in)) continue;
        if (in->fam_away && a->interact_text_fam[0]) *key = a->interact_text_fam;
        else if (door && (in->keys >> PK_APPROACH_KEY_GOLD & 1u)) {   /* KeyVariants: DA_KeyItem_Gold, MinGameLevel 3 e 0 */
            *key = in->level >= 3 ? "BAR_F_NEXTBATTLE_PHASE020_000" : "BAR_F_NEXTBATTLE_PHASE000_100";
            *speech = 1;
        } else if (a->interact_text[0]) *key = a->interact_text;
        if (*key) return i;
    }
    return -1;
}

int pk_approach_text(PkApproachText *s, PkWidgetSys *ws, const PkText *text, const char *key, float dt)
{
    PkWNode *n = pk_widget_find(ws, "WB_ApproachMessage"), *m = n ? pk_widget_find_in(n, "TextBlock_Message") : NULL;
    if (!m) return 0;
    int ch = 0;
    float to = key ? 1.0f : 0.0f;
    if (key && strcmp(key, s->key)) {
        const char *t = text ? pk_text_get(text, key) : NULL;
        snprintf(s->key, sizeof(s->key), "%s", key);
        pk_widget_set_text(ws, m, t ? t : key);
        NO_LOG("[SEARCH] mensagem de aproximacao %s", key);
        ch = 1;
    }
    if (to != s->to) { s->from = s->a; s->to = to; s->t = 0.0f; }
    if (s->a != s->to || ch) {
        s->t += dt;
        s->a = s->t >= FADE ? s->to : s->from + (s->to - s->from) * s->t / FADE;
        ch = 1;
    }
    int vis = s->a > 0.0f || key ? 3 : 1;
    if (n->vis != vis) { n->vis = (uint8_t)vis; ch = 1; }
    if (ch) n->opacity = s->a;
    if (!key && s->a <= 0.0f) s->key[0] = 0;
    return ch;
}
