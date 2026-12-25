/* Jogo principal (ver pk_maingame.h). Extraido do executavel (Ghidra: tools\ghidra_decomp.ps1, saidas em
 * assets_test/mg_*.c, assets_test/trick_exe.c, assets_test/trick_helpers.c) e do bytecode dos GA_MainGameState_*
 * (assets_test/ga/):
 *
 * BCS_MainGameSubsystem (ctor 0x144d10d50): DrinkDeck TArray +0xc8; grupos de opcoes +0xd8 (TMap bForte -> lista).
 *  - InitDrinkDeckOption 0x144df1ff0: cada bebida desbloqueada vira instancia (MakeDuplicated 0x144df2a60: bencao
 *    dobra o Alcohol ate 16 vezes, limite +-99; sem bencao no comeco) no grupo forte (Alcohol > 3) ou fraco.
 *  - SetupDrinkDeck 0x144d29d40: limpa o baralho; regras de transformacao = subsystem +0x3b0 (vazio) + regra
 *    DrinkTransformRules; padrao = DrinkDeckPatterns por peso (RandRange(1, soma)); sem regra: 3 sorteios com 50% de
 *    forte. Cada carta: 0x144def8c0 (candidatos 0x144dee180: normais e especiais do grupo; se ha especiais, chance
 *    BaseDrinkMinRate% (60) de sair normal, senao especial por peso Weak/StrongSpecialDrinkWeight (50) via
 *    0x144df3c80) + transformacao 0x144deb6c0 (1a regra que bate: tipo 0 = bebida, 1 = forca, 2 = qualquer; alvo
 *    desbloqueado (ou nao exigido); rand% < Rate). Ordena (0x144dea0f0): Alcohol decrescente, empate DrinkID crescente.
 *  - ShuffleDrinkDeck 0x144d2a3e0 -> 0x144479830 = funcao vazia no Shipping (nao embaralha).
 *  - TakeDrinkFromDeck 0x144df8bf0: tira o ultimo. GetSortedDrinks 0x144df18d0: tira nulos e ordena igual.
 *  - CalcDrinkDeckBonus 0x144decde0: soma = sum(Alcohol) + 5 * especiais; maior repeticao de Alcohol 2 -> x1,5
 *    (trunca), 3 -> x2; >= 0; x multiplicadores (+0x398, +0x3a0; 1 sem itens) com floor.
 *  - GetCoinChangeFamRuleCost 0x144df0c30 (= GetRerollCost): n = RerollCount - contagem no inicio da rodada (+0x670,
 *    zera quando a rodada +0x37c muda) - trocas gratis; custo = floor(n * base * mult), base = Rounds[r].
 *    RerollCostBaseOverride (> 0) ou RerollCostBase (ctor 10, 0x144de6ab0). A 1a troca da rodada sai de graca.
 *  - GetCurrentFamAlcoholMax 0x144df0df0: Rounds[ClearedRound+1].FamAlcoholMax x FamAlcoholMaxMultiplier (Dificil
 *    1,5), arredondado, >= 1 (sem nivel: 12).
 *  - CanUseTrick 0x144ded680: OutReason 1 sem item, 2 !bCanSelect (+0xa1), 7 bIsSealed (+0x130), 8
 *    bRequiresUnopenedGlass (+0xa2) sem copo fechado na mesa, 3 alcool do jogador < requerido (0x144dcfc10 +
 *    0x144df1890), 4 proibido abaixo da Fam (+0x478), 5 so mesmo truque (+0x480), 6 moedas < GetTrickUseCoinCost
 *    0x144df1b70 (+0x484), 0 ok.
 *  - GetEffectiveTrickRank 0x144dce5f0 / GetEffectiveTrickRequiredAlcohol 0x144dce860: rank desbloqueado (0..3, sem
 *    save = 0), cai enquanto requerido[r] > alcool do jogador. HasUsableTrick 0x144dd00d0: SkillDataMap tem chave 0/1.
 *  - NotifyTrickUsed 0x144df2bb0: registra 1o truque da rodada (+0x48c), guarda ReactionScript (+0x578) de
 *    SkillDataMap[1]; PlayPendingTrickReaction 0x144df40b0 roda o ReactionScript.
 * BCS_PlayerProgressSubsystem: AddCoin 0x144d1b310 -> SetCoin 0x144e12820 (0..MaxCoins). Moedas iniciais = InitialCoins
 *  do DA_MainGameRule (ctor 100). Nivel 1 (DT_PlayerLevelStatus, 0x144e05e50): AlcoholMax 15, TrickCount 0,
 *  HandLimit 2, LP 0 -> ResetCurrentSkillItemsToInitial 0x144d27320 / GetInitialActiveTrickCount 0x144d1faf0 = 0
 *  cartas iniciais no turno 1 de um Novo Jogo sem save.
 * GA_MainGameState_SelectTrickCard (assets_test/ga/GA_MainGameState_SelectTrickCard.txt): ativado 0,8 s apos o inicio
 *  do ShuffleDrinksOnBoard (em paralelo com LS_GlassShuffle 1,17 s). GetCurrentSkillItems vazio -> K2_EndAbility ->
 *  CS_Battle_Trick_Select_End + TransitionToNextState (SelectGlassPlayer). Com cartas -> tag BeforeStart (camera 3),
 *  ShowHandCards(WB_MainGame_BeforeStart_V2, ZOrder 10) + CS_Battle_Trick_Wait_Select; OnPressedHand -> K2_EndAbility;
 *  OnSelected_Card -> HideHandCards, FrameAfterSelectCard (WB_Common_Frame), RemoveCurrentSkillItem, NotifyTrickUsed,
 *  ActiveSkills (BP_SkillEffect_* = UNIMPL), WB_MainGame_RunSkill (SkillVideo + SkillScript) -> PlayPendingTrickReaction
 *  -> CS_Battle_Trick_Select_End -> Restart V2 (volta a Setup Card UI se IsCanRunSkill? e !bForceMoveToSelectGlass,
 *  senao K2_EndAbility). */
#include "pk_maingame.h"
#include "pk_check.h"
#include "pk_hud.h"
#include "pk_cardburn.h"
#include "pk_growth.h"
#include "pk_mgext.h"
#include "pk_run.h"
#include "pk_post.h"
#include "pk_mg_int.h"
#include "pk_trophy.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_smesh.h"   /* pk_game_path_to_ios */
#include "pk_zen.h"

#define RULE_PKG        "/Game/Bacchus/Gameplay/MainGame/DA_MainGameRule"
#define SKILL_IOS_PRE   "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Gameplay/MainGame/SkillItem/DA_SkillItemV2_"
#define CS_DIR          "/Game/Bacchus/EventScript/Battle/"
#define TAG_IDLE        "Bacchus.Anim.Fam.MainGame.Idle"
#define BEFORE_PKG      "/Game/Bacchus/Art/UI/MainGame/BeforeStart/WB_MainGame_BeforeStart_V2"
#define CARD_PKG        "/Game/Bacchus/Art/UI/MainGame/BeforeStart/WB_MainGame_SkillCard"
#define CARD_BACK_TEX   "/Game/Bacchus/Art/Prop/Card/T_CARD_I_99_Background"
#define HAND_R_PKG      "/Game/Bacchus/Art/UI/Choice/WB_ChoiseHandItem_Right"
#define DLG_PKG         "/Game/Bacchus/Art/UI/Common/WB_CommonDialogue"
#define FRAME_PKG       "/Game/Bacchus/Art/UI/Common/WB_Common_Frame"
#define RUNSKILL_PKG    "/Game/Bacchus/Art/UI/MainGame/RunSkill/WB_MainGame_RunSkill"
#define CHROMA_MAT      "/Game/Bacchus/Art/Material/BaseM_ChromaKeySimple"
#define HAND_ARR_WAIT   "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Choise_Wait"
#define HAND_ARR_YES    "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Choise_Yes"
#define OBI_NORM_1      "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_1W_Dup_0"
#define OBI_NORM_2      "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_2W_Dup_1"
#define OBI_FOC_1       "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_psd/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_1W_Dup_0"
#define OBI_FOC_2       "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_psd/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_2W_Dup_1"
#define DLG_OBI_TRICK   "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_01_DaialogueBASE-01_psd/Bacchus_GUI_01_DaialogueBASE-01_DialogueBox_Obi"
#define DLG_OBI_FAM     "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_01_DaialogueBASE-02_psd/Bacchus_GUI_01_DaialogueBASE-02_Fam_Obi"
#define DRINK_RES_PKG   "/Game/Bacchus/Art/UI/MainGame/DrinkResult/WB_MainGame_DrinkResult"
#define DRINK_NUM_PKG   "/Game/Bacchus/Art/UI/MainGame/DrinkResult/WB_MainGame_DrinkResult_Number"
#define DRAW_CARD_PKG   "/Game/Bacchus/Art/UI/MainGame/DrawCard/WB_MainGame_DrawCard"
#define DRAW_ITEM_PKG   "/Game/Bacchus/Art/UI/MainGame/DrawCard/WB_MainGame_SkillCard_Draw"
#define GLASS_LOOP_TEX  "/Game/Bacchus/Art/Prop/Glass/Texture/T_GLASS_A_TYPEA_LOOP/T_GLASS_A_TYPEA_LOOP_0001"
#define SUGGEST_PKG     "/Game/Bacchus/Art/UI/MainGame/FamRule/WB_MainGame_SuggestFamRule"
#define BOARD_UI_PKG    "/Game/Bacchus/Art/UI/MainGame/Board/WB_MainGame_Board"
#define BOARD_SCORE_PKG "/Game/Bacchus/Art/UI/MainGame/Board/WB_MainGame_Board_Score"
#define DRINK_NUM_MINUS "/Game/Bacchus/Art/UI/Common/Number/N2_-_Number_blackborder"
#define PARR_CHEER      "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Player_Cheer"
#define PARR_DRINK      "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Player_Drink"

static const char *k_drink_num_tex[10] = {
    "/Game/Bacchus/Art/UI/Common/Number/N2_0_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_1_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_2_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_3_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_4_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_5_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_6_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_7_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_8_Number_blackborder",
    "/Game/Bacchus/Art/UI/Common/Number/N2_9_Number_blackborder",
};

enum { VIS_VISIBLE = 0, VIS_COLLAPSED = 1, VIS_HIDDEN = 2, VIS_HTI = 3, VIS_SELF_HTI = 4 };

static const char *k_state_name[] = { "-", "Start", "PlayDrinkToBoard", "ShuffleDrinksOnBoard", "SelectTrickCard",
                                      "SelectGlassPlayer", "SelectGlassBartender", "SelectedGlassBoth", "DrawCard",
                                      "SuggestChangeRules", "BustPlayer", "BustBartender", "BustBoth", "GameOver", "?" };

/* ---------------------------------------------------------------- aleatorio (rand() do MSVC) */
static int urand(PkMainGame *m)
{
    m->rng = m->rng * 214013u + 2531011u;
    return (int)((m->rng >> 16) & 0x7fff);
}

/* FMath::RandRange 0x141ea8830 */
static int rand_range(PkMainGame *m, int a, int b)
{
    int d = b - a;
    if (d + 1 < 1) return a;
    int r = (int)((float)urand(m) * (float)(d + 1) * 3.0518509447574615e-05f);
    return a + (r < d ? r : d);
}

/* rand% em 0..99 (constante 0x146aa36e0 = 100/32767) */
static int rand_pct(PkMainGame *m)
{
    int r = (int)((float)urand(m) * 0.0030518509447574615f);
    return r < 99 ? r : 99;
}

/* ---------------------------------------------------------------- leitura dos assets */
typedef struct {
    uint8_t     *b;
    size_t       n;
    PkZenPackage z;
} Pkg;

static int pkg_open(PkIoStore *ios, const char *game_path, Pkg *p)
{
    char ip[320];
    memset(p, 0, sizeof(*p));
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &p->b, &p->n) != 0) { MG_LOG("[MAIN] nao achei %s", ip); return -1; }
    if (pk_zen_parse(&p->z, p->b, p->n) != 0) { free(p->b); p->b = NULL; return -2; }
    return 0;
}

static void pkg_close(Pkg *p)
{
    if (!p->b) return;
    pk_zen_free(&p->z);
    free(p->b);
    p->b = NULL;
}

static int read_first(PkSchema *s, Pkg *p, const char *cls, PkPropVal *v, int max)
{
    for (uint32_t e = 0; e < p->z.export_count; e++) {
        const char *c = pk_schema_script_name(s, p->z.exports[e].class_index);
        if (!c || strcmp(c, cls)) continue;
        int t = pk_schema_find(s, cls, 0), cnt = 0;
        const char *err = NULL;
        const PkZenExport *x = &p->z.exports[e];
        const uint8_t *d = p->b + p->z.header_size + x->serial_offset;
        if (t < 0 || !pk_uprops_read(s, t, d, d + x->serial_size, v, max, &cnt, &err)) {
            MG_LOG("[MAIN] %s ilegivel: %s", cls, err ? err : "?");
            return -1;
        }
        return cnt;
    }
    return -1;
}

static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }

/* FSoftObjectPath serializado (FName pacote, FName asset, FString) -> '/Game/...' do pacote */
static const char *soft_pkg(const PkZenPackage *z, const uint8_t *d, char *out, size_t cap)
{
    uint32_t ni = (uint32_t)rd32(d), num = (uint32_t)rd32(d + 4);
    out[0] = 0;
    if (ni >= z->name_count) return out;
    int k = snprintf(out, cap, "%s", z->names[ni]);
    if (num && k > 0 && (size_t)k < cap) snprintf(out + k, cap - (size_t)k, "_%u", num - 1);
    return out;
}

static int int_or(const PkPropVal *v, int n, const char *name, int def)
{
    const PkPropVal *x = pk_uprops_find(v, n, name);
    return x ? (int)pk_prop_i32(x) : def;
}

static int bool_or(const PkPropVal *v, int n, const char *name, int def)
{
    const PkPropVal *x = pk_uprops_find(v, n, name);
    return x ? pk_prop_bool(x) : def;
}

static void obj_pkg(const PkZenPackage *z, const PkPropVal *x, char *out, size_t cap)
{
    out[0] = 0;
    if (!x || x->zero || x->size < 4) return;
    pk_zen_import_package(z, pk_prop_i32(x), out, cap);
}

/* FString em [p, end) -> ASCII/UTF-8 em out */
static int read_fstr_buf(const uint8_t **pp, const uint8_t *end, char *out, size_t cap)
{
    const uint8_t *p = *pp;
    out[0] = 0;
    if (p + 4 > end) return -1;
    int32_t len = rd32(p);
    p += 4;
    if (len == 0) { *pp = p; return 0; }
    if (len > 0) {
        if (len > 4096 || p + len > end) return -1;
        size_t k = (size_t)(len - 1) < cap - 1 ? (size_t)(len - 1) : cap - 1;
        memcpy(out, p, k);
        out[k] = 0;
        *pp = p + len;
        return 0;
    }
    int32_t n = -len;
    if (n > 4096 || p + 2 * (size_t)n > end) return -1;
    size_t o = 0;
    for (int32_t i = 0; i < n && o + 4 < cap; i++) {
        uint32_t c = (uint32_t)(p[2 * i] | p[2 * i + 1] << 8);
        if (!c) break;
        if (c < 0x80) out[o++] = (char)c;
        else if (c < 0x800) { out[o++] = (char)(0xC0 | c >> 6); out[o++] = (char)(0x80 | (c & 0x3F)); }
        else { out[o++] = (char)(0xE0 | c >> 12); out[o++] = (char)(0x80 | (c >> 6 & 0x3F)); out[o++] = (char)(0x80 | (c & 0x3F)); }
    }
    out[o] = 0;
    *pp = p + 2 * (size_t)n;
    return 0;
}

/* FText -> chave da StringTable (hist 11) ou chave/texto base (hist 0) */
static void prop_text_key(const PkPropVal *x, char *out, size_t cap)
{
    out[0] = 0;
    if (!x || x->zero || x->size < 5) return;
    const uint8_t *p = x->data, *end = p + x->size;
    int8_t hist = (int8_t)p[4];
    p += 5;
    if (hist == 11) {
        if (p + 8 > end) return;
        p += 8;
        read_fstr_buf(&p, end, out, cap);
    } else if (hist == 0) {
        char ns[64], key[64], src[64];
        if (read_fstr_buf(&p, end, ns, sizeof(ns)) == 0 && read_fstr_buf(&p, end, key, sizeof(key)) == 0) {
            const char *v = (read_fstr_buf(&p, end, src, sizeof(src)) == 0 && src[0]) ? src : key;
            size_t n = strlen(v);
            if (cap) {
                if (n >= cap) n = cap - 1;
                memcpy(out, v, n);
                out[n] = 0;
            }
        }
    }
}

static int drink_by_soft(PkMainGame *m, const PkZenPackage *z, const PkPropVal *x)
{
    char path[160];
    if (!x || x->zero || x->size < 16) return -1;
    return pk_glass_drink_index(m->gs, soft_pkg(z, x->data, path, sizeof(path)));
}

/* m/eff/neff (opcionais): efeitos de cada rank (SkillEffects) */
static void parse_skill_entry(PkSchema *s, const PkZenPackage *z, int stype, const uint8_t *d, const uint8_t *end,
                              PkSkillMapEntry *o, PkMainGame *m, PkTrickEff (*eff)[PKT_MAX_EFF], uint8_t *neff)
{
    PkPropVal sv[24];
    int sc = 0;
    const char *err = NULL;
    memset(o, 0, sizeof(*o));
    if (stype < 0 || !pk_uprops_read(s, stype, d, end, sv, 24, &sc, &err)) return;
    o->present = 1;
    o->force_select_glass = (uint8_t)bool_or(sv, sc, "bForceMoveToSelectGlass", 0);
    prop_text_key(pk_uprops_find(sv, sc, "SkillName"), o->skill_name, sizeof(o->skill_name));
    obj_pkg(z, pk_uprops_find(sv, sc, "SkillVideo"), o->video, sizeof(o->video));
    obj_pkg(z, pk_uprops_find(sv, sc, "SkillScript"), o->script, sizeof(o->script));
    obj_pkg(z, pk_uprops_find(sv, sc, "ReactionScript"), o->reaction, sizeof(o->reaction));
    obj_pkg(z, pk_uprops_find(sv, sc, "AfterCheerScript"), o->after_cheer, sizeof(o->after_cheer));
    const PkPropVal *ic = pk_uprops_find(sv, sc, "Icons");
    const uint8_t *iel[4];
    int ni = ic ? pk_prop_array(s, ic, iel, 4) : 0;
    for (int i = 0; i < ni && i < 4; i++) pk_zen_import_package(z, rd32(iel[i]), o->icons[i], sizeof(o->icons[i]));
    const PkPropVal *rm = pk_uprops_find(sv, sc, "RankDataMap");
    const uint8_t *rk[8], *rvp[8];
    int nr = rm ? pk_prop_map(s, rm, rk, rvp, 8) : 0;
    for (int i = 0; i < nr && i < 8; i++) {
        int rank = (int)rd32(rk[i]);
        if (rank < 0 || rank >= 4) continue;
        PkPropVal rdv[8];
        int rdc = 0;
        if (!pk_uprops_read(s, rm->p->kids[1].stype, rvp[i], rm->data + rm->size, rdv, 8, &rdc, &err)) continue;
        prop_text_key(pk_uprops_find(rdv, rdc, "SkillDescriptionMain"), o->desc[rank], sizeof(o->desc[rank]));
        const PkPropVal *se = eff ? pk_uprops_find(rdv, rdc, "SkillEffects") : NULL;
        const uint8_t *el[PKT_MAX_EFF];
        int ne = se && !se->zero ? pk_prop_array(s, se, el, PKT_MAX_EFF) : 0;
        for (int k = 0; k < ne && k < PKT_MAX_EFF; k++)
            if (pkt_eff_load(m, z, rd32(el[k]) - 1, &eff[rank][neff[rank]]) == 0) neff[rank]++;
    }
}

/* ate max cartas por chamada; 1 = ainda falta */
static int skills_load(PkMainGame *m, int max)
{
    size_t plen = strlen(SKILL_IOS_PRE);
    for (uint32_t fi = m->ld_file; fi < m->ios->file_count && m->nskills < PKM_MAX_SKILLS; fi++) {
        const char *ip = m->ios->files[fi].path;
        size_t l = strlen(ip);
        if (strncmp(ip, SKILL_IOS_PRE, plen) || l < 8 || strcmp(ip + l - 7, ".uasset")) continue;
        if (max-- <= 0) { m->ld_file = fi; return 1; }
        /* PUKEY_GODDESS_SHOT_TRICK/Content/X.uasset -> /Game/X */
        char gp[256];
        const char *rel = ip + strlen("PUKEY_GODDESS_SHOT_TRICK/Content");
        snprintf(gp, sizeof(gp), "/Game%.*s", (int)(strlen(rel) - 7), rel);
        Pkg p;
        if (pkg_open(m->ios, gp, &p) != 0) continue;
        static PkPropVal v[48];
        int cnt = read_first(m->s, &p, "BCS_SkillItemDataAsset", v, 48);
        if (cnt > 0) {
            PkSkillItem *it = &m->skills[m->nskills++];
            memset(it, 0, sizeof(*it));
            snprintf(it->path, sizeof(it->path), "%.127s", gp);
            /* ctor 0x144d11e70: bCanSelect padrao true (+0xa1 = 1) */
            it->id = int_or(v, cnt, "SkillItemID", 0);
            it->req_alcohol = int_or(v, cnt, "RequiredAlcohol", 0);
            it->req_is_pct = (uint8_t)bool_or(v, cnt, "bRequiredAlcoholIsPercentage", 0);
            it->rank_req_mode = (uint8_t)int_or(v, cnt, "RankRequiredAlcoholMode", 0);
            it->special = (uint8_t)bool_or(v, cnt, "bIsSpecial", 0);
            it->can_select = (uint8_t)bool_or(v, cnt, "bCanSelect", 1);
            it->req_unopened = (uint8_t)bool_or(v, cnt, "bRequiresUnopenedGlass", 0);
            it->auto_remove = (uint8_t)bool_or(v, cnt, "bAutoRemove", 0);
            it->auto_turns = int_or(v, cnt, "AutoRemoveRemainTurn", 0);
            it->draw_rate = int_or(v, cnt, "RandomDrawRate", 0);
            const PkPropVal *hd = pk_uprops_find(v, cnt, "HandCountDrawDecay");
            it->hand_decay = hd ? pk_prop_f32(hd) : 1.0f;
            it->no_fade_finish = (uint8_t)bool_or(v, cnt, "bNoFadeOnMovieFinish", 0);
            prop_text_key(pk_uprops_find(v, cnt, "ItemName"), it->item_name, sizeof(it->item_name));
            obj_pkg(&p.z, pk_uprops_find(v, cnt, "Icon"), it->icon, sizeof(it->icon));
            const PkPropVal *di = pk_uprops_find(v, cnt, "DescriptionImage");
            if (di && !di->zero) soft_pkg(&p.z, di->data, it->desc_image, sizeof(it->desc_image));
            const PkPropVal *ds = pk_uprops_find(v, cnt, "DescriptionImageScale");
            it->desc_scale = ds ? pk_prop_f32(ds) : 1.0f;
            const PkPropVal *rr = pk_uprops_find(v, cnt, "RankRequiredAlcohol");
            const uint8_t *rel_a[4];
            int nr = rr ? pk_prop_array(m->s, rr, rel_a, 4) : 0;
            for (int i = 0; i < nr && i < 4; i++) it->rank_req[it->n_rank_req++] = (int)rd32(rel_a[i]);
            const PkPropVal *sm = pk_uprops_find(v, cnt, "SkillDataMap");
            const uint8_t *mk[4], *mv[4];
            int nm = sm ? pk_prop_map(m->s, sm, mk, mv, 4) : 0;
            for (int i = 0; i < nm && i < 4; i++) {
                uint32_t ni = (uint32_t)rd32(mk[i]);
                const char *kn = ni < p.z.name_count ? p.z.names[ni] : "";
                if (strstr(kn, "::Passive")) {
                    it->has_usable = 1;
                } else if (strstr(kn, "::ActiveSkill")) {
                    it->has_usable = 1;
                    parse_skill_entry(m->s, &p.z, sm->p->kids[1].stype, mv[i], sm->data + sm->size, &it->active, m,
                                      it->eff, it->neff);
                } else if (strstr(kn, "::BuffDebuff")) {
                    PkTrickEff be[4][PKT_MAX_EFF];
                    uint8_t bn[4] = { 0 };
                    parse_skill_entry(m->s, &p.z, sm->p->kids[1].stype, mv[i], sm->data + sm->size, &it->buff, m, be, bn);
                    for (int k = 0; k < bn[0] && k < 2; k++) it->buff_eff[it->nbuff++] = be[0][k];
                }
            }
        }
        pkg_close(&p);
    }
    /* ordena por SkillItemID crescente */
    for (int i = 1; i < m->nskills; i++) {
        PkSkillItem tmp = m->skills[i];
        int j = i - 1;
        while (j >= 0 && m->skills[j].id > tmp.id) { m->skills[j + 1] = m->skills[j]; j--; }
        m->skills[j + 1] = tmp;
    }
    MG_LOG("[MAIN] %d cartas de truque (DA_SkillItemV2_*)", m->nskills);
    return 0;
}

/* indice em fam_skills[]; quem so aparece em FamSkillCombos entra com peso 0 */
static int fam_skill_load(PkMainGame *m, const char *path, float weight, int change_cost, int scaling)
{
    if (!path || !path[0]) return -1;
    for (int i = 0; i < m->nfam_skills; i++)
        if (!strcmp(m->fam_skills[i].path, path)) return i;
    if (m->nfam_skills >= PKM_MAX_FAM_SKILLS) { MG_LOG("[MAIN] regras da Fam demais: %s", path); return -1; }
    Pkg p;
    if (pkg_open(m->ios, path, &p) != 0) return -1;
    int res = -1;
    static PkPropVal v[48];
    int cnt = read_first(m->s, &p, "BCS_FamSkillItemDataAsset", v, 48);
    if (cnt > 0) {
        res = m->nfam_skills;
        PkFamSkillItem *it = &m->fam_skills[m->nfam_skills++];
        memset(it, 0, sizeof(*it));
        snprintf(it->path, sizeof(it->path), "%.127s", path);
        it->weight = weight;
        it->change_cost = change_cost;
        it->scaling = scaling;
        it->enabled = bool_or(v, cnt, "bIsEnabled", 1);
        it->need_special = int_or(v, cnt, "RequiredUnlockedSpecialDrinkCount", 0);
        it->need_fam_pct = int_or(v, cnt, "RequiredFamAlcoholPercent", 0);
        const PkPropVal *rd = pk_uprops_find(v, cnt, "RequiredUnlockedDrinks");
        const uint8_t *rel[4];
        int nrd = rd && !rd->zero ? pk_prop_array(m->s, rd, rel, 4) : 0;
        for (int i = 0; i < nrd && i < 4; i++) {
            char dp[160];
            if (rd->p->kids[0].type == PKP_SOFT_OBJECT) soft_pkg(&p.z, rel[i], dp, sizeof(dp));
            else if (pk_zen_import_package(&p.z, rd32(rel[i]), dp, sizeof(dp)) != 0) dp[0] = 0;
            int d = pk_glass_drink_index(m->gs, dp);
            it->need[it->nneed++] = d >= 0 ? m->gs->drinks[d].id : -1;
        }
        it->id = int_or(v, cnt, "SkillItemID", 0);
        it->cutin_cat = int_or(v, cnt, "CutInCategory", 0);
        prop_text_key(pk_uprops_find(v, cnt, "ItemName"), it->name_key, sizeof(it->name_key));
        obj_pkg(&p.z, pk_uprops_find(v, cnt, "Icon"), it->icon, sizeof(it->icon));
        const PkPropVal *sm = pk_uprops_find(v, cnt, "SkillDataMap");
        if (sm && !sm->zero) {
            const uint8_t *mk[4], *mv[4];
            int nm = pk_prop_map(m->s, sm, mk, mv, 4);
            for (int i = 0; i < nm; i++) {
                PkSkillMapEntry me;
                parse_skill_entry(m->s, &p.z, sm->p->kids[1].stype, mv[i], sm->data + sm->size, &me, NULL, NULL, NULL);
                if (me.desc[0][0]) {
                    snprintf(it->desc_key, sizeof(it->desc_key), "%s", me.desc[0]);
                    break;
                }
            }
        }
        for (uint32_t ei = 0; ei < p.z.export_count && it->neff < PKFR_MAX_EFF; ei++) {
            const char *cn = pk_schema_script_name(m->s, p.z.exports[ei].class_index);
            if (!cn || strcmp(cn, "BCS_SkillEffect_ActivateDirectorAbility_Fam")) continue;
            if (pkt_fam_eff_load(m, &p.z, ei, &it->eff[it->neff]) == 0) it->neff++;
        }
    }
    pkg_close(&p);
    return res;
}

/* TArray<SoftObject BCS_KeyItemDataAsset> -> bits */
static uint32_t key_mask(PkMainGame *m, Pkg *p, const PkPropVal *x)
{
    const uint8_t *el[PK_KEY_MAX];
    char path[160];
    uint32_t r = 0;
    int n = x && !x->zero ? pk_prop_array(m->s, x, el, PK_KEY_MAX) : 0;
    for (int i = 0; i < n && i < PK_KEY_MAX; i++) {
        int k = pk_soul_key_by_path(&m->soul, soft_pkg(&p->z, el[i], path, sizeof(path)));
        if (k >= 0) r |= 1u << k;
        else MG_LOG("[MAIN] chave %s desconhecida", path);
    }
    return r;
}

/* AdvanceCondition, KeyItemsLostOnLevelStart, KeyItemsReturnedOnWin */
static void level_keys_load(PkMainGame *m, Pkg *p, const PkPropVal *v, int cnt)
{
    PkPropVal w[8];
    int n = 0;
    const char *err = NULL;
    const PkPropVal *x = pk_uprops_find(v, cnt, "AdvanceCondition");
    if (x && !x->zero && pk_uprops_read(m->s, x->p->stype, x->data, x->data + x->size, w, 8, &n, &err)) {
        m->adv_enabled = (uint8_t)bool_or(w, n, "bEnabled", 0);
        m->adv_script = (uint8_t)bool_or(w, n, "bRequireScriptApproval", 0);
        m->adv_wins = int_or(w, n, "RequiredLevelWinCount", 0);
        m->adv_keys = key_mask(m, p, pk_uprops_find(w, n, "RequiredKeyItems"));
    }
    m->lost_keys = key_mask(m, p, pk_uprops_find(v, cnt, "KeyItemsLostOnLevelStart"));
    const uint8_t *el[4];
    x = pk_uprops_find(v, cnt, "KeyItemsReturnedOnWin");
    int k = x && !x->zero ? pk_prop_array(m->s, x, el, 4) : 0;
    for (int i = 0; i < k && i < 4; i++) {
        if (!pk_uprops_read(m->s, x->p->kids[0].stype, el[i], x->data + x->size, w, 8, &n, &err)) continue;
        m->ret_keys[m->nret_keys].wins = int_or(w, n, "LevelWinCount", 0);
        m->ret_keys[m->nret_keys++].keys = key_mask(m, p, pk_uprops_find(w, n, "KeyItems"));
    }
}

