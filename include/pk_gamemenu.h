#ifndef PK_GAMEMENU_H
#define PK_GAMEMENU_H
/* Menu de pausa WB_GameMenu (BCS_GameMenuWidget, ctor 0x144e5e450, super BCS_MenuRootWidget), sem GL. Do executavel:
 *   BCS_UserSettingsSubsystem::OpenGameMenu 0x144dc0aa0: ZOrder 90, SetGamePaused(true), >= 0,3 s (0x146926360) desde o
 *     ultimo fechamento; fechar 0x144dc0790 despausa.
 *   CanOpen 0x144dbe630: 1 bloqueio por nome (AddGameMenuBlock, +0xe8) ou script registrado em +0x138 rodando; 2/3 outro
 *     menu aberto; 7 sem jogo principal; 8 tag Bacchus.MainGame.State.PlayDrinkToBoard ativa; 9 sem habilidade ativa com
 *     Bacchus.MainGame.State.PlayerSelectGlass -> so abre na escolha do copo do jogador. O CS_Battle_Glass_Wait_Select
 *     fica vivo a escolha toda (WaitSelectGlass) e nao pode bloquear; quem registra em +0x138 nao foi achado
 *     (APROXIMACAO: aqui bloqueiam so quadrinho e escolha abertos).
 *   NativeConstruct 0x144e604a0: SoulPopup Collapsed, RefreshStats 0x144e60f20, animacao In. BP Construct:
 *     RunGameMenuScript(CS_Battle_Pose) + SE OpenMenu. Foco inicial 0x144e60180 = TrickListButton.
 *   Botoes: Configuracoes 0x144e60ce0 (opacidade do menu 0; volta em 0x144e60950), Titulo 0x144e617d0 / Sair 0x144e617b0
 *     -> confirmacao (CDO: SYS_05BTN_MNU_040 / 041), ZOrder 120, resultado 0x144e60190; Sim (lambda 0x144e5ff90) toca
 *     Exit, abre WB_GameMenu_QuitDialogue e roda QuitScript = CS_Menu_Exit; ao fim -> OpenLevel(titulo) / QuitGame.
 *   Voltar/cancelar 0x144e5fc80: para a fala, toca Out e fecha no fim. */
#include "pk_chobi.h"
#include "pk_confirm.h"
#include "pk_maingame.h"
#include "pk_settings.h"
#include "pk_soulrow.h"
#include "pk_tricklist.h"
#include "pk_widget.h"

#define PK_GMENU_REOPEN_DELAY 0.3f   /* 0x146926360 */

/* resultado de pk_gamemenu_input */
enum { PK_GMENU_NONE = 0, PK_GMENU_CLOSED, PK_GMENU_TITLE, PK_GMENU_QUIT, PK_GMENU_SETTINGS /* m->set.cur mudou */ };
enum { PK_GMENU_F_TRICK = 0, PK_GMENU_F_SETTING, PK_GMENU_F_TITLE, PK_GMENU_F_QUIT, PK_GMENU_F_BACK, PK_GMENU_NFOCUS };

typedef struct {
    PkWidgetSys       ws, quit_ws;     /* quit_ws = WB_GameMenu_QuitDialogue (fala da saida) */
    PkSchema         *s;
    PkIoStore        *ios;
    const PkText     *text;
    PkWHost           host;
    PkChobi           chobi;           /* falas do menu (GameMenuScript); o PkChobi do mundo fica pausado */
    PkMainGame       *mg;
    const PkUserSettings *user;
    PkWAnim           anim[3];         /* In, Out, Exit */
    uint8_t           has[3];
    int               playing;         /* indice em anim ou -1 */
    float             t, exit_t;
    int               focus, pending;  /* pending: 1 titulo, 2 sair (+0x6c8) */
    int               closing, exiting, has_quit;
    PkConfirmDlg      conf;
    int               conf_open;
    PkSettingsMenu    set;
    int               set_open;
    PkTrickList       tl;
    int               tl_open;
    PkSoulRow         row;             /* SoulPanel / SoulPopup */
} PkGameMenu;

/* No Vita o menu abre a qualquer momento (pedido do usuario); CanOpen so decide o botao do HUD, o "Ver status" e a fala da Fam.
 * CanOpen (0 = pode; senao o codigo do executavel) */
int  pk_gamemenu_can_open(const PkMainGame *mg, const PkChobi *chobi);
/* world = PkChobi do mundo (so para copiar o audio e os ganchos) */
int  pk_gamemenu_open(PkGameMenu *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host, const PkChobi *world,
                      PkMainGame *mg, const PkUserSettings *user);
void pk_gamemenu_close(PkGameMenu *m);
/* dir 1 cima 2 baixo 3 esq 4 dir; tab_dir -1/+1 (L/R, so nas configuracoes) */
int  pk_gamemenu_input(PkGameMenu *m, float dt, int dir, int tab_dir, int confirm, int cancel, int tap, float tx, float ty);
/* listas de desenho na ordem (de baixo para cima); retorna quantas (max 4) */
int  pk_gamemenu_layers(const PkGameMenu *m, const PkWidgetSys *out[4]);

#endif
