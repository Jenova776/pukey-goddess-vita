#ifndef PK_HUD_H
#define PK_HUD_H

/* HUD do jogo principal (WB_MainGame + WB_MainGame_DrinkDeckBonus), sem GL. Scripts BP emulados (lidos do bytecode,
 * tools/kismet.py; detalhes no pk_hud.c): WB_Coin (Start/End/On Update Coin), WB_MainGame_RountTurnCount
 * (FadeIn/FadeOut), WB_MainGame_DrinkDeckBonus (Construct/End). O host desenha hud->ws e bonus[i].ws. */

#include "pk_widget.h"

enum { PKH_COIN_IN = 0, PKH_COIN_UPDATE, PKH_COIN_CHANGE, PKH_RTC_IN, PKH_RTC_ROUNDUP, PKH_RTC_OUT, PKH_RULE_IN, PKH_RULE_OUT, PKH_GUIDE_IN,
       PKH_GUIDE_OUT, PKH_NANIM };

typedef struct {
    PkWAnim a;
    int     ok, on;
    float   t, speed;
    int     dir;            /* 1 frente, -1 reverso */
    int     done;           /* terminou neste tick (Finished) */
} PkHudAnim;

typedef struct {
    PkWidgetSys ws;
    int         used, closing;
    PkHudAnim   in, out;
} PkHudBonus;

typedef struct {
    void *user;
    void (*se)(void *user, const char *name);       /* /Game/Bacchus/Audio/SE/<name> */
} PkHudHost;

typedef struct {
    PkWidgetSys ws;
    int         ok;
    PkSchema   *s;
    PkIoStore  *ios;
    const PkText *text;
    PkWHost     whost;
    PkHudHost   host;
    PkHudAnim   an[PKH_NANIM];
    PkWNode    *status_btn;             /* "Ver status" (pk_check.h) */
    PkWNode    *coin, *money, *money_cv, *rtc, *t_round, *t_level, *t_turn, *menu_btn, *rule, *guide;
    int         guide_shown;    /* WB_MainGame_SelectGlassGuide.bIsShown */
    /* WB_Coin */
    int         coins;          /* GetCoin() */
    int         coin_shown, wait_end, timer_on, cur, goal, step;
    float       timer_t;
    /* RoundTurnCount */
    int         rtc_delay;      /* Delay 0,2 depois do "In" */
    float       rtc_t;
    int         turn;           /* MainGameSubsystem.CurrentTurn */
    PkHudBonus  bonus[2];
    int         dirty;
} PkHud;

int  pk_hud_init(PkHud *h, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *whost, const PkHudHost *host,
                 int coins);
void pk_hud_free(PkHud *h);
void pk_hud_update(PkHud *h, float dt);
/* WB_GameMenu_OpenButton: visivel (toque = abrir o menu de pausa) */
void pk_hud_menu_button(PkHud *h, int show);
/* WB_MainGame: Pop Coin UI / Out Coin UI */
void pk_hud_coin_start(PkHud *h);
void pk_hud_coin_end(PkHud *h);
/* BCS_PlayerProgressSubsystem.OnCoinChanged -> WB_Coin.On Update Coin */
void pk_hud_coin_changed(PkHud *h, int old_coin, int new_coin);
/* RoundTurnCount.FadeIn / FadeOut */
void pk_hud_round_in(PkHud *h, int round, int level, int turn);
void pk_hud_round_out(PkHud *h);
/* CurrentFamRule.Start In / Start Out: regra ativa da Fam (nome NULL = sem regra -> Collapsed) */
void pk_hud_rule_in(PkHud *h, const char *name);
/* nomes ("a" ou "a\nb") num WB_MainGame_CurrentFamRule */
void pk_hud_rule_text(PkWidgetSys *ws, PkWNode *rule, const char *name);
void pk_hud_rule_out(PkHud *h);
/* SelectGlassGuide.StartIn / StartOut ("escolha um copo") */
void pk_hud_glass_guide(PkHud *h, int show);
/* WB_MainGame_DrinkDeckBonus: Create + AddToPlayerScreen (Construct) / End */
void pk_hud_bonus_open(PkHud *h, int sum, int special, int same, int bonus);
void pk_hud_bonus_end(PkHud *h);

#endif /* PK_HUD_H */