/* FamSkillCombos, FamSkillComboBaseChance, RandomFamSkillPairCostPercent (ctor 70) */
static void combos_load(PkMainGame *m, Pkg *p, const PkPropVal *v, int cnt)
{
    const PkPropVal *x = pk_uprops_find(v, cnt, "FamSkillComboBaseChance");
    m->combo_chance = x ? pk_prop_f32(x) : 0.0f;
    m->pair_cost_pct = int_or(v, cnt, "RandomFamSkillPairCostPercent", 70);
    x = pk_uprops_find(v, cnt, "FamSkillCombos");
    const uint8_t *el[PKT_MAX_COMBOS];
    int n = x && !x->zero ? pk_prop_array(m->s, x, el, PKT_MAX_COMBOS) : 0;
    for (int i = 0; i < n && i < PKT_MAX_COMBOS; i++) {
        PkPropVal w[8];
        int wc = 0;
        const char *err = NULL;
        char sp[160];
        if (!pk_uprops_read(m->s, x->p->kids[0].stype, el[i], x->data + x->size, w, 8, &wc, &err)) continue;
        PkFamCombo *c = &m->combos[m->ncombos];
        memset(c, 0, sizeof(*c));
        const PkPropVal *y = pk_uprops_find(w, wc, "Weight");
        c->weight = y ? pk_prop_f32(y) : 1.0f;
        c->random_pair = (uint8_t)bool_or(w, wc, "bRandomPair", 0);
        c->cost = int_or(w, wc, "ChangeCost", -1);
        c->scaling = (y = pk_uprops_find(w, wc, "WeightScaling")) && !y->zero ? y->data[0] : 0;
        c->a = c->b = -1;
        if (!c->random_pair) {
            y = pk_uprops_find(w, wc, "SkillItem");
            c->a = y && !y->zero ? fam_skill_load(m, soft_pkg(&p->z, y->data, sp, sizeof(sp)), 0.0f, -1, 0) : -1;
            y = pk_uprops_find(w, wc, "PartnerSkillItem");
            c->b = y && !y->zero ? fam_skill_load(m, soft_pkg(&p->z, y->data, sp, sizeof(sp)), 0.0f, -1, 0) : -1;
            if (c->a < 0 || c->b < 0) { MG_LOG("[MAIN] FamSkillCombos[%d] sem par", i); continue; }
        }
        m->ncombos++;
    }
}

static int level_load(PkMainGame *m, const char *path)
{
    m->ncombos = 0;
    m->combo_chance = 0.0f;
    m->pair_cost_pct = 70;
    Pkg p;
    m->nrounds = 0;
    m->nfam_skills = 0;
    m->search_fam_tex[0] = 0;
    /* BCS_GameLevelDataAsset ctor 0x144de6870: RerollCostBase 10, VictoryCoinMultiplier 2, SoulDropCount 3,
     * UniqueSoulDrawRate 80, SoulSpotCandidates [8, 7, 3, 9] */
    static const uint8_t def_spot[4] = { 8, 7, 3, 9 };
    m->reroll_base = 10;
    m->win_coin_mult = 2;
    m->adv_enabled = m->adv_script = 0;
    m->adv_wins = m->nret_keys = 0;
    m->adv_keys = m->lost_keys = 0;
    memset(&m->soul_ctx, 0, sizeof(m->soul_ctx));
    m->soul_ctx.drop_count = 3;
    m->soul_ctx.unique_rate = 80;
    m->soul_ctx.nspot = 4;
    memcpy(m->soul_ctx.spot, def_spot, 4);
    if (pkg_open(m->ios, path, &p) != 0) return -1;
    static PkPropVal v[64];
    int cnt = read_first(m->s, &p, "BCS_GameLevelDataAsset", v, 64);
    if (cnt > 0) {
        m->reroll_base = int_or(v, cnt, "RerollCostBase", 10);
        m->win_coin_mult = int_or(v, cnt, "VictoryCoinMultiplier", 2);
        m->soul_ctx.drop_count = int_or(v, cnt, "SoulDropCount", 3);
        m->soul_ctx.unique_rate = int_or(v, cnt, "UniqueSoulDrawRate", 80);
        if (pk_uprops_find(v, cnt, "SoulSpotCandidates"))
            MG_LOG("[UNIMPLEMENTED] %s muda SoulSpotCandidates (usa o padrao do ctor)", path);
        level_keys_load(m, &p, v, cnt);
        const PkPropVal *sf = pk_uprops_find(v, cnt, "SearchFamTexture");
        if (sf && !sf->zero) soft_pkg(&p.z, sf->data, m->search_fam_tex, sizeof(m->search_fam_tex));
        m->nbgm = 0;
        m->search_bgm[0] = 0;
        const PkPropVal *sb = pk_uprops_find(v, cnt, "SearchBGM");
        if (sb && !sb->zero) soft_pkg(&p.z, sb->data, m->search_bgm, sizeof(m->search_bgm));
        const PkPropVal *bb = pk_uprops_find(v, cnt, "BattleBGMByAlcohol");
        const uint8_t *bel[6];
        int nb = bb ? pk_prop_array(m->s, bb, bel, 6) : 0;
        for (int i = 0; i < nb && i < 6; i++) {
            PkPropVal bv[4];
            int bc = 0;
            const char *err = NULL;
            if (!pk_uprops_read(m->s, bb->p->kids[0].stype, bel[i], bb->data + bb->size, bv, 4, &bc, &err)) continue;
            const PkPropVal *so = pk_uprops_find(bv, bc, "Sound");
            m->bgm[m->nbgm].min = int_or(bv, bc, "MinAlcohol", 0);
            if (so && !so->zero) soft_pkg(&p.z, so->data, m->bgm[m->nbgm++].path, sizeof(m->bgm[0].path));
        }
        const PkPropVal *r = pk_uprops_find(v, cnt, "Rounds");
        const uint8_t *el[PKM_MAX_ROUNDS];
        int n = r ? pk_prop_array(m->s, r, el, PKM_MAX_ROUNDS) : 0;   /* nivel 5: 99 rodadas */
        if (n > PKM_MAX_ROUNDS) n = PKM_MAX_ROUNDS;
        for (int i = 0; i < n; i++) {
            PkPropVal rv[8];
            int rc = 0;
            const char *err = NULL;
            PkRoundData *d = &m->rounds[m->nrounds];
            memset(d, 0, sizeof(*d));
            if (!pk_uprops_read(m->s, r->p->kids[0].stype, el[i], r->data + r->size, rv, 8, &rc, &err)) continue;
            d->internal_level = int_or(rv, rc, "InternalLevel", 0);
            d->fam_table_level = int_or(rv, rc, "FamTableLevel", 0);
            d->fam_alcohol_max = int_or(rv, rc, "FamAlcoholMax", 0);
            d->reroll_override = int_or(rv, rc, "RerollCostBaseOverride", 0);
            m->nrounds++;
        }
        const PkPropVal *fs = pk_uprops_find(v, cnt, "FamSkillItems");
        const uint8_t *fel[PKM_MAX_FAM_SKILLS];
        int nf = fs ? pk_prop_array(m->s, fs, fel, PKM_MAX_FAM_SKILLS) : 0;
        for (int i = 0; i < nf && i < PKM_MAX_FAM_SKILLS; i++) {
            PkPropVal fv[8];
            int fc = 0;
            const char *err = NULL;
            if (!pk_uprops_read(m->s, fs->p->kids[0].stype, fel[i], fs->data + fs->size, fv, 8, &fc, &err)) continue;
            char sp[160] = { 0 };
            const PkPropVal *si = pk_uprops_find(fv, fc, "SkillItem");
            if (si && !si->zero) soft_pkg(&p.z, si->data, sp, sizeof(sp));
            const PkPropVal *wp = pk_uprops_find(fv, fc, "Weight");
            const PkPropVal *ws = pk_uprops_find(fv, fc, "WeightScaling");
            float w = wp ? pk_prop_f32(wp) : 1.0f;
            int cc = int_or(fv, fc, "ChangeCost", -1);
            if (sp[0]) fam_skill_load(m, sp, w, cc, ws && !ws->zero ? ws->data[0] : 0);
        }
        combos_load(m, &p, v, cnt);
    }
    pkg_close(&p);
    MG_LOG("[MAIN] %s: %d rodadas (1a: Fam max %d, mesa %d), RerollCostBase %d, %d regras da Fam", path, m->nrounds,
           m->nrounds ? m->rounds[0].fam_alcohol_max : 0, m->nrounds ? m->rounds[0].fam_table_level : 0, m->reroll_base,
           m->nfam_skills);
    return m->nrounds ? 0 : -2;
}

/* DA_FamSkillItem_0006 -> 6 */
static int fam_id(const char *path)
{
    const char *u = strrchr(path, '_');
    return u ? atoi(u + 1) : 0;
}

static int rule_load(PkMainGame *m)
{
    Pkg p;
    if (pkg_open(m->ios, RULE_PKG, &p) != 0) return -1;
    static PkPropVal v[128];
    int cnt = read_first(m->s, &p, "BCS_MainGameRuleDataAsset", v, 128);
    if (cnt <= 0) { pkg_close(&p); return -2; }
    /* padroes do ctor 0x144de8049 */
    m->initial_coins = int_or(v, cnt, "InitialCoins", 100);
    m->max_coins = int_or(v, cnt, "MaxCoins", 999);
    m->initial_alcohol_max = int_or(v, cnt, "InitialAlcoholMax", 10);
    m->base_drink_min_rate = int_or(v, cnt, "BaseDrinkMinRate", 60);
    m->weak_special_w = int_or(v, cnt, "WeakSpecialDrinkWeight", 50);
    m->strong_special_w = int_or(v, cnt, "StrongSpecialDrinkWeight", 50);
    m->discard_coin = int_or(v, cnt, "HandDiscardCoinPerCard", 20);     /* 0x144de8142 */
    m->overkill_coin = int_or(v, cnt, "OverkillCoinPerAlcohol", 10);    /* 0x144294f7e */
    m->search_max = int_or(v, cnt, "MaxSearchAvailableCount", 4);
    m->search_div = int_or(v, cnt, "SearchAvailableCountDenominator", 3);   /* 0x144de82b3; o asset muda para 5 */
    m->one_night_max = int_or(v, cnt, "OneNightEndingCount", 3);        /* 0x144de839d */
    m->hard_fam_mult = 1.0f;
    m->hard_ignore = 0;
    for (int i = 0; i < 32; i++) m->hard_combo_mult[i] = 1.0f;
    const PkPropVal *x = pk_uprops_find(v, cnt, "HardModifiers");
    if (x && !x->zero) {
        PkPropVal hv[16];
        int hc = 0;
        const char *err = NULL;
        if (pk_uprops_read(m->s, x->p->stype, x->data, x->data + x->size, hv, 16, &hc, &err)) {
            const PkPropVal *f = pk_uprops_find(hv, hc, "FamAlcoholMaxMultiplier");
            if (f) m->hard_fam_mult = pk_prop_f32(f);
            const uint8_t *hel[8];
            char hp[160];
            f = pk_uprops_find(hv, hc, "FamSkillsIgnoringFamAlcoholCondition");
            int hn = f && !f->zero ? pk_prop_array(m->s, f, hel, 8) : 0;
            for (int i = 0; i < hn && i < 8; i++) m->hard_ignore |= 1u << (fam_id(soft_pkg(&p.z, hel[i], hp, sizeof(hp))) & 31);
            f = pk_uprops_find(hv, hc, "FamSkillComboWeightMultipliers");
            hn = f && !f->zero ? pk_prop_array(m->s, f, hel, 8) : 0;
            for (int i = 0; i < hn && i < 8; i++) {
                PkPropVal mv[4];
                int mc = 0;
                if (!pk_uprops_read(m->s, f->p->kids[0].stype, hel[i], f->data + f->size, mv, 4, &mc, &err)) continue;
                const PkPropVal *a = pk_uprops_find(mv, mc, "SkillItem"), *b = pk_uprops_find(mv, mc, "Multiplier");
                if (a && b && !a->zero) m->hard_combo_mult[fam_id(soft_pkg(&p.z, a->data, hp, sizeof(hp))) & 31] = pk_prop_f32(b);
            }
        }
    }
    const uint8_t *el[16];
    int n;
    x = pk_uprops_find(v, cnt, "EscapeSpecialSouls");
    n = x && !x->zero ? pk_prop_array(m->s, x, el, 4) : 0;
    m->nescape = 0;
    for (int i = 0; i < n && i < 4; i++) {
        char path[160];
        int si = pk_soul_find_asset(&m->soul, soft_pkg(&p.z, el[i], path, sizeof(path)));
        if (si >= 0) m->escape_soul[m->nescape++] = si;
        else MG_LOG("[MAIN] EscapeSpecialSouls: %s fora do catalogo", path);
    }
    x = pk_uprops_find(v, cnt, "InitialUnlockedDrinks");
    n = x ? pk_prop_array(m->s, x, el, 16) : 0;
    m->nunlocked = 0;
    for (int i = 0; i < n; i++) {
        char path[160];
        int d = pk_glass_drink_index(m->gs, soft_pkg(&p.z, el[i], path, sizeof(path)));
        if (d >= 0) m->unlocked[m->nunlocked++] = d;
        else MG_LOG("[MAIN] bebida desbloqueada %s fora do catalogo", path);
    }
    m->ninit_unlocked = m->nunlocked;
    memcpy(m->init_unlocked, m->unlocked, sizeof(m->unlocked));
    x = pk_uprops_find(v, cnt, "DrinkTransformRules");
    n = x ? pk_prop_array(m->s, x, el, 8) : 0;
    m->nrules = 0;
    for (int i = 0; i < n; i++) {
        PkPropVal rv[16];
        int rc = 0;
        const char *err = NULL;
        if (!pk_uprops_read(m->s, x->p->kids[0].stype, el[i], x->data + x->size, rv, 16, &rc, &err)) continue;
        PkDrinkRule *r = &m->rules[m->nrules++];
        memset(r, 0, sizeof(*r));
        const PkPropVal *y;
        r->src_type = (uint8_t)((y = pk_uprops_find(rv, rc, "SourceType")) && !y->zero ? y->data[0] : 0);
        r->src_strong = (uint8_t)((y = pk_uprops_find(rv, rc, "SourceAlcoholType")) && !y->zero ? y->data[0] : 0);
        r->require_unlocked = (uint8_t)((y = pk_uprops_find(rv, rc, "bRequireTargetUnlocked")) ? pk_prop_bool(y) : 0);
        r->rate = int_or(rv, rc, "Rate", 0);
        int si = drink_by_soft(m, &p.z, pk_uprops_find(rv, rc, "SourceDrink"));
        int di = drink_by_soft(m, &p.z, pk_uprops_find(rv, rc, "TargetDrink"));
        r->src = si >= 0 ? m->gs->drinks[si].id : -1;
        r->dst = di >= 0 ? m->gs->drinks[di].id : -1;
    }
    x = pk_uprops_find(v, cnt, "DrinkDeckPatterns");
    n = x ? pk_prop_array(m->s, x, el, 8) : 0;
    m->npat = 0;
    for (int i = 0; i < n; i++) {
        PkPropVal rv[8];
        int rc = 0;
        const char *err = NULL;
        if (!pk_uprops_read(m->s, x->p->kids[0].stype, el[i], x->data + x->size, rv, 8, &rc, &err)) continue;
        PkDeckPattern *d = &m->pat[m->npat++];
        d->strong = int_or(rv, rc, "StrongDrinkCount", 0);
        d->weak = int_or(rv, rc, "WeakDrinkCount", 0);
        d->weight = int_or(rv, rc, "Weight", 0);
    }
    char lvl[160] = "";
    x = pk_uprops_find(v, cnt, "GameLevelDatas");
    n = x ? pk_prop_array(m->s, x, el, 16) : 0;
    int li = m->game_level - 1;
    if (li >= 0 && li < n) soft_pkg(&p.z, el[li], lvl, sizeof(lvl));
    pkg_close(&p);
    MG_LOG("[MAIN] DA_MainGameRule: moedas %d (max %d), %d desbloqueadas, %d regras, %d padroes, MinRate %d, Dificil x%.2f",
           m->initial_coins, m->max_coins, m->nunlocked, m->nrules, m->npat, m->base_drink_min_rate, (double)m->hard_fam_mult);
    if (lvl[0]) level_load(m, lvl);
    return 0;
}

static void trick_destroy(PkMainGame *m);

/* ---------------------------------------------------------------- almas (host do PkSoulSys) */
static int soul_ref(void *u, int kind, const char *path)
{
    PkMainGame *m = (PkMainGame *)u;
    if (kind == PK_REF_DRINK) {
        int d = pk_glass_drink_index(m->gs, path);
        return d >= 0 ? m->gs->drinks[d].id : -1;
    }
    for (int i = 0; i < m->nskills; i++)
        if (!strcmp(m->skills[i].path, path)) return m->skills[i].id;
    return -1;
}

static void soul_unlock_drink(void *u, int id)
{
    PkMainGame *m = (PkMainGame *)u;
    const PkDrinkInfo *d = pk_glass_drink(m->gs, id);
    if (!d) return;
    int di = (int)(d - m->gs->drinks);
    for (int i = 0; i < m->nunlocked; i++)
        if (m->unlocked[i] == di) return;
    if (m->nunlocked >= PKG_MAX_DRINKS) return;
    m->unlocked[m->nunlocked++] = di;
    MG_LOG("[MAIN] UnlockDrink %d (%d desbloqueadas)", id, m->nunlocked);
}

static void soul_rank_up(void *u, int skill_id, int rank)
{
    PkMainGame *m = (PkMainGame *)u;
    int i = pk_maingame_find_skill(m, skill_id);
    if (i < 0 || m->skill_ranks[i] >= rank) return;
    m->skill_ranks[i] = rank > 3 ? 3 : rank;
    MG_LOG("[MAIN] SetSkillRank %d -> %d", skill_id, m->skill_ranks[i]);
}

/* AlcoholMax/HandLimit = nivel do jogador + passivos das almas (+0x248/+0x250) + bonus da rodada (+0x2b8) */
static void refresh_limits(PkMainGame *m)
{
    int mx = m->base_alcohol_max + m->soul.p_alc + m->soul.r_alc + m->tr.alc_max_add;   /* 0x144e07e80 */
    if (mx < 0) mx = 0;
    m->player_alcohol_max = mx - m->tr.max_down < 0 ? 0 : mx - m->tr.max_down;          /* 0x144df16f0 */
    m->hand_limit = m->base_hand_limit + m->soul.p_hand;
}

/* AddBattleXP 0x144e05570: RunAlcoholConsumed vira XP; se o nivel do jogador sobe, o LP sobe com o maximo */
void pk_maingame_add_battle_xp(PkMainGame *m)
{
    int v = m->run_alcohol_consumed;
    m->run_alcohol_consumed = 0;
    if (v <= 0) return;
    m->total_xp += v;
    if (!m->prog || m->prog->nrows <= 0) return;
    PkProgress tmp = *m->prog;
    tmp.total_xp = m->total_xp;
    PkDifficultyPreview pv;
    pk_progress_preview(&tmp, m->hard, &pv);
    m->base_alcohol_max = pv.alcohol_max;
    m->base_hand_limit = pv.hand_limit;
    if (pv.lp > m->lp_max) m->lp += pv.lp - m->lp_max;
    m->lp_max = pv.lp;
    if (m->lp > m->lp_max) m->lp = m->lp_max;
    refresh_limits(m);
}

void pk_maingame_mark(PkMainGame *m, uint32_t flag)
{
    if (m->save_res[PKR_FLAGS] & flag) return;
    m->save_res[PKR_FLAGS] |= flag;
    if (m->host.on_save) m->host.on_save(m->host.user);
}

/* 0x144deb5f0 ApplyCoinGain: floor(valor x CoinGainedMultiplier), so para ganhos */
static int coin_gain(const PkMainGame *m, int v)
{
    float k = m->tr.gain_mult > 0.0f ? m->tr.gain_mult : 1.0f;   /* regra da Fam (+0x3a0) */
    return v > 0 ? (int)floorf((float)v * k * (m->soul.r_coin >= 0.0f ? m->soul.r_coin : 1.0f)) : v;
}

int pk_maingame_init(PkMainGame *m, PkSchema *s, PkIoStore *ios, const PkText *text, PkChobi *chobi, PkGlassSys *gs,
                     const PkMainGameHost *host)
{
    int rc = pk_maingame_init_begin(m, s, ios, text, chobi, gs, host);
    while (rc > 0) rc = pk_maingame_init_step(m);
    return rc;
}

/* carga em partes (1 = falta, 0 = pronto, < 0 = erro): ver pk_glass_init_begin */
int pk_maingame_init_begin(PkMainGame *m, PkSchema *s, PkIoStore *ios, const PkText *text, PkChobi *chobi, PkGlassSys *gs,
                           const PkMainGameHost *host)
{
    uint32_t seed = m->rng;
    memset(m, 0, sizeof(*m));
    m->rng = seed ? seed : 0x2545F491u;
    m->s = s;
    m->ios = ios;
    m->text = text;
    m->chobi = chobi;
    m->gs = gs;
    if (host) m->host = *host;
    m->game_level = 1;   /* sem save (marco 7): nivel 1, rodada 1 */
    m->player_alcohol_max = 15;   /* DT_PlayerLevelStatus linha 1 (0x144e05e50): AlcoholMax 15, TrickCount 0, HandLimit 2 */
    m->hand_limit = 2;
    m->base_alcohol_max = m->player_alcohol_max;
    m->base_hand_limit = m->hand_limit;
    m->reroll_round = -1;
    m->first_trick_id = -1;
    m->turn_tricks = 0;
    m->sel_skill_idx = -1;
    if (!gs || !gs->ndrinks) { MG_LOG("[MAIN] sem catalogo de bebidas"); return -1; }
    return 1;
}

int pk_maingame_init_step(PkMainGame *m)
{
    if (m->ld_stage == 0) {
        if (skills_load(m, 2)) return 1;
        PkSoulHost sh = { m, soul_ref, soul_unlock_drink, soul_rank_up };
        m->ld_stage = pk_soul_init_begin(&m->soul, &sh) > 0 ? 1 : 2;
        if (m->ld_stage == 2) MG_LOG("[SOUL] sem memoria para o catalogo");
        return 1;
    }
    if (m->ld_stage == 1) {
        int rc = pk_soul_init_step(&m->soul, m->s, m->ios, 4);
        if (rc > 0) return 1;
        if (rc < 0) MG_LOG("[SOUL] catalogo vazio");
        m->ld_stage = 2;
        return 1;
    }
    pkt_fam_clear(m);
    m->tr.sug[0] = m->tr.sug[1] = -1;
    if (rule_load(m) != 0) return -2;   /* depois das chaves: o DA_GameLevel cita as chaves */
    m->coins = m->initial_coins;
    m->ok = 1;
    return 0;
}

void pk_maingame_set_ui_host(PkMainGame *m, const PkWHost *whost)
{
    if (!m || !whost) return;
    m->whost = *whost;
    m->has_whost = 1;
}

static void trick_destroy(PkMainGame *m);
static void drink_res_close(PkMainGame *m);
static void draw_card_close(PkMainGame *m);
static void suggest_ui_close(PkMainGame *m);
static void board_ui_close(PkMainGame *m);

void pk_maingame_free(PkMainGame *m)
{
    if (!m) return;
    trick_destroy(m);
    pkt_ui_free(m);
    drink_res_close(m);
    draw_card_close(m);
    suggest_ui_close(m);
    board_ui_close(m);
    pk_growth_close(m);
    pk_ending_close(m);
    if (m->soul.def) pk_soul_free(&m->soul);
}

/* ---------------------------------------------------------------- almas na busca */
void pk_maingame_soul_draw(PkMainGame *m, int win)
{
    PkSoulCtx *c = &m->soul_ctx;
    c->level = m->game_level;
    c->level_wins = m->level_wins;
    c->tips = m->tips_mask;
    c->special_drinks = 0;
    for (int i = 0; i < m->nunlocked; i++) c->special_drinks += m->gs->drinks[m->unlocked[i]].special != 0;
    MG_LOG("[SOUL] sorteio por %s: nivel %d, %d vitoria(s) no nivel, %d bebida(s) especiais", win ? "vitoria" : "derrota",
           c->level, c->level_wins, c->special_drinks);
    m->rng = m->rng * 214013u + 2531011u;
    pk_soul_draw(&m->soul, c, win, (m->rng >> 16) & 0x7fff);   /* semente = rand() */
}

/* 0x144e20da0: clamp(alcool do jogador / divisor + 1, 1, maximo) */
int pk_maingame_search_count(const PkMainGame *m)
{
    int n = (m->search_div > 0 ? m->player_alcohol / m->search_div : 0) + 1;
    if (n > m->search_max) n = m->search_max;
    return n < 1 ? 1 : n;
}

static void add_coin(PkMainGame *m, int d);

int pk_maingame_soul_acquire(PkMainGame *m, int soul)
{
    if (soul < 0 || soul >= m->soul.ndef || !pk_soul_can_acquire(&m->soul, soul, m->coins)) return -1;
    int cost = pk_soul_cost(&m->soul, soul);
    if (cost) add_coin(m, -cost);
    /* 0x144e2b520: truques que a alma liberou ou subiu (fotografia antes/depois, por ID) */
    int was[PKM_MAX_SKILLS];
    for (int i = 0; i < m->nskills; i++) was[i] = pk_maingame_skill_unlocked(m, i) ? pk_maingame_skill_rank(m, i) : -1;
    pk_soul_acquire(&m->soul, soul);
    m->soul_trick = 0;
    for (int i = 0; i < m->nskills; i++) {
        int now = pk_maingame_skill_unlocked(m, i) ? pk_maingame_skill_rank(m, i) : -1;
        if (now <= was[i]) continue;
        MG_LOG("[MAIN] truque %d: nivel %d -> %d", m->skills[i].id, was[i] + 1, now + 1);
        if (!m->soul_trick) m->soul_trick = m->skills[i].id;
    }
    for (int i = 0; i < PK_SOUL_SPOTS; i++) if (m->soul.assign[i] == soul + 1) m->soul.assign[i] = 0;   /* pk_resume.h */
    refresh_limits(m);
    if (m->host.on_save) m->host.on_save(m->host.user);
    return 0;
}

const char *pk_maingame_soul_text(const PkMainGame *m, int soul, int which)
{
    if (!m || soul < 0 || soul >= m->soul.ndef) return "";
    const PkSoulDef *d = &m->soul.def[soul];
    return which == 0 ? d->name : which == 1 ? d->sub : which == 2 ? d->desc : d->accept;
}

uint32_t pk_maingame_key_spots(const PkMainGame *m)
{
    uint32_t r = 0;
    for (int k = 0; m && k < m->soul.nkey; k++)
        if ((m->soul.owned >> k & 1u) && m->soul.key[k].spot > 0 && m->soul.key[k].spot < 32) r |= 1u << m->soul.key[k].spot;
    return r;
}

/* 0x144e7f7f0: as mesmas contas do menu de pausa (0x144e60f20) */
int pk_maingame_soul_result(PkMainGame *m, PkSoulResult *o)
{
    memset(o, 0, sizeof(*o));
    if (!m) return -1;
    int hand = 0, base = m->player_alcohol_max;
    if (m->prog && m->prog->nrows > 0) {
        int lv = pk_progress_level_for_xp(m->prog, m->total_xp, m->hard);
        if (lv > m->prog->nrows) lv = m->prog->nrows;
        if (lv < 1) lv = 1;
        hand = m->prog->rows[lv - 1].trick_count;
        base = m->prog->rows[lv - 1].alcohol_max;
    }
    o->alc = m->player_alcohol_max;
    o->alc_bonus = m->player_alcohol_max - base;
    o->lp = m->lp;
    o->hand = hand < 0 ? 0 : hand > 5 ? 5 : hand;
    o->limit = m->hand_limit;
    o->limit_bonus = m->hand_limit - m->base_hand_limit;
    for (int i = 0; i < m->soul.nrecent && o->nicon < 5; i++) {
        const PkSoulDef *d = &m->soul.def[m->soul.recent[i]];
        o->icon[o->nicon++] = d->menu_icon[0] ? d->menu_icon : d->icon;
    }
    o->mg = (void *)m;
    o->skill = m->soul_trick;
    return 0;
}

void pk_maingame_input(PkMainGame *m, int dir, int confirm, int cancel, int tap, float tx, float ty)
{
    if (!m) return;
    m->in_dir = dir;
    m->in_confirm = confirm;
    m->in_cancel = cancel;
    m->in_tap = tap;
    m->in_tx = tx;
    m->in_ty = ty;
}

/* Habilidades dadas pelo BP_Player_Search (2437) ao entrar na busca sem EventScene (assets_test/ga):
 * StartFromLose: DecreaseLP (0x144d1d880: limita a 0..MaxLP), DecreseFamAlcohol = trunc(alcool * 0,1), AsyncSaveData.
 * StartFromWin: SetCurrentAlcohol(0); AdvanceClearedRoundIndex e o save ja foram feitos em st_bust_bartender. */
static void save_now(PkMainGame *m)
{
    if (m->host.on_save) m->host.on_save(m->host.user);
}

void pk_maingame_search_start(PkMainGame *m, int won)
{
    if (!m) return;
    m->bar_pending = m->bar_bonus = 0;   /* fim da fase do jogo principal (0x144defcc0) */
    if (won) {
        m->fam_alcohol = m->fam_alcohol_carry = 0;
        save_now(m);   /* StartFromWin (45): AsyncSaveData */
        return;
    }
    pk_trophy_unlock(33);   /* TOILET_SEARCH 0x144e200f0 */
    if (m->lp > 0) m->lp--;
    m->fam_alcohol = m->fam_alcohol_carry = m->fam_alcohol / 10;
    MG_LOG("[MAIN] StartFromLose: LP %d/%d, alcool da Fam %d", m->lp, m->lp_max, m->fam_alcohol);
    if (m->host.on_save) m->host.on_save(m->host.user);
}

int pk_maingame_camera_mode(const PkMainGame *m) { return !m ? PKM_CAM_FAR : m->win_cam_t > 0.0f ? PKM_CAM_WATCH_BOARD : m->cam_mode; }

int pk_maingame_has_dialogue_ui(const PkMainGame *m)
{
    return m && m->trick && (m->trick->has_ws || m->trick->has_run);
}

int pk_maingame_find_skill(const PkMainGame *m, int skill_id)
{
    if (!m) return -1;
    for (int i = 0; i < m->nskills; i++)
        if (m->skills[i].id == skill_id) return i;
    return -1;
}

int pk_maingame_add_card(PkMainGame *m, int skill_id)
{
    int idx = pk_maingame_find_skill(m, skill_id);
    if (idx < 0 || m->nhand >= PKM_MAX_HAND) return -1;
    PkHandCard *c = &m->hand[m->nhand++];
    memset(c, 0, sizeof(*c));
    c->skill_idx = idx;
    c->remain = m->skills[idx].auto_turns;
    return 0;
}

