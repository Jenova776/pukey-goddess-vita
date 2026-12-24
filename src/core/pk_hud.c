/* HUD do jogo principal: WB_MainGame (/Game/Bacchus/Art/UI/MainGame/WB_MainGame) + WB_MainGame_DrinkDeckBonus.
 *
 * Scripts lidos do bytecode (tools/kismet.py; dumps em assets_test/kismet_WB_*.txt):
 *  WB_MainGame: Pop Coin UI = WB_Coin.Start, Out Coin UI = WB_Coin.End. Criado no "Init UI" do GA_MainGameState_Start
 *    (AddToPlayerScreen(0)).
 *  WB_Coin (/Game/Bacchus/Art/UI/Common/WB_Coin): Construct = Sync Coin (fica Collapsed como na arvore).
 *    Start: se nao visivel -> StopAnimation(ShowChangeValue) + Money_text_ChangeValue Collapsed; bCoinShown = true,
 *      WaitEndCountTimer = false, Sync Coin, anim "In" do inicio, SetVisibility(SelfHitTestInvisible).
 *    End: se visivel -> bCoinShown = false; com o timer da contagem ativo WaitEndCountTimer = true; senao "In" reverso
 *      a 2,0x e no fim (se !bCoinShown) Collapsed.
 *    On Update Coin(old, new): Current = old, Goal = new, Step = max((|new-old| + 24) / 25, 1); visivel ->
 *      ChangeValue = "+{vale}" (ganho) ou o numero (perda), anim ShowChangeValue, SE GainCoins/LoseCoins, timer 0,02 s
 *      em loop: Current = clamp(Goal, Current - Step, Current + Step), Money_text, anim "Update"; Current == Goal ->
 *      para o timer e, se WaitEndCountTimer, End(). Nao visivel -> SE, Current = Goal = new, Sync Coin.
 *  WB_MainGame_RountTurnCount: Construct = Collapsed. FadeIn: SetVisibility(HitTestInvisible), "In" do 0,
 *    TextBlock_Round = Format(SYS_05BTN_TURN_010, GetCurrentRoundNumber), Update Level Text, SE RoundStart; fim do
 *    "In" -> Delay 0,2 -> "RoundUp", TextBlock_Turn_Count = CurrentTurn + 1, SE RoundCountUp. FadeOut: "Out" ->
 *    Collapsed. GetLevelLabelText 0x144e75120: Format(SYS_05BTN_TURN_000, nivel) (no desafio, 0x144e0c540, SYS_DIALOGUE_99inHELL_TITLE).
 *  WB_MainGame_DrinkDeckBonus: Construct: CalcDrinkDeckBonus; TextBlock_Basic = "{Basic} : {Count}" (ING_011, soma),
 *    TextBlock_Special = (ING_013, 5 x especiais), TextBlock_SameAlcohol = "{Basic} : {Rate}" (ING_012; iguais 0/1 "0",
 *    2 "× 1.5", 3 "× 2"), TextBlock_CoinBonus = MakeSignedNumberText(bonus, true) 0x144e57270 = "{0}{1}{2}" com
 *    sinal ("+"/"-"), " " (bool) e |v|; iguais == 3 -> SE ChallengeBonus; anim FadeIn, SE OpenInfoPanel.
 *    End: FadeOut -> RemoveFromParent.
 * PlayManagedSE vira SE simples (o "managed" so evita repeticao do mesmo som).
 * WB_GameMenu_OpenButton (0x144e5e070): opacidade 1 so com CanOpen continuo por 0,3 s, senao 0.
 * UNIMPL: StatusCheckButton (BCS_StatusCheckButton), WB_Common_OperateGuide, HelpButtons,
 * CurrentFamRule (sem habilidade da Fam no inicio fica Collapsed de qualquer jeito). */
#include "pk_hud.h"
#include "pk_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define HUD_LOG pk_logf
#else
#define HUD_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define HUD_PKG   "/Game/Bacchus/Art/UI/MainGame/WB_MainGame"
#define COIN_PKG  "/Game/Bacchus/Art/UI/Common/WB_Coin"
#define RULE_PKG "/Game/Bacchus/Art/UI/MainGame/FamRule/WB_MainGame_CurrentFamRule"
#define GUIDE_PKG "/Game/Bacchus/Art/UI/MainGame/SelectGlass/WB_MainGame_SelectGlassGuide"
#define RTC_PKG   "/Game/Bacchus/Art/UI/MainGame/Round/WB_MainGame_RountTurnCount"
#define BONUS_PKG "/Game/Bacchus/Art/UI/MainGame/WB_MainGame_DrinkDeckBonus"

