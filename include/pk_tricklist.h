#ifndef PK_TRICKLIST_H
#define PK_TRICKLIST_H
/* Lista de truques ebrios WB_TrickList (BCS_TrickListWidget, ctor 0x144e62540, super BCS_MenuRootWidget; sem script BP),
 * aberta pelo TrickListButton do menu de pausa (ZOrder 95, menu com opacidade 0). Do executavel:
 *   NativeConstruct 0x144e63fb0 -> PopulateCards 0x144e629a0: itens com bCanSelect e ID em [1..10] (0x608/0x60c), por ID;
 *     os 3 primeiros (TopRowCount 0x610) em TopRow, o resto em BottomRow. Descoberta = icone do rank (0x144e65670), senao
 *     CardBackTexture (CDO: T_CARD_I_99_Background). Selo Novo 0x144e655b0 (Visible/Hidden).
 *   Descoberta (IsSkillItemUnlocked 0x144e0c620) nao vem do save: e a uniao das cartas das bebidas desbloqueadas
 *     (0x144e0eb50). Selo = rank visto < rank atual (0x144e0c590; por rank 0x144e0c670; marcar 0x144e0daf0).
 *   Clique 0x144e643a0 -> dialogo de niveis 0x144e645a0 (so em carta descoberta): 4 WB_TrickList_RankPanel; ate o rank atual
 *     "{0} {1}" = nome + RankLabels (SYS_00TRK_00_01..04), descricao, RequiredAlcoholFormat (CDO) = SYS_05BTN_MNU_051 com o
 *     alcool do rank; acima do rank so UnknownText (SYS_05BTN_MNU_050). Imagem 0x144e64cd0 = DescriptionImage encaixada em
 *     720x720 x DescriptionImageScale. O foco vai para o BackButton e volta a carta ao fechar.
 *   Voltar 0x144e64500: toca ReturnSound (CancelSelected); com o dialogo aberto so o fecha.
 *   Navegacao 0x144e63d20 / vizinha 0x144e636d0 (da a volta) / subir 0x144e632d0 (centro mais proximo).
 * Modo alma = WB_SoulTrickResult (BCS_SoulTrickResultWidget, super desta; ctor 0x144e810e0): mostrada pelo ShowSoulResult
 *   quando a ultima alma mudou um truque (0x144d8a870). Mesmas cartas; foco inicial 0x144e81260 = carta do 1o truque
 *   mudado; OkButton (so sem o dialogo de niveis; BackButton/BackGuideGlyph so com ele, tick 0x144e81610) fecha a tela
 *   (0x144e81160); Voltar 0x144e816f0 so fecha o dialogo; opacidade 0->1 linear em FadeInSeconds 0,2.
 *   Escala do foco 0x144e656f0 + curva 0x144e64eb0: 1,1; 0,14 s com overshoot 0,1; volta 0,09 s com expoente 2. */
#include "pk_chobi.h"
#include "pk_maingame.h"
#include "pk_widget.h"

#define PK_TRICKLIST_MAX 10   /* MaxSkillItemID 0x60c */

enum { PK_TRICKLIST_NONE = 0, PK_TRICKLIST_CLOSED };

typedef struct {
    PkWNode *root, *nav, *img, *badge;
    int      skill;                 /* indice em PkMainGame.skills */
    float    from, to, cur, t;      /* escala do foco */
} PkTrickCard;

typedef struct PkTrickList {
    PkWidgetSys   ws;
    PkMainGame   *mg;
    const PkText *text;
    PkChobiAudio  audio;
    PkTrickCard   card[PK_TRICKLIST_MAX];
    int           ncards;
    PkWNode      *panel[4], *popup, *dim, *image, *back, *ok, *glyph;
    int           focus;            /* 0..ncards-1 = carta; ncards = BackButton */
    int           prev_focus;       /* foco do quadro anterior: a escala so comeca com o foco estavel por 2 quadros */
    int           last_card, dialog, dialog_card;
    int           soul;             /* 1 = WB_SoulTrickResult */
    float         age;
} PkTrickList;

int  pk_tricklist_open(PkTrickList *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                       const PkChobiAudio *audio, PkMainGame *mg);
/* WB_SoulTrickResult com o foco na carta do truque skill_id */
int  pk_tricklist_open_soul(PkTrickList *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                            const PkChobiAudio *audio, PkMainGame *mg, int skill_id);
void pk_tricklist_close(PkTrickList *m);
/* dir 1 cima 2 baixo 3 esq 4 dir */
int  pk_tricklist_input(PkTrickList *m, float dt, int dir, int confirm, int cancel, int tap, float tx, float ty);

#endif
