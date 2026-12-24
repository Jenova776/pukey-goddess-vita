#ifndef PK_CONFIRM_H
#define PK_CONFIRM_H
/* Dialogo de confirmacao Sim/Nao (WB_Setting_Confirm / BCS_SettingConfirmDialog), aberto por
 * BCS_MenuRootWidget::OpenConfirmDialog(classe, mensagem, RequestId, ZOrder 120). Do executavel:
 *   ctor 0x144e76bc0 (vtable 0x14791c180, super BCS_MenuRootWidget),
 *   NativeOnInitialized 0x144e78b60: clique do YesButton -> 0x144e77fe0(true), NoButton -> (false) -> SubmitAnswer,
 *   foco inicial 0x144e77cf0: nenhum com bStartWithoutSelection (CDO = true), senao o YesButton.
 * CDO: bModalWhileOpen, bSimpleButtonHighlight, OpenSound = SE/Opendialog. Construct (BP) toca a animacao FadeIn. */
#include "pk_difficulty.h"   /* PK_DLG_* */
#include "pk_widget.h"

enum { PK_CONFIRM_FOCUS_NONE = -1, PK_CONFIRM_FOCUS_YES = 0, PK_CONFIRM_FOCUS_NO = 1 };

typedef struct {
    PkWidgetSys ws;
    PkWAnim     fade_in;
    int         has_anim;
    float       t;
    int         focus;
    char        request[32];   /* RequestId (FName) devolvido no OnConfirmDialogResult */
} PkConfirmDlg;

/* message_key: chave do DA_LocalizeTextData_UI (ex. SYS_05BTN_TTL_090) */
int  pk_confirm_open(PkConfirmDlg *d, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                     const char *message_key, const char *request_id);
void pk_confirm_close(PkConfirmDlg *d);
/* mesma convencao do pk_difficulty_input; dt em segundos (animacao FadeIn). Retorna PK_DLG_*. */
int  pk_confirm_input(PkConfirmDlg *d, float dt, int dir, int confirm, int cancel, int tap, float tx, float ty);

#endif