enum { VIS_VISIBLE = 0, VIS_COLLAPSED = 1, VIS_HIDDEN = 2, VIS_HTI = 3, VIS_SELF_HTI = 4 };

static int is_visible(const PkWNode *n) { return n && n->vis != VIS_COLLAPSED && n->vis != VIS_HIDDEN; }

static void se(PkHud *h, const char *name)
{
    if (h->host.se) h->host.se(h->host.user, name);
}

static const char *loc(const PkHud *h, const char *key)
{
    const char *t = h->text ? pk_text_get(h->text, key) : NULL;
    return t ? t : key;
}

/* troca "{<arg>}" por 'val' (FText::Format com 1 argumento) */
static void fmt1(char *out, size_t cap, const char *pat, const char *arg, const char *val)
{
    char tag[32];
    snprintf(tag, sizeof(tag), "{%s}", arg);
    const char *p = strstr(pat, tag);
    if (!p) { snprintf(out, cap, "%s", pat); return; }
    snprintf(out, cap, "%.*s%s%s", (int)(p - pat), pat, val, p + strlen(tag));
}

/* ---- animacoes ---- */

static void an_apply(PkHudAnim *a)
{
    float t = a->t < 0.0f ? 0.0f : (a->t > a->a.length ? a->a.length : a->t);
    pk_widget_anim_apply(&a->a, t);
}

static void an_play(PkHud *h, PkHudAnim *a, float speed, int dir)
{
    if (!a->ok) return;
    a->on = 1;
    a->done = 0;
    a->speed = speed;
    a->dir = dir;
    a->t = dir > 0 ? 0.0f : a->a.length;
    an_apply(a);
    h->dirty = 1;
}

static void an_stop(PkHudAnim *a)
{
    a->on = 0;
    a->done = 0;
}

static void an_tick(PkHud *h, PkHudAnim *a, float dt)
{
    a->done = 0;
    if (!a->on) return;
    a->t += dt * a->speed * (float)a->dir;
    if ((a->dir > 0 && a->t >= a->a.length) || (a->dir < 0 && a->t <= 0.0f)) {
        a->t = a->dir > 0 ? a->a.length : 0.0f;
        a->on = 0;
        a->done = 1;
    }
    an_apply(a);
    h->dirty = 1;
}

static int an_load(PkHud *h, PkHudAnim *a, const char *pkg, PkWNode *scope, const char *name)
{
    memset(a, 0, sizeof(*a));
    a->ok = scope && pk_widget_anim_load_in(&h->ws, pkg, scope, name, &a->a) == 0;
    if (!a->ok) HUD_LOG("[HUD] animacao %s de %s ausente", name, pkg);
    return a->ok;
}

/* ---- WB_Coin ---- */

static void set_int_text(PkWidgetSys *ws, PkWNode *n, int v)
{
    char b[16];
    snprintf(b, sizeof(b), "%d", v);   /* Conv_IntToText(v, false, true, 1, 324): moedas <= 999, sem agrupamento */
    pk_widget_set_text(ws, n, b);
}

static void coin_sync(PkHud *h)
{
    set_int_text(&h->ws, h->money, h->coins);
    h->dirty = 1;
}

void pk_hud_coin_start(PkHud *h)
{
    if (!h->ok || !h->coin) return;
    if (!is_visible(h->coin)) {
        an_stop(&h->an[PKH_COIN_CHANGE]);
        if (h->money_cv) h->money_cv->vis = VIS_COLLAPSED;
    }
    h->coin_shown = 1;
    h->wait_end = 0;
    coin_sync(h);
    an_play(h, &h->an[PKH_COIN_IN], 1.0f, 1);
    h->coin->vis = VIS_SELF_HTI;
    h->dirty = 1;
}

void pk_hud_coin_end(PkHud *h)
{
    if (!h->ok || !is_visible(h->coin)) return;
    h->coin_shown = 0;
    if (h->timer_on) { h->wait_end = 1; return; }
    h->wait_end = 0;
    an_play(h, &h->an[PKH_COIN_IN], 2.0f, -1);
}