void pk_maingame_clear_cards(PkMainGame *m)
{
    if (m) m->nhand = 0;
}

/* ---------------------------------------------------------------- BCS_MainGameSubsystem */
static int dr_alc(const PkMainGame *m, int d) { return m->gs->drinks[d].alcohol; }
static int dr_id(const PkMainGame *m, int d) { return m->gs->drinks[d].id; }
static int is_unlocked(const PkMainGame *m, int id)
{
    for (int i = 0; i < m->nunlocked; i++)
        if (dr_id(m, m->unlocked[i]) == id) return 1;
    return 0;
}

/* 0x144dea0f0: Alcohol decrescente, empate DrinkID crescente */
static void sort_drinks(const PkMainGame *m, int *a, int n)
{
    for (int i = 1; i < n; i++) {
        int x = a[i], j = i - 1;
        while (j >= 0 && (dr_alc(m, a[j]) < dr_alc(m, x) || (dr_alc(m, a[j]) == dr_alc(m, x) && dr_id(m, a[j]) > dr_id(m, x)))) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = x;
    }
}

/* 0x144dee180: com AllowedAlcohols vale so a lista; sem, o grupo (forte = Alcohol original > 3) */
static int draw_ok(const PkFamEff *mod, int raw, int strong)
{
    if (!mod || !mod->nallow) return (raw > 3) == strong;
    for (int i = 0; i < mod->nallow; i++)
        if (mod->allow[i] == raw) return 1;
    return 0;
}

/* 0x144def8c0: uma carta do grupo */
static int pick_drink(PkMainGame *m, int strong)
{
    const PkFamEff *mod = pkt_fam_eff(m, PKFR_DRAW_MOD);
    if (!mod) mod = pkt_fam_eff(m, PKFR_ASTAKILA);
    int norm[PKG_MAX_DRINKS], spec[PKG_MAX_DRINKS], nn = 0, ns = 0;
    float w[PKG_MAX_DRINKS], wsum = 0.0f;
    for (int i = 0; i < m->nunlocked; i++) {
        int d = m->unlocked[i];
        int raw = pkt_raw_alcohol(m, d);
        if (!draw_ok(mod, raw, strong)) continue;
        if (m->gs->drinks[d].special) {
            int dup = 0;
            for (int k = 0; k < ns; k++) dup |= dr_id(m, spec[k]) == dr_id(m, d);
            if (!dup) {
                /* peso = Weak/StrongSpecialDrinkWeight x multiplicador das almas (0x144e2e120, 0x144deeba1) */
                w[ns] = (mod ? mod->special_mult : 1.0f) * (float)(raw < 4 ? m->weak_special_w : m->strong_special_w) *
                        pk_soul_drink_mult(&m->soul, dr_id(m, d));
                wsum += w[ns];
                spec[ns++] = d;
            }
        } else {
            norm[nn++] = d;
        }
    }
    for (int i = 0; mod && i < mod->ntemp && nn < PKG_MAX_DRINKS; i++) {   /* TemporarilyDrawableDrinks */
        int d = mod->temp[i], dup = 0;
        for (int k = 0; k < nn; k++) dup |= norm[k] == d;
        if (!dup && draw_ok(mod, pkt_raw_alcohol(m, d), strong)) norm[nn++] = d;
    }
    int pick;
    if (!nn && !ns) return -1;
    if (!ns) {
        pick = norm[rand_range(m, 0, nn - 1)];
    } else if (nn && (float)urand(m) * 0.0030518509447574615f < (mod && mod->ignore_min_rate ? 0.0f : (float)m->base_drink_min_rate)) {
        pick = norm[rand_range(m, 0, nn - 1)];
    } else if (wsum > 0.0f) {
        /* 0x144df3c80: sorteio por peso */
        float r = (float)urand(m) * 3.0518509447574615e-05f * wsum;
        pick = spec[ns - 1];
        for (int k = 0; k < ns; k++) {
            if (w[k] <= 0.0f) continue;
            if (r < w[k]) { pick = spec[k]; break; }
            r -= w[k];
        }
    } else {
        pick = spec[rand_range(m, 0, ns - 1)];
    }
    /* 0x144deb6c0: transformacao (regra da Fam +0x3b0; depois as do DA_MainGameRule) */
    int nmod = mod ? mod->nrules : 0;
    for (int i = 0; i < nmod + m->nrules; i++) {
        PkDrinkRule fr;
        const PkDrinkRule *r = &m->rules[i - nmod];
        if (i < nmod) {
            fr.src_type = mod->rule[i].src_type;
            fr.src_strong = mod->rule[i].src_strong;
            fr.require_unlocked = mod->rule[i].require_unlocked;
            fr.src = mod->rule[i].src;
            fr.dst = mod->rule[i].dst;
            fr.rate = mod->rule[i].rate;
            r = &fr;
        }
        if (r->dst < 0 || r->dst == dr_id(m, pick)) continue;
        if (r->src_type == 0) { if (r->src < 0 || r->src != dr_id(m, pick)) continue; }
        else if (r->src_type == 1) { if (r->src_strong != (mod && mod->nallow ? pkt_raw_alcohol(m, pick) > 3 : strong)) continue; }
        else if (r->src_type != 2) continue;
        const PkDrinkInfo *t = pk_glass_drink(m->gs, r->dst);
        if (!t || (mod && mod->nallow && !draw_ok(mod, pkt_raw_alcohol(m, (int)(t - m->gs->drinks)), 0))) continue;
        /* alvo nao desbloqueado: so vale sem bRequireTargetUnlocked (o conjunto +0x408 vem do save = vazio) */
        if (!is_unlocked(m, r->dst) && r->require_unlocked) continue;
        if (r->rate > 0 && rand_pct(m) < r->rate) {
            MG_LOG("[MAIN] bebida %d virou %d (regra %d, %d%%)", dr_id(m, pick), r->dst, i, r->rate);
            return (int)(t - m->gs->drinks);
        }
    }
    return pick;
}

static void setup_deck(PkMainGame *m)
{
    m->ndeck = 0;
    int tot = 0, ns = 3, nw = 0, rnd = 0;
    for (int i = 0; i < m->npat; i++)
        if (m->pat[i].strong + m->pat[i].weak > 0 && m->pat[i].weight > 0) tot += m->pat[i].weight;
    if (tot > 0) {
        int r = rand_range(m, 1, tot), acc = 0;
        for (int i = 0; i < m->npat; i++) {
            if (m->pat[i].strong + m->pat[i].weak <= 0 || m->pat[i].weight <= 0) continue;
            acc += m->pat[i].weight;
            ns = m->pat[i].strong;
            nw = m->pat[i].weak;
            if (r <= acc) break;
        }
    } else {
        rnd = 1;   /* sem padrao: 3 cartas, cada uma forte com 50% (constante 0x146952cb8 = 2/32767) */
    }
    for (int i = 0; i < (rnd ? 3 : ns + nw) && m->ndeck < 8; i++) {
        int strong = rnd ? ((int)((float)urand(m) * 6.103701889514923e-05f) >= 1 ? 0 : 1) : i < ns;
        int d = pick_drink(m, strong);
        if (d >= 0) m->deck[m->ndeck++] = d;
    }
    sort_drinks(m, m->deck, m->ndeck);
    char b[96];
    int k = 0;
    for (int i = 0; i < m->ndeck; i++) k += snprintf(b + k, sizeof(b) - (size_t)k, " %d(%d)", dr_id(m, m->deck[i]), dr_alc(m, m->deck[i]));
    MG_LOG("[MAIN] SetupDrinkDeck: %d fortes + %d fracas ->%s", ns, nw, m->ndeck ? b : " vazio");
}

static void add_coin(PkMainGame *m, int d)
{
    long v = (long)m->coins + d;
    if (v > m->max_coins) v = m->max_coins;
    if (v < 0) v = 0;
    int old = m->coins;
    m->coins = (int)v;
    MG_LOG("[MAIN] moedas %+d -> %d", d, m->coins);
    pk_trophy_coins(old, m->coins);
    if (m->hud && old != m->coins) pk_hud_coin_changed(m->hud, old, m->coins);   /* OnCoinChanged -> WB_Coin */
}

static int calc_bonus_parts(const PkMainGame *m, int *o_sum, int *o_spec, int *o_same)
{
    int sum = 0, spec = 0, same = 0;
    for (int i = 0; i < m->ndeck; i++) {
        int d = m->deck[i], c = 0;
        sum += dr_alc(m, d);
        spec += m->gs->drinks[d].special != 0;
        for (int k = 0; k < m->ndeck; k++) c += dr_alc(m, m->deck[k]) == dr_alc(m, d);
        if (c > same) same = c;
    }
    int b = sum + spec * 5;
    if (same == 2) b = (int)((double)b * 1.5);
    else if (same == 3) b *= 2;
    if (b < 0) b = 0;
    if (o_sum) *o_sum = sum;
    if (o_spec) *o_spec = spec;
    if (o_same) *o_same = same;
    return coin_gain(m, b);   /* 0x144decde0 */
}

static int calc_bonus(const PkMainGame *m)
{
    int sum, spec, same, b = calc_bonus_parts(m, &sum, &spec, &same);
    MG_LOG("[MAIN] CalcDrinkDeckBonus: soma %d, especiais %d, iguais %d -> %d", sum, spec, same, b);
    return b;
}

/* GA: Create(WB_MainGame_DrinkDeckBonus) + AddToPlayerScreen; o Construct dele chama CalcDrinkDeckBonus */
static void bonus_open(PkMainGame *m)
{
    int sum, spec, same, b = calc_bonus_parts(m, &sum, &spec, &same);
    if (m->hud) pk_hud_bonus_open(m->hud, sum, spec, same, b);
}

static const char *loc(const PkMainGame *m, const char *key);

static const char *rule_names(const PkMainGame *m, char *b, size_t cap)
{
    int i = m->tr.fam[0], j = m->tr.fam[1];
    if (i < 0) return NULL;
    snprintf(b, cap, j >= 0 ? "%s\n%s" : "%s", loc(m, m->fam_skills[i].name_key), j >= 0 ? loc(m, m->fam_skills[j].name_key) : "");
    return b;
}

/* CurrentFamRule.Start In: ItemName da regra ativa (CurrentFamSkill) */
static void fam_rule_in(PkMainGame *m)
{
    if (!m->hud) return;
    char b[160];
    pk_hud_rule_in(m->hud, rule_names(m, b, sizeof(b)));
}

/* RoundTurnCount.FadeIn + CurrentFamRule.Start In (1437) */
static void round_banner_in(PkMainGame *m)
{
    if (m->hud) pk_hud_round_in(m->hud, m->round_index, m->game_level, m->current_turn);
    fam_rule_in(m);
}

static const PkRoundData *round_data(const PkMainGame *m, int round)
{
    if (!m->nrounds) return NULL;
    int i = round - 1;
    if (i > m->nrounds - 1) i = m->nrounds - 1;
    if (i < 0) i = 0;
    return &m->rounds[i];
}

static int reroll_cost(PkMainGame *m, int count)
{
    if (count < 0) count = 0;
    if (m->reroll_round != m->round_index || count < m->reroll_start) {
        m->reroll_round = m->round_index;
        m->reroll_start = count;
    }
    const PkRoundData *r = round_data(m, m->round_index);
    int base = r && r->reroll_override > 0 ? r->reroll_override : m->reroll_base;
    int n = count - m->reroll_start - pk_soul_free_changes(&m->soul);   /* 0x144df0c30 */
    if (n < 0) n = 0;
    float mult = m->cost_coin_mult > 0.0f ? m->cost_coin_mult : 1.0f;
    return (int)floorf((float)(n * (base < 0 ? 0 : base)) * mult + 0.5f);
}

static int fam_alcohol_max(const PkMainGame *m)
{
    const PkRoundData *r = round_data(m, m->round_index);
    if (!r) return 12;
    float f = m->hard ? m->hard_fam_mult : 1.0f;
    float x = f * (float)r->fam_alcohol_max;   /* FMath::RoundToInt */
    int v = (int)floorf(x + 0.5f);
    return v < 1 ? 1 : v;
}

/* ---------------------------------------------------------------- regras de truques (0x144dcfc10 / 0x144dce5f0 / 0x144ded680) */

static void se(PkMainGame *m, const char *name)
{
    if (m->host.se) m->host.se(m->host.user, name);
}

static const char *loc(const PkMainGame *m, const char *key)
{
    if (!key || !key[0]) return "";
    const char *t = m->text ? pk_text_get(m->text, key) : NULL;
    return t ? t : key;
}

/* 0x144dcfc10: vetor de alcool requerido para ranks 0..3 */
static void trick_rank_reqs(const PkMainGame *m, const PkSkillItem *it, int out[4])
{
    int amax = m->player_alcohol_max;
    if (it->n_rank_req > 0) {
        for (int r = 0; r < 4; r++) {
            int idx = it->n_rank_req - 1 < r ? it->n_rank_req - 1 : r;
            int v = it->rank_req[idx];
            if (it->rank_req_mode == 1) v = amax < 1 ? 0 : (v + amax < 0 ? 0 : v + amax);
            if (v < 0) v = 0;
            if (r > 0 && v < out[r - 1]) v = out[r - 1];
            out[r] = v;
        }
        return;
    }
    int v = it->req_alcohol;
    if (it->req_is_pct) v = amax > 0 ? (int)ceilf((float)amax * 0.01f * (float)v) : 0;
    for (int r = 0; r < 4; r++) out[r] = v;
}

static void trick_eff_reqs(const PkMainGame *m, const PkSkillItem *it, int out[4]);

/* 0x144e63b80: na lista de truques o alcool ja vem com os modificadores (0x144dce9d0: almas, cartas) */
void pk_maingame_skill_rank_reqs(const PkMainGame *m, int si, int out[4])
{
    trick_eff_reqs(m, &m->skills[si], out);
}

int pk_maingame_skill_unlocked(const PkMainGame *m, int si)
{
    if (si < 0 || si >= m->nskills) return 0;
    const char *path = m->skills[si].path;
    for (int i = 0; i < m->nunlocked; i++) {
        const PkDrinkInfo *d = &m->gs->drinks[m->unlocked[i]];
        if (!strcmp(d->add_special, path)) return 1;
        for (int k = 0; k < d->n_add_skill; k++)
            if (!strcmp(d->add_skill[k], path)) return 1;
    }
    /* 0x144e07360 soma as cartas citadas por essas cartas (6, 9, 10 -> 1; 7 -> 101..104): nao muda as da lista (1..10),
     * porque toda bebida ja da a 1 */
    return 0;
}

int pk_maingame_skill_rank(const PkMainGame *m, int si)
{
    int r = m->skill_ranks[si];
    return r < 0 ? 0 : r > 3 ? 3 : r;
}

int pk_maingame_skill_rank_new(const PkMainGame *m, int si, int rank)
{
    return pk_maingame_skill_unlocked(m, si) && rank <= m->skill_ranks[si] && rank + 1 > m->skill_seen[si];
}

int pk_maingame_skill_new(const PkMainGame *m, int si)
{
    return pk_maingame_skill_rank_new(m, si, m->skill_ranks[si]);
}

void pk_maingame_skill_mark_seen(PkMainGame *m, int si)
{
    if (pk_maingame_skill_new(m, si)) m->skill_seen[si] = m->skill_ranks[si] + 1;
}

int pk_maingame_any_new_skill(const PkMainGame *m)
{
    for (int i = 0; i < m->nskills; i++)
        if (pk_maingame_skill_new(m, i)) return 1;
    return 0;
}

/* exigencia com o RequiredAlcoholOffset da rodada (0x144dce9d0) e a regra da Fam (RequiredAlcoholMultiplier/Addition) */
static void trick_eff_reqs(const PkMainGame *m, const PkSkillItem *it, int out[4])
{
    trick_rank_reqs(m, it, out);
    for (int r = 0; r < 4; r++) {
        int v = (int)((float)out[r] * m->tr.req_mult) + m->tr.req_add + m->soul.r_off;
        out[r] = v < 0 ? 0 : v;
    }
}

/* 0x144dce5f0: GetEffectiveTrickRank */
static int trick_eff_rank(const PkMainGame *m, int skill_idx)
{
    if (skill_idx < 0 || skill_idx >= m->nskills) return 0;
    const PkSkillItem *it = &m->skills[skill_idx];
    int req[4];
    trick_eff_reqs(m, it, req);
    int r = m->skill_ranks[skill_idx];
    if (r > 3) r = 3;
    if (r < 0) r = 0;
    while (r > 0 && req[r] > m->player_alcohol) r--;
    return r;
}

/* 0x144dce860: GetEffectiveTrickRequiredAlcohol */
static int trick_eff_req_alcohol(const PkMainGame *m, int skill_idx)
{
    if (skill_idx < 0 || skill_idx >= m->nskills) return 0;
    int req[4];
    trick_eff_reqs(m, &m->skills[skill_idx], req);
    return req[trick_eff_rank(m, skill_idx)];
}

/* 0x144df1b70: GetTrickUseCoinCost (multiplicadores 1 sem almas) */
static int trick_coin_cost(const PkMainGame *m)
{
    return m->trick_coin_cost > 0 ? (int)floorf((float)m->trick_coin_cost * m->cost_coin_mult) : 0;
}

/* 0x144ded680: BCS_MainGameSubsystem::CanUseTrick */
static int can_use_trick(const PkMainGame *m, const PkHandCard *hc, int *out_reason)
{
    int reason = 0;
    if (!hc || hc->skill_idx < 0 || hc->skill_idx >= m->nskills) {
        reason = 1;
    } else {
        const PkSkillItem *it = &m->skills[hc->skill_idx];
        if (!it->can_select) {
            reason = 2;
        } else if (hc->sealed) {
            reason = 7;
        } else {
            if (it->req_unopened && m->gs && m->gs->n > 0) {
                int unop = 0;
                for (int i = 0; i < m->gs->n; i++)
                    if (m->gs->g[i].alive && !m->gs->g[i].opened) unop++;
                if (unop == 0) reason = 8;
            }
            if (reason == 0) {
                int req[4];
                trick_eff_reqs(m, it, req);
                if (m->player_alcohol < req[0]) reason = 3;
            }
            if (reason == 0 && m->forbid_trick_below_fam && m->fam_alcohol > m->player_alcohol) reason = 4;
            if (reason == 0 && m->only_same_trick && m->first_trick_id != -1 && it->id != m->first_trick_id) reason = 5;
            if (reason == 0) {
                int cost = trick_coin_cost(m);
                if (cost > 0 && m->coins < cost) reason = 6;
            }
        }
    }
    if (out_reason) *out_reason = reason;
    return reason == 0;
}

/* IsCanRunSkill? (GA_MainGameState_SelectTrickCard kismet) */
static int can_run_any_skill(const PkMainGame *m)
{
    for (int i = 0; i < m->nhand; i++)
        if (can_use_trick(m, &m->hand[i], NULL)) return 1;
    return 0;
}

/* ---------------------------------------------------------------- UI de truques (WB_MainGame_BeforeStart_V2 / RunSkill) */

static int node_hit(const PkWNode *n, float x, float y)
{
    return n && n->aw > 0.0f && n->ah > 0.0f && x >= n->ax && x < n->ax + n->aw && y >= n->ay && y < n->ay + n->ah;
}

static PkTrickUi *trick_ensure(PkMainGame *m)
{
    if (!m->trick) {
        m->trick = (PkTrickUi *)calloc(1, sizeof(PkTrickUi));
        if (m->trick) { m->trick->focus = -1; m->trick->ev_selected = -1; }
    }
    return m->trick;
}

static void trick_close_cards(PkMainGame *m)
{
    PkTrickUi *u = m->trick;
    if (!u || !u->has_ws) return;
    if (m->chobi) pk_chobi_remove_view(m->chobi, &u->ws);
    pk_widget_free(&u->ws);
    memset(&u->ws, 0, sizeof(u->ws));
    u->has_ws = 0;
    u->ncards = 0;
    u->focus = -1;
    free(u->burn_px);
    u->burn_px = NULL;
    u->burn_rows = u->burning = 0;
}

static void trick_close_run(PkMainGame *m)
{
    PkTrickUi *u = m->trick;
    if (!u || !u->has_run) return;
    if (m->chobi) pk_chobi_remove_view(m->chobi, &u->run_ws);
    if (u->run_has_video && m->host.skill_video) m->host.skill_video(m->host.user, NULL);
    pk_widget_free(&u->run_ws);
    memset(&u->run_ws, 0, sizeof(u->run_ws));
    u->has_run = 0;
    u->run_has_video = 0;
}

static void trick_close_frame(PkMainGame *m)
{
    PkTrickUi *u = m->trick;
    if (!u || !u->has_frame) return;
    pk_widget_free(&u->frame_ws);
    memset(&u->frame_ws, 0, sizeof(u->frame_ws));
    u->has_frame = 0;
}

static void trick_destroy(PkMainGame *m)
{
    if (!m->trick) return;
    trick_close_cards(m);
    trick_close_run(m);
    trick_close_frame(m);
    free(m->trick);
    m->trick = NULL;
}

