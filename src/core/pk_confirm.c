/* Dialogo de confirmacao Sim/Nao: ver pk_confirm.h. */
#include "pk_confirm.h"

#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define CF_LOG pk_logf
#else
#define CF_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define CONFIRM_UI "/Game/Bacchus/Art/UI/Setting/WB_Setting_Confirm"
#define LAYOUT_W 1920.0f
#define LAYOUT_H 1080.0f

static const char *k_names[2] = { "YesButton", "NoButton" };

static void set_focus(PkConfirmDlg *d, int f)
{
    d->focus = f;
    for (int i = 0; i < 2; i++) {
        PkWNode *n = pk_widget_find(&d->ws, k_names[i]);
        if (n) n->hovered = (uint8_t)(i == f);
    }
}

int pk_confirm_open(PkConfirmDlg *d, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                    const char *message_key, const char *request_id)
{
    memset(d, 0, sizeof(*d));
    snprintf(d->request, sizeof(d->request), "%s", request_id ? request_id : "");
    pk_widget_init(&d->ws, s, ios, text, host);
    if (pk_widget_load(&d->ws, CONFIRM_UI) != 0) return -1;
    /* SetMessage (exec 0x144d28fa0): MessageText = mensagem do chamador */
    const char *msg = text && message_key ? pk_text_get(text, message_key) : NULL;
    PkWNode *m = pk_widget_find(&d->ws, "MessageText");
    if (m && msg) pk_widget_set_text(&d->ws, m, msg);
    else CF_LOG("[CONFIRM] mensagem '%s' nao encontrada", message_key ? message_key : "?");
    d->has_anim = pk_widget_anim_load(&d->ws, "FadeIn", &d->fade_in) == 0;
    if (d->has_anim) pk_widget_anim_apply(&d->fade_in, 0.0f);
    else CF_LOG("[UNIMPLEMENTED] dialogo de confirmacao sem a animacao FadeIn");
    set_focus(d, PK_CONFIRM_FOCUS_NONE);   /* bStartWithoutSelection */
    pk_widget_layout(&d->ws, LAYOUT_W, LAYOUT_H);
    return 0;
}

void pk_confirm_close(PkConfirmDlg *d)
{
    pk_widget_free(&d->ws);
}

int pk_confirm_input(PkConfirmDlg *d, float dt, int dir, int confirm, int cancel, int tap, float tx, float ty)
{
    int r = PK_DLG_NONE;
    if (d->has_anim && d->t < d->fade_in.length) {
        d->t += dt;
        pk_widget_anim_apply(&d->fade_in, d->t < d->fade_in.length ? d->t : d->fade_in.length);
    }
    if (tap) {
        confirm = 0;   /* toque fora dos botoes nao confirma o que tem foco */
        for (int i = 0; i < 2; i++)
            if (pk_widget_hit(&d->ws, k_names[i], tx, ty)) {
                set_focus(d, i);
                confirm = 1;
                break;
            }
    }
    /* VerticalBox: Sim em cima, Nao embaixo; sem selecao, a 1a direcao seleciona o Sim */
    if (dir == 1 || dir == 2) {
        if (d->focus == PK_CONFIRM_FOCUS_NONE) set_focus(d, PK_CONFIRM_FOCUS_YES);
        else set_focus(d, dir == 1 ? PK_CONFIRM_FOCUS_YES : PK_CONFIRM_FOCUS_NO);
    }
    if (cancel) r = PK_DLG_CANCEL;
    else if (confirm && d->focus != PK_CONFIRM_FOCUS_NONE)
        r = d->focus == PK_CONFIRM_FOCUS_YES ? PK_DLG_CONFIRM : PK_DLG_CANCEL;
    pk_widget_layout(&d->ws, LAYOUT_W, LAYOUT_H);
    return r;
}