void pk_hud_coin_changed(PkHud *h, int old_coin, int new_coin)
{
    if (!h->ok) return;
    h->coins = new_coin;
    h->cur = old_coin;
    h->goal = new_coin;
    int d = new_coin - old_coin, ad = d < 0 ? -d : d;
    h->step = (ad + 24) / 25;
    if (h->step < 1) h->step = 1;
    int lose = old_coin > new_coin;
    if (is_visible(h->coin)) {
        char b[24];
        if (d > 0) snprintf(b, sizeof(b), "+%d", d);
        else snprintf(b, sizeof(b), "%d", d);
        pk_widget_set_text(&h->ws, h->money_cv, b);
        /* ShowChangeValue: o texto esta Collapsed na arvore e a animacao so tem opacidade/transformacao no nosso
         * leitor -> APROXIMACAO: mostra o texto enquanto a animacao toca (trilha de visibilidade nao lida) */
        if (h->money_cv) h->money_cv->vis = VIS_HTI;
        an_play(h, &h->an[PKH_COIN_CHANGE], 1.0f, 1);
        se(h, lose ? "LoseCoins" : "GainCoins");
        set_int_text(&h->ws, h->money, h->cur);
        h->timer_on = 1;
        h->timer_t = 0.0f;
    } else {
        se(h, lose ? "LoseCoins" : "GainCoins");
        h->cur = h->goal = new_coin;
        coin_sync(h);
    }
    h->dirty = 1;
}

static void coin_timer(PkHud *h)
{
    int lo = h->cur - h->step, hi = h->cur + h->step;
    h->cur = h->goal < lo ? lo : (h->goal > hi ? hi : h->goal);
    set_int_text(&h->ws, h->money, h->cur);
    an_play(h, &h->an[PKH_COIN_UPDATE], 1.0f, 1);
    if (h->cur == h->goal) {
        h->timer_on = 0;
        if (h->wait_end) pk_hud_coin_end(h);
    }
}

/* ---- RoundTurnCount ---- */

void pk_hud_round_in(PkHud *h, int round, int level, int turn)
{
    if (!h->ok || !h->rtc) return;
    char n[16], b[160];
    h->rtc->vis = VIS_HTI;
    h->turn = turn;
    an_play(h, &h->an[PKH_RTC_IN], 1.0f, 1);
    snprintf(n, sizeof(n), "%d", round);
    fmt1(b, sizeof(b), loc(h, "SYS_05BTN_TURN_010"), "0", n);
    pk_widget_set_text(&h->ws, h->t_round, b);
    snprintf(n, sizeof(n), "%d", level);
    fmt1(b, sizeof(b), loc(h, level == 5 ? "SYS_DIALOGUE_99inHELL_TITLE" : "SYS_05BTN_TURN_000"), "0", n);   /* 5 = desafio */
    pk_widget_set_text(&h->ws, h->t_level, b);
    se(h, "RoundStart");
    h->rtc_delay = 0;
    h->dirty = 1;
}

void pk_hud_round_out(PkHud *h)
{
    if (!h->ok || !h->rtc) return;
    h->rtc_delay = 0;
    an_play(h, &h->an[PKH_RTC_OUT], 1.0f, 1);
    if (!h->an[PKH_RTC_OUT].ok) h->rtc->vis = VIS_COLLAPSED;
}

/* ---- WB_MainGame_DrinkDeckBonus ---- */

static void bonus_free(PkHudBonus *b)
{
    if (!b->used) return;
    pk_widget_free(&b->ws);
    memset(b, 0, sizeof(*b));
}

