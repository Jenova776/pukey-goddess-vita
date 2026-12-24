/* "Ver status" / "Ver mao" e glifos de botao: ver pk_check.h */
#include "pk_check.h"

#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define CK_LOG pk_logf
#else
#define CK_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define CK_DIR "/Game/Bacchus/Art/UI/MainGame/StatusCheck/WB_MainGame_"

void pk_glyph_set(PkWidgetSys *ws, PkWNode *n, const char *glyph)
{
    if (!n) return;
    n->vis = 3;   /* HitTestInvisible */
    n->font = "/Game/Bacchus/Gameplay/Font/promptfont_Font";
    pk_widget_set_text(ws, n, glyph);
}

int pk_check_open(PkCheck *c, int mode, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host)
{
    pk_check_close(c);
    const char *pkg = mode == PK_CHECK_HAND ? CK_DIR "HandCheck" : CK_DIR "StatusCheck";
    if (pk_widget_init(&c->ws, s, ios, text, host) != 0 || pk_widget_load(&c->ws, pkg) != 0) {
        CK_LOG("[CHECK] %s nao carregou", pkg);
        pk_widget_free(&c->ws);
        memset(c, 0, sizeof(*c));
        return -1;
    }
    pk_glyph_set(&c->ws, pk_widget_find(&c->ws, "BackGuideGlyph"), PK_GLYPH_BACK);
    pk_widget_layout(&c->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    c->mode = mode;
    c->t = 0.0f;
    CK_LOG("[CHECK] %s aberto", mode == PK_CHECK_HAND ? "Ver mao" : "Ver status");
    return 0;
}

int pk_check_input(PkCheck *c, float dt, int back, int ok, int tap, float tx, float ty)
{
    if (!c->mode) return 0;
    c->t += dt;
    if (c->t < 0.2f) return 0;
    return back || (ok && c->mode == PK_CHECK_STATUS) || (tap && pk_widget_hit(&c->ws, "BackButton", tx, ty));
}

void pk_check_close(PkCheck *c)
{
    if (c->mode) pk_widget_free(&c->ws);
    memset(c, 0, sizeof(*c));
}
