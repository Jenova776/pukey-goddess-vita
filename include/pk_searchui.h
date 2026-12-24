#ifndef PK_SEARCHUI_H
#define PK_SEARCHUI_H

/* Telas da exploracao abertas pelo ChobiScript (sem GL; o host desenha as camadas, de baixo para cima):
 *  - dialogo: WB_CommonDialogue_ForSearch (Text_Heading = nome, Text_Sub = descricao curta);
 *  - ShowScreenImage (ctor 0x144d8a4d0/0x144d8a530): textura centrada em Position (% da tela), altura = Height % da
 *    tela, girada em Angle, alfa 0->1 em FadeSeconds; HideScreenImage 0x144d7f910;
 *  - WhiteOut (0x144d8eed0) / HideWhiteOut (0x144d7fb30): cor por cima de tudo;
 *  - ShowItemGet -> WB_ItemGet (BCS_ItemGetWidget: ctor 0x144d9a570 FadeInSeconds 0,2; tick 0x144d9ab60 = opacidade
 *    linear; confirma 0x144d9a880 so com o fade completo);
 *  - ShowSoulResult -> WB_SoulResult (Construct 0x144e7f140, textos 0x144e7f7f0, icones das ultimas 5 almas).
 *  - ShowTutorial / ShowRabbitMemo -> WB_TutorialDialog (0x144d9b7c0: Text_Title vazio esconde o TitlePanel,
 *    Text_SubTitle Collapsed, Text_Body).
 * ShowSoulResult com truque mudado -> WB_SoulTrickResult (pk_tricklist, modo alma).
 * APROXIMACOES (log): icones parados no 1o quadro do Flipbook; SoulPopup. */

#include <stdint.h>

#include "pk_widget.h"

enum { PKS_MODAL_NONE = 0, PKS_MODAL_ITEM, PKS_MODAL_SOUL, PKS_MODAL_TUTORIAL, PKS_MODAL_SOULTRICK };

struct PkTrickList;
struct PkChobiAudio;

/* valores do WB_SoulResult (host = pk_maingame_soul_result) */
typedef struct {
    int         alc, alc_bonus, lp, hand, limit, limit_bonus;
    const char *icon[5];     /* PaperFlipbook '/Game/...' */
    int         nicon;
    void       *mg;          /* PkMainGame */
    int         skill;       /* ID do 1o truque que a ultima alma mudou (0 = nenhum): abre o WB_SoulTrickResult */
} PkSoulResult;

typedef struct { float v, from, to, t, dur; } PkSFade;

typedef struct {
    PkSchema     *s;
    PkIoStore    *ios;
    const PkText *text;
    PkWHost       host;
    PkWidgetSys  *dlg, *modal;   /* NULL = fechado */
    int           modal_kind;
    float         modal_t;
    struct PkTrickList *tl;      /* PKS_MODAL_SOULTRICK: modal = &tl->ws */
    struct PkSoulRow *row;       /* PKS_MODAL_SOUL: almas do SoulPanel */
    void         *mg;            /* PkMainGame do resultado */
    const struct PkChobiAudio *audio;
    int           in_dir, in_cancel;   /* do quadro (so o WB_SoulTrickResult usa) */
    PkWidgetSys   scr, white;    /* so 1 comando de desenho cada (sem arvore) */
    PkWDraw       scr_d, white_d;
    char          scr_path[128];
    PkSFade       scr_f, white_f;
} PkSearchUi;

void pk_searchui_init(PkSearchUi *u, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host);
void pk_searchui_free(PkSearchUi *u);
/* chaves de texto */
int  pk_searchui_dialogue(PkSearchUi *u, const char *title, const char *sub);
void pk_searchui_dialogue_close(PkSearchUi *u);
int  pk_searchui_item(PkSearchUi *u, const char *title, const char *desc, const char *image);
int  pk_searchui_tutorial(PkSearchUi *u, const char *title, const char *body);
int  pk_searchui_soul(PkSearchUi *u, const PkSoulResult *r);
void pk_searchui_image(PkSearchUi *u, const char *image, float px, float py, float height, float angle, float fade);
void pk_searchui_image_hide(PkSearchUi *u, float fade);
void pk_searchui_white(PkSearchUi *u, const uint8_t rgb[3], float to, float dur);   /* rgb NULL = mantem a cor */
void pk_searchui_modal_close(PkSearchUi *u);
/* confirm = X/"proxima"; tap em 1920x1080 (so no OkButton). 1 = o modal foi confirmado e fechado neste quadro */
int  pk_searchui_update(PkSearchUi *u, float dt, int confirm, int tap, float tx, float ty);

#endif /* PK_SEARCHUI_H */
