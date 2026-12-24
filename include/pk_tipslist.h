#ifndef PK_TIPSLIST_H
#define PK_TIPSLIST_H

/* Lista de recados WB_TipsList (BCS_TipsListWidget), aberta por BCS_ChobiCommand_ShowTipsList (0x144d8b330), sem GL.
 *
 * Origem (executavel / assets):
 *  - CDO do WB_TipsList: ColumnCount 3, EntriesPerPage 18, EntryClass WB_TipsList_Entry, ReturnSound CancelSelected,
 *    OpenEntrySound Memo_Open (LockedSound existe no CDO, mas o C++ da classe nunca o usa: 144e90000..144e9a000).
 *  - Montagem 0x144e93230: ordem do DA_Tips; linha i / colunas, coluna i % colunas; paginas = ceil(n / por pagina);
 *    setas e PageText ("%d / %d") Collapsed com menos de 2 paginas. Obtida (0x144e0bdb0): "<chave>_TITLE" e cor branca;
 *    senao UnknownText (ctor 0x144e930a0) e ColorAndOpacity 0,21586. NewBadge com a dica obtida e nao vista (0x144e0bf10).
 *  - Foco: 1a entrada (0x144e939f0); ultima fileira para baixo e ultima entrada para a direita -> BackButton;
 *    0x144e93c80: esquerda na 1a coluna / direita na ultima mudam de pagina.
 *  - Clique 0x144e93e20: so com a dica obtida -> WB_TutorialDialog (titulo + "<chave>_TEXT") e marca como vista
 *    (0x144e0dd60). Voltar 0x144e93940: so sem dialogo aberto.
 *  - EntryText: OnNavigatedTo branco, OnNavigatedFrom (0,05; 0,05; 0,06).
 * APROXIMACAO: do BackButton para cima = entrada da ultima coluna mais proxima (no original e a varredura do Slate). */

#include <stdint.h>

#include "pk_widget.h"

#define PK_TL_MAX   32     /* entradas do DA_Tips (17 no jogo) */
#define PK_TL_COLS  3
#define PK_TL_PAGE  18

enum { PK_TL_NONE = 0, PK_TL_MOVED, PK_TL_OPEN, PK_TL_CLOSE };   /* resultado de pk_tipslist_input */

typedef struct {
    PkWidgetSys ws;
    int         n;                  /* entradas */
    int         tip[PK_TL_MAX];     /* indice de pk_tip_find, na ordem do DA_Tips */
    PkWNode    *ent[PK_TL_PAGE], *txt[PK_TL_PAGE], *badge[PK_TL_PAGE], *back;
    uint32_t    have, seen;         /* mascaras por indice de dica */
    int         page, pages, on_page;
    int         focus;              /* 0..on_page-1 = entrada; on_page = BackButton */
    int         age;
} PkTipsList;

int  pk_tipslist_open(PkTipsList *t, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host, uint32_t have,
                      uint32_t seen);
void pk_tipslist_close(PkTipsList *t);
/* dir 1 cima 2 baixo 3 esquerda 4 direita. PK_TL_OPEN: *entry = entrada a abrir (ja marcada como vista em t->seen) */
int  pk_tipslist_input(PkTipsList *t, int dir, int confirm, int cancel, int tap, float tx, float ty, int *entry);

#endif /* PK_TIPSLIST_H */