static void trick_fade_out_frame(PkMainGame *m)
{
    PkTrickUi *u = m->trick;
    if (!u || !u->has_frame || u->after_out_on) return;
    if (u->after_out_ok) {
        u->after_out_on = 1;
        u->after_out_t = 0.0f;
        pk_widget_anim_apply(&u->after_out, 0.0f);
        pk_widget_layout(&u->frame_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    } else {
        trick_close_frame(m);
    }
}

static void trick_open_after_frame(PkMainGame *m)
{
    if (!m->has_whost) return;
    PkTrickUi *u = trick_ensure(m);
    if (!u) return;
    trick_close_frame(m);
    if (pk_widget_init(&u->frame_ws, m->s, m->ios, m->text, &m->whost) != 0 ||
        pk_widget_load(&u->frame_ws, FRAME_PKG) != 0) {
        pk_widget_free(&u->frame_ws);
        return;
    }
    u->has_frame = 1;
    u->after_out_ok = pk_widget_anim_load(&u->frame_ws, "FadeOut", &u->after_out) == 0;
    u->after_out_on = 0;
    /* bAutoPlayFadeIn = false (kismet 1389): quadro ja aberto */
    pk_widget_layout(&u->frame_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static void trick_obi_set(PkTrickUi *u, int focus)
{
    if (u->obi[0]) pk_widget_set_brush_texture(&u->ws, u->obi[0], focus ? OBI_FOC_1 : OBI_NORM_1, 0.0f, 0.0f);
    if (u->obi[1]) pk_widget_set_brush_texture(&u->ws, u->obi[1], focus ? OBI_FOC_2 : OBI_NORM_2, 0.0f, 0.0f);
}

/* WB_CommonDialogue.Change By SkillItem (kismet 30..3378) + WB_BeforeStart_V2.OnFocused_Event (kismet 2317..3220) */
static int  trick_discard_input(PkMainGame *m, PkTrickUi *u, float dt);
static void trick_discard_place(PkTrickUi *u);
static void trick_dlg_show(PkMainGame *m, PkTrickUi *u, const PkHandCard *hc)
{
    if (!u->dlg || !hc || hc->face_down) {
        if (u->dlg) u->dlg->vis = VIS_COLLAPSED;
        return;
    }
    const PkSkillItem *it = &m->skills[hc->skill_idx];
    const PkSkillMapEntry *me = it->auto_remove && it->buff.present ? &it->buff : &it->active;
    int reason = 0;
    can_use_trick(m, hc, &reason);
    int rank = trick_eff_rank(m, hc->skill_idx);
    int req = trick_eff_req_alcohol(m, hc->skill_idx);
    int cost = trick_coin_cost(m);

    se(m, "OpenInfoPanel");
    if (u->dlg_obi) pk_widget_set_brush_texture(&u->ws, u->dlg_obi, DLG_OBI_TRICK, 0.0f, 0.0f);
    if (u->t_main) {
        u->t_main->color[0] = 0.0f; u->t_main->color[1] = 1.0f;
        u->t_main->color[2] = 0.304987f; u->t_main->color[3] = 1.0f;
    }
    if (u->t_type) pk_widget_set_text(&u->ws, u->t_type, loc(m, "SYS_05BTN_ING_020"));
    if (u->t_head) {
        static const char *const k_rk[4] = { "SYS_00TRK_00_01", "SYS_00TRK_00_02", "SYS_00TRK_00_03", "SYS_00TRK_00_04" };
        const char *nm = loc(m, me->skill_name[0] ? me->skill_name : it->item_name);
        if (!it->has_usable) {
            pk_widget_set_text(&u->ws, u->t_head, nm);
        } else {
            char head[256];
            snprintf(head, sizeof(head), "%s %s", nm, loc(m, k_rk[rank & 3]));
            pk_widget_set_text(&u->ws, u->t_head, head);
        }
    }
    const char *dk = me->desc[rank][0] ? me->desc[rank] : me->desc[0];
    const char *desc = loc(m, dk);
    if (u->t_main) pk_widget_set_text(&u->ws, u->t_main, desc);
    if (u->sb_main) {
        /* ApplyMainTextHeight (kismet 208..511): >= 3 linhas -> HeightOverride 80, senao 100 */
        int lines = 1;
        for (const char *q = desc; *q; q++)
            if (*q == '\n' && q[1] != 0) lines++;
        u->sb_main->ho = lines >= 3 ? 80.0f : 100.0f;
    }
    if (u->t_need1) {
        char nb[32];
        snprintf(nb, sizeof(nb), " : %d", req);
        pk_widget_set_text(&u->ws, u->t_need1, nb);
    }
    float c = reason == 0 ? 1.0f : (reason == 3 ? 0.5f : 0.2f);
    u->dlg->color[0] = u->dlg->color[1] = u->dlg->color[2] = c;
    u->dlg->color[3] = 1.0f;
    float rcol[4] = { 1.0f, reason == 3 ? 0.0f : 1.0f, reason == 3 ? 0.0f : 1.0f, 1.0f };
    if (u->t_need0) memcpy(u->t_need0->color, rcol, sizeof(rcol));
    if (u->t_need1) memcpy(u->t_need1->color, rcol, sizeof(rcol));
    if (u->sw_bot) {
        u->sw_bot->vis = VIS_VISIBLE;
        u->sw_bot->active = (reason >= 4 && reason <= 8) ? 1 : 0;
    }
    if (u->t_cost) {
        char cb[16];
        snprintf(cb, sizeof(cb), "%d", cost);
        pk_widget_set_text(&u->ws, u->t_cost, cb);
    }
    if (u->hb_cost) u->hb_cost->vis = (cost != 0 && it->has_usable) ? VIS_SELF_HTI : VIS_COLLAPSED;
    u->dlg->vis = VIS_HTI;
    if (u->dlg_in_ok) {
        u->dlg_in_on = 1;
        u->dlg_in_t = 0.0f;
        pk_widget_anim_apply(&u->dlg_in, 0.0f);
    }
}

static void trick_card_play(PkTrickUi *u, int idx, int anim)
{
    if (idx < 0 || idx >= u->ncards || !u->c_ok[idx][anim]) return;
    u->c_cur[idx] = anim;
    u->c_t[idx] = 0.0f;
    pk_widget_anim_apply(&u->c_anim[idx][anim], 0.0f);
}

static void trick_set_focus(PkMainGame *m, PkTrickUi *u, int next)
{
    if (next == u->focus || next < 0 || next > u->ncards) return;
    /* desfoca o anterior */
    if (u->focus >= 0 && u->focus < u->ncards) {
        int old = u->focus;
        trick_card_play(u, old, 2);   /* UnFocus */
        if (u->card_nav[old]) {
            u->card_nav[old]->rt_t[0] = u->card_nav[old]->rt_t[1] = 0.0f;
            u->card_nav[old]->rt_s[0] = u->card_nav[old]->rt_s[1] = 1.0f;
            u->card_nav[old]->hovered = 0;
        }
        if (u->dlg) u->dlg->vis = VIS_COLLAPSED;
    } else if (u->focus == u->ncards) {
        if (u->hand_nav) u->hand_nav->hovered = 0;
        trick_obi_set(u, 0);
        if (u->h_focus_ok) {
            if (!u->h_focus_on) u->h_focus_t = u->h_focus.length;
            u->h_focus_on = 1;
            u->h_focus_dir = -1;
            pk_widget_anim_apply(&u->h_focus, u->h_focus_t);
        }
    }
    u->focus = next;
    /* foca o novo */
    if (next < u->ncards) {
        trick_card_play(u, next, 1);   /* Focus */
        if (u->card_nav[next]) {
            u->card_nav[next]->rt_t[0] = 0.0f;
            u->card_nav[next]->rt_t[1] = -25.0f;
            u->card_nav[next]->rt_s[0] = 1.0f;
            u->card_nav[next]->rt_s[1] = 1.125f;
            u->card_nav[next]->hovered = 1;
        }
        if (!u->no_dlg) trick_dlg_show(m, u, &m->hand[next]);
    } else {
        if (u->hand_nav) u->hand_nav->hovered = 1;
        trick_obi_set(u, 1);
        if (u->h_focus_ok) {
            u->h_focus_on = 1;
            u->h_focus_dir = 1;
            pk_widget_anim_apply(&u->h_focus, u->h_focus_t);
        }
        se(m, "FocusHand");
    }
}

/* start = 0: a mao mudou com a tela aberta (as cartas ja aparecem no lugar) */
static void trick_sync(PkMainGame *m, PkTrickUi *u, int start)
{
    /* SyncHandCards / GetHandPageIndex (kismet 15..856, 1837..2132): pagina 1..10 pre-montada, >=11 dinamica */
    PkWNode *sw = pk_widget_find(&u->ws, "WidgetSwitcher");
    int n = m->nhand < PKM_MAX_HAND ? m->nhand : PKM_MAX_HAND;
    u->ncards = n;
    if (sw && sw->nkids > 0) {
        sw->vis = VIS_SELF_HTI;
        int last_page = sw->nkids - 1;
        int page = (n >= 0 && n < last_page) ? n : last_page;
        sw->active = page;
        PkWNode *panel = sw->kids[page];
        if (page == last_page && panel) {
            panel->nkids = 0;
            for (int i = 0; i < n; i++) {
                PkWNode *c = pk_widget_instantiate(&u->ws, CARD_PKG);
                if (!c) continue;
                float u01 = n > 1 ? -1.0f + 2.0f * (float)i / (float)(n - 1) : 0.0f;
                c->rt_t[0] = u01 * 600.0f;
                c->rt_t[1] = -10.0f + (u01 * u01) * 115.0f;
                pk_widget_add_child(&u->ws, panel, c, 0, 0);
            }
        }
        static const char *const k_canim[4] = { "Start", "Focus", "UnFocus", "Error" };
        for (int i = 0; i < n; i++) {
            PkWNode *cn = panel && i < panel->nkids ? panel->kids[i] : NULL;
            u->card[i] = cn;
            u->card_img[i] = cn ? pk_widget_find_in(cn, "Image") : NULL;
            u->card_nav[i] = cn ? pk_widget_find_in(cn, "NavButton") : NULL;
            u->c_cur[i] = -1;
            for (int a = 0; a < 4; a++)
                u->c_ok[i][a] = cn && pk_widget_anim_load_in(&u->ws, CARD_PKG, cn, k_canim[a], &u->c_anim[i][a]) == 0;
            if (!cn) continue;
            /* WB_MainGame_SkillCard.Change SkillData (kismet 15..1007) */
            const PkHandCard *hc = &m->hand[i];
            const PkSkillItem *it = &m->skills[hc->skill_idx];
            int rank = trick_eff_rank(m, hc->skill_idx);
            const char *tex = CARD_BACK_TEX;
            if (!hc->face_down)
                tex = (it->active.present && it->active.icons[rank][0]) ? it->active.icons[rank] : it->icon;
            if (u->card_img[i] && tex[0]) pk_widget_set_brush_texture(&u->ws, u->card_img[i], tex, 0.0f, 0.0f);
            int reason = 0;
            int ok = can_use_trick(m, hc, &reason);
            float tint = ok || u->view ? 1.0f : (reason == 3 ? 0.5f : 0.2f);
            if (u->card_img[i]) {
                u->card_img[i]->color[0] = u->card_img[i]->color[1] = u->card_img[i]->color[2] = tint;
                u->card_img[i]->color[3] = 1.0f;
            }
            trick_card_play(u, i, 0);   /* Construct: Start */
            if (!start && u->c_ok[i][0]) u->c_t[i] = u->c_anim[i][0].length;
        }
    }
}

static int trick_open_cards(PkMainGame *m, int view)
{
    if (!m->has_whost) {
        MG_LOG("[MAIN] SelectTrickCard sem host de UI: encerrando selecao");
        return -1;
    }
    PkTrickUi *u = trick_ensure(m);
    if (!u) return -1;
    trick_close_cards(m);
    /* WB_Common_Frame "Play FadeIn": com outra moldura na tela a nova entra ja no lugar, sem animacao nem SE. A antiga sai na hora
     * (no original o FadeOut dela, 0,5 s, corre por baixo da nova: APROXIMACAO, ficavam duas molduras na tela) */
    int had_frame = u->has_frame;
    trick_close_frame(m);
    if (pk_widget_init(&u->ws, m->s, m->ios, m->text, &m->whost) != 0 ||
        pk_widget_load(&u->ws, BEFORE_PKG) != 0) {
        MG_LOG("[MAIN] %s nao carregou", BEFORE_PKG);
        pk_widget_free(&u->ws);
        return -2;
    }
    u->has_ws = 1;
    u->view = view;
    u->check = 0;
    u->no_dlg = 0;
    u->disc = u->disc_done = 0;
    u->ev_battle_start = 0;
    u->ev_selected = -1;
    u->hand_pressed = 0;
    u->se_delay = u->sel_delay = 0.0f;
    u->tax_t = 0.0f;
    u->tax_done = 0;
    u->focus = -1;
    if (m->chobi) pk_chobi_add_view(m->chobi, &u->ws);

    /* WB_Common_Frame: Construct toca FadeIn + SE Framein */
    PkWNode *fr = pk_widget_find(&u->ws, "WB_Common_Frame");
    u->frame_in_ok = fr && pk_widget_anim_load_in(&u->ws, FRAME_PKG, fr, "FadeIn", &u->frame_in) == 0;
    if (u->frame_in_ok) {
        u->frame_in_on = !had_frame;
        u->frame_in_t = had_frame ? u->frame_in.length : 0.0f;
        pk_widget_anim_apply(&u->frame_in, u->frame_in_t);
    }
    if (!had_frame) se(m, "Framein");

    /* regra ativa da Fam; "Ver status" e menu so na escolha (nao no DrawCard) */
    char rb[160];
    const char *rn = view ? NULL : rule_names(m, rb, sizeof(rb));
    PkWNode *rule = pk_widget_find(&u->ws, "CurrentFamRule"), *sb = pk_widget_find(&u->ws, "StatusCheckButton"),
            *mb = pk_widget_find(&u->ws, "GameMenuOpenButton");
    if (rule) {
        rule->vis = rn ? VIS_SELF_HTI : VIS_COLLAPSED;
        pk_hud_rule_text(&u->ws, rule, rn ? rn : "");   /* sem regra: tira o texto de exemplo em japones */
    }
    if (sb) sb->vis = view ? VIS_COLLAPSED : VIS_VISIBLE;
    if (mb) {
        mb->vis = view ? VIS_COLLAPSED : VIS_VISIBLE;
        pk_glyph_set(&u->ws, pk_widget_find_in(mb, "KeyGlyph"), PK_GLYPH_MENU);
    }

    /* WB_CommonDialogue */
    u->dlg = pk_widget_find(&u->ws, "WB_CommonDialogue");
    if (u->dlg) {
        u->dlg->vis = VIS_COLLAPSED;
        u->dlg_obi = pk_widget_find_in(u->dlg, "DialogueBox_Obi");
        u->t_type = pk_widget_find_in(u->dlg, "Text_Type");
        u->t_head = pk_widget_find_in(u->dlg, "Text_Heading");
        u->t_main = pk_widget_find_in(u->dlg, "00_Text_Main");
        u->sb_main = pk_widget_find_in(u->dlg, "SizeBox");
        u->sw_bot = pk_widget_find_in(u->dlg, "WidgetSwitcher_Bottom");
        u->t_need0 = pk_widget_find_in(u->dlg, "00_Text_NeedValue_00");
        u->t_need1 = pk_widget_find_in(u->dlg, "00_Text_NeedValue_01");
        u->hb_cost = pk_widget_find_in(u->dlg, "HorizontalBox_TrickCost");
        u->t_cost = pk_widget_find_in(u->dlg, "Text_TrickCost");
        u->dlg_in_ok = pk_widget_anim_load_in(&u->ws, DLG_PKG, u->dlg, "In", &u->dlg_in) == 0;
        PkWNode *hf = pk_widget_find_in(u->dlg, "HelpButton_FamTrick");
        PkWNode *hd = pk_widget_find_in(u->dlg, "HelpButton_DrunkTrick");
        if (hf) hf->vis = VIS_COLLAPSED;
        if (hd) hd->vis = VIS_COLLAPSED;
    }

    /* WB_ChoiseHandItem_Right (bIsDrawCard = false -> visivel) */
    u->hand_item = pk_widget_find(&u->ws, "WB_ChoiseHandItem_Right");
    if (u->hand_item) {
        u->hand_item->vis = VIS_SELF_HTI;
        u->hand_r = pk_widget_find_in(u->hand_item, "Hand_R");
        u->hand_img = u->hand_r ? pk_widget_find_in(u->hand_r, "Image") : NULL;
        u->hand_nav = pk_widget_find_in(u->hand_item, "NavButton");
        u->obi[0] = pk_widget_find_in(u->hand_item, "Obi_Right_1W");
        u->obi[1] = pk_widget_find_in(u->hand_item, "Obi_Right_2W");
        u->h_focus_ok = pk_widget_anim_load_in(&u->ws, HAND_R_PKG, u->hand_item, "Focus", &u->h_focus) == 0;
        u->h_yes_ok = pk_widget_anim_load_in(&u->ws, HAND_R_PKG, u->hand_item, "Yes", &u->h_yes) == 0;
        u->h_focus_on = u->h_yes_on = 0;
        u->h_focus_t = u->h_yes_t = 0.0f;
        trick_obi_set(u, 0);
        if (m->chobi && u->hand_img) pk_chobi_hand_load(m->chobi, &u->hand_anim, u->hand_img, HAND_ARR_WAIT, 1, 24);
    }

    trick_sync(m, u, 1);
    int n = u->ncards;
    if (view) {   /* bIsDrawCard: sem mao direita e sem foco */
        if (u->hand_item) u->hand_item->vis = VIS_COLLAPSED;
        pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        MG_LOG("[MAIN] ShowHandCards (DrawCard): %d cartas", n);
        return 0;
    }
    /* BCS_HandCardsWidget (0x144e6ef10): foco inicial na 1a carta (ou na mao direita se nao houver cartas) */
    trick_set_focus(m, u, n > 0 ? 0 : 0);
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    MG_LOG("[MAIN] WB_MainGame_BeforeStart_V2 aberto: %d cartas", n);
    return 0;
}

/* "Ver mao" (WB_MainGame_HandCheck): as cartas da mao so para leitura */
int pk_maingame_hand_check(PkMainGame *m, int open)
{
    PkTrickUi *u = m->trick;
    if (!open) {
        if (u && u->has_ws && u->check) trick_close_cards(m);
        return 0;
    }
    if (m->nhand <= 0 || (u && (u->has_ws || u->has_run)) || trick_open_cards(m, 0) != 0) return -1;
    u = m->trick;
    u->check = 1;
    if (u->hand_item) u->hand_item->vis = VIS_COLLAPSED;
    PkWNode *fr = pk_widget_find(&u->ws, "WB_Common_Frame");
    if (fr) fr->vis = VIS_COLLAPSED;
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return 0;
}

/* moedas do descarte (0x144e09780) */
static void discard_pay(PkMainGame *m, int n)
{
    int gain = coin_gain(m, n * m->discard_coin), old = m->coins;
    m->coins += gain;
    if (m->coins > m->max_coins) m->coins = m->max_coins;
    if (m->hud) pk_hud_coin_changed(m->hud, old, m->coins);
    MG_LOG("[MAIN] descarte de %d carta(s): +%d moedas -> %d", n, gain, m->coins);
}

#define DISC_CHECK_X 20.0f   /* DiscardCheckInset = (20, 5), ctor 0x144d1082b/0x144d108ea */
#define DISC_CHECK_Y 5.0f
/* a sombra e o visto acompanham a carta (animacoes Focus/UnFocus) */
static void trick_discard_place(PkTrickUi *u)
{
    for (int i = 0; i < u->ncards; i++) {
        PkWNode *sh = u->card[i] ? pk_widget_find_in(u->card[i], "DiscardShade") : NULL;
        PkWNode *ck = u->card[i] ? pk_widget_find_in(u->card[i], "DiscardCheck") : NULL;
        const PkWNode *im = u->card_img[i];
        if (im && sh) {   /* 0x144e74090: a sombra segue a Image; o visto fica no canto superior direito dela */
            float a = im->rt_angle * 3.14159265f / 180.0f, c = cosf(a), s = sinf(a);
            float dx = (im->brush.size[0] * 0.5f - DISC_CHECK_X) * im->rt_s[0];
            float dy = (DISC_CHECK_Y - im->brush.size[1] * 0.5f) * im->rt_s[1];
            memcpy(sh->rt_t, im->rt_t, sizeof(sh->rt_t));
            memcpy(sh->rt_s, im->rt_s, sizeof(sh->rt_s));
            sh->rt_angle = im->rt_angle;
            if (ck) {
                ck->rt_t[0] = c * dx - s * dy + im->rt_t[0];
                ck->rt_t[1] = s * dx + c * dy + im->rt_t[1];
                ck->rt_angle = im->rt_angle;
            }
        }
    }
}

/* RefreshDiscardVisuals 0x144e6f630 */
static void trick_discard_refresh(PkMainGame *m, PkTrickUi *u)
{
    int sel = 0;
    for (int i = 0; i < u->ncards; i++) sel += u->disc_sel[i];
    u->disc_ok = sel == u->disc_req;
    for (int i = 0; i < u->ncards; i++) {
        PkWNode *sh = u->card[i] ? pk_widget_find_in(u->card[i], "DiscardShade") : NULL;
        PkWNode *ck = u->card[i] ? pk_widget_find_in(u->card[i], "DiscardCheck") : NULL;
        if (sh) sh->vis = u->disc_sel[i] ? VIS_HTI : VIS_COLLAPSED;
        if (ck) ck->vis = u->disc_sel[i] ? VIS_HTI : VIS_COLLAPSED;
    }
    trick_discard_place(u);
    char b[160];
    const char *lb = loc(m, "SYS_05BTN_ING_081");
    snprintf(b, sizeof(b), "%s\n(%d/%d)", lb, sel, u->disc_req);
    int nl = 1;
    for (const char *q = lb; *q; q++) nl += *q == '\n';
    PkWNode *t = u->hand_item ? pk_widget_find_in(u->hand_item, "TextBox_Right") : NULL;
    PkWNode *sw = u->hand_item ? pk_widget_find_in(u->hand_item, "WidgetSwitcher_Image_Right") : NULL;
    if (t) pk_widget_set_text(&u->ws, t, b);
    if (sw && sw->nkids > 0) sw->active = nl < sw->nkids ? nl : sw->nkids - 1;
    if (u->hand_item) u->hand_item->opacity = u->disc_ok ? 1.0f : 0.5f;   /* DiscardDisabledOpacity */
}

/* EnterDiscardMode 0x144e6cc50: devolve quantas cartas precisam sair (0 = cabe na mao) */
static int trick_discard_enter(PkMainGame *m)
{
    PkTrickUi *u = m->trick;
    int over = m->nhand - m->hand_limit;
    if (over <= 0 || !u || !u->has_ws) return 0;
    u->disc = 1;
    u->disc_done = 0;
    u->disc_t = 0.0f;
    u->disc_req = over < m->nhand ? over : m->nhand;
    memset(u->disc_sel, 0, sizeof(u->disc_sel));
    if (u->hand_item) u->hand_item->vis = VIS_SELF_HTI;
    PkWNode *bx = pk_widget_find(&u->ws, "DiscardMessageBox"), *tx = pk_widget_find(&u->ws, "DiscardMessageText");
    if (bx) bx->vis = VIS_HTI;
    if (tx) pk_widget_set_text(&u->ws, tx, loc(m, "SYS_05BTN_ING_080"));
    if (u->dlg) u->dlg->vis = VIS_COLLAPSED;
    u->no_dlg = 1;
    trick_discard_refresh(m, u);
    u->focus = -1;
    trick_set_focus(m, u, 0);
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    MG_LOG("[MAIN] EnterDiscardMode: mao %d, limite %d -> escolher %d", m->nhand, m->hand_limit, u->disc_req);
    return u->disc_req;
}

/* padrao da queima: algumas linhas por quadro enquanto o jogador escolhe (inteiro ~20 mil pontos de ruido) */
static void trick_burn_pattern(PkTrickUi *u, int rows)
{
    if (u->burn_rows >= PK_BURN_H) return;
    if (!u->burn_px && !(u->burn_px = (uint8_t *)malloc(PK_BURN_W * PK_BURN_H * 4))) return;
    pk_cardburn_rows(u->burn_px, u->burn_rows, u->burn_rows + rows);
    u->burn_rows += rows;
    if (u->burn_rows >= PK_BURN_H) pk_cardburn_finish(u->burn_px);
}

static void trick_burn_tick(PkMainGame *m, PkTrickUi *u, float dt)
{
    float dis, pre;
    u->burn_t += dt;
    pk_cardburn_time(u->burn_t, &dis, &pre);
    int end = u->burn_t >= PK_BURN_DELAY + PK_BURN_SECS;
    for (int i = 0; i < u->ncards; i++) {
        PkWNode *im = u->card_img[i], *sh = u->card[i] ? pk_widget_find_in(u->card[i], "DiscardShade") : NULL;
        PkWNode *ck = u->card[i] ? pk_widget_find_in(u->card[i], "DiscardCheck") : NULL;
        if (!im || !u->disc_sel[i]) continue;
        if (sh) sh->vis = VIS_COLLAPSED;
        if (ck) ck->vis = VIS_COLLAPSED;
        im->burn_px = u->burn_px;
        im->burn[0] = dis;
        im->burn[1] = pre;
        im->burn[2] = u->burn_t * 7.0f - floorf(u->burn_t * 7.0f) + (float)(i & 1) * 1.0f;   /* > 1 espelha o padrao */
        im->color[3] = 1.0f;
    }
    if (!end) return;
    u->burning = 0;
    trick_sync(m, u, 0);
}

/* ToggleDiscardSelection 0x144e74f90, ConfirmDiscard 0x144e6c610 */
static int trick_discard_input(PkMainGame *m, PkTrickUi *u, float dt)
{
    int hit = -1;
    u->disc_t += dt;
    trick_burn_pattern(u, 8);
    if (u->disc_done) return 0;
    if (m->in_dir == 3 || m->in_dir == 4) {
        int ring = u->ncards + (u->disc_ok ? 1 : 0);   /* a mao direita so entra na navegacao se puder confirmar */
        if (ring > 0) trick_set_focus(m, u, (u->focus + (m->in_dir == 3 ? ring - 1 : 1)) % ring);
        return 1;
    }
    if (m->in_tap) {
        for (int i = 0; i < u->ncards; i++)
            if (node_hit(u->card_nav[i], m->in_tx, m->in_ty) || node_hit(u->card[i], m->in_tx, m->in_ty)) hit = i;
        if (hit < 0 && (node_hit(u->hand_nav, m->in_tx, m->in_ty) || node_hit(u->hand_item, m->in_tx, m->in_ty))) hit = u->ncards;
    } else if (m->in_confirm) hit = u->focus;
    if (hit < 0) return 0;
    if (hit < u->ncards) {
        int sel = 0;
        for (int i = 0; i < u->ncards; i++) sel += u->disc_sel[i];
        if (!u->disc_sel[hit] && sel >= u->disc_req) { se(m, "TrickCardError"); trick_card_play(u, hit, 3); return 1; }
        u->disc_sel[hit] = !u->disc_sel[hit];
        if (u->focus != hit) trick_set_focus(m, u, hit);
        trick_discard_refresh(m, u);
        if (u->disc_ok && u->disc_sel[hit]) trick_set_focus(m, u, u->ncards);
        return 1;
    }
    if (!u->disc_ok) return 0;
    se(m, "ClickHand");
    se(m, "TrickCard_Lost");
    trick_burn_pattern(u, PK_BURN_H);
    MG_LOG("[UNIMPLEMENTED] descarte: labaredas do WB_CardBurnFX (as cartas queimam pelo M_SkillCardBurn, com faiscas)");
    int k = 0, nd = 0;
    for (int i = 0; i < m->nhand; i++) {
        if (i < u->ncards && u->disc_sel[i]) { MG_LOG("[MAIN] descartou a carta %d", m->skills[m->hand[i].skill_idx].id); nd++; continue; }
        m->hand[k++] = m->hand[i];
    }
    m->nhand = k;
    discard_pay(m, nd);
    PkWNode *bx = pk_widget_find(&u->ws, "DiscardMessageBox");
    if (bx) bx->vis = VIS_COLLAPSED;
    if (u->hand_item) u->hand_item->vis = VIS_COLLAPSED;
    u->focus = -1;
    u->disc = 0;
    u->disc_done = 1;
    u->burn_t = 0.0f;
    u->burning = u->burn_px != NULL;
    if (u->burning) trick_burn_tick(m, u, 0.0f);   /* as cartas saem da tela quando a queima acaba */
    else trick_sync(m, u, 0);
    return 1;
}

static void trick_press_hand(PkMainGame *m, PkTrickUi *u)
{
    if (u->hand_pressed) return;
    u->hand_pressed = 1;
    se(m, "ClickHand");
    u->se_delay = 0.3f;
    u->sel_delay = 0.0f;
    if (m->chobi && u->hand_img) pk_chobi_hand_load(m->chobi, &u->hand_anim, u->hand_img, HAND_ARR_YES, 0, 15);
    if (u->h_yes_ok) {
        u->h_yes_on = 1;
        u->h_yes_t = 0.0f;
        pk_widget_anim_apply(&u->h_yes, 0.0f);
    }
}

static void trick_press_card(PkMainGame *m, PkTrickUi *u, int idx)
{
    if (idx < 0 || idx >= u->ncards || u->hand_pressed || u->ev_selected >= 0) return;
    const PkHandCard *hc = &m->hand[idx];
    if (can_use_trick(m, hc, NULL) && !hc->sealed) {
        u->ev_selected = idx;
    } else {
        se(m, "TrickCardError");
        trick_card_play(u, idx, 3);
    }
}

static void trick_tick_cards(PkMainGame *m, float dt)
{
    PkTrickUi *u = m->trick;
    if (!u || !u->has_ws) return;
    int dirty = 0;

    if (u->burning) { trick_burn_tick(m, u, dt); dirty = 1; }
    if (u->disc) dirty |= trick_discard_input(m, u, dt);
    else if (!u->view && !u->hand_pressed && u->ev_selected < 0) {
        int ring = u->ncards + !u->check;
        if (m->in_dir == 3 && ring > 1) {
            trick_set_focus(m, u, (u->focus + ring - 1) % ring);
            dirty = 1;
        } else if (m->in_dir == 4 && ring > 1) {
            trick_set_focus(m, u, (u->focus + 1) % ring);
            dirty = 1;
        }
        if (m->in_tap) {
            int hit = -1;
            for (int i = 0; i < u->ncards; i++)
                if (node_hit(u->card_nav[i], m->in_tx, m->in_ty) || node_hit(u->card[i], m->in_tx, m->in_ty)) hit = i;
            if (hit >= 0) {
                trick_set_focus(m, u, hit);
                if (!u->check) trick_press_card(m, u, hit);
                dirty = 1;
            } else if (!u->check && (node_hit(u->hand_nav, m->in_tx, m->in_ty) || node_hit(u->hand_item, m->in_tx, m->in_ty))) {
                trick_set_focus(m, u, u->ncards);
                trick_press_hand(m, u);
                dirty = 1;
            }
        } else if (m->in_confirm && u->focus >= 0) {
            if (u->check) {}
            else if (u->focus < u->ncards) trick_press_card(m, u, u->focus);
            else trick_press_hand(m, u);
            dirty = 1;
        }
    }

    if (u->frame_in_on) {
        u->frame_in_t += dt;
        if (u->frame_in_t >= u->frame_in.length) { u->frame_in_t = u->frame_in.length; u->frame_in_on = 0; }
        pk_widget_anim_apply(&u->frame_in, u->frame_in_t);
        dirty = 1;
    }
    for (int i = 0; i < u->ncards; i++) {
        int a = u->c_cur[i];
        if (a < 0) continue;
        u->c_t[i] += dt;
        float len = u->c_anim[i][a].length;
        if (u->c_t[i] >= len) { u->c_t[i] = len; u->c_cur[i] = -1; }
        pk_widget_anim_apply(&u->c_anim[i][a], u->c_t[i]);
        dirty = 1;
    }
    if (u->h_focus_on) {
        u->h_focus_t += dt * (float)u->h_focus_dir;
        if (u->h_focus_t >= u->h_focus.length) { u->h_focus_t = u->h_focus.length; u->h_focus_on = 0; }
        if (u->h_focus_t <= 0.0f) { u->h_focus_t = 0.0f; u->h_focus_on = 0; }
        pk_widget_anim_apply(&u->h_focus, u->h_focus_t);
        dirty = 1;
    }
    if (u->h_yes_on) {
        u->h_yes_t += dt;
        if (u->h_yes_t >= u->h_yes.length) { u->h_yes_t = u->h_yes.length; u->h_yes_on = 0; }
        pk_widget_anim_apply(&u->h_yes, u->h_yes_t);
        dirty = 1;
    }
    if (u->dlg_in_on) {
        u->dlg_in_t += dt;
        if (u->dlg_in_t >= u->dlg_in.length) { u->dlg_in_t = u->dlg_in.length; u->dlg_in_on = 0; }
        pk_widget_anim_apply(&u->dlg_in, u->dlg_in_t);
        dirty = 1;
    }
    if (u->hand_img && pk_chobi_hand_step(&u->hand_anim, u->hand_img, dt)) dirty = 1;
    if (u->se_delay > 0.0f) {
        u->se_delay -= dt;
        if (u->se_delay <= 0.0f) se(m, "ClickRightHand2");
    }
    if (u->hand_pressed && (!u->hand_img || u->hand_anim.finished) && !u->ev_battle_start) {
        u->sel_delay += dt;
        if (u->sel_delay >= 0.15f) u->ev_battle_start = 1;
    }
    if (!u->tax_done && !u->view) {
        u->tax_t += dt;
        if (u->tax_t >= 0.4f) {
            u->tax_done = 1;
            if (trick_coin_cost(m) > 0 && m->hud) pk_hud_coin_start(m->hud);
        }
    }
    if (dirty && u->disc) trick_discard_place(u);
    if (dirty) pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static void trick_tick_frame(PkMainGame *m, float dt)
{
    PkTrickUi *u = m->trick;
    if (!u || !u->has_frame || !u->after_out_on) return;
    u->after_out_t += dt;
    if (u->after_out_t >= u->after_out.length) {
        trick_close_frame(m);
        return;
    }
    pk_widget_anim_apply(&u->after_out, u->after_out_t);
    pk_widget_layout(&u->frame_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* WB_MainGame_RunSkill (kismet 172..2299) */
static int trick_open_run(PkMainGame *m, const PkSkillItem *it)
{
    PkTrickUi *u = trick_ensure(m);
    if (!u || !m->has_whost) return -1;
    trick_close_run(m);
    const PkSkillMapEntry *me = &it->active;
    if (!me->video[0] && !me->script[0]) return -1;   /* ex. DA_SkillItemV2_0009: sem video/script -> Skip Movie */
    if (pk_widget_init(&u->run_ws, m->s, m->ios, m->text, &m->whost) != 0 ||
        pk_widget_load(&u->run_ws, RUNSKILL_PKG) != 0) {
        pk_widget_free(&u->run_ws);
        return -2;
    }
    u->has_run = 1;
    u->run_closing = 0;
    u->run_done = 0;
    u->run_elapsed = 0.0f;
    u->run_img = pk_widget_find(&u->run_ws, "Image");
    u->run_dlg = pk_widget_find(&u->run_ws, "MovieDialogue");
    u->run_skip = pk_widget_find(&u->run_ws, "SkipButton");
    if (u->run_img) {
        u->run_img->brush.res = CHROMA_MAT;
        u->run_img->brush.res_kind = PKW_RES_OTHER;
        u->run_img->vis = VIS_HTI;
    }
    if (u->run_dlg) u->run_dlg->vis = VIS_COLLAPSED;   /* aparece com a fala: trick_tick_run */
    u->run_script = me->script[0] != 0;
    if (m->chobi) pk_chobi_add_view(m->chobi, &u->run_ws);
    static const char *const k_ran[3] = { "Fade", "Start", "Finish" };
    for (int i = 0; i < 3; i++) {
        u->run_ok[i] = pk_widget_anim_load(&u->run_ws, k_ran[i], &u->run_an[i]) == 0;
        u->run_on[i] = 0;
        u->run_t[i] = 0.0f;
        u->run_spd[i] = 1.0f;
    }
    for (int i = 0; i < 2; i++)
        if (u->run_ok[i]) { u->run_on[i] = 1; pk_widget_anim_apply(&u->run_an[i], 0.0f); }
    u->run_has_video = me->video[0] != 0 && m->host.skill_video != NULL;
    if (u->run_has_video) m->host.skill_video(m->host.user, me->video);
    if (me->script[0] && m->chobi) pk_chobi_run(m->chobi, me->script);
    pk_widget_layout(&u->run_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return 0;
}

static void trick_run_begin_finish(PkMainGame *m, PkTrickUi *u)
{
    if (u->run_closing) return;
    u->run_closing = 1;
    if (m->chobi && m->chobi->running) pk_chobi_abort(m->chobi);
    if (u->run_ok[2]) {
        u->run_on[2] = 1;
        u->run_t[2] = 0.0f;
        pk_widget_anim_apply(&u->run_an[2], 0.0f);
    } else {
        u->run_done = 1;
    }
}

static void trick_tick_run(PkMainGame *m, float dt)
{
    PkTrickUi *u = m->trick;
    if (!u || !u->has_run) return;
    int dirty = 0;
    u->run_elapsed += dt;
    if (m->tf.video_s >= 1.0f && u->run_spd[1] == 1.0f) u->run_spd[1] = 3.0f / floorf(m->tf.video_s);   /* script 1562: 3 / GetSeconds(duracao) */
    if (!u->run_closing) {
        int skip = m->in_cancel || (m->in_tap && node_hit(u->run_skip, m->in_tx, m->in_ty));
        int vdone = u->run_has_video ? (m->host.skill_video_done && m->host.skill_video_done(m->host.user))
                                     : (u->run_elapsed >= 3.0f && (!m->chobi || !m->chobi->running));
        if (skip || vdone) {
            trick_run_begin_finish(m, u);
            dirty = 1;
        }
    }
    for (int i = 0; i < 3; i++) {
        if (!u->run_on[i]) continue;
        u->run_t[i] += dt * u->run_spd[i];
        if (u->run_t[i] >= u->run_an[i].length) {
            u->run_t[i] = u->run_an[i].length;
            u->run_on[i] = 0;
            if (i == 2) u->run_done = 1;
        }
        pk_widget_anim_apply(&u->run_an[i], u->run_t[i]);
        dirty = 1;
    }
    if (u->run_dlg) {   /* NativeTick 0x144e7e5f0: a faixa escura (DialogueShadow) so existe com uma fala do script da carta na tela */
        const PkChobi *c = m->chobi;
        int vis = u->run_script && !u->run_closing && c && c->running && c->is_show && c->goal[0] ? VIS_HTI : VIS_COLLAPSED;
        if (u->run_dlg->vis != vis) {
            u->run_dlg->vis = vis;
            dirty = 1;
            MG_LOG("[MAIN] video da carta: faixa da fala %s em %.2f s", vis == VIS_HTI ? "aparece" : "some", (double)u->run_elapsed);
        }
    }
    if (dirty) pk_widget_layout(&u->run_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* ---------------------------------------------------------------- estados */

static void run_script(PkMainGame *m, const char *name)
{
    char p[160];
    snprintf(p, sizeof(p), CS_DIR "%s", name);
    if (pk_chobi_run(m->chobi, p) != 0) MG_LOG("[MAIN] script %s nao carregou", name);
}

static void enter(PkMainGame *m, int st)
{
    MG_LOG("[MAIN] estado %s -> %s", k_state_name[m->state < PKM_UNIMPL ? m->state : PKM_UNIMPL],
           k_state_name[st < PKM_UNIMPL ? st : PKM_UNIMPL]);
    m->state = st;
    m->step = 0;
    m->t = 0.0f;
}

void pk_maingame_start(PkMainGame *m)
{
    if (!m->ok) { MG_LOG("[MAIN] StartMainGame sem dados (UNIMPL)"); return; }
    m->trip_armed = 0;   /* 0x144df82b0 */
    enter(m, PKM_START);
}

static void board_show(PkMainGame *m)
{
    /* BP_DrinkBoard.Show: DrinkOptions = GetSortedDrinks(DrinkDeck[0], [1], [2]) */
    int ids[3], n = 0;
    for (int i = 0; i < 3 && i < m->ndeck; i++) m->options[n++] = m->deck[i];
    sort_drinks(m, m->options, n);
    for (int i = 0; i < n; i++) ids[i] = dr_id(m, m->options[i]);
    pk_glass_board_show(m->gs, ids, n);
}

static void ensure_game_level(PkMainGame *m);

/* 0x144e35b20 TryAdvanceGameLevelOnRoundStart / 0x144e2e820 */
static int advance_met(const PkMainGame *m)
{
    if (!m->adv_enabled) return 0;
    if (m->adv_script ? !m->soul.approved : m->level_wins < m->adv_wins) return 0;
    return (m->soul.owned & m->adv_keys) == m->adv_keys;
}

static uint32_t returned_keys(const PkMainGame *m)   /* 0x144e2b060 */
{
    uint32_t r = 0;
    for (int i = 0; i < m->nret_keys; i++)
        if (m->ret_keys[i].wins == m->level_wins) r |= m->ret_keys[i].keys;
    return r;
}

/* 0x144e35de0/0x144e2b260: chave ainda nao obtida cujo GrantOnFamDefeatedBy foi usado */
static uint32_t spit_keys(const PkMainGame *m)
{
    uint32_t r = 0;
    for (int k = 0; k < m->soul.nkey; k++) {
        int s = m->soul.key[k].grant_skill;
        if (s > 0 && s < 32 && (m->turn_tricks >> s & 1u) && !(m->soul.owned >> k & 1u)) r |= 1u << k;
    }
    return r;
}

/* BeginRound 0x144debb90: totais da rodada e cartas das almas pendentes */
static void souls_begin_round(PkMainGame *m)
{
    PkSoulSys *ss = &m->soul;
    pk_soul_begin_round(ss);
    refresh_limits(m);
    for (int p = 0; p < ss->npend; p++) {
        const PkSoulDef *d = &ss->def[ss->pend[p]];
        int idx[PK_SOUL_REFS], w[PK_SOUL_REFS], n = 0, tot = 0;
        for (int k = 0; k < d->ncard; k++) {
            int si = pk_maingame_find_skill(m, d->card[k]);
            if (d->card_w[k] <= 0 || !pk_maingame_skill_unlocked(m, si)) continue;
            idx[n] = si;
            w[n++] = d->card_w[k];
            tot += d->card_w[k];
        }
        for (int q = 0; q < d->n_draw && n; q++) {
            int r = (int)((float)urand(m) * 3.0518509447574615e-05f * (float)tot), k = 0;
            if (r > tot - 1) r = tot - 1;
            while (k < n - 1 && r >= w[k]) r -= w[k++];
            if (m->nhand >= m->hand_limit) { MG_LOG("[SOUL] %s: mao cheia, carta perdida", d->id); break; }
            pk_maingame_add_card(m, m->skills[idx[k]].id);
            MG_LOG("[SOUL] %s: carta %d na mao", d->id, m->skills[idx[k]].id);
        }
    }
    ss->npend = 0;
}

static void st_start(PkMainGame *m, float dt)
{
    switch (m->step) {
    case 0:
        pk_growth_close(m);
        pk_ending_close(m);
        m->want_title = m->want_retry = 0;
        ensure_game_level(m);
        m->present_lv = 0;
        m->level_advanced = 0;
        if (m->game_level < 5 && advance_met(m)) {
            m->game_level++;
            m->level_wins = 0;   /* SetGameLevel 0x144e12940 */
            m->level_advanced = 1;
            ensure_game_level(m);
            m->soul.owned &= ~m->lost_keys;
            MG_LOG("[MAIN] avancou para o nivel %d (chaves 0x%x)", m->game_level, (unsigned)m->soul.owned);
        }
        m->soul.approved = 0;
        souls_begin_round(m);
        /* Rounds[], FamAlcoholMax (0x144df0df0) e o rotulo usam LevelWinCount + 1 */
        m->round_index = m->level_wins + 1;
        m->ndeck = 0;                            /* Reset 0x144d272c0 */
        m->finished_1st_cheer = 0;
        m->current_turn = 0;      /* CurrentTurn 0 no 1o tabuleiro; AddCurrentTurn(1) no fim de SuggestChangeRules */
        m->fam_rule_gauge = 0;
        m->fam_rule_gauge_max = 3;   /* DA_MainGameRule.FamRuleGaugeMax (ctor 0x144de8299: 3) */
        pkt_reset_round(m);
        m->player_busted = m->fam_busted = 0;
        m->first_trick_id = -1;
        m->turn_tricks = 0;
        m->pending_reaction[0] = 0;
        m->cam_mode = PKM_CAM_FAR;
        MG_LOG("[MAIN] InitDrinkDeckOption: %d bebidas", m->nunlocked);
        m->drunk_gen++;   /* GA_MainGame_UpdateDrunkEffect (host) */
        /* Init UI: WB_MainGame = m->hud (host) */
        pk_chobi_fam_anim_tag(m->chobi, TAG_IDLE);
        m->fam_alcohol_max = fam_alcohol_max(m);
        /* o GA Start nao mexe no alcool da Fam: vem da busca (vitoria 0, derrota 10%) */
        m->fam_alcohol = m->fam_alcohol_carry;
        m->fam_alcohol_carry = 0;
        m->player_alcohol = 0;
        m->board_snap = 1;
        m->bar_bonus = m->bar_pending;   /* 0x144df89a0 */
        m->bar_used = m->docs_read = 0;  /* fim da busca (0x144e18a70) */
        MG_LOG("[MAIN] Fam SetAlcoholMax(%d), jogador SetCurrentAlcohol(0)", m->fam_alcohol_max);
        if (m->host.sub_level) {
            m->host.sub_level(m->host.user, "LV_Sandbox_Opening_Light", 0);
            m->host.sub_level(m->host.user, "LV_Sandbox_Opening_Prop", 0);
        }
        /* Init (1206 -> 1396): StartCameraFade(1 -> 0, 1 s) ja na ativacao; o ramo SetManualCameraFade(1) + WaitDelay
         * 0,5 + StartCameraFade de novo (1830 -> 882 -> 1370) nao muda o resultado visivel */
        if (m->host.cam_fade) m->host.cam_fade(m->host.user, 1.0f, 0.0f, 1.0f);
        run_script(m, "CS_Battle_Start");
        m->step = 1;
        break;
    case 1:
        (void)dt;
        if (!m->chobi->running) enter(m, PKM_PLAY_DRINK);   /* WaitScriptFinished (600 s) -> TransitionToNextState */
        break;
    }
}

static void choice_open(PkMainGame *m)
{
    const char *l = m->text ? pk_text_get(m->text, "SYS_05BTN_ING_000") : NULL;
    const char *r = m->text ? pk_text_get(m->text, "SYS_05BTN_ING_001") : NULL;
    pk_chobi_choice_open(m->chobi, l ? l : "", r ? r : "", 1, m->reroll_cost, m->coins, 1);
    /* EnableBattleHelp (3725): os botoes "?" ficam no pk_help */
}

static void st_play_drink(PkMainGame *m, float dt)
{
    m->t += dt;
    switch (m->step) {
    case 0:   /* K2_ActivateAbility: Update Reroll Cost, Idle, WaitDelay 1 */
        m->reroll_cost = reroll_cost(m, m->reroll_count);
        pk_chobi_fam_anim_tag(m->chobi, TAG_IDLE);
        m->step = 1;
        m->t = 0.0f;
        break;
    case 1:
        if (m->t < 1.0f) break;
        setup_deck(m);
        board_show(m);   /* ShuffleDrinkDeck(5) nao faz nada no Shipping */
        if (m->hud) pk_hud_coin_start(m->hud);   /* 2881: Pop Coin UI, WB Bonus, Wait_Select, WB_Choise */
        bonus_open(m);
        run_script(m, "CS_Battle_Bottle_Wait_Select");
        choice_open(m);
        round_banner_in(m);   /* DelayUntilNextTick -> 1437 */
        m->step = 2;
        break;
    case 2: {   /* esperando o WB_Choise */
        int ev = pk_chobi_choice_poll(m->chobi);
        if (ev & PKC_CHEV_LEFT_FAST) {
            /* Reroll (4682) */
            add_coin(m, -m->reroll_cost);
            m->reroll_cost += 5;
            pk_chobi_choice_money(m->chobi, m->reroll_cost);
            if (m->coins < m->reroll_cost) pk_chobi_choice_disable(m->chobi, 0);
            m->reroll_count++;
            m->reroll_cost = reroll_cost(m, m->reroll_count);
            pk_chobi_choice_money(m->chobi, m->reroll_cost);
            MG_LOG("[MAIN] troca de bebidas #%d (proxima custa %d)", m->reroll_count, m->reroll_cost);
            pk_glass_board_hide(m->gs);   /* 5089: Hide, WB Bonus.End, Delay 0,5 (-> 1015); depois 1727: Cancel */
            if (m->hud) pk_hud_bonus_end(m->hud);
            run_script(m, "CS_Battle_Bottle_Cancel");
            m->step = 3;
            m->t = 0.0f;
        } else if (ev & PKC_CHEV_RIGHT) {
            /* Accept (5327) */
            pk_glass_board_hide(m->gs);
            pk_chobi_choice_remove(m->chobi);
            if (m->hud) pk_hud_bonus_end(m->hud);
            add_coin(m, calc_bonus(m));
            run_script(m, "CS_Battle_Bottle_Confirm");
            m->step = 4;
            m->t = 0.0f;
        } else if (!m->chobi->choice) {
            MG_LOG("[MAIN] WB_Choise sumiu: aceita");
            m->step = 4;
            m->t = 0.0f;
        }
        break;
    }
    case 3:   /* Delay 0,5 -> 1015: SetupDrinkDeck, Show, SE BottleChange, WB Bonus, 1437 RoundTurnCount.FadeIn */
        if (m->t < 0.5f) break;
        setup_deck(m);
        board_show(m);
        se(m, "BottleChange");
        bonus_open(m);
        round_banner_in(m);
        m->step = 2;
        break;
    case 4:   /* Delay 0,4 -> 3 copos */
        if (m->t < 0.4f) break;
        for (int i = 0; i < 3 && i < m->ndeck; i++) {
            int gi = pk_glass_add(m->gs, dr_id(m, m->options[i]), 0);
            pk_glass_open(m->gs, gi);
        }
        m->step = 5;
        m->t = 0.0f;
        break;
    case 5:   /* Delay 0,61 -> K2_EndAbility -> OnEnd */
        if (m->t < 0.61f) break;
        m->finished_1st_cheer = 1;   /* 5750: ToFront, bIsFinished1stCheer, Out Coin UI, Transition, OnEnd: Hide, */
        if (m->hud) pk_hud_coin_end(m->hud);
        enter(m, PKM_SHUFFLE);
        if (m->hud) {
            pk_hud_round_out(m->hud);
            pk_hud_rule_out(m->hud);
        }
        break;
    }
}

/* BCS_GlassPlacementHandler::Shuffle(false) 0x144dc6c00: sem a tag de habilidade (148b008b8) CloseFromPlayer em todos;
 * permutacao Fisher-Yates com rand() (j = i + min(rand * (n - i) / 32767, n - i - 1)); copo i recebe o conteudo de
 * perm[i] (DrinkData, PlacedBy, bIsKnownToPlayer/Bartender); com a outra tag (148b008c0) abre o do centro (UNIMPL);
 * depois RefreshGlassSelectionNeighbors. */
static void handler_shuffle(PkMainGame *m)
{
    PkGlassSys *gs = m->gs;
    int perm[PKG_MAX], n = gs->n;
    pk_glass_close_all(gs);
    for (int i = 0; i < n; i++) perm[i] = i;
    for (int i = 0, left = n; i < n - 1; i++, left--) {
        int k = (int)((float)urand(m) * (float)left * 3.0518509447574615e-05f);
        if (k > left - 1) k = left - 1;
        int j = i + k, t = perm[i];
        perm[i] = perm[j];
        perm[j] = t;
    }
    pk_glass_permute(gs, perm);
    char b[64];
    int k = 0;
    for (int i = 0; i < n; i++) k += snprintf(b + k, sizeof(b) - (size_t)k, " %d", gs->g[i].drink_id);
    MG_LOG("[MAIN] Shuffle: copos ->%s", b);
}

/* GA_MainGameState_ShuffleDrinksOnBoard: LS_GlassShuffle (1,17 s), Event Shuffle.Start, WaitDelay 0,8 ->
 * GiveAbilityAndActivateOnceOnDirector(SelectTrickCard) em paralelo; o OnFinished do LS_GlassShuffle (PutGlass +
 * handler_shuffle) termina em pk_maingame_update quando gs->sh_done fica 1. */
static void st_shuffle(PkMainGame *m, float dt)
{
    m->t += dt;
    switch (m->step) {
    case 0:
        if (pk_glass_shuffle_play(m->gs) != 0) MG_LOG("[MAIN] LS_GlassShuffle ausente");
        m->sh_active = 1;
        m->step = 1;
        break;
    case 1:
        if (m->t < 0.8f) break;
        enter(m, PKM_SELECT_TRICK);
        break;
    }
}

/* K2_OnEndAbility (kismet 3559..4012): CS_Battle_Trick_Select_End, HideHandCards, FadeOutFrame, HideTrickTaxCoin,
 * remove tag BeforeStart, TransitionToNextState (SelectGlassPlayer). */
static void trick_end_ability(PkMainGame *m)
{
    trick_close_cards(m);
    trick_close_run(m);
    trick_fade_out_frame(m);
    if (m->tax_coin_shown) {
        m->tax_coin_shown = 0;
        if (m->hud) pk_hud_coin_end(m->hud);
    }
    m->cam_mode = PKM_CAM_FAR;
    run_script(m, "CS_Battle_Trick_Select_End");
    enter(m, PKM_SELECT_GLASS_PLAYER);
}

static void trick_setup_ui(PkMainGame *m)
{
    m->cam_mode = PKM_CAM_BEFORE_START;
    if (trick_open_cards(m, 0) != 0) {
        trick_end_ability(m);
        return;
    }
    run_script(m, "CS_Battle_Trick_Wait_Select");
    m->step = 1;
    m->t = 0.0f;
}

/* BCS_AbilityTask_TrickMovieFadeOut "MovieStart": espera a tela preta (pk_trickfade.h) */
static void trick_movie(PkMainGame *m)
{
    const PkSkillItem *it = &m->skills[m->sel_skill_idx];
    m->t = 0.0f;
    if (!pktf_black(&m->tf)) {
        if (m->step != 8) pktf_out(&m->tf, PK_TF_OUT);
        m->step = 8;
        return;
    }
    m->tf.first = 0;
    m->tf.video_s = 0.0f;
    if (trick_open_run(m, it) == 0) {
        if (m->trick && m->trick->has_frame && m->trick->frame_ws.root) {   /* CollapseWidgetWhenBlack (826): o video tem a propria moldura */
            m->trick->frame_ws.root->vis = VIS_COLLAPSED;
            pk_widget_layout(&m->trick->frame_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);   /* sem isto a lista de desenho antiga continuava na tela */
        }
        m->step = 4;
    } else {   /* ex. carta 9: sem video/script */
        m->step = 5;
        pktf_in(&m->tf);
    }
}

static void trick_tax_hide(PkMainGame *m, float t)
{
    m->tax_coin_shown = 1;
    m->tax_coin_t = t;
}

/* GA_MainGameState_SelectTrickCard (assets_test/ga): OnSelected -> PlayCardUseAnim -> HideHandCards, moldura, carta sai
 * da mao, taxa, NotifyTrickUsed, ActiveSkills -> [copo + WB_Common_TrickCancelButton] -> video -> Skill.Movie.End ->
 * [efeito no copo] -> PlayPendingTrickReaction (30 s) -> Restart V2 */
static void st_select_trick(PkMainGame *m, float dt)
{
    m->t += dt;
    if (m->tax_coin_shown) {
        m->tax_coin_t -= dt;
        if (m->tax_coin_t <= 0.0f) {
            m->tax_coin_shown = 0;
            if (m->hud) pk_hud_coin_end(m->hud);
        }
    }
    switch (m->step) {
    case 0:   /* K2_ActivateAbility (2185): GetCurrentSkillItems vazio -> K2_EndAbility (2497) */
        if (m->test_cards[0]) {
            int al = 1, rk = 0, ga = 0;
            const char *p = m->test_cards, *q = strchr(p, '@');
            if (q) sscanf(q, "@%d@%d@%d", &al, &rk, &ga);
            for (int i = 0; i < m->nskills; i++) m->skill_ranks[i] = rk;
            m->nhand = 0;
            while (p && *p && *p != '@') {
                pk_maingame_add_card(m, atoi(p));
                p = strpbrk(p, ",@");
                if (p && *p == ',') p++;
            }
            if (al >= m->player_alcohol_max) m->tr.alc_max_add = al + 30 - m->player_alcohol_max;
            refresh_limits(m);
            m->player_alcohol = al;
            if (ga) m->fam_rule_gauge = ga;
            MG_LOG("[MAIN] diagnostico: mao %s", m->test_cards);
            m->test_cards[0] = 0;
        }
        m->force_select_glass = 0;
        m->sel_skill_idx = -1;
        if (m->nhand <= 0) {
            MG_LOG("[MAIN] SelectTrickCard: mao vazia (0 cartas) -> SelectGlassPlayer");
            trick_end_ability(m);
            break;
        }
        trick_setup_ui(m);
        break;
    case 1: {   /* aguardando escolha em WB_MainGame_BeforeStart_V2 */
        trick_tick_cards(m, dt);
        if (!m->trick) { trick_end_ability(m); break; }
        if (m->trick->ev_battle_start) {
            MG_LOG("[MAIN] SelectTrickCard: On Battle Start -> SelectGlassPlayer");
            trick_end_ability(m);
            break;
        }
        if (m->trick->ev_selected >= 0) {
            m->sel_hand = m->trick->ev_selected;
            m->trick->ev_selected = -1;
            if (m->sel_hand >= m->nhand) break;
            m->sel_skill_idx = m->hand[m->sel_hand].skill_idx;
            pkt_use_begin(m, m->sel_hand);
            m->step = 2;
            m->t = 0.0f;
        }
        break;
    }
    case 2: {   /* fim de PlayCardUseAnim (3315) -> HideHandCards, FrameAfterSelectCard, Run Skill Item V2 (4829) */
        if (!m->tf.card) {
            if (!pkt_use_tick(m, dt)) break;
            pktf_out(&m->tf, PK_TF_CARD_OUT);
            m->tf.card = 1;
        }
        if (!pktf_black(&m->tf)) break;
        const PkSkillItem *it = &m->skills[m->sel_skill_idx];
        int rank = trick_eff_rank(m, m->sel_skill_idx);
        trick_close_cards(m);
        trick_open_after_frame(m);
        m->cam_mode = PKM_CAM_FAR;
        /* estado para o Cancelar (0x144df96c0) */
        m->snap_coins = m->coins;
        m->snap_first = m->first_trick_id;
        m->snap_turn = m->turn_tricks;
        m->snap_nhand = m->nhand;
        memcpy(m->snap_hand, m->hand, sizeof(m->hand));
        m->snap_tr = m->tr;
        memmove(&m->hand[m->sel_hand], &m->hand[m->sel_hand + 1],
                sizeof(m->hand[0]) * (size_t)(m->nhand - m->sel_hand - 1));   /* RemoveCurrentSkillItem (5016) */
        m->nhand--;
        int cost = trick_coin_cost(m);
        if (cost > 0) {
            add_coin(m, -cost);
            trick_tax_hide(m, 2.0f);
            if (m->hud) pk_hud_coin_start(m->hud);
        }
        /* NotifyTrickUsed (0x144df2bb0) */
        pk_trophy_trick(it->id);
        if (m->first_trick_id == -1) m->first_trick_id = it->id;
        if (it->id > 0 && it->id < 32) m->turn_tricks |= 1u << it->id;
        snprintf(m->pending_reaction, sizeof(m->pending_reaction), "%s", it->active.reaction);
        m->force_select_glass = it->active.force_select_glass;
        MG_LOG("[MAIN] NotifyTrickUsed: carta %d (rank %d, ForceSelectGlass %d)", it->id, rank, m->force_select_glass);
        if (pkt_activate(m, m->sel_skill_idx, rank, 0)) {
            if (pkt_glass_begin(m) > 0) {
                run_script(m, "CS_Battle_Trick_Select_End");
                pkt_cancel_open(m);
                pktf_in(&m->tf);   /* "GlassSelect" */
                m->step = 3;
                m->t = 0.0f;
                break;
            }
            MG_LOG("[TRICK] carta %d: nenhum copo pode ser escolhido", it->id);
            m->tr.sel_kind = 0;
        }
        trick_movie(m);
        break;
    }
    case 3:   /* GA_SkillEffect_SelectGlass_*: escolha do copo ou Cancelar */
        if (pkt_cancel_tick(m, dt)) {
            pkt_cancel_close(m);
            m->gs->waiting = 0;
            for (int i = 0; i < m->gs->n; i++) m->gs->g[i].locked = m->gs->g[i].focused = 0;
            int old = m->coins;
            PkTrickFx *fx = m->tr.fx;
            m->coins = m->snap_coins;
            m->first_trick_id = m->snap_first;
            m->turn_tricks = m->snap_turn;
            m->nhand = m->snap_nhand;
            memcpy(m->hand, m->snap_hand, sizeof(m->hand));
            m->tr = m->snap_tr;
            m->tr.fx = fx;
            m->pending_reaction[0] = 0;
            m->force_select_glass = 0;
            if (m->coins != old && m->hud) pk_hud_coin_changed(m->hud, old, m->coins);
            MG_LOG("[MAIN] truque cancelado: carta volta para a mao, moedas %d", m->coins);
            trick_setup_ui(m);
            if (m->coins != old) trick_tax_hide(m, 2.0f);
            break;
        }
        if (m->gs->waiting || m->gs->picked < 0) break;
        pkt_cancel_close(m);
        m->tr.sel_glass = m->gs->picked;
        MG_LOG("[MAIN] carta %d no copo %d", m->skills[m->sel_skill_idx].id, m->tr.sel_glass);
        trick_movie(m);
        break;
    case 4:   /* WB_MainGame_RunSkill rodando ate OnEnd (5709 -> 847) */
        trick_tick_run(m, dt);
        if (m->trick && !m->trick->run_closing && pktf_black(&m->tf) &&
            (m->tf.first || m->trick->run_elapsed >= (m->tf.card ? PK_TF_CARD_HOLD : PK_TF_HOLD))) pktf_in(&m->tf);
        if (m->trick && m->trick->run_closing && !m->tf.ending) {   /* "MovieFinish": no fim da animacao Finish */
            float left = m->trick->run_on[2] ? m->trick->run_an[2].length - m->trick->run_t[2] : 0.0f;
            if (left <= PK_TF_OUT) { pktf_out(&m->tf, left); m->tf.ending = 1; }
        }
        if (m->trick && m->trick->run_done && pktf_black(&m->tf)) {
            trick_close_run(m);
            pktf_in(&m->tf);
            if (m->trick->has_frame && m->trick->frame_ws.root) {
                m->trick->frame_ws.root->vis = VIS_SELF_HTI;
                pk_widget_layout(&m->trick->frame_ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
            }
            m->step = 5;
            m->t = 0.0f;
        }
        break;
    case 8:   /* esperando o preto do MovieStart */
        trick_movie(m);
        break;
    case 5:   /* Event Skill.Movie.End: efeitos com bActivateAfterSkillMovie */
        pkt_activate(m, m->sel_skill_idx, m->tr.use_rank, 1);
        m->step = 6;
        m->t = 0.0f;
        break;
    case 6:   /* SkillEffect.Wait */
        if (!pkt_glass_tick(m, dt, m->in_confirm || m->in_tap)) break;
        if (m->pending_reaction[0]) {   /* PlayPendingTrickReaction (1642 -> WaitScriptFinished 30 s) */
            if (m->chobi) pk_chobi_run(m->chobi, m->pending_reaction);
            m->pending_reaction[0] = 0;
        }
        m->step = 7;
        m->t = 0.0f;
        break;
    case 7:   /* fim da reacao -> CS_Battle_Trick_Select_End -> Restart V2 (4296) */
        if (m->chobi && m->chobi->running && m->t < 30.0f) break;
        run_script(m, "CS_Battle_Trick_Select_End");
        m->cam_mode = PKM_CAM_BEFORE_START;
        if (can_run_any_skill(m) && !m->force_select_glass && !pkt_overuse(m)) {
            MG_LOG("[MAIN] SelectTrickCard: Restart V2 -> reabre mao (%d restantes)", m->nhand);
            trick_setup_ui(m);
        } else {
            trick_end_ability(m);
        }
        break;
    }
}

/* GA_MainGameState_SelectGlassPlayer (assets_test/ga/GA_MainGameState_SelectGlassPlayer.txt):
 *  Activate (5059 -> 4564): HasGameplayTag(SkillEffect.Drink.Skip.Player) -> sim: SelectGlassBartender (sem tags de
 *    efeito aqui: nao). Nao (3339): GA_Fam_WaitPlayerAction no Bartender (UNIMPL), liga OnSelected em cada copo,
 *    Board.StartWatchGlassFocus, Watch Input (proximo tick: ActorSelectionSubsystem.SetSelectionEnabled(true),
 *    CurrentFamRule.StartIn, SelectGlassGuide.StartIn), RunScript CS_Battle_Glass_Wait_Select, Timeline
 *    CurveFloat_WaitSelectedGlass_EmissivePlane -> MPC_WaitSelectGlass.WallEmissiveRate (UNIMPL).
 *  OnGlassSelected (5740): Pending Hide Offset = (0,10,0) ((0,-10,0) com bIsReverseGlassSelect), HideAfterPick,
 *    WaitDelay(GetPickDuration = duracao do Flipbook Pick) -> 4812: WB_PlayerAnimation T2DArray_Player_WaitCheer
 *    (MaxFrame 1, Loop, UseFadeInAnimation; Use Reverse so com Drink.Twice), RunScript CS_Battle_Glass_Selected,
 *    SelectGlassGuide.StartOut; WaitDelay 0,5 -> HasGameplayTag(Drink.Twice.Player) ? SelectGlassPlayer de novo :
 *    SelectGlassBartender; EndAbility.
 *  OnEndAbility (5064): termina a espera da Fam, CurrentFamRule/SelectGlassGuide StartOut, tira a tag
 *    Flag.Talk.Fam.RandomDone.Pour, Board.EndWatchGlassFocus, SetSelectionEnabled(false), SendGameplayEventToAll
 *    (Event.Glass.Selected), MPC WallEmissiveRate = 1. */
/* BP_Board: ToBack/ToFront 0/0 -> Rotate (SE RotateBoard) so quando muda de lado */
static void board_side(PkMainGame *m, int back)
{
    if (m->board_back == back) return;
    m->board_back = back;
    se(m, "RotateBoard");
}

/* Start/EndWatchGlassFocus (5451/5822). No gamepad o ActorSelectionSubsystem::SetSelectedActor (0x144e26250) avisa
 * OnBegin/EndCursorOver do copo: fim -> ToFront; comeco com bIsOpenedToPlayer -> Change DrinkData + ToBack (5565..5792) */
static void board_watch(PkMainGame *m, int on)
{
    m->board_watch = on;
    m->watch_glass = -1;
    if (!on) board_side(m, 0);
}

/* garrafas (Start Watch Drink Focus 3460/3602..3800, chamado pelo GA PlayDrinkToBoard 1245/2795): o mesmo com a bebida da garrafa; aqui 100 + i */
#define WATCH_BOTTLE 100

static void board_watch_tick(PkMainGame *m)
{
    int deck = m->state == PKM_PLAY_DRINK;
    if ((!m->board_watch && !deck) || !m->gs) return;
    int f = -1;
    if (deck) { f = pk_glass_board_focused(m->gs); if (f >= 0) f += WATCH_BOTTLE; }
    else for (int i = 0; i < m->gs->n; i++) if (m->gs->g[i].focused && m->gs->g[i].opened) f = i;
    if (f == m->watch_glass) return;
    m->watch_glass = f;
    PkBoardUi *u = m->board_ui;
    const PkDrinkInfo *d = NULL;
    if (f >= WATCH_BOTTLE) d = &m->gs->drinks[m->gs->b[f - WATCH_BOTTLE].drink];
    else for (int i = 0; f >= 0 && i < m->gs->ndrinks; i++) if (m->gs->drinks[i].id == m->gs->g[f].drink_id) d = &m->gs->drinks[i];
    if (d && u && u->back_ok) {   /* Change DrinkData (971..1170) */
        PkWNode *nm = pk_widget_find(&u->back, "TextBlock_Name"), *im = pk_widget_find(&u->back, "Image_67");
        if (nm) pk_widget_set_text(&u->back, nm, loc(m, d->name_key));
        if (im) pk_widget_set_brush_texture(&u->back, im, d->icon, 0.0f, 0.0f);
        pk_widget_layout(&u->back, 664.0f, 604.0f);
        MG_LOG("[MAIN] placar: verso com a %s %d (\"%s\")", deck ? "garrafa" : "bebida", d->id, loc(m, d->name_key));
        board_side(m, 1);
    } else board_side(m, 0);
}

static void st_select_glass_player(PkMainGame *m, float dt)
{
    m->t += dt;
    switch (m->step) {
    case 0:
        /* GA_Fam_WaitPlayerAction e vazio (so K2_ActivateAbility/OnEnd sem corpo); nenhum material M_* usa o MPC_WaitSelectGlass */
        board_watch(m, 1);
        m->player_glass = -1;
        if (m->tr.skip_player) {   /* 4564: tag Drink.Skip.Player */
            MG_LOG("[MAIN] Drink.Skip.Player -> SelectGlassBartender");
            enter(m, PKM_SELECT_GLASS_BARTENDER);
            break;
        }
        fam_rule_in(m);                                    /* 233 */
        if (m->hud) pk_hud_glass_guide(m->hud, 1);         /* 346 */
        pk_glass_wait_select(m->gs);
        run_script(m, "CS_Battle_Glass_Wait_Select");
        m->step = 1;
        break;
    case 1:
        if (m->gs->waiting || m->gs->picked < 0) break;
        {   /* OnGlassSelected */
            static const float off[3] = { 0.0f, 10.0f, 0.0f };   /* bIsReverseGlassSelect falso */
            m->player_glass = m->gs->picked;
            board_watch(m, 0);
            pk_glass_hide_after_pick(m->gs, m->player_glass, off);
            m->pick_wait = pk_glass_pick_duration(m->gs);
            MG_LOG("[MAIN] jogador escolheu o copo %d (bebida %d), Pick %.2f s", m->player_glass,
                   m->gs->g[m->player_glass].drink_id, (double)m->pick_wait);
        }
        m->step = 2;
        m->t = 0.0f;
        break;
    case 2:
        if (m->t < m->pick_wait) break;
        /* 4812 -> 405: Use Reverse quando Drink.Twice ativo */
        pk_chobi_player_anim_ex(m->chobi, "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Player_WaitCheer", 1, 1, 0,
                                m->tr.twice_player, 0.0f, 0.0f, 0.0f, 0.0f);
        pk_chobi_player_anim_fade_in(m->chobi);   /* UseFadeInAnimation (569) */
        run_script(m, "CS_Battle_Glass_Selected");
        if (m->hud) pk_hud_glass_guide(m->hud, 0);         /* 1469 */
        m->step = 3;
        m->t = 0.0f;
        break;
    case 3:
        if (m->t < 0.5f) break;
        if (m->hud) pk_hud_rule_out(m->hud);   /* OnEnd 5372 */
        /* WaitDelay 0,5 -> 1978 (Drink.Twice.Player) -> 1528 */
        if (m->tr.twice_player) {
            m->tr.twice_player = 0;
            MG_LOG("[MAIN] Drink.Twice.Player -> SelectGlassPlayer de novo");
            enter(m, PKM_SELECT_GLASS_PLAYER);
            break;
        }
        enter(m, PKM_SELECT_GLASS_BARTENDER);
        break;
    }
}

/* GA_MainGameState_SelectGlassBartender (assets_test/ga/GA_MainGameState_SelectGlassBartender.txt):
 *  Activate (2190 -> 1056): GiveAbilityAndActivateOnce(GA_Fam_SelectGlass) no ASC da Fam + WaitAbilityEnd -> 29:
 *    WaitDelay 0,5 -> HasGameplayTag(Drink.Twice.Fam) ? (Event Glass.Selected.Fam, 0,5 s, Fam escolhe de novo) :
 *    HasGameplayTag(Drink.Skip.Player) ? SelectedGlassBoth : (IsSelectedByPlayerAndBartender ? SelectedGlassBoth :
 *    SelectGlassPlayer); EndAbility. (Tags de efeito = cartas, UNIMPL: aqui nunca.)
 *  GA_Fam_SelectGlass (assets_test/ga/GA_Fam_SelectGlass.txt): WaitDelay 0,5 -> copos com SelectedBy nulo ->
 *    Array_Random (FMath::RandRange = trunc(FRand * n), FRand = rand() / 32767) -> Select(Bartender) (BP_Glass.Select:
 *    SE SelectGlass, Pick) + Pending Hide Offset (0,-10,0) ((0,10,0) com bIsReverseGlassSelect) + HideAfterPick;
 *    EndAbility logo depois (nao espera o Pick). */
static void st_select_glass_bartender(PkMainGame *m, float dt)
{
    m->t += dt;
    switch (m->step) {
    case 0:
        m->fam_glass = -1;
        m->step = 1;
        m->t = 0.0f;
        break;
    case 1:   /* GA_Fam_SelectGlass: WaitDelay 0,5 */
        if (m->t < 0.5f) break;
        {
            int cand[PKG_MAX], nc = 0;
            for (int i = 0; i < m->gs->n; i++)
                if (m->gs->g[i].alive && !m->gs->g[i].selected) cand[nc++] = i;
            if (nc > 0) {
                int k = (int)((float)urand(m) * (float)nc * 3.0518509447574615e-05f);
                if (k > nc - 1) k = nc - 1;
                static const float off[3] = { 0.0f, -10.0f, 0.0f };
                m->fam_glass = cand[k];
                pk_glass_select(m->gs, m->fam_glass, 2);
                pk_glass_hide_after_pick(m->gs, m->fam_glass, off);
                MG_LOG("[MAIN] Fam escolheu o copo %d (bebida %d) de %d livres", m->fam_glass,
                       m->gs->g[m->fam_glass].drink_id, nc);
            } else MG_LOG("[MAIN] Fam: nenhum copo livre");
        }
        m->step = 2;
        m->t = 0.0f;
        break;
    case 2:   /* WaitAbilityEnd -> WaitDelay 0,5 */
        if (m->t < 0.5f) break;
        if (m->tr.twice_fam) {   /* Event Glass.Selected.Fam, 0,5 s, a Fam escolhe de novo */
            m->tr.twice_fam = 0;
            MG_LOG("[MAIN] Drink.Twice.Fam -> a Fam escolhe de novo");
            m->step = 3;
            m->t = 0.0f;
            break;
        }
        if (m->tr.skip_player || (m->player_glass >= 0 && m->fam_glass >= 0)) enter(m, PKM_SELECTED_BOTH);
        else {
            MG_LOG("[MAIN] IsSelectedByPlayerAndBartender falso -> SelectGlassPlayer");
            enter(m, PKM_SELECT_GLASS_PLAYER);
        }
        break;
    case 3:
        if (m->t < 0.5f) break;
        m->step = 1;
        m->t = 0.0f;
        break;
    }
}

/* ---- WB_MainGame_DrinkResult + WB_MainGame_DrinkResult_Number (bytecode kismet) ---- */
static void drink_res_close(PkMainGame *m)
{
    if (!m || !m->drink_res) return;
    pk_widget_free(&m->drink_res->ws);
    free(m->drink_res);
    m->drink_res = NULL;
}

static int drink_res_open(PkMainGame *m)
{
    drink_res_close(m);
    if (!m->has_whost) return -1;
    PkDrinkResultUi *u = (PkDrinkResultUi *)calloc(1, sizeof(*u));
    if (!u) return -1;
    if (pk_widget_init(&u->ws, m->s, m->ios, m->text, &m->whost) != 0 ||
        pk_widget_load(&u->ws, DRINK_RES_PKG) != 0) {
        MG_LOG("[MAIN] WB_MainGame_DrinkResult nao carregou");
        pk_widget_free(&u->ws);
        free(u);
        return -2;
    }
    u->img_fam[0] = pk_widget_find(&u->ws, "Image_Drink_Fam_00");
    u->img_fam[1] = pk_widget_find(&u->ws, "Image_Drink_Fam_01");
    u->img_pl[0]  = pk_widget_find(&u->ws, "Image_Drink_Player_00");
    u->img_pl[1]  = pk_widget_find(&u->ws, "Image_Drink_Player_01");
    u->num_fam[0] = pk_widget_find(&u->ws, "NumberFam00");
    u->num_fam[1] = pk_widget_find(&u->ws, "NumberFam01");
    u->num_pl[0]  = pk_widget_find(&u->ws, "NumberPlayer00");
    u->num_pl[1]  = pk_widget_find(&u->ws, "NumberPlayer01");
    u->has_fade_fam = pk_widget_anim_load(&u->ws, "FadeIn_Fam", &u->fade_fam) == 0;
    u->has_fade_pl  = pk_widget_anim_load(&u->ws, "FadeIn_Player", &u->fade_pl) == 0;
    PkWNode *nums[4] = { u->num_fam[0], u->num_fam[1], u->num_pl[0], u->num_pl[1] };
    for (int i = 0; i < 4; i++)
        if (nums[i]) u->has_num_fade[i] = pk_widget_anim_load_in(&u->ws, DRINK_NUM_PKG, nums[i], "FadeIn", &u->num_fade[i]) == 0;
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    m->drink_res = u;
    return 0;
}

static void drink_res_set_num(PkDrinkResultUi *u, int slot, PkWNode *num, int val)
{
    if (!num) return;
    /* WB_MainGame_DrinkResult_Number.Init: Clamp(-99, 999); >= 10 ou < 0 -> WidgetSwitcher 1 (ImageLead/10/11),
     * senao 0 (Image00); PlayAnimation(FadeIn) */
    if (val < -99) val = -99;
    if (val > 999) val = 999;
    num->vis = VIS_SELF_HTI;
    PkWNode *sw = pk_widget_find_in(num, "WidgetSwitcher_0");
    if (!sw) sw = pk_widget_find_in(num, "WidgetSwitcher");
    if (val >= 0 && val < 10) {
        if (sw) sw->active = 0;
        PkWNode *i00 = pk_widget_find_in(num, "Image00");
        if (i00) { i00->brush.res = k_drink_num_tex[val]; i00->brush.res_kind = PKW_RES_TEXTURE; i00->brush.draw_as = 3; }
    } else {
        if (sw) sw->active = 1;
        int neg = val < 0, av = neg ? -val : val;
        PkWNode *lead = pk_widget_find_in(num, "ImageLead");
        PkWNode *i10  = pk_widget_find_in(num, "Image10");
        PkWNode *i11  = pk_widget_find_in(num, "Image11");
        if (lead) {
            if (neg) { lead->vis = VIS_VISIBLE; lead->brush.res = DRINK_NUM_MINUS; lead->brush.res_kind = PKW_RES_TEXTURE; lead->brush.draw_as = 3; }
            else if (av >= 100) { lead->vis = VIS_VISIBLE; lead->brush.res = k_drink_num_tex[(av / 100) % 10]; lead->brush.res_kind = PKW_RES_TEXTURE; lead->brush.draw_as = 3; }
            else lead->vis = VIS_COLLAPSED;
        }
        if (i10) { i10->brush.res = k_drink_num_tex[(av / 10) % 10]; i10->brush.res_kind = PKW_RES_TEXTURE; i10->brush.draw_as = 3; }
        if (i11) { i11->brush.res = k_drink_num_tex[av % 10]; i11->brush.res_kind = PKW_RES_TEXTURE; i11->brush.draw_as = 3; }
    }
    if (slot >= 0 && slot < 4 && u->has_num_fade[slot]) {
        u->on_num_fade[slot] = 1;
        u->t_num_fade[slot] = 0.0f;
        pk_widget_anim_apply(&u->num_fade[slot], 0.0f);
    }
}

static void drink_res_show_fam(PkMainGame *m)
{
    PkDrinkResultUi *u = m->drink_res;
    if (!u) return;
    for (int i = 0; i < 2; i++) {
        if (u->img_fam[i]) u->img_fam[i]->vis = VIS_COLLAPSED;
        if (u->num_fam[i]) u->num_fam[i]->vis = VIS_COLLAPSED;
    }
    se(m, "JudgeBottleSlotin");
    int n = m->ch_fam_n > 2 ? 2 : m->ch_fam_n;
    for (int i = 0; i < n; i++) {
        const PkDrinkInfo *di = pk_glass_drink(m->gs, m->ch_fam_drinks[i]);
        if (u->img_fam[i]) {
            u->img_fam[i]->vis = VIS_HTI;
            if (di && di->icon[0]) {
                snprintf(u->icon_fam[i], sizeof(u->icon_fam[i]), "%s", di->icon);
                u->img_fam[i]->brush.res = u->icon_fam[i];
                u->img_fam[i]->brush.res_kind = PKW_RES_TEXTURE;
                u->img_fam[i]->brush.draw_as = 3;
                u->img_fam[i]->brush.size[0] = 480.0f;   /* SetBrushFromTexture(Icon, bMatchSize=true) dentro de SizeBox 480x480 */
                u->img_fam[i]->brush.size[1] = 480.0f;
            }
        }
        drink_res_set_num(u, i, u->num_fam[i], m->ch_fam_alc[i]);
    }
    if (u->has_fade_fam) {
        u->on_fade_fam = 1;
        u->t_fade_fam = 0.0f;
        pk_widget_anim_apply(&u->fade_fam, 0.0f);
    }
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static void drink_res_show_player(PkMainGame *m)
{
    PkDrinkResultUi *u = m->drink_res;
    if (!u) return;
    for (int i = 0; i < 2; i++) {
        if (u->img_pl[i]) u->img_pl[i]->vis = VIS_COLLAPSED;
        if (u->num_pl[i]) u->num_pl[i]->vis = VIS_COLLAPSED;
    }
    se(m, "JudgeBottleSlotin");
    int n = m->ch_pl_n > 2 ? 2 : m->ch_pl_n;
    for (int i = 0; i < n; i++) {
        const PkDrinkInfo *di = pk_glass_drink(m->gs, m->ch_pl_drinks[i]);
        if (u->img_pl[i]) {
            u->img_pl[i]->vis = VIS_HTI;
            if (di && di->icon[0]) {
                snprintf(u->icon_pl[i], sizeof(u->icon_pl[i]), "%s", di->icon);
                u->img_pl[i]->brush.res = u->icon_pl[i];
                u->img_pl[i]->brush.res_kind = PKW_RES_TEXTURE;
                u->img_pl[i]->brush.draw_as = 3;
                u->img_pl[i]->brush.size[0] = 480.0f;
                u->img_pl[i]->brush.size[1] = 480.0f;
            }
        }
        drink_res_set_num(u, 2 + i, u->num_pl[i], m->ch_pl_alc[i]);
    }
    if (u->has_fade_pl) {
        u->on_fade_pl = 1;
        u->t_fade_pl = 0.0f;
        pk_widget_anim_apply(&u->fade_pl, 0.0f);
    }
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static void drink_res_tick(PkMainGame *m, float dt)
{
    PkDrinkResultUi *u = m->drink_res;
    if (!u) return;
    int dirty = 0;
    if (u->on_fade_fam) {
        u->t_fade_fam += dt;
        if (u->t_fade_fam >= u->fade_fam.length) { u->t_fade_fam = u->fade_fam.length; u->on_fade_fam = 0; }
        pk_widget_anim_apply(&u->fade_fam, u->t_fade_fam);
        dirty = 1;
    }
    if (u->on_fade_pl) {
        u->t_fade_pl += dt;
        if (u->t_fade_pl >= u->fade_pl.length) { u->t_fade_pl = u->fade_pl.length; u->on_fade_pl = 0; }
        pk_widget_anim_apply(&u->fade_pl, u->t_fade_pl);
        dirty = 1;
    }
    for (int i = 0; i < 4; i++) {
        if (!u->on_num_fade[i]) continue;
        u->t_num_fade[i] += dt;
        if (u->t_num_fade[i] >= u->num_fade[i].length) { u->t_num_fade[i] = u->num_fade[i].length; u->on_num_fade[i] = 0; }
        pk_widget_anim_apply(&u->num_fade[i], u->t_num_fade[i]);
        dirty = 1;
    }
    if (dirty) pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* Cheer 6603/9492: com Drink.Skip.Player a WB_PlayerAnimation toca com opacidade 0 */
static void skip_hide_hand(PkMainGame *m)
{
    if (!m->tr.skip_player || !m->chobi || !m->chobi->panim || !m->chobi->panim->ws.root) return;
    m->chobi->panim->ws.root->opacity = 0.0f;
    pk_widget_layout(&m->chobi->panim->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* UpdateFamDefeatSealedOnCheer 0x144d9cb20: ultima vitoria do nivel 4, a Fam estoura neste brinde e o jogador nao.
 * 0x144e35e40 = AdvanceEnabled && (por script: aprovado; senao Wins <= LevelWinCount + (RoundIndex > Cleared, sempre 1 na
 * partida)) && todas as chaves pedidas no inventario */
static void sealed_update(PkMainGame *m)
{
    int adv = m->adv_enabled && (m->adv_script ? m->soul.approved : m->level_wins + 1 >= m->adv_wins) &&
              (m->soul.owned & m->adv_keys) == m->adv_keys;
    m->tr.sealed_on_cheer = 0;
    if (!adv || m->game_level != 4) return;
    int d = pkt_drink_fam(m, m->ch_fam_alc, m->ch_fam_n, 0);
    m->tr.sealed_on_cheer = m->fam_alcohol + d >= m->fam_alcohol_max && !pkt_would_bust_player(m, m->ch_pl_alc, m->ch_pl_n);
    if (m->tr.sealed_on_cheer) MG_LOG("[MAIN] FamDefeatSealedOnCheer");
}

/* pulso negativo (regras no pk_post.h) */
static void nega_fire(PkMainGame *m)
{
    int big = m->nega_arm == 2;
    m->nega_arm = 0;
    if (!m->host.nega_pulse || m->host.nega_pulse(m->host.user, big ? 1.0f : 0.3f, big ? 1.0f : 0.6f)) m->nega_t = PK_NEGA_LEN;
}

/* BCS_MainGameRuleDataAsset::GetAlcoholUpdateEffectDuration (0x144de95d0; defaults ctor 0x144de810b/22c/2ab:
 * MinDuration 0,5, MaxDuration 1,0, MinAlcohol 1, MaxAlcohol 5) */
static float alcohol_effect_dur(int sum)
{
    float t = (float)(sum - 1) / 4.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return 0.5f + t * 0.5f;
}

/* BCS_MainGameSubsystem::AddDrinkToDeckRandom (0x144deae90): insere em posicao aleatoria 0..ndeck */
static void add_drink_to_deck_random(PkMainGame *m, int drink_id)
{
    if (!m->gs || m->ndeck >= 8) return;
    int cat = -1;
    for (int i = 0; i < m->gs->ndrinks; i++)
        if (m->gs->drinks[i].id == drink_id) { cat = i; break; }
    if (cat < 0) return;
    int pos = rand_range(m, 0, m->ndeck);
    for (int i = m->ndeck; i > pos; i--) m->deck[i] = m->deck[i - 1];
    m->deck[pos] = cat;
    m->ndeck++;
}

static int fam_anim_finished(const PkMainGame *m)
{
    return !m->chobi || !m->chobi->world.fam_anim_done || m->chobi->world.fam_anim_done(m->chobi->world.user);
}

/* GA_MainGameState_SelectedGlassBoth (assets_test/ga/GA_MainGameState_SelectedGlassBoth.txt) +
 * GA_MainGameState_Cheer (assets_test/ga/GA_MainGameState_Cheer.txt):
 *   Camera.Mode.Near -> WaitDelay 0,2 -> Cheer:
 *     TakeSelectedGlass(Player/Bartender, 3x) -> 10*0,041667 s -> Fam Cheers + T2DArray_Player_Cheer + CS_Battle_Cheers
 *     -> ambos terminam -> 0,5 + 10*0,041667 s -> Fam Drink.Strong/Weak + T2DArray_Player_Drink (MaxFrame 35, offset +-350)
 *     + SE Drinking (0,22 s, e +0,30 s se >1 bebida) -> fim Drink -> 0,75 + 10*0,041667 s
 *     -> SE CheersReaction + WB_MainGame_DrinkResult + Fam Result.Strong/Weak -> Camera.Mode.WatchBoard + CS_Battle_Judge_Start
 *     -> Apply Drink Bartender + Show Result Fam -> dur+0,2 s -> Apply Drink Player + Show Result Player -> dur s
 *     -> GlassPlacementHandler.Reset (0x144dc6b10) -> 1,0 s -> Back to Deck -> Bust* ou (6*0,041667 s -> Idle ->
 *     SelectedGlassBoth.AfterCheer: Remain Glass via CurveFloat_GlassMoveToCenter 0,3 s + OpenToPlayer -> DrawCard). */
/* BCS_PlayerCameraManager 0x144de7560 (ao sair a tag WatchBoard) e condicao 0x144de7670: a Fam estourou e o jogador nao, e
 * ou a vitoria devolve uma chave (0x144e35d20) ou e a ultima do nivel (0x144e35e40) no nivel 4 ou no ultimo (0x144e0c540).
 * A camera fica no placar por 2,0 s (0x146952df8) ou ate o comando ReleaseWinCamera (0x144d67920 -> 0x144de7600). */
static int win_camera_held(const PkMainGame *m)
{
    if (!m->fam_busted || m->player_busted) return 0;
    uint32_t r = returned_keys(m);
    if (r & (~m->soul.owned | m->soul.returned_now)) return 1;
    int adv = m->adv_enabled && (m->adv_script ? m->soul.approved : m->level_wins + 1 >= m->adv_wins) &&
              (m->soul.owned & m->adv_keys) == m->adv_keys;
    return adv && m->game_level >= 4;
}

static void st_selected_both(PkMainGame *m, float dt)
{
    m->t += dt;
    if (m->nega_t > 0.0f) m->nega_t -= dt;
    switch (m->step) {
    case 0:
        m->cam_mode = PKM_CAM_NEAR;
        m->ch_pl_n = m->ch_fam_n = 0;
        m->ch_pl_sum = m->ch_fam_sum = 0;
        m->ch_se_stage = m->ch_hide_pending = 0;
        m->ch_after_played = 0;
        m->step = 1;
        m->t = 0.0f;
        break;
    case 1:   /* SelectedGlassBoth: WaitDelay 0,2 -> Activate Cheer */
        if (m->t < 0.2f) break;
        for (int k = 0; k < m->gs->n; k++)   /* 0x144dc5d10: qualquer copo do balcao, antes de tirar os escolhidos */
            if (m->gs->g[k].alive && pk_glass_value(&m->gs->g[k]) >= 99) pk_trophy_unlock(28);
        for (int k = 0; k < 3; k++) {
            int id = 0, alc = 0;
            if (pk_glass_take_selected(m->gs, 1, &id, &alc) && m->ch_pl_n < 3) {
                m->ch_pl_drinks[m->ch_pl_n] = id;
                m->ch_pl_alc[m->ch_pl_n++] = alc;
                m->ch_pl_sum += alc;
            }
            if (pk_glass_take_selected(m->gs, 2, &id, &alc) && m->ch_fam_n < 3) {
                m->ch_fam_drinks[m->ch_fam_n] = id;
                m->ch_fam_alc[m->ch_fam_n++] = alc;
                m->ch_fam_sum += alc;
            }
        }
        m->ch_strong_fam = m->ch_fam_sum >= 4;
        m->ch_strong_any = m->ch_fam_sum >= 4 || m->ch_pl_sum >= 4;
        MG_LOG("[MAIN] Cheer: jogador %d copo(s) (soma %d), Fam %d copo(s) (soma %d)", m->ch_pl_n, m->ch_pl_sum,
               m->ch_fam_n, m->ch_fam_sum);
        sealed_update(m);
        m->step = 2;
        m->t = 0.0f;
        break;
    case 2:   /* Cheer 13409: Delay (8 + 2) * 0,041667 s -> PlayFamAnim Cheers + WB_PlayerAnimation + CS_Battle_Cheers */
        if (m->t < 10.0f * 0.041667f) break;
        pk_chobi_fam_anim_tag(m->chobi, m->tr.sealed_on_cheer ? "Bacchus.Anim.Fam.MainGame.FinalCheers"
                                                          : "Bacchus.Anim.Fam.MainGame.Cheers");
        pk_chobi_player_anim_hide(m->chobi);
        pk_chobi_player_anim_ex(m->chobi, PARR_CHEER, 0, 0, 0, m->ch_pl_n > 1, 0.0f, 0.0f, 0.0f, 0.0f);
        skip_hide_hand(m);   /* 6529 */
        pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_Cheers");
        m->step = 3;
        m->t = 0.0f;
        break;
    case 3:   /* gate 13558: espera Fam Cheers E WB_PlayerAnimation terminarem */
        if (!fam_anim_finished(m) || !pk_chobi_player_anim_done(m->chobi)) break;
        m->step = 4;
        m->t = 0.0f;
        break;
    case 4:   /* To Drink 14546: Delay 0,5 + (8 + 2) * 0,041667 s -> Fam Drink.Strong/Weak + T2DArray_Player_Drink */
        if (m->t < 0.5f + 10.0f * 0.041667f) break;
        pk_chobi_fam_anim_tag(m->chobi, m->tr.sealed_on_cheer ? "Bacchus.Anim.Fam.MainGame.FinalDrink"
                                        : m->ch_strong_fam ? "Bacchus.Anim.Fam.MainGame.Drink.Strong"
                                                         : "Bacchus.Anim.Fam.MainGame.Drink.Weak");
        {   /* 7390: ArmForDrinkAnimation(Drink Alcohol Sum Player, WouldBustOnDrink) */
            int sum = m->tr.skip_player ? 0 : m->ch_pl_sum;
            m->nega_t = 0.0f;
            m->nega_arm = sum >= PK_NEGA_MIN_ALCOHOL || m->nega_test ? 1 + (pkt_would_bust_player(m, m->ch_pl_alc, m->ch_pl_n) != 0) : 0;
            if (m->nega_arm) MG_LOG("[MAIN] NegaPulse armado: alcool %d%s", sum, m->nega_arm == 2 ? ", estoura" : "");
        }
        pk_chobi_player_anim_hide(m->chobi);
        pk_chobi_player_anim_ex(m->chobi, PARR_DRINK, 0, 35, 0, m->ch_pl_n > 1, 350.0f, 0.0f, -350.0f, 0.0f);
        skip_hide_hand(m);   /* 9418 */
        m->ch_se_stage = 1;
        m->ch_se_t = 0.0f;
        m->ch_hide_pending = m->ch_strong_fam;
        m->ch_hide_t = 0.0f;
        m->step = 5;
        m->t = 0.0f;
        break;
    case 5:   /* Drink tocando: SE Drinking (0,22 s; +0,30 s se >1) + hide antecipado em 1,5 s se Strong */
        if (m->nega_arm && (m->t >= PK_NEGA_ANCHOR || pk_chobi_player_anim_done(m->chobi))) nega_fire(m);
        if (m->ch_se_stage == 1) {
            m->ch_se_t += dt;
            if (m->ch_se_t >= 0.22f) {
                se(m, "Drinking");
                m->ch_se_stage = m->ch_pl_n > 1 ? 2 : 0;
                m->ch_se_t = 0.0f;
            }
        } else if (m->ch_se_stage == 2) {
            m->ch_se_t += dt;
            if (m->ch_se_t >= 0.30f) {
                se(m, "Drinking");
                m->ch_se_stage = 0;
            }
        }
        if (m->ch_hide_pending) {
            m->ch_hide_t += dt;
            if (m->ch_hide_t >= 1.5f) {
                pk_chobi_player_anim_hide(m->chobi);
                m->ch_hide_pending = 0;
            }
        }
        /* no PC (fam_anim_done NULL) espera a animacao do jogador terminar para os SEs tocarem */
        if (m->chobi && m->chobi->world.fam_anim_done) {
            if (!m->chobi->world.fam_anim_done(m->chobi->world.user)) break;
        } else {
            if (!pk_chobi_player_anim_done(m->chobi)) break;
        }
        if (m->nega_arm) nega_fire(m);   /* 7343: NotifyDrinkAnimationFinished */
        {   /* 11579: PlayTrickAfterCheerScript (0x144df4360) -> WaitScriptFinished 40 s */
            int rank = 0;
            const char *sc = pkt_after_cheer_script(m, &rank);
            if (sc && m->chobi) {
                MG_LOG("[MAIN] AfterCheerScript %s (TrickRank %d)", sc, rank);
                m->ch_after_played = 1;
                pk_chobi_player_anim_hide(m->chobi);
                pk_chobi_run(m->chobi, sc);
            }
        }
        m->step = 6;
        m->t = 0.0f;
        break;
    case 6:   /* Cheer 11849: Delay (0,75 s se nao houve AfterCheerScript) -> 1479 WaitNegaPulse (ate 6 s) -> Delay 8 + 2 quadros
               * (0,041667 s) -> DrinkResult + Fam Result */
        if (m->ch_after_played == 1) {
            if (m->chobi && m->chobi->running && m->t < 40.0f) break;
            m->ch_after_played = 2;
            m->t = 0.0f;
        }
        if (m->nega_t > 0.0f && m->t >= (m->ch_after_played ? 0.0f : 0.75f) && m->t < 6.75f) {
            m->t = m->ch_after_played ? 0.0f : 0.75f;
            break;
        }
        if (m->t < (m->ch_after_played ? 2.0f * 0.041667f : 0.75f + 10.0f * 0.041667f)) break;
        pk_chobi_player_anim_hide(m->chobi);
        se(m, "CheersReaction");
        drink_res_open(m);
        pk_chobi_fam_anim_tag(m->chobi, m->tr.sealed_on_cheer ? "Bacchus.Anim.Fam.MainGame.FinalResult"
                                        : m->ch_strong_any ? "Bacchus.Anim.Fam.MainGame.Result.Strong"
                                                         : "Bacchus.Anim.Fam.MainGame.Result.Weak");
        m->cam_mode = PKM_CAM_WATCH_BOARD;
        m->face_req = 1;
        pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_Judge_Start");
        m->step = 7;
        m->t = 0.0f;
        break;
    case 7:   /* 4686: Apply Drink Bartender + Show Result Fam */
        pkt_drink_fam(m, m->ch_fam_alc, m->ch_fam_n, 1);
        pkt_gauge_add(m, m->ch_fam_n);   /* OnBartenderDrinkedForFamRuleGauge (0x144df2fa0) */
        MG_LOG("[MAIN] Fam bebeu %d -> alcool %d/%d (gauge %d/%d)%s", m->ch_fam_sum, m->fam_alcohol, m->fam_alcohol_max,
               m->fam_rule_gauge, m->fam_rule_gauge_max, m->fam_busted ? " (BUST)" : "");
        drink_res_show_fam(m);
        if (m->fam_busted) { pk_chobi_stop_bgm(m->chobi, 1.0f); m->bgm_key = -2; }
        m->step = 8;
        m->t = 0.0f;
        break;
    case 8:   /* WaitDelay(GetAlcoholUpdateEffectDuration(Fam) + 0,2) -> Apply Drink Player + Show Result Player */
        if (m->t < alcohol_effect_dur(m->ch_fam_sum) + 0.2f) break;
        {
            int psum = 0;
            if (m->ch_pl_n) psum = pkt_drink_player(m, m->ch_pl_alc, m->ch_pl_n, 1);
            for (int k = 0; k < m->ch_pl_n; k++) pk_trophy_drink(m->ch_pl_drinks[k]);   /* 0x144df30b0 */
            m->run_alcohol_consumed += psum > 0 ? psum : 0;   /* 0x144da9700: so soma o que entra */
            if (m->ch_pl_n && m->ch_fam_n) pkt_after_both_drank(m, m->ch_pl_sum, m->ch_fam_sum);
            MG_LOG("[MAIN] Jogador bebeu %d -> alcool %d/%d%s", psum, m->player_alcohol, m->player_alcohol_max,
                   m->player_busted ? " (BUST)" : "");
        }
        drink_res_show_player(m);
        if (m->player_busted || m->fam_busted) { pk_chobi_stop_bgm(m->chobi, 1.0f); m->bgm_key = -2; }
        m->step = 9;
        m->t = 0.0f;
        break;
    case 9:   /* WaitDelay(GetAlcoholUpdateEffectDuration(Player)) -> GlassPlacementHandler.Reset (0x144dc6b10) */
        if (m->t < alcohol_effect_dur(m->ch_pl_sum)) break;
        pk_glass_reset(m->gs);
        m->step = 10;
        m->t = 0.0f;
        break;
    case 10:  /* WaitDelay 1,0 -> OnFinishCheer -> After Cheer 13651 */
        if (m->t < 1.0f) break;
        for (int i = 0; i < m->ch_pl_n; i++) add_drink_to_deck_random(m, m->ch_pl_drinks[i]);
        for (int i = 0; i < m->ch_fam_n; i++) add_drink_to_deck_random(m, m->ch_fam_drinks[i]);
        /* Event.Glass.ReturnToDeck so encerra os efeitos de copo das cartas (pk_trick); Event.Drank ninguem escuta */
        if (m->player_busted || m->fam_busted) {
            m->face_req = -1;   /* Cheer 15180 (fim da ability): End Face To Camera */
            drink_res_close(m);
            m->cam_mode = PKM_CAM_NEAR;
            if (win_camera_held(m)) {
                m->win_cam_t = 2.0f;
                MG_LOG("[MAIN] camera da vitoria presa no placar (ate ReleaseWinCamera)");
            }
            enter(m, (m->player_busted && m->fam_busted) ? PKM_BUST_BOTH
                                                         : (m->player_busted ? PKM_BUST_PLAYER : PKM_BUST_BARTENDER));
            break;
        }
        m->step = 11;
        m->t = 0.0f;
        break;
    case 11:  /* Delay (4 + 2) * 0,041667 s -> remove WatchBoard + Idle + SelectedGlassBoth.AfterCheer */
        if (m->t < 6.0f * 0.041667f) break;
        m->cam_mode = PKM_CAM_NEAR;
        m->face_req = -1;
        drink_res_close(m);
        pk_chobi_fam_anim_tag(m->chobi, "Bacchus.Anim.Fam.MainGame.Idle");
        m->finished_1st_cheer = 1;
        /* SelectedGlassBoth 2315: se sobrou copo em GlassesOnBoard com offset != 0, desliza para o centro */
        if (m->gs && m->gs->n > 0 && pk_glass_location_offset(m->gs, 0, m->rem_off) == 0 &&
            (fabsf(m->rem_off[0]) > 1e-4f || fabsf(m->rem_off[1]) > 1e-4f || fabsf(m->rem_off[2]) > 1e-4f)) {
            m->step = 12;
            m->t = 0.0f;
        } else {
            m->step = 13;
            m->t = 0.0f;
        }
        break;
    case 12:  /* CurveFloat_GlassMoveToCenter (0,3 s): handler + rem_off * (1 - curve) */
        {
            float dur = m->gs->center_len > 0.0f ? m->gs->center_len : 0.3f;
            float a = pk_glass_eval_center_curve(m->gs, m->t > dur ? dur : m->t);
            float pos[3];
            for (int k = 0; k < 3; k++) pos[k] = m->gs->handler[k] + m->rem_off[k] * (1.0f - a);
            pk_glass_set_pos(m->gs, 0, pos);
            if (m->t >= dur) {
                pk_glass_open(m->gs, 0);
                m->step = 13;
                m->t = 0.0f;
            }
        }
        break;
    case 13:  /* ToEnd: Event.Turn.End -> GA_MainGameState_DrawCard */
        pkt_end_turn(m);
        enter(m, PKM_DRAW_CARD);
        break;
    }
}

/* ---- GA_MainGameState_DrawCard (assets_test/ga/GA_MainGameState_DrawCard.txt) + WB_MainGame_DrawCard ---- */
static void draw_card_close(PkMainGame *m)
{
    if (!m || !m->draw_card) return;
    pk_widget_free(&m->draw_card->ws);
    free(m->draw_card);
    m->draw_card = NULL;
}

static int draw_card_open(PkMainGame *m, const int *skills, const int *drinks, int n)
{
    draw_card_close(m);
    if (!m->has_whost || n <= 0) return -1;
    if (n > PKM_MAX_DRAW) n = PKM_MAX_DRAW;
    PkDrawCardUi *u = (PkDrawCardUi *)calloc(1, sizeof(*u));
    if (!u) return -1;
    if (pk_widget_init(&u->ws, m->s, m->ios, m->text, &m->whost) != 0 ||
        pk_widget_load(&u->ws, DRAW_CARD_PKG) != 0) {
        MG_LOG("[MAIN] WB_MainGame_DrawCard nao carregou");
        pk_widget_free(&u->ws);
        free(u);
        return -2;
    }
    u->ok_fadeout = pk_widget_anim_load(&u->ws, "FadeOut", &u->an_fadeout) == 0;
    PkWNode *hb = pk_widget_find(&u->ws, "HorizontalBox_Card");
    if (hb) {
        for (int i = 0; i < n; i++) {
            PkWNode *cn = pk_widget_instantiate(&u->ws, DRAW_ITEM_PKG);
            if (!cn) continue;
            cn->size_rule = 1;   /* SlateChildSize::Fill */
            cn->ha = 2;          /* HAlign_Center */
            cn->va = 2;          /* VAlign_Center */
            pk_widget_add_child(&u->ws, hb, cn, 0, 0);
            int k = u->ncards++;
            u->card[k] = cn;
            u->img[k] = pk_widget_find_in(cn, "Image");
            u->skill_idx[k] = skills[i];
            u->drink_id[k] = drinks[i];
            u->ok_change[k] = pk_widget_anim_load_in(&u->ws, DRAW_ITEM_PKG, cn, "ChangeToCard", &u->an_change[k]) == 0;
            u->ok_draw[k] = pk_widget_anim_load_in(&u->ws, DRAW_ITEM_PKG, cn, "Draw", &u->an_draw[k]) == 0;
            /* WB_MainGame_SkillCard_Draw.Construct (218): bIsSpecial && DrinkData ? DrinkData.Icon : T_GLASS_A_TYPEA_LOOP_0001 */
            const PkSkillItem *it = &m->skills[skills[i]];
            const PkDrinkInfo *di = pk_glass_drink(m->gs, drinks[i]);
            const char *init_tex = (it->special && di && di->icon[0]) ? di->icon : GLASS_LOOP_TEX;
            if (u->img[k]) pk_widget_set_brush_texture(&u->ws, u->img[k], init_tex, 400.0f, 400.0f);
        }
    }
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    m->draw_card = u;
    return 0;
}

static void draw_card_tick(PkMainGame *m, float dt)
{
    PkDrawCardUi *u = m->draw_card;
    if (!u) return;
    int dirty = 0;
    for (int i = 0; i < u->ncards; i++) {
        if (u->on_change[i]) {
            u->t_change[i] += dt;
            if (u->t_change[i] >= u->an_change[i].length) { u->t_change[i] = u->an_change[i].length; u->on_change[i] = 0; }
            pk_widget_anim_apply(&u->an_change[i], u->t_change[i]);
            dirty = 1;
        }
        if (u->on_draw[i]) {
            u->t_draw[i] += dt;
            if (u->t_draw[i] >= u->an_draw[i].length) { u->t_draw[i] = u->an_draw[i].length; u->on_draw[i] = 0; }
            pk_widget_anim_apply(&u->an_draw[i], u->t_draw[i]);
            dirty = 1;
        }
    }
    if (u->on_fadeout) {
        u->t_fadeout += dt;
        if (u->t_fadeout >= u->an_fadeout.length) { u->t_fadeout = u->an_fadeout.length; u->on_fadeout = 0; }
        pk_widget_anim_apply(&u->an_fadeout, u->t_fadeout);
        dirty = 1;
    }
    if (dirty) pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static void st_draw_card(PkMainGame *m, float dt)
{
    m->t += dt;
    if (m->trick && m->trick->has_ws) trick_tick_cards(m, dt);
    switch (m->step) {
    case 0: {
        m->cam_mode = PKM_CAM_BEFORE_START;
        if (m->t < 0.8f) break;                            /* WaitDelay 0,8 */
        int sk[PKM_MAX_DRAW], dr[PKM_MAX_DRAW], rep = 0;
        int n = pkt_draw_list(m, sk, dr, PKM_MAX_DRAW, &rep);
        if (trick_open_cards(m, 1) != 0) se(m, "Framein");   /* ShowHandCards(bIsDrawCard = true) */
        if (n <= 0) {
            MG_LOG("[MAIN] DrawCard: 0 cartas sorteadas -> Finish");
            m->cam_mode = PKM_CAM_NEAR;
            m->step = 5;
            m->t = 0.0f;
            break;
        }
        MG_LOG("[MAIN] DrawCard: %d carta(s) sorteada(s) (1a SkillID %d)", n, m->skills[sk[0]].id);
        draw_card_open(m, sk, dr, n);
        m->step = 1;
        m->t = 0.0f;
        break;
    }
    case 1:   /* WaitDelayOrInput(0,5) -> ChangeToCard + SE TakeTrickCard */
        if (m->t < 0.5f && !m->in_confirm) break;
        se(m, "TakeTrickCard");
        if (m->draw_card) {
            PkDrawCardUi *u = m->draw_card;
            for (int i = 0; i < u->ncards; i++) {
                const PkSkillItem *it = &m->skills[u->skill_idx[i]];
                int rank = trick_eff_rank(m, u->skill_idx[i]);
                const char *tex = (it->active.present && it->active.icons[rank][0]) ? it->active.icons[rank]
                                : (it->buff.present && it->buff.icons[rank][0]) ? it->buff.icons[rank] : it->icon;
                if (u->img[i] && tex[0]) pk_widget_set_brush_texture(&u->ws, u->img[i], tex, 225.0f, 400.0f);
                if (u->ok_change[i]) {
                    u->on_change[i] = 1;
                    u->t_change[i] = 0.0f;
                    pk_widget_anim_apply(&u->an_change[i], 0.0f);
                }
            }
            pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        }
        m->step = 2;
        m->t = 0.0f;
        break;
    case 2:   /* WaitDelay(0,5) -> StartDraw (SE TrickCardServe se >1) */
        if (m->t < 0.5f) break;
        if (m->draw_card) {
            PkDrawCardUi *u = m->draw_card;
            if (u->ncards > 1) se(m, "TrickCardServe");
            for (int i = 0; i < u->ncards; i++) {
                if (u->ok_draw[i]) {
                    u->on_draw[i] = 1;
                    u->t_draw[i] = 0.0f;
                    pk_widget_anim_apply(&u->an_draw[i], 0.0f);
                }
            }
            pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        }
        m->step = 3;
        m->t = 0.0f;
        break;
    case 3:   /* aguarda animacao Draw de todas as cartas -> OnDrawed: adiciona na mao */
        if (m->draw_card) {
            PkDrawCardUi *u = m->draw_card;
            int busy = 0;
            for (int i = 0; i < u->ncards; i++) if (u->on_draw[i]) busy = 1;
            if (busy) break;
            for (int i = 0; i < u->ncards; i++) {
                pkt_add_card(m, m->skills[u->skill_idx[i]].id, 1);   /* AllowOverLimit 0x144e05820 */
                if (u->img[i]) u->img[i]->vis = VIS_COLLAPSED;
            }
            if (m->trick && m->trick->has_ws) trick_sync(m, m->trick, 0);
            pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        }
        m->step = 4;
        m->t = 0.0f;
        break;
    case 4:   /* WaitDelayOrInput(1,0) -> Finish: DiscardMode (excesso vira +20 moedas/carta) + FadeOut */
        if (m->t < 1.0f && !m->in_confirm) break;
        if (m->nhand > m->hand_limit) {
            if (m->trick && m->trick->has_ws && trick_discard_enter(m) > 0) {
                draw_card_close(m);
                if (m->hud) pk_hud_coin_start(m->hud);   /* PopCoinUI */
                m->step = 6;
                m->t = 0.0f;
                break;
            }
            /* sem host de UI (testes): descarta as ultimas */
            for (int i = m->hand_limit; i < m->nhand; i++) MG_LOG("[MAIN] descarte sem tela: carta %d", m->skills[m->hand[i].skill_idx].id);
            int nd = m->nhand - m->hand_limit;
            m->nhand = m->hand_limit;
            discard_pay(m, nd);
        }
        if (m->draw_card && m->draw_card->ok_fadeout) {
            m->draw_card->on_fadeout = 1;
            m->draw_card->t_fadeout = 0.0f;
            pk_widget_anim_apply(&m->draw_card->an_fadeout, 0.0f);
            pk_widget_layout(&m->draw_card->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        }
        m->cam_mode = PKM_CAM_NEAR;
        m->step = 5;
        m->t = 0.0f;
        break;
    case 5:   /* WaitDelay(0,5) -> TransitionToNextState (GA_MainGameState_SuggestChangeRules) */
        if (m->t < 0.5f) break;
        draw_card_close(m);
        trick_close_cards(m);
        enter(m, PKM_SUGGEST_RULES);
        break;
    case 6:   /* OnDiscardConfirmed (ConfirmDiscard 0x144e6c610 -> 0x144e09780) */
        if (!m->trick || !m->trick->disc_done) break;
        m->step = 7;
        m->t = 0.0f;
        break;
    case 7:   /* 0,8 s -> OutCoinUI -> FadeOut */
        if (m->t < 0.8f) break;
        if (m->hud) pk_hud_coin_end(m->hud);
        m->cam_mode = PKM_CAM_NEAR;
        m->step = 5;
        m->t = 0.0f;
        break;
    }
}

/* ---- GA_MainGameState_SuggestChangeRules (assets_test/ga/GA_MainGameState_SuggestChangeRules.txt) ----
 * IsFamRuleGaugeFull (0x144df2790: gauge >= max(1, FamRuleGaugeMax=3)):
 *   falso: PlayFamAnim Idle -> AddCurrentTurn(1) -> PlayDrinkToBoard.
 *   verdadeiro: SelectRandomFamSkillItem -> CS_Battle_FamRule_Suggest + Fam Suggest -> 0,2 s WB_MainGame_SuggestFamRule
 *     -> 0,4 s WB_Choise (SYS_05BTN_ING_050 Trocar / SYS_05BTN_ING_051 Aceitar, UseMoney = GetFamRuleChangeCost 0x144df1400)
 *     + PopCoinUI -> Esquerda: PayFamRuleChangeCost (0x144df3310) + re-sorteia; Direita: OutCoinUI -> 0,5 s ->
 *     ApplyFamSkill (0x144deb9c0) + Fam Suggest.Yes -> CS_Battle_FamRule_CutIn + 0,9 s + 6*0,041667 s -> ResetFamRuleGauge
 *     -> AddCurrentTurn(1) -> PlayDrinkToBoard. */
static void suggest_ui_close(PkMainGame *m)
{
    if (!m || !m->suggest_ui) return;
    pk_widget_free(&m->suggest_ui->ws);
    free(m->suggest_ui);
    m->suggest_ui = NULL;
}

static PkWNode *parent_of(PkWNode *root, const PkWNode *n)
{
    if (!root || !n) return NULL;
    for (int i = 0; i < root->nkids; i++) {
        PkWNode *p = root->kids[i] == n ? root : parent_of(root->kids[i], n);
        if (p) return p;
    }
    return NULL;
}

/* mesma posicao no painel */
static void copy_slot(PkWNode *d, const PkWNode *o)
{
    memcpy(d->off, o->off, sizeof(d->off));
    memcpy(d->anc, o->anc, sizeof(d->anc));
    memcpy(d->align, o->align, sizeof(d->align));
    memcpy(d->pad, o->pad, sizeof(d->pad));
    memcpy(d->rt_t, o->rt_t, sizeof(d->rt_t));
    d->autosize = o->autosize;
    d->ha = o->ha;
    d->va = o->va;
    d->size_rule = o->size_rule;
    d->size_val = o->size_val;
    d->zorder = o->zorder;
}

/* WB_CommonDialogue com a regra (item de fam_skills) */
void pk_maingame_rule_dialogue(PkMainGame *m, PkWidgetSys *ws, PkWNode *dlg, int item)
{
    const PkFamSkillItem *it = &m->fam_skills[item];
    PkWNode *obi = pk_widget_find_in(dlg, "DialogueBox_Obi");
    PkWNode *th  = pk_widget_find_in(dlg, "Text_Heading");
    PkWNode *tm  = pk_widget_find_in(dlg, "00_Text_Main");
    PkWNode *tt  = pk_widget_find_in(dlg, "Text_Type");
    PkWNode *sw  = pk_widget_find_in(dlg, "WidgetSwitcher_Bottom");
    PkWNode *h1  = pk_widget_find_in(dlg, "HelpButton_FamTrick"), *h2 = pk_widget_find_in(dlg, "HelpButton_DrunkTrick");
    if (h1) h1->vis = VIS_COLLAPSED;   /* pk_help mostra o da sugestao */
    if (h2) h2->vis = VIS_COLLAPSED;
    if (obi) pk_widget_set_brush_texture(ws, obi, DLG_OBI_FAM, 0.0f, 0.0f);
    if (th && it->name_key[0]) pk_widget_set_text(ws, th, loc(m, it->name_key));
    if (tm && it->desc_key[0]) pk_widget_set_text(ws, tm, loc(m, it->desc_key));
    if (tt) tt->vis = VIS_COLLAPSED;
    if (sw) sw->vis = VIS_COLLAPSED;
}

static int suggest_ui_open(PkMainGame *m)
{
    suggest_ui_close(m);
    if (!m->has_whost || m->tr.sug[0] < 0) return -1;
    PkSuggestRuleUi *u = (PkSuggestRuleUi *)calloc(1, sizeof(*u));
    if (!u) return -1;
    if (pk_widget_init(&u->ws, m->s, m->ios, m->text, &m->whost) != 0 ||
        pk_widget_load(&u->ws, SUGGEST_PKG) != 0) {
        MG_LOG("[MAIN] WB_MainGame_SuggestFamRule nao carregou");
        pk_widget_free(&u->ws);
        free(u);
        return -2;
    }
    for (int k = 0; k < 2 && m->tr.sug[k] >= 0; k++) {
        PkWNode *dlg = pk_widget_find(&u->ws, "Dialogue");
        if (k) {   /* ShowSuggestPartnerDialog(widget, 244) 0x144e6a900: o 1o painel sobe 244, o par fica no lugar */
            PkWNode *par = parent_of(u->ws.root, dlg), *d2 = par ? pk_widget_instantiate(&u->ws, DLG_PKG) : NULL;
            if (!d2 || pk_widget_add_child(&u->ws, par, d2, 0, 0) != 0) { MG_LOG("[MAIN] 2o painel da regra nao abriu"); break; }
            copy_slot(d2, dlg);
            dlg->rt_t[0] = 0.0f;
            dlg->rt_t[1] = -244.0f;
            dlg = d2;
        }
        if (!dlg) break;
        pk_maingame_rule_dialogue(m, &u->ws, dlg, m->tr.sug[k]);
        if (!k) u->ok_in = pk_widget_anim_load_in(&u->ws, DLG_PKG, dlg, "In", &u->an_in) == 0;
        if (!k && u->ok_in) { u->on_in = 1; u->t_in = 0.0f; pk_widget_anim_apply(&u->an_in, 0.0f); }
    }
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    m->suggest_ui = u;
    return 0;
}

static void suggest_ui_tick(PkMainGame *m, float dt)
{
    PkSuggestRuleUi *u = m->suggest_ui;
    if (!u || !u->on_in) return;
    u->t_in += dt;
    if (u->t_in >= u->an_in.length) { u->t_in = u->an_in.length; u->on_in = 0; }
    pk_widget_anim_apply(&u->an_in, u->t_in);
    pk_widget_layout(&u->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static void suggest_finish_turn(PkMainGame *m)
{
    /* K2_OnEndAbility (4911): AddCurrentTurn(1) + Event.CoolOff.Finish */
    m->current_turn += 1;
    m->first_trick_id = -1;
    m->turn_tricks = 0;
    MG_LOG("[MAIN] SuggestChangeRules -> turno %d (gauge %d/%d)", m->current_turn, m->fam_rule_gauge, m->fam_rule_gauge_max);
    /* Event.CoolOff.Finish: nenhum asset escuta */
    enter(m, PKM_PLAY_DRINK);
}

static void st_suggest_rules(PkMainGame *m, float dt)
{
    m->t += dt;
    switch (m->step) {
    case 0:
        if (m->fam_rule_gauge < m->fam_rule_gauge_max || m->nfam_skills <= 0) {
            if (m->fam_rule_gauge >= m->fam_rule_gauge_max) m->fam_rule_gauge = 0;
            pk_chobi_fam_anim_tag(m->chobi, TAG_IDLE);
            suggest_finish_turn(m);
            break;
        }
        m->tr.changes = 0;
        if (pkt_fam_pick(m) != 0) {
            MG_LOG("[MAIN] SuggestChangeRules: nenhuma regra disponivel");
            pkt_gauge_reset(m);
            pk_chobi_fam_anim_tag(m->chobi, TAG_IDLE);
            suggest_finish_turn(m);
            break;
        }
        MG_LOG("[MAIN] SuggestChangeRules: Fam sugeriu regra ID %d + %d (custo troca %d)", m->fam_skills[m->tr.sug[0]].id,
               m->tr.sug[1] >= 0 ? m->fam_skills[m->tr.sug[1]].id : 0, pkt_fam_cost(m));
        pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_FamRule_Suggest");
        m->fam_rule_seen = 1;
        pk_chobi_fam_anim_tag(m->chobi, "Bacchus.Anim.Fam.MainGame.Suggest");
        m->step = 1;
        m->t = 0.0f;
        break;
    case 1:   /* GetFamTrickSuggestUIDelay(0,2) -> WB_MainGame_SuggestFamRule */
        if (m->t < 0.2f) break;
        suggest_ui_open(m);
        m->step = 2;
        m->t = 0.0f;
        break;
    case 2: {   /* GetFamTrickSuggestUIDelay(0,4) -> WB_Choise (SYS_05BTN_ING_050 / 051) + PopCoinUI */
        if (m->t < 0.4f) break;
        int cost = pkt_fam_cost(m);
        const char *tl = pk_text_get(m->text, "SYS_05BTN_ING_050");
        const char *tr = pk_text_get(m->text, "SYS_05BTN_ING_051");
        pk_chobi_choice_open(m->chobi, tl ? tl : "Change", tr ? tr : "Accept", 1, cost, m->coins, 1);
        if (m->hud) pk_hud_coin_start(m->hud);
        m->step = 3;
        m->t = 0.0f;
        break;
    }
    case 3: {   /* escolha do jogador: Left = Trocar (paga moedas), Right = Aceitar */
        int ev = pk_chobi_choice_poll(m->chobi);
        if (ev & PKC_CHEV_LEFT) {
            int cost = pkt_fam_cost(m);
            if (cost > 0 && m->coins >= cost) {
                int old = m->coins;
                m->coins -= cost;
                pk_trophy_coins(old, m->coins);
                if (m->hud) pk_hud_coin_changed(m->hud, old, m->coins);
            }
            m->tr.changes++;
            pkt_fam_pick(m);
            int nc = pkt_fam_cost(m);
            pk_chobi_choice_money(m->chobi, nc);
            if (m->coins < nc) pk_chobi_choice_disable(m->chobi, 0);
            MG_LOG("[MAIN] SuggestChangeRules: trocou -> regra ID %d (custo %d, moedas %d)",
                   m->fam_skills[m->tr.sug[0]].id, nc, m->coins);
            suggest_ui_open(m);
            pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_FamRule_Suggest");
        }
        if (ev & PKC_CHEV_RIGHT_FAST) {
            if (m->hud) pk_hud_coin_end(m->hud);
        }
        if (ev & PKC_CHEV_RIGHT) {
            pk_chobi_choice_remove(m->chobi);
            suggest_ui_close(m);
            m->step = 4;
            m->t = 0.0f;
        }
        break;
    }
    case 4:   /* WaitDelay 0,5 -> ApplyFamSkill + Fam Suggest.Yes */
        if (m->t < 0.5f) break;
        pkt_fam_apply(m);
        pk_chobi_fam_anim_tag(m->chobi, "Bacchus.Anim.Fam.MainGame.Suggest.Yes");
        m->step = 5;
        m->t = 0.0f;
        break;
    case 5:   /* aguarda Fam Suggest.Yes -> CS_Battle_FamRule_CutIn + WaitDelay 0,9 */
        if (!fam_anim_finished(m)) break;
        pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_FamRule_CutIn");
        m->step = 6;
        m->t = 0.0f;
        break;
    case 6:   /* WaitDelay 0,9 + 6*0,041667 s -> ResetFamRuleGauge -> PlayDrinkToBoard */
        if (m->t < 0.9f + 6.0f * 0.041667f) break;
        pkt_gauge_reset(m);
        suggest_finish_turn(m);
        break;
    }
}

/* ---- WB_MainGame_Board (placar de alcool 512x512 no WidgetComponent do BP_Board) ---- */
static void board_ui_close(PkMainGame *m)
{
    if (!m || !m->board_ui) return;
    pk_widget_free(&m->board_ui->ws);
    if (m->board_ui->back_ok) pk_widget_free(&m->board_ui->back);
    free(m->board_ui);
    m->board_ui = NULL;
}

static void board_ui_sync(PkMainGame *m, float dt)
{
    if (!m || !m->has_whost || (m->state == PKM_NONE && !m->pv_on && !m->board_ui)) return;
    if (!m->board_ui) {
        PkBoardUi *u = (PkBoardUi *)calloc(1, sizeof(*u));
        if (!u) return;
        if (pk_widget_init(&u->ws, m->s, m->ios, m->text, &m->whost) != 0 ||
            pk_widget_load(&u->ws, BOARD_UI_PKG) != 0) {
            pk_widget_free(&u->ws);
            free(u);
            return;
        }
        PkWNode *sf = pk_widget_find(&u->ws, "Score_Fam");
        PkWNode *sp = pk_widget_find(&u->ws, "Score_Player");
        if (sf) {
            PkWNode *nm = pk_widget_find_in(sf, "TextBlock_Name");
            u->fam_cur = pk_widget_find_in(sf, "TextBlock_Score");
            u->fam_max = pk_widget_find_in(sf, "TextBlock_MAX");
            /* TextBlock_Name.SetText(Name) (Board_Score, bytecode 83); Name da instancia Score_Fam = SYS_05BTN_BOARD_000
             * ("FEMME"; o "FAM" do asset e so rascunho) e Score Text Color = branco nas duas colunas */
            const char *t = m->text ? pk_text_get(m->text, "SYS_05BTN_BOARD_000") : NULL;
            if (nm) pk_widget_set_text(&u->ws, nm, t ? t : "FEMME");
            if (u->fam_cur) for (int i = 0; i < 4; i++) u->fam_cur->color[i] = 1.0f;
        }
        if (sp) {
            PkWNode *nm = pk_widget_find_in(sp, "TextBlock_Name");
            u->pl_cur = pk_widget_find_in(sp, "TextBlock_Score");
            u->pl_max = pk_widget_find_in(sp, "TextBlock_MAX");
            const char *t = m->text ? pk_text_get(m->text, "SYS_05BTN_BOARD_010") : NULL;   /* Name da instancia Score_Player */
            if (nm) pk_widget_set_text(&u->ws, nm, t ? t : "YOU");
            if (u->pl_cur) for (int i = 0; i < 4; i++) u->pl_cur->color[i] = 1.0f;
        }
        u->last_fm = u->last_pm = -999;
        u->ok_an[0] = sf && pk_widget_anim_load_in(&u->ws, BOARD_SCORE_PKG, sf, "Change", &u->an[0]) == 0;
        u->ok_an[1] = sp && pk_widget_anim_load_in(&u->ws, BOARD_SCORE_PKG, sp, "Change", &u->an[1]) == 0;
        if (!u->ok_an[0] || !u->ok_an[1]) MG_LOG("[MAIN] placar: animacao Change nao carregou (%d %d)", u->ok_an[0], u->ok_an[1]);
        /* verso: WB_MainGame_Board_Drink; o Reset (StartWatchDrinkFocus, todo turno) deixa nome e "+n" vazios */
        if (pk_widget_init(&u->back, m->s, m->ios, m->text, &m->whost) == 0 && pk_widget_load(&u->back, BOARD_UI_PKG "_Back") == 0) {
            PkWNode *pl = pk_widget_find(&u->back, "TextBlock_Plus");
            if (pl) pk_widget_set_text(&u->back, pl, "");
            u->back_ok = 1;
        } else pk_widget_free(&u->back);
        m->board_ui = u;
    }
    PkBoardUi *u = m->board_ui;
    int now[2] = { m->fam_alcohol, m->player_alcohol }, dirty = 0;
    int snap = !u->ready || m->board_snap || (m->state == PKM_NONE && !m->pv_on);
    PkWNode *cur[2] = { u->fam_cur, u->pl_cur };
    char buf[32];
    m->board_snap = 0;
    m->board_snaps += (unsigned)snap;
    u->ready = 1;
    for (int i = 0; i < 2; i++) {
        PkBoardCount *c = &u->cnt[i];
        int step = 0, was = c->on, text = snap && (c->cur != now[i] || c->on || u->last_fm == -999);
        if (snap) pk_board_count_set(c, now[i]);
        else if (c->goal != now[i]) {
            int n = abs(now[i] - c->goal);
            step = pk_board_count_to(c, now[i], alcohol_effect_dur(n));
            MG_LOG("[MAIN] placar: %s conta %d passo(s) ate %d (%.2f s)", i ? "jogador" : "Fam", n, now[i], (double)alcohol_effect_dur(n));
        } else step = pk_board_count_tick(c, dt);
        if (step) {
            pk_board_count_sound(c->cur > u->shown[i], c->count, buf, sizeof(buf));
            se(m, buf);
            m->shake_req++;
        }
        if ((step || text) && cur[i]) {
            snprintf(buf, sizeof(buf), "%d", c->cur);
            pk_widget_set_text(&u->ws, cur[i], buf);
            dirty = 1;
        }
        if (step || text) u->shown[i] = c->cur;
        if (u->ok_an[i] && (c->on || was)) {   /* PlayRate = duracao da animacao / duracao do passo */
            pk_widget_anim_apply(&u->an[i], c->on ? c->t / c->step * u->an[i].length : u->an[i].length);
            dirty = 1;
        }
    }
    if (u->last_fm != m->fam_alcohol_max || u->last_pm != m->player_alcohol_max) {
        u->last_fm = m->fam_alcohol_max;
        u->last_pm = m->player_alcohol_max;
        if (u->fam_max) { snprintf(buf, sizeof(buf), "%d", m->fam_alcohol_max); pk_widget_set_text(&u->ws, u->fam_max, buf); }
        if (u->pl_max)  { snprintf(buf, sizeof(buf), "%d", m->player_alcohol_max); pk_widget_set_text(&u->ws, u->pl_max, buf); }
        dirty = 1;
    }
    if (dirty) pk_widget_layout(&u->ws, 512.0f, 512.0f);
}

/* ---- GA_MainGameState_BustBartender / BustPlayer / BustBoth / GameOver ---- */
static void ensure_game_level(PkMainGame *m)
{
    int lv = m->game_level < 1 ? 1 : (m->game_level > 5 ? 5 : m->game_level);
    pk_trophy_level(lv);
    if (m->loaded_game_level == lv) return;
    char path[128];
    snprintf(path, sizeof(path), "/Game/Bacchus/Gameplay/MainGame/Level/DA_GameLevel_%02d", lv);
    if (level_load(m, path) == 0) m->loaded_game_level = lv;
}

/* GA_MainGameState_BustBartender (assets_test/ga/GA_MainGameState_BustBartender.txt):
 * MarkFamWon() -> true (1a vitoria): CS_EVENT_010_00; false: CS_Battle_Win. Os scripts encerram a rodada e chamam
 * StartSearchMode + EnablePlayerControl. (bIsRecoverCoinFlip = carta, UNIMPL) */
static void st_bust_bartender(PkMainGame *m, float dt)
{
    (void)dt;
    switch (m->step) {
    case 0: {
        int first_win = !m->fam_won_once;
        m->fam_won_once = 1;
        pk_trophy_unlock(2);   /* FAM_WIN */
        m->cleared_round++;   /* AdvanceClearedRoundIndex; o nivel so avanca no inicio da rodada (0x144e35b20) */
        m->level_wins++;
        /* o XP (AddBattleXP) so entra na tela de crescimento (pk_growth) */
        m->after_retry = 0;   /* AdvanceClearedRoundIndex */
        pk_maingame_mark(m, PKR_F_FIRST_HELP);
        if (m->host.on_save) m->host.on_save(m->host.user);
        const char *sc = first_win ? "/Game/Bacchus/EventScript/Event/EVENT_010/CS_EVENT_010_00"
                                   : "/Game/Bacchus/EventScript/Battle/CS_Battle_Win";
        MG_LOG("[MAIN] BustBartender (first_win=%d, cleared_round=%d, lv=%d, xp=%d) -> %s", first_win,
               m->cleared_round, m->game_level, m->total_xp, sc);
        pk_chobi_run(m->chobi, sc);
        m->step = 1;
        break;
    }
    case 1:
        if (m->chobi && m->chobi->running) break;
        MG_LOG("[MAIN] BustBartender: script terminou -> K2_EndAbility");
        enter(m, PKM_NONE);
        break;
    }
}

/* GA_MainGameState_BustPlayer (assets_test/ga/GA_MainGameState_BustPlayer.txt):
 * LP == 0 -> CS_EVENT_020_00 -> GA_MainGameState_GameOver; LP > 0 -> CS_Battle_Lose -> K2_EndAbility. */
static void st_bust_player(PkMainGame *m, float dt)
{
    (void)dt;
    switch (m->step) {
    case 0:
        /* 0x144df4960: excesso de alcool >= max(1, DA_MainGameRule +0xec = 10) -> pode cair na escada (TripDeath) */
        m->trip_armed = m->player_alcohol - m->player_alcohol_max >= 10;
        if (m->lp == 0) {
            MG_LOG("[MAIN] BustPlayer (LP=0) -> CS_EVENT_020_00");
            pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Event/EVENT_020/CS_EVENT_020_00");
            m->step = 1;
        } else {
            MG_LOG("[MAIN] BustPlayer (LP=%d) -> CS_Battle_Lose", m->lp);
            pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_Lose");
            m->step = 2;
        }
        break;
    case 1:
        if (m->chobi && m->chobi->running) break;
        enter(m, PKM_GAME_OVER);
        break;
    case 2:
        if (m->chobi && m->chobi->running) break;
        enter(m, PKM_NONE);
        break;
    }
}

/* GA_MainGameState_BustBoth (assets_test/ga/GA_MainGameState_BustBoth.txt):
 * CS_Battle_Draw (chama RestartMainGame no fim) -> K2_EndAbility. */
static void st_bust_both(PkMainGame *m, float dt)
{
    (void)dt;
    switch (m->step) {
    case 0:
        MG_LOG("[MAIN] BustBoth -> CS_Battle_Draw");
        pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_Draw");
        m->step = 1;
        break;
    case 1:
        if (m->chobi && m->chobi->running) break;
        enter(m, PKM_NONE);
        break;
    }
}

/* GA_MainGameState_GameOver (assets_test/ga/GA_MainGameState_GameOver.txt):
 * CS_Battle_GameOver -> cria WB_GameOver (AddToPlayerScreen 0) -> Direita: ResetProgressForNewGame + OpenLevel;
 * Esquerda: titulo. No Modo Desafio a tela so tem a escolha (bChallengeChoiceOnly). */
static void st_game_over(PkMainGame *m, float dt)
{
    m->t += dt;
    switch (m->step) {
    case 0:
        pk_maingame_mark(m, PKR_F_FIRST_HELP);
        MG_LOG("[MAIN] GameOver (xp=%d) -> CS_Battle_GameOver", m->total_xp);
        pk_chobi_run(m->chobi, "/Game/Bacchus/EventScript/Battle/CS_Battle_GameOver");
        m->step = 1;
        m->t = 0.0f;
        break;
    case 1:
        if (m->chobi && m->chobi->running) break;
        if (pk_growth_open(m, m->game_level == 5 ? PKGR_CHOICE_ONLY : PKGR_GAME_OVER, "") != 0) {
            m->want_title = 1;
            enter(m, PKM_NONE);
            break;
        }
        m->step = 2;
        break;
    case 2:
        if (!m->growth_res) break;
        pk_maingame_growth_end(m);
        enter(m, PKM_NONE);
        break;
    }
}

int pk_maingame_fam_max(const PkMainGame *m)
{
    ensure_game_level((PkMainGame *)m);
    return fam_alcohol_max(m);
}

void pk_maingame_growth_end(PkMainGame *m)
{
    if (m->growth_res == PKGR_RETRY) m->want_retry = 1;
    else if (m->growth_res == PKGR_TITLE) m->want_title = 1;
    MG_LOG("[MAIN] tela de crescimento: %s", m->want_retry ? "continuar" : m->want_title ? "titulo" : "fim");
    m->growth_res = 0;
}

void pk_maingame_update(PkMainGame *m, float dt)
{
    if (!m->ok) return;
    if (m->growth && !m->growth_res) m->growth_res = pk_growth_update(m, dt);
    pk_ending_update(m, dt);
    pktf_tick(&m->tf, dt);
    if (m->win_cam_t > 0.0f) m->win_cam_t -= dt;
    /* LS_GlassShuffle (1,17 s) continua ate o fim mesmo depois que SelectTrickCard comeca aos 0,8 s */
    if (m->sh_active && m->gs && m->gs->sh_done) {
        m->sh_active = 0;
        se(m, "PutGlass");
        handler_shuffle(m);
        /* Event Shuffle.End: ninguem escuta; PlayEffects(ToGlass): nenhum DA_Drink preenche */
    }
    if (m->trick && m->trick->has_ws && m->trick->check) trick_tick_cards(m, dt);
    trick_tick_frame(m, dt);
    drink_res_tick(m, dt);
    draw_card_tick(m, dt);
    suggest_ui_tick(m, dt);
    board_ui_sync(m, dt);
    board_watch_tick(m);
    switch (m->state) {
    case PKM_START: st_start(m, dt); break;
    case PKM_PLAY_DRINK: st_play_drink(m, dt); break;
    case PKM_SHUFFLE: st_shuffle(m, dt); break;
    case PKM_SELECT_TRICK: st_select_trick(m, dt); break;
    case PKM_SELECT_GLASS_PLAYER: st_select_glass_player(m, dt); break;
    case PKM_SELECT_GLASS_BARTENDER: st_select_glass_bartender(m, dt); break;
    case PKM_SELECTED_BOTH: st_selected_both(m, dt); break;
    case PKM_DRAW_CARD: st_draw_card(m, dt); break;
    case PKM_SUGGEST_RULES: st_suggest_rules(m, dt); break;
    case PKM_BUST_BARTENDER: st_bust_bartender(m, dt); break;
    case PKM_BUST_PLAYER: st_bust_player(m, dt); break;
    case PKM_BUST_BOTH: st_bust_both(m, dt); break;
    case PKM_GAME_OVER: st_game_over(m, dt); break;
    case PKM_NONE: break;
    default:
        if (m->step == 0) {
            MG_LOG("[UNIMPLEMENTED] GA_MainGameState_%s", k_state_name[m->state < PKM_UNIMPL ? m->state : PKM_UNIMPL]);
            m->step = 1;
        }
        break;
    }
    m->in_dir = m->in_confirm = m->in_cancel = m->in_tap = 0;
}

int pk_maingame_ctx_get(const PkMainGame *m, int ctx, const char *prop, double *out)
{
    if (ctx == 2) {
        if (!strcmp(prop, "CurrentGameLevel")) { *out = m->game_level; return 0; }
        if (!strcmp(prop, "bIsMultipleOfTenRound")) { *out = (m->cleared_round + 1) % 10 == 0; return 0; }
        if (!strcmp(prop, "Coin")) { *out = m->coins; return 0; }
    } else if (ctx == 3) {
        if (!strcmp(prop, "CurrentPhase")) { *out = m->current_phase; return 0; }
        if (!strcmp(prop, "CurrentRoundNumber")) { *out = m->level_wins + 1; return 0; }
        if (!strcmp(prop, "CurrentTurn")) { *out = m->current_turn; return 0; }
        if (!strcmp(prop, "TripDeathArmed")) { *out = m->trip_armed; return 0; }
        if (!strcmp(prop, "EndingsMask")) { *out = m->endings_mask; return 0; }
        if (!strcmp(prop, "RemainLife")) { *out = m->lp; return 0; }
        if (!strcmp(prop, "FamOverkill")) { *out = m->fam_alcohol >= m->fam_alcohol_max + 10 ? 1 : 0; return 0; }
        if (!strcmp(prop, "FamSkillID")) { *out = m->tr.sug[0] >= 0 ? m->fam_skills[m->tr.sug[0]].id : 0; return 0; }
        if (!strcmp(prop, "PartnerFamSkillID")) { *out = m->tr.sug[1] >= 0 ? m->fam_skills[m->tr.sug[1]].id : 0; return 0; }
        if (!strcmp(prop, "IsFirst")) { *out = m->fam_rule_seen ? 0 : 1; return 0; }
        if (!strcmp(prop, "FamTrickCutIn")) { *out = pkt_cutin(m); return 0; }
        if (!strcmp(prop, "FamDefeatSealed") || !strcmp(prop, "FamDefeatSealedOnCheer")) { *out = m->tr.sealed_on_cheer; return 0; }
        if (!strcmp(prop, "TrickOveruse")) { *out = pkt_overuse(m); return 0; }
        if (!strcmp(prop, "TrickRank")) { *out = m->tr.use_rank; return 0; }
        if (!strcmp(prop, "FamTableLevel")) {
            const PkRoundData *r = round_data(m, m->round_index);
            *out = r ? r->fam_table_level : 0;
            return 0;
        }
        if (!strcmp(prop, "ChallengeMode")) { *out = m->game_level == 5; return 0; }   /* 0x144d90c50 */
        if (!strcmp(prop, "AfterRetry")) { *out = m->after_retry; return 0; }            /* 0x144d90910 (+0x199) */
        if (pk_mgext_get(m, prop, out) == 0) return 0;
        if (!strcmp(prop, "FamInRoom")) { *out = m->fam_in_room; return 0; }
        if (!strcmp(prop, "FamRoomMorningTalk")) { *out = m->morning_talk; return 0; }   /* 0x144d916a0 */
        if (!strcmp(prop, "FamRoomDocumentsRead")) { *out = m->docs_read; return 0; }
        if (!strcmp(prop, "OneNightEnding")) {   /* 0x144d92540 */
            *out = m->one_night_max > 0 && m->one_night + 1 >= m->one_night_max;
            return 0;
        }
        if (!strcmp(prop, "HasEscapeSpecialSoul")) {   /* 0x144d91a70: todas com contagem > 0 */
            int ok = m->nescape > 0;
            for (int i = 0; i < m->nescape; i++) ok &= m->soul.count[m->escape_soul[i]] > 0;
            *out = ok;
            return 0;
        }
        if (!strcmp(prop, "EndingsRunMask")) { *out = m->endings_run; return 0; }
        if (!strcmp(prop, "FamRetreatOnWin")) {
            /* 0x144df7ef0, com FamRoomRetreatTrick vazio no DA: fora do ultimo nivel, nivel >= FamRoomRetreatMinGameLevel
             * (3) e vitoria com excesso (0x144df26b0) */
            *out = m->game_level < 5 && m->game_level >= 3 && m->fam_alcohol >= m->fam_alcohol_max + 10;
            return 0;
        }
        if (!strcmp(prop, "BarDrinkUsed")) { *out = m->bar_used; return 0; }   /* 0x144d90970 */
        if (!strcmp(prop, "TipsMask")) { *out = m->tips_mask; return 0; }
        if (!strcmp(prop, "TipsSeen")) { *out = m->tips_seen; return 0; }
        if (!strncmp(prop, "Tip:", 4)) {
            int t = pk_tip_find(prop + 4);
            if (t < 0) MG_LOG("[UNIMPLEMENTED] TipAcquired %s (dica fora do DA_Tips)", prop + 4);
            *out = t >= 0 && (m->tips_mask >> t & 1u);
            return 0;
        }
        if (!strcmp(prop, "LevelAdvanced")) { *out = m->level_advanced; return 0; }
        if (!strcmp(prop, "AdvanceConditionMetOnWin")) { *out = advance_met(m); return 0; }
        if (!strcmp(prop, "KeyItemsReturnOnWin")) {   /* 0x144e35d20 */
            uint32_t r = returned_keys(m);
            *out = (r & (~m->soul.owned | m->soul.returned_now)) != 0;
            return 0;
        }
        if (!strcmp(prop, "KeyItemSpitOnWin")) { *out = m->soul.spit_now || spit_keys(m); return 0; }
        if (!strncmp(prop, "HasKey:", 7) || !strncmp(prop, "EverKey:", 8)) {
            int k = pk_soul_find_key(&m->soul, strchr(prop, ':') + 1);
            *out = k >= 0 && ((prop[0] == 'H' ? m->soul.owned : m->soul.ever) >> k & 1u);
            return 0;
        }
    } else if (ctx == 1) {
        if (!strcmp(prop, "AlcoholCurrent")) { *out = m->fam_alcohol; return 0; }
    }
    return -1;
}

int pk_maingame_rabbit_draw(PkMainGame *m, int win, const uint8_t *present, PkRabbitDraw *out)
{
    PkRabbitIn in = { present, win, m->game_level, m->fam_won_once, m->tips_mask, (uint32_t)urand(m) };
    int n = pk_rabbit_draw(&in, out);
    for (int i = 0; i < n; i++) MG_LOG("[RABBIT] coelho no ponto %d, recado %d", out[i].spot, out[i].memo);
    if (!n) MG_LOG("[RABBIT] nenhum coelho nesta busca");
    return n;
}

void pk_maingame_ctx_set(PkMainGame *m, int ctx, const char *prop, double v)
{
    if (ctx == 3 && !strcmp(prop, "CurrentPhase")) m->current_phase = (int)v;
    else if (ctx == 3 && !strcmp(prop, "ReleaseWinCamera")) m->win_cam_t = 0.0f;
    else if (ctx == 3 && !strcmp(prop, "HideFrame")) trick_fade_out_frame(m);
    else if (ctx == 3 && !strcmp(prop, "BattleWinCoin")) {
        if (v < 0.5) {
            if (m->hud) pk_hud_coin_start(m->hud);
        } else {
            /* CalcVictoryCoinReward 0x144ded2b0: VictoryCoinMultiplier x (alcool da Fam + do jogador) + excesso da Fam x
             * OverkillCoinPerAlcohol se overkill (0x144df26b0), x ganhos */
            int over = m->fam_alcohol - m->fam_alcohol_max;
            int gain = m->win_coin_mult * (m->fam_alcohol + m->player_alcohol) + (over >= 10 ? over * m->overkill_coin : 0);
            add_coin(m, coin_gain(m, gain));
        }
    } else if (ctx == 3 && !strcmp(prop, "ApproveLevelAdvance")) {
        m->soul.approved = 1;
        MG_LOG("[MAIN] ApproveLevelAdvance");
    } else if (ctx == 3 && !strncmp(prop, "GrantKey:", 9)) {   /* 0x144e35a30 */
        int k = pk_soul_find_key(&m->soul, prop + 9);
        if (k < 0) { MG_LOG("[SOUL] chave %s desconhecida", prop + 9); return; }
        if (returned_keys(m) >> k & 1u) m->soul.returned_now |= 1u << k;
        if (spit_keys(m) >> k & 1u) m->soul.spit_now |= 1u << k;
        if (!(m->soul.owned >> k & 1u)) pk_soul_grant_key(&m->soul, k);
        if (m->host.on_save) m->host.on_save(m->host.user);
    } else if (ctx == 3 && !strcmp(prop, "AddCoin")) {
        add_coin(m, (int)v);
    } else if (ctx == 3 && !strcmp(prop, "FamInRoom")) {
        m->fam_in_room = v != 0.0;
        save_now(m);
    } else if (ctx == 3 && !strcmp(prop, "RecordOneNight")) {   /* 0x144e0f100 */
        m->one_night++;
        pk_trophy_unlock(27);   /* ONE_NIGHT */
        if (m->one_night_max > 0 && m->one_night >= m->one_night_max) m->one_night = 0;
        m->fam_in_room = 0;
        m->morning_talk = 1;
        MG_LOG("[MAIN] RecordOneNight: %d de %d", m->one_night, m->one_night_max);
        save_now(m);
    } else if (ctx == 3 && !strcmp(prop, "ClearFamRoomMorningTalk")) {   /* 0x144e08aa0 */
        m->morning_talk = 0;
        save_now(m);
    } else if (ctx == 3 && !strcmp(prop, "FamRoomDocumentsRead")) {   /* 0x144e1f400: so salva se mudou */
        if (m->docs_read == (v != 0.0)) return;
        m->docs_read = v != 0.0;
        save_now(m);
    } else if (ctx == 3 && (!strncmp(prop, "MarkTip:", 8) || !strcmp(prop, "MarkTipIndex"))) {
        int t = prop[7] == ':' ? pk_tip_find(prop + 8) : (int)v;
        if (t < 0 || (t >= PK_TIP_COUNT && t != PK_TIP_LUST)) { MG_LOG("[MAIN] dica desconhecida (%s)", prop); return; }
        m->tips_mask |= 1u << t;
        MG_LOG("[MAIN] dica %d registrada (0x%x)", t, (unsigned)m->tips_mask);
        save_now(m);
    } else if (ctx == 3 && !strcmp(prop, "TipSeen")) {   /* 0x144e0dd60: so se obtida e ainda nao vista */
        int t = (int)v;
        if (t < 0 || t >= PK_TIP_COUNT || !(m->tips_mask >> t & 1u) || (m->tips_seen >> t & 1u)) return;
        m->tips_seen |= 1u << t;
        MG_LOG("[MAIN] recado %d visto na lista (0x%x)", t, (unsigned)m->tips_seen);
        save_now(m);
    } else if (ctx == 3 && !strncmp(prop, "MarkPainting:", 13)) {
        int p = pk_painting_find(prop + 13);
        if (p < 0) { MG_LOG("[MAIN] quadro desconhecido (%s)", prop + 13); return; }
        m->paintings_mask |= 1u << p;
        MG_LOG("[MAIN] quadro %s visto (0x%x)", prop + 13, (unsigned)m->paintings_mask);
        save_now(m);
    } else if (ctx == 3 && !strcmp(prop, "UseBarDrink")) {   /* 0x144d74ce0 (a fase e conferida no host) */
        if (m->bar_used) return;
        m->bar_pending = m->bar_used = 1;
        save_now(m);
    } else if (ctx == 3 && !strcmp(prop, "BattleStartBonus")) {   /* 0x144deb400 */
        if (!m->bar_bonus) return;
        int gmax = m->fam_rule_gauge_max > 1 ? m->fam_rule_gauge_max : 1;
        m->bar_bonus = 0;
        m->fam_alcohol++;
        m->player_alcohol++;
        m->run_alcohol_consumed++;   /* 0x144e05ae0 */
        if (m->fam_rule_gauge < gmax) m->fam_rule_gauge++;
        MG_LOG("[MAIN] bonus da bebida do bar: Fam %d, jogador %d, gauge %d", m->fam_alcohol, m->player_alcohol, m->fam_rule_gauge);
    } else if (ctx == 3 && !strcmp(prop, "BoardPreviewPrepare")) {
        if (!m->pv_on) { m->pv_fam = m->fam_alcohol; m->pv_player = m->player_alcohol; m->pv_gauge = m->fam_rule_gauge; }
        m->pv_on = m->board_snap = 1;
        m->fam_alcohol = m->player_alcohol = 0;
        ensure_game_level(m);
        if (m->fam_alcohol_max <= 0) m->fam_alcohol_max = fam_alcohol_max(m);
    } else if (ctx == 3 && !strcmp(prop, "BoardPreviewShow")) {   /* 0x144e17740 */
        if (!m->pv_on) return;
        m->fam_alcohol++;
        m->player_alcohol++;
        m->fam_rule_gauge++;
    } else if (ctx == 3 && !strcmp(prop, "BoardPreviewEnd")) {
        if (!m->pv_on) return;
        m->fam_alcohol = m->pv_fam;
        m->player_alcohol = m->pv_player;
        m->fam_rule_gauge = m->pv_gauge;
        m->pv_on = 0;
        m->board_snap = 1;
    } else if (ctx == 3 && !strcmp(prop, "SelectGlassGuide")) {
        if (m->hud) pk_hud_glass_guide(m->hud, v != 0.0);
    } else if (ctx == 3 && !strcmp(prop, "HideCoinUI")) {
        if (m->hud) pk_hud_coin_end(m->hud);
    } else if (ctx == 3 && !strcmp(prop, "AchieveEnding")) {
        int id = (int)v;
        if (id > 0 && id < 32) {
            m->endings_mask |= (1u << (unsigned)id);
            m->endings_run |= (1u << (unsigned)id);
            pk_trophy_ending(id);
            if (m->host.on_save) m->host.on_save(m->host.user);
            MG_LOG("[MAIN] Ending %d registrado (mask=0x%x)", id, (unsigned)m->endings_mask);
        }
    } else if (ctx == 3) pk_mgext_set(m, prop, v);
}

/* bits fixos das chaves no save (independem da ordem dos arquivos) */
static int save_key_bit(const char *id)
{
    static const char *k[3] = { "KEY_SILVER", "KEY_GOLD", "KEY_GODDESS_FRAGMENT" };
    for (int i = 0; i < 3; i++)
        if (!strcmp(k[i], id)) return i;
    return -1;
}

void pk_maingame_apply_save(PkMainGame *m, const PkSave *sv, const PkProgress *prog)
{
    if (!m || !sv) return;
    m->prog = prog;
    m->total_xp = sv->total_xp;
    m->coins = sv->coins;
    m->hard = sv->difficulty != 0;
    m->game_level = sv->game_level > 0 ? sv->game_level : 1;
    m->cleared_round = sv->cleared_round >= 0 ? sv->cleared_round : 0;
    m->fam_won_once = sv->fam_won_once != 0;
    m->fam_rule_seen = sv->fam_rule_seen != 0;
    m->endings_mask = sv->endings_mask;
    m->tips_mask = sv->tips_mask;
    m->tips_seen = sv->tips_seen;
    m->paintings_mask = sv->paintings_mask;
    m->bar_pending = sv->bar_pending != 0;
    m->bar_used = sv->bar_used != 0;
    m->fam_in_room = sv->fam_in_room != 0;
    m->morning_talk = sv->morning_talk != 0;
    m->one_night = sv->one_night > 0 ? sv->one_night : 0;
    m->endings_run = sv->endings_run;
    m->tr.alc_max_add = sv->alc_bonus;
    m->docs_read = sv->srch_on && sv->srch_docs;
    memcpy(m->save_res, sv->reserved, sizeof(m->save_res));
    m->run_alcohol_consumed = (int)sv->reserved[PKR_RUN_ALCOHOL];
    for (int i = 0; i < m->nskills; i++) {
        int id = m->skills[i].id;
        m->skill_seen[i] = id > 0 && id < PK_SAVE_MAX_SEEN ? sv->skill_seen[id] : 0;
    }
    m->level_wins = sv->level_wins;
    m->nunlocked = m->ninit_unlocked;
    memcpy(m->unlocked, m->init_unlocked, sizeof(m->unlocked));
    pk_soul_reset(&m->soul);
    for (int i = 0; i < sv->nunlocked; i++) soul_unlock_drink(m, sv->unlocked_ids[i]);
    for (int i = 0; i < m->nskills; i++) {
        int id = m->skills[i].id;
        m->skill_ranks[i] = id > 0 && id < PK_SAVE_MAX_SEEN && sv->skill_ranks[id] < 4 ? sv->skill_ranks[id] : 0;
    }
    for (int i = 0; i < PK_SAVE_MAX_SOULS; i++) {
        int k = sv->soul_count[i] ? pk_soul_find_hash(&m->soul, sv->soul_hash[i]) : -1;
        if (k >= 0) m->soul.count[k] = sv->soul_count[i];
        else if (sv->soul_count[i]) MG_LOG("[SAVE] alma 0x%08x desconhecida", (unsigned)sv->soul_hash[i]);
    }
    for (int i = 0; i < PK_SAVE_MAX_PEND; i++) {
        int k = sv->pend_hash[i] ? pk_soul_find_hash(&m->soul, sv->pend_hash[i]) : -1;
        if (k >= 0) m->soul.pend[m->soul.npend++] = k;
    }
    for (int i = 0; i < PK_SAVE_MAX_RECENT; i++) {
        int k = sv->recent_hash[i] ? pk_soul_find_hash(&m->soul, sv->recent_hash[i]) : -1;
        if (k >= 0) m->soul.recent[m->soul.nrecent++] = k;
    }
    for (int k = 0; k < m->soul.nkey; k++) {
        int b = save_key_bit(m->soul.key[k].id);
        if (b >= 0 && (sv->keys_owned >> b & 1u)) m->soul.owned |= 1u << k;
        if (b >= 0 && (sv->keys_ever >> b & 1u)) m->soul.ever |= 1u << k;
    }
    m->soul.approved = sv->level_approved != 0;
    pk_soul_recalc(&m->soul);
    ensure_game_level(m);
    m->nhand = 0;
    for (int i = 0; i < sv->nhand && i < PK_SAVE_MAX_HAND; i++) pk_maingame_add_card(m, sv->hand_ids[i]);
    if (prog && prog->nrows > 0) {
        PkProgress tmp = *prog;
        tmp.total_xp = m->total_xp;
        PkDifficultyPreview pv;
        pk_progress_preview(&tmp, m->hard, &pv);
        m->base_alcohol_max = pv.alcohol_max;
        m->base_hand_limit = pv.hand_limit;
        m->lp_max = pv.lp;
        m->lp = sv->lp1 > 0 && sv->lp1 - 1 < pv.lp ? sv->lp1 - 1 : pv.lp;
    }
    refresh_limits(m);
    MG_LOG("[SAVE] aplicado: lv_jogo=%d rodada=%d moedas=%d xp=%d alc_max=%d lp=%d mao=%d endings=0x%x",
           m->game_level, m->cleared_round + 1, m->coins, m->total_xp, m->player_alcohol_max, m->lp, m->nhand,
           (unsigned)m->endings_mask);
}

void pk_maingame_export_save(const PkMainGame *m, PkSave *sv)
{
    if (!m || !sv) return;
    pk_save_default(sv);
    sv->total_xp = m->total_xp;
    sv->coins = m->coins;
    sv->difficulty = m->hard;
    sv->game_level = m->game_level > 0 ? m->game_level : 1;
    sv->cleared_round = m->cleared_round >= 0 ? m->cleared_round : 0;
    sv->fam_won_once = m->fam_won_once;
    sv->fam_rule_seen = m->fam_rule_seen;
    sv->endings_mask = m->endings_mask;
    sv->tips_mask = m->tips_mask;
    sv->tips_seen = m->tips_seen;
    sv->paintings_mask = m->paintings_mask;
    sv->bar_pending = m->bar_pending;
    sv->bar_used = m->bar_used;
    sv->fam_in_room = m->fam_in_room;
    sv->morning_talk = m->morning_talk;
    sv->one_night = m->one_night;
    sv->endings_run = m->endings_run;
    sv->alc_bonus = m->tr.alc_max_add;
    sv->srch_docs = m->docs_read;
    memcpy(sv->reserved, m->save_res, sizeof(sv->reserved));
    sv->reserved[PKR_RUN_ALCOHOL] = (uint32_t)m->run_alcohol_consumed;
    sv->lp1 = m->lp_max > 0 ? m->lp + 1 : 0;
    for (int i = 0; i < m->nskills; i++) {
        int id = m->skills[i].id;
        if (id > 0 && id < PK_SAVE_MAX_SEEN) sv->skill_seen[id] = (uint8_t)m->skill_seen[i];
    }
    sv->level_wins = m->level_wins;
    sv->level_approved = m->soul.approved;
    for (int i = 0; i < m->nskills; i++) {
        int id = m->skills[i].id;
        if (id > 0 && id < PK_SAVE_MAX_SEEN) sv->skill_ranks[id] = (uint8_t)m->skill_ranks[i];
    }
    for (int i = 0; i < m->nunlocked && sv->nunlocked < PK_SAVE_MAX_DRINKS; i++)
        sv->unlocked_ids[sv->nunlocked++] = dr_id(m, m->unlocked[i]);
    for (int i = 0, n = 0; i < m->soul.ndef && n < PK_SAVE_MAX_SOULS; i++) {
        if (!m->soul.count[i]) continue;
        sv->soul_hash[n] = m->soul.def[i].hash;
        sv->soul_count[n++] = (uint8_t)(m->soul.count[i] > 255 ? 255 : m->soul.count[i]);
    }
    for (int i = 0; i < m->soul.npend && i < PK_SAVE_MAX_PEND; i++) sv->pend_hash[i] = m->soul.def[m->soul.pend[i]].hash;
    for (int i = 0; i < m->soul.nrecent && i < PK_SAVE_MAX_RECENT; i++)
        sv->recent_hash[i] = m->soul.def[m->soul.recent[i]].hash;
    for (int k = 0; k < m->soul.nkey; k++) {
        int b = save_key_bit(m->soul.key[k].id);
        if (b >= 0 && (m->soul.owned >> k & 1u)) sv->keys_owned |= 1u << b;
        if (b >= 0 && (m->soul.ever >> k & 1u)) sv->keys_ever |= 1u << b;
    }
    sv->nhand = m->nhand > PK_SAVE_MAX_HAND ? PK_SAVE_MAX_HAND : m->nhand;
    for (int i = 0; i < sv->nhand; i++) sv->hand_ids[i] = m->skills[m->hand[i].skill_idx].id;
}

/* ---- pontes para pk_trick.c / pk_trickui.c ---- */
int  pkmg_rand(PkMainGame *m) { return urand(m); }
int  pkmg_rand_range(PkMainGame *m, int a, int b) { return rand_range(m, a, b); }
const char *pkmg_soft(const PkZenPackage *z, const uint8_t *d, char *out, size_t cap) { return soft_pkg(z, d, out, cap); }
int  pkmg_int(const PkPropVal *v, int n, const char *name, int def) { return int_or(v, n, name, def); }
int  pkmg_bool(const PkPropVal *v, int n, const char *name, int def) { return bool_or(v, n, name, def); }
const char *pkmg_loc(const PkMainGame *m, const char *key) { return loc(m, key); }
void pkmg_se(PkMainGame *m, const char *name) { se(m, name); }
int  pkmg_can_use(const PkMainGame *m, const PkHandCard *hc, int *reason) { return can_use_trick(m, hc, reason); }
int  pkmg_eff_rank(const PkMainGame *m, int skill_idx) { return trick_eff_rank(m, skill_idx); }
void pkmg_refresh_limits(PkMainGame *m) { refresh_limits(m); }
int  pkmg_drink_unlocked(const PkMainGame *m, int id)
{
    for (int i = 0; i < m->nunlocked; i++)
        if (m->gs->drinks[m->unlocked[i]].id == id) return 1;
    return 0;
}

/* ---- so para tools/pc/trick_test.c ---- */
int  pk_maingame_eff_rank(const PkMainGame *m, int skill_idx) { return trick_eff_rank(m, skill_idx); }
int  pk_maingame_can_use(const PkMainGame *m, int hand, int *reason) { return can_use_trick(m, &m->hand[hand], reason); }
int  pk_maingame_test_pick(PkMainGame *m, int strong) { return pick_drink(m, strong); }
void pk_maingame_test_level(PkMainGame *m, int level) { m->game_level = level; ensure_game_level(m); }
