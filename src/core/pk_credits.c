/* Creditos do titulo (WB_Credits): ver pk_credits.h */
#include "pk_credits.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "pk_check.h"   /* pk_glyph_set */

#ifdef __vita__
#include "pk_log.h"
#define CR_LOG pk_logf
#else
#define CR_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define CREDITS_UI "/Game/Bacchus/Art/UI/Title/WB_Credits"
#define ROLL_DATA  "/Game/Bacchus/EventScript/StaffRoll/DA_StaffRoll"
#define ROLL_PAD   40.0f
#define HOLD_SPEED 900.0f
#define DEAD_ZONE  0.2f

static void refresh(PkCredits *c)
{
    PkWNode *b = pk_widget_find(&c->ws, "ScrollBar");
    float k = c->max > 0.0f ? c->pos / c->max : 0.0f;
    pk_overlay_roll_view(c->roll, c->area, c->pos - ROLL_PAD, b ? b->ax + b->aw * 0.5f : 0.0f, b ? b->ay : 0.0f, b ? b->ah : 0.0f, k);
}

int pk_credits_open(PkCredits *c, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host)
{
    memset(c, 0, sizeof(*c));
    pk_widget_init(&c->ws, s, ios, text, host);
    if (pk_widget_load(&c->ws, CREDITS_UI) != 0) { pk_widget_free(&c->ws); return -1; }
    c->roll = pk_overlay_new(s, ios, text, host);
    if (!c->roll || pk_overlay_roll(c->roll, ROLL_DATA, 0.0f) != 0) { pk_credits_close(c); return -1; }
    pk_glyph_set(&c->ws, pk_widget_find(&c->ws, "BackGuideGlyph"), PK_GLYPH_BACK);
    PkWNode *n = pk_widget_find(&c->ws, "BackButton"), *b = pk_widget_find(&c->ws, "ScrollBar");
    if (n) n->hovered = 1;                  /* 0x144e81ab0: foco inicial */
    pk_widget_layout(&c->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    if (b) b->vis = 2;                      /* o Slider do pk_widget e horizontal: a barra vertical sai na lista das linhas */
    pk_widget_layout(&c->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    n = pk_widget_find(&c->ws, "RollArea");
    if (n) { c->area[0] = n->ax; c->area[1] = n->ay; c->area[2] = n->aw; c->area[3] = n->ah; }
    c->max = fmaxf(0.0f, ROLL_PAD * 2.0f + c->roll->roll_h - c->area[3]);
    CR_LOG("[CREDITS] area %.0f %.0f %.0f x %.0f, rolagem 0..%.0f", (double)c->area[0], (double)c->area[1], (double)c->area[2],
           (double)c->area[3], (double)c->max);
    refresh(c);
    return 0;
}

void pk_credits_close(PkCredits *c)
{
    pk_overlay_free(c->roll);
    c->roll = NULL;
    pk_widget_free(&c->ws);
}

int pk_credits_input(PkCredits *c, float dt, float axis, int page, int back, int tap, int hold, float tx, float ty)
{
    if (back || (tap && pk_widget_hit(&c->ws, "BackButton", tx, ty))) return 1;
    if (hold && pk_widget_hit(&c->ws, "ScrollUpButton", tx, ty)) axis = -1.0f;
    if (hold && pk_widget_hit(&c->ws, "ScrollDownButton", tx, ty)) axis = 1.0f;
    if (fabsf(axis) > DEAD_ZONE) c->pos += axis * HOLD_SPEED * dt * c->area[3] / PK_W_LAYOUT_H;
    c->pos += (float)page * c->area[3];
    c->pos = fmaxf(0.0f, fminf(c->pos, c->max));
    refresh(c);
    return 0;
}