void pk_hud_bonus_open(PkHud *h, int sum, int special, int same, int bonus)
{
    if (!h->ok) return;
    PkHudBonus *b = NULL;
    for (int i = 0; i < 2 && !b; i++) if (!h->bonus[i].used) b = &h->bonus[i];
    if (!b) { bonus_free(&h->bonus[0]); b = &h->bonus[0]; }   /* o mais antigo ainda fechando */
    memset(b, 0, sizeof(*b));
    if (pk_widget_init(&b->ws, h->s, h->ios, h->text, &h->whost) != 0 || pk_widget_load(&b->ws, BONUS_PKG) != 0) {
        HUD_LOG("[HUD] %s nao carregou", BONUS_PKG);
        pk_widget_free(&b->ws);
        return;
    }
    b->used = 1;
    char v[24], t[160];
    snprintf(v, sizeof(v), "%d", sum);
    fmt1(t, sizeof(t), "{Basic} : {Count}", "Basic", loc(h, "SYS_05BTN_ING_011"));
    {
        char t2[160];
        fmt1(t2, sizeof(t2), t, "Count", v);
        pk_widget_set_text(&b->ws, pk_widget_find(&b->ws, "TextBlock_Basic"), t2);
    }
    snprintf(v, sizeof(v), "%d", special * 5);
    fmt1(t, sizeof(t), "{Basic} : {Count}", "Basic", loc(h, "SYS_05BTN_ING_013"));
    {
        char t2[160];
        fmt1(t2, sizeof(t2), t, "Count", v);
        pk_widget_set_text(&b->ws, pk_widget_find(&b->ws, "TextBlock_Special"), t2);
    }
    const char *rate = same == 2 ? "\xC3\x97 1.5" : (same == 3 ? "\xC3\x97 2" : "0");
    fmt1(t, sizeof(t), "{Basic} : {Rate}", "Basic", loc(h, "SYS_05BTN_ING_012"));
    {
        char t2[160];
        fmt1(t2, sizeof(t2), t, "Rate", rate);
        pk_widget_set_text(&b->ws, pk_widget_find(&b->ws, "TextBlock_SameAlcohol"), t2);
    }
    snprintf(v, sizeof(v), "%s %d", bonus < 0 ? "-" : "+", bonus < 0 ? -bonus : bonus);
    pk_widget_set_text(&b->ws, pk_widget_find(&b->ws, "TextBlock_CoinBonus"), v);
    if (same == 3) se(h, "ChallengeBonus");
    b->in.ok = pk_widget_anim_load(&b->ws, "FadeIn", &b->in.a) == 0;
    b->out.ok = pk_widget_anim_load(&b->ws, "FadeOut", &b->out.a) == 0;
    an_play(h, &b->in, 1.0f, 1);
    se(h, "OpenInfoPanel");
    PkWNode *help = pk_widget_find(&b->ws, "HelpButton");
    if (help) help->vis = VIS_COLLAPSED;   /* pk_help mostra */
    pk_widget_layout(&b->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

void pk_hud_bonus_end(PkHud *h)
{
    for (int i = 0; i < 2; i++) {
        PkHudBonus *b = &h->bonus[i];
        if (!b->used || b->closing) continue;
        b->closing = 1;
        an_stop(&b->in);
        if (b->out.ok) an_play(h, &b->out, 1.0f, 1);
        else bonus_free(b);
    }
}

/* ---- ciclo ---- */

int pk_hud_init(PkHud *h, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *whost, const PkHudHost *host,
                int coins)
{
    memset(h, 0, sizeof(*h));
    h->s = s;
    h->ios = ios;
    h->text = text;
    if (whost) h->whost = *whost;
    if (host) h->host = *host;
    h->coins = coins;
    if (pk_widget_init(&h->ws, s, ios, text, whost) != 0 || pk_widget_load(&h->ws, HUD_PKG) != 0) {
        HUD_LOG("[HUD] %s nao carregou", HUD_PKG);
        pk_widget_free(&h->ws);
        return -1;
    }
    h->coin = pk_widget_find(&h->ws, "WB_Coin");
    h->money = h->coin ? pk_widget_find_in(h->coin, "Money_text") : NULL;
    h->money_cv = h->coin ? pk_widget_find_in(h->coin, "Money_text_ChangeValue") : NULL;
    h->rtc = pk_widget_find(&h->ws, "RoundTurnCount");
    h->t_round = h->rtc ? pk_widget_find_in(h->rtc, "TextBlock_Round") : NULL;
    h->t_level = h->rtc ? pk_widget_find_in(h->rtc, "TextBlock_Level") : NULL;
    h->t_turn = h->rtc ? pk_widget_find_in(h->rtc, "TextBlock_Turn_Count") : NULL;
    an_load(h, &h->an[PKH_COIN_IN], COIN_PKG, h->coin, "In");
    an_load(h, &h->an[PKH_COIN_UPDATE], COIN_PKG, h->coin, "Update");
    an_load(h, &h->an[PKH_COIN_CHANGE], COIN_PKG, h->coin, "ShowChangeValue");
    an_load(h, &h->an[PKH_RTC_IN], RTC_PKG, h->rtc, "In");
    an_load(h, &h->an[PKH_RTC_ROUNDUP], RTC_PKG, h->rtc, "RoundUp");
    an_load(h, &h->an[PKH_RTC_OUT], RTC_PKG, h->rtc, "Out");
    /* Construct: WB_Coin Sync Coin; RoundTurnCount Collapsed */
    h->ok = 1;
    coin_sync(h);
    if (h->rtc) h->rtc->vis = VIS_COLLAPSED;
    /* WB_Common_OperateGuide fica Collapsed como no asset (nada no script do WB_MainGame o mostra) */
    h->status_btn = pk_widget_find(&h->ws, "StatusCheckButton");
    if (h->status_btn) h->status_btn->opacity = 0.0f;
    h->rule = pk_widget_find(&h->ws, "CurrentFamRule");
    h->guide = pk_widget_find(&h->ws, "SelectGlassGuide");
    an_load(h, &h->an[PKH_RULE_IN], RULE_PKG, h->rule, "In");
    an_load(h, &h->an[PKH_RULE_OUT], RULE_PKG, h->rule, "Out");
    an_load(h, &h->an[PKH_GUIDE_IN], GUIDE_PKG, h->guide, "In");
    an_load(h, &h->an[PKH_GUIDE_OUT], GUIDE_PKG, h->guide, "Out");
    if (h->rule) {
        static const char *const help[] = { "WB_Guide_Button", "HelpButton_ActiveFamTrick2" };
        h->rule->vis = VIS_COLLAPSED;
        pk_widget_set_text(&h->ws, pk_widget_find_in(h->rule, "TextBlock_SkillName"), "");    /* texto de exemplo em japones na arvore */
        pk_widget_set_text(&h->ws, pk_widget_find_in(h->rule, "TextBlock_SkillName2"), "");
        for (int i = 0; i < 2; i++) {
            PkWNode *n = pk_widget_find_in(h->rule, help[i]);
            if (n) n->vis = VIS_COLLAPSED;   /* pk_help mostra */
        }
    }
    h->menu_btn = pk_widget_find(&h->ws, "GameMenuOpenButton");
    if (h->menu_btn) {
        PkWNode *g = pk_widget_find_in(h->menu_btn, "KeyGlyph");
        pk_glyph_set(&h->ws, g, PK_GLYPH_MENU);
        h->menu_btn->opacity = 0.0f;
    }
    if (h->coin) {
        PkWNode *help = pk_widget_find_in(h->coin, "HelpButton");
        if (help) help->vis = VIS_COLLAPSED;
    }
    if (h->rtc) {
        PkWNode *help = pk_widget_find_in(h->rtc, "HelpButton");
        if (help) help->vis = VIS_COLLAPSED;
    }
    pk_widget_layout(&h->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    HUD_LOG("[HUD] WB_MainGame: %d widgets", h->ws.nnodes);
    return 0;
}

void pk_hud_free(PkHud *h)
{
    for (int i = 0; i < 2; i++) bonus_free(&h->bonus[i]);
    if (h->ok) pk_widget_free(&h->ws);
    h->ok = 0;
}

/* WB_MainGame_CurrentFamRule (bytecode): Start In 429 = sem CurrentFamSkill -> Collapsed; com In tocando nao faz nada;
 * senao para tudo, SelfHitTestInvisible, SetText(ItemName), ApplyCurrentFamSkillsToHud (0x144e6a240: 2o nome so com 2
 * regras ativas: Overlay_Name2/TextBlock_SkillName2; aqui "nome1\nnome2") e toca In. Start Out 727: com Out tocando nao faz nada; no fim Collapsed. */
void pk_hud_rule_in(PkHud *h, const char *name)
{
    if (!h->ok || !h->rule) return;
    if (!name) {
        h->rule->vis = VIS_COLLAPSED;
        h->dirty = 1;
        return;
    }
    if (h->an[PKH_RULE_IN].on) return;
    an_stop(&h->an[PKH_RULE_OUT]);
    h->rule->vis = VIS_SELF_HTI;
    pk_hud_rule_text(&h->ws, h->rule, name);
    an_play(h, &h->an[PKH_RULE_IN], 1.0f, 1);
    h->dirty = 1;
}

void pk_hud_rule_text(PkWidgetSys *ws, PkWNode *rule, const char *name)
{
    char n1[96];
    const char *nl = strchr(name, '\n');
    snprintf(n1, sizeof(n1), "%.*s", nl ? (int)(nl - name) : (int)strlen(name), name);
    pk_widget_set_text(ws, pk_widget_find_in(rule, "TextBlock_SkillName"), n1);
    PkWNode *o2 = pk_widget_find_in(rule, "Overlay_Name2");
    if (o2) o2->vis = nl ? VIS_SELF_HTI : VIS_COLLAPSED;
    pk_widget_set_text(ws, pk_widget_find_in(rule, "TextBlock_SkillName2"), nl ? nl + 1 : "");
}

void pk_hud_rule_out(PkHud *h)
{
    if (!h->ok || !h->rule || h->rule->vis == VIS_COLLAPSED || h->an[PKH_RULE_OUT].on) return;
    an_stop(&h->an[PKH_RULE_IN]);
    an_play(h, &h->an[PKH_RULE_OUT], 1.0f, 1);
}

/* WB_MainGame_SelectGlassGuide (bytecode): bIsShown evita repetir */
void pk_hud_glass_guide(PkHud *h, int show)
{
    if (!h->ok || !h->guide || h->guide_shown == show) return;
    h->guide_shown = show;
    an_stop(&h->an[PKH_GUIDE_IN]);
    an_stop(&h->an[PKH_GUIDE_OUT]);
    an_play(h, &h->an[show ? PKH_GUIDE_IN : PKH_GUIDE_OUT], 1.0f, 1);
}

void pk_hud_menu_button(PkHud *h, int show)
{
    if (!h->ok || !h->menu_btn || h->menu_btn->opacity == (show ? 1.0f : 0.0f)) return;
    h->menu_btn->opacity = show ? 1.0f : 0.0f;
    if (h->status_btn) h->status_btn->opacity = h->menu_btn->opacity;   /* mesma janela: escolha do copo do jogador */
    pk_widget_layout(&h->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

void pk_hud_update(PkHud *h, float dt)
{
    if (!h->ok) return;
    for (int i = 0; i < PKH_NANIM; i++) an_tick(h, &h->an[i], dt);
    /* WB_Coin: fim do "In" reverso do End -> Collapsed se !bCoinShown */
    PkHudAnim *ci = &h->an[PKH_COIN_IN];
    if (ci->done && ci->dir < 0 && !h->coin_shown && h->coin) h->coin->vis = VIS_COLLAPSED;
    if (h->an[PKH_COIN_CHANGE].done && h->money_cv) h->money_cv->vis = VIS_COLLAPSED;   /* ver coin_changed */
    if (h->timer_on) {
        h->timer_t += dt;
        while (h->timer_on && h->timer_t >= 0.02f) {
            h->timer_t -= 0.02f;
            coin_timer(h);
        }
    }
    /* RoundTurnCount */
    if (h->an[PKH_RTC_IN].done) { h->rtc_delay = 1; h->rtc_t = 0.0f; }
    if (h->rtc_delay) {
        h->rtc_t += dt;
        if (h->rtc_t >= 0.2f) {
            h->rtc_delay = 0;
            an_play(h, &h->an[PKH_RTC_ROUNDUP], 1.0f, 1);
            set_int_text(&h->ws, h->t_turn, h->turn + 1);
            se(h, "RoundCountUp");
        }
    }
    if (h->an[PKH_RULE_OUT].done && h->rule) h->rule->vis = VIS_COLLAPSED;
    if (h->an[PKH_RTC_OUT].done && h->rtc) h->rtc->vis = VIS_COLLAPSED;
    if (h->dirty) {
        pk_widget_layout(&h->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        h->dirty = 0;
    }
    for (int i = 0; i < 2; i++) {
        PkHudBonus *b = &h->bonus[i];
        if (!b->used) continue;
        int d = h->dirty;
        h->dirty = 0;
        an_tick(h, &b->in, dt);
        an_tick(h, &b->out, dt);
        if (b->out.done) { bonus_free(b); h->dirty = d; continue; }
        if (h->dirty) pk_widget_layout(&b->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        h->dirty = d;
    }
}
