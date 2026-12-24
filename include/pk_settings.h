#ifndef PK_SETTINGS_H
#define PK_SETTINGS_H
/* Configuracoes do usuario (BCS_GameUserSettings / BCS_UserSettingsSubsystem) e o menu WB_Setting
 * (BCS_SettingMenuWidget + BCS_ViewModel_Setting). Valores do executavel:
 *   padroes (ctor 0x144d0e3f0): TextSpeedType 1, volumes 100, LookSensitivity 5 (1..10, 0x144db7870), efeitos
 *   especiais ligados, SearchFieldOfView 80, SearchMoveSpeedPercent 100, sem inverter, MoveKeyPreset "WASD";
 *   DefaultVolume=100 e SupportedLanguages (15) do DefaultGame.ini.
 *   Opcoes (GetOptionTexts 0x144e96200, switch por EBCS_SettingItem): Quality SET_075..077 (3 niveis, senao
 *   "LEVEL %d"), WindowMode 078..080, Resolution "%d×%d", FrameRate 081..083, TextSpeed 084..087,
 *   LookInvert/SpecialScreenEffect 038 (Desativado) / 037 (Ativado), KeyboardLayout 071..074.
 *   Sliders (BCS_SettingVolumeRow ctor 0x144e7b770): 0..100, passo 5; a instancia muda Min/Max/Interval.
 *   RequestClose 0x144e7ac70: com mudancas pendentes abre WB_Setting_Confirm (mensagem padrao SET_060), Sim ->
 *   Commit, Nao -> Discard (0x144e78080), depois fecha; Decide 0x144e77a60 = Commit. */
#include "pk_confirm.h"
#include "pk_widget.h"

enum {   /* EBCS_SettingItem */
    PK_SET_QUALITY = 0, PK_SET_WINDOW_MODE, PK_SET_RESOLUTION, PK_SET_FRAME_RATE, PK_SET_TEXT_SPEED,
    PK_SET_VOL_MASTER, PK_SET_VOL_BGM, PK_SET_VOL_SE, PK_SET_VOL_VOICE, PK_SET_LANGUAGE, PK_SET_LOOK_SENS,
    PK_SET_LOOK_INVERT, PK_SET_KEYBOARD, PK_SET_SPECIAL_FX, PK_SET_FOV, PK_SET_MOVE_SPEED, PK_SET_COUNT
};

#define PK_LANG_COUNT 15
#define PK_LANG_DEFAULT 0   /* "en" (escolha do port); vale sem settings.ini e no botao de valores padrao */

typedef struct {
    int v[PK_SET_COUNT];   /* opcoes: indice; sliders: valor do jogo (LookSensitivity 1..10) */
} PkUserSettings;

void        pk_settings_defaults(PkUserSettings *u);
int         pk_settings_load(PkUserSettings *u, const char *path);
int         pk_settings_save(const PkUserSettings *u, const char *path);
const char *pk_settings_culture(int lang);          /* "pt-BR"... */
int         pk_settings_lang_supported(int lang);   /* ha fonte para a escrita do idioma */
void        pk_settings_set_lang_supported(int lang, int ok);

enum { PK_SETMENU_NONE = 0, PK_SETMENU_APPLIED = 1, PK_SETMENU_CLOSED = 2 };

#define PK_SETMENU_MAX_FOCUS 24

typedef struct {
    PkWidgetSys    ws;
    PkSchema      *s;
    PkIoStore     *ios;
    const PkText  *text;
    PkWHost        host;
    PkUserSettings cur, edit;   /* aplicado / em edicao (BeginEdit .. Commit/Discard) */
    int            tab;         /* 0 geral, 1 som, 2 idioma */
    PkWNode       *focus_nodes[PK_SETMENU_MAX_FOCUS];
    int            focus_item[PK_SETMENU_MAX_FOCUS];   /* EBCS_SettingItem ou -1 (botao) */
    int            nfocus, focus;
    PkWNode       *lang_btn[PK_LANG_COUNT];
    PkConfirmDlg   conf;
    int            conf_open;
} PkSettingsMenu;

int  pk_settings_menu_open(PkSettingsMenu *m, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host,
                           const PkUserSettings *cur, int tab);
void pk_settings_menu_close(PkSettingsMenu *m);
/* dir 1 cima 2 baixo 3 esq 4 dir; tab_dir -1/+1 (L/R); retorna PK_SETMENU_* (APPLIED: m->cur mudou). */
int  pk_settings_menu_input(PkSettingsMenu *m, float dt, int dir, int tab_dir, int confirm, int cancel, int tap,
                            float tx, float ty);

#endif
