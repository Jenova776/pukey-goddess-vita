#ifndef PK_DIFFICULTY_H
#define PK_DIFFICULTY_H
/* Escolha de dificuldade (WB_DifficultySelect / BCS_DifficultySelectDialog), aberta por "Novo jogo" sem save
 * (WB_Title -> BCS_MenuRootWidget::OpenDifficultySelect, ZOrder 120). Logica do C++ do jogo:
 *   ctor 0x144e5d3d0 (Normal), NativeConstruct 0x144e5d740 -> SelectDifficulty(Normal),
 *   SelectDifficulty 0x144e5d900 (cards + previa + textos "%d (+%d)"), foco no card seleciona 0x144e5d840,
 *   X no card 0x144e5d6a0 -> seleciona e foca o YesButton; card: SetCardSelected 0x144e5d0b0. */
#include "pk_progress.h"
#include "pk_widget.h"

enum { PK_DLG_NONE = 0, PK_DLG_CONFIRM = 1, PK_DLG_CANCEL = -1 };
enum { PK_DIFF_FOCUS_NORMAL = 0, PK_DIFF_FOCUS_HARD, PK_DIFF_FOCUS_YES, PK_DIFF_FOCUS_NO };

typedef struct {
    PkWidgetSys        ws;
    const PkProgress  *prog;
    int                selected;   /* EBCS_Difficulty */
    int                focus;
} PkDifficultyDlg;

int  pk_difficulty_open(PkDifficultyDlg *d, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                        const PkProgress *prog);
void pk_difficulty_close(PkDifficultyDlg *d);
/* entrada ja filtrada (borda): dir 0 nada, 1 cima, 2 baixo, 3 esquerda, 4 direita; toque em (tx,ty) no espaco
 * 1920x1080 se tap. Retorna PK_DLG_*. */
int  pk_difficulty_input(PkDifficultyDlg *d, int dir, int confirm, int cancel, int tap, float tx, float ty);

#endif
