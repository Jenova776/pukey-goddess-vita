#ifndef PK_MAINGAME_H
#define PK_MAINGAME_H

/* Jogo principal (BCS_MainGameSubsystem + GA_MainGameState_*), sem GL. Os estados sao GameplayAbilities com script
 * Blueprint (assets_test/ga/); a logica nativa (baralho de bebidas, moedas, custos, truques) vem do executavel
 * (enderecos no cabecalho de pk_maingame.c). O mundo (copos, garrafas, camera, sons, video) fica com o host (main.c);
 * scripts ChobiScript e o WB_Choise rodam no PkChobi do host. */

#include "pk_board.h"
#include "pk_chobi.h"
#include "pk_glass.h"
#include "pk_hud.h"
#include "pk_progress.h"
#include "pk_rabbit.h"
#include "pk_save.h"
#include "pk_soul.h"
#include "pk_trick.h"
#include "pk_trickfade.h"

enum {
    PKM_NONE = 0, PKM_START, PKM_PLAY_DRINK, PKM_SHUFFLE, PKM_SELECT_TRICK, PKM_SELECT_GLASS_PLAYER,
    PKM_SELECT_GLASS_BARTENDER, PKM_SELECTED_BOTH, PKM_DRAW_CARD, PKM_SUGGEST_RULES,
    PKM_BUST_PLAYER, PKM_BUST_BARTENDER, PKM_BUST_BOTH, PKM_GAME_OVER, PKM_UNIMPL
};

/* BCS_MainGameSubsystem::GetCameraMode 0x144de7320 */
enum { PKM_CAM_FAR = 0, PKM_CAM_NEAR = 1, PKM_CAM_WATCH_BOARD = 2, PKM_CAM_BEFORE_START = 3 };

/* BCS_DrinkTransformRule / BCS_DrinkDeckPattern (DA_MainGameRule) */
typedef struct { uint8_t src_type, src_strong, require_unlocked; int src, dst, rate; } PkDrinkRule;
typedef struct { int strong, weak, weight; } PkDeckPattern;
/* BCS_GameLevelRoundData */
typedef struct { int internal_level, fam_table_level, fam_alcohol_max, reroll_override; } PkRoundData;

#define PKM_MAX_ROUNDS 100   /* DA_GameLevel_05 (desafio) tem 99 */
#define PKM_MAX_SKILLS 32
#define PKM_MAX_HAND   16
#define PKM_MAX_FAM_SKILLS 24

/* BCS_FamSkillItemDataAsset (DA_FamSkillItem_*) carregado de DA_GameLevel.FamSkillItems */
typedef struct {
    int   id, cutin_cat, change_cost;
    float weight;
    int   scaling;                      /* WeightScaling (0x144ded240) */
    int   enabled, need_special, need_fam_pct;
    int   need[4], nneed;               /* RequiredUnlockedDrinks (DrinkID) */
    PkFamEff eff[PKFR_MAX_EFF];
    int   neff;
    char  path[128], name_key[48], desc_key[48], icon[128];
} PkFamSkillItem;

/* UI de GA_MainGameState_SuggestChangeRules (WB_MainGame_SuggestFamRule, no heap enquanto ativa) */
typedef struct {
    PkWidgetSys ws;
    PkWAnim     an_in;
    uint8_t     ok_in, on_in;
    float       t_in;
} PkSuggestRuleUi;

/* Placar de alcool do BP_Board (WB_MainGame_Board, DrawSize 512x512, RelativeLocation (0,4,5), Scale 0,075) */
typedef struct {
    PkWidgetSys ws;
    PkWNode    *fam_cur, *fam_max, *pl_cur, *pl_max;
    int         last_fm, last_pm;
    int         ready, ok_an[2], shown[2];
    PkBoardCount cnt[2];      /* 0 Fam, 1 jogador */
    PkWAnim     an[2];         /* "Change" do WB_MainGame_Board_Score */
    PkWidgetSys back;          /* BoardWidgetBack = WB_MainGame_Board_Back (bebida do copo aberto com foco) */
    int         back_ok;
} PkBoardUi;

/* FBCS_SkillData (entrada do SkillDataMap de BCS_SkillItemDataAsset) */
typedef struct {
    uint8_t present, force_select_glass;
    char    skill_name[48];         /* chave em DA_LocalizeTextData_Trick */
    char    icons[4][128];          /* /Game/Bacchus/Art/Prop/Card/... por rank 0..3 */
    char    desc[4][48];            /* RankDataMap[0..3].SkillDescriptionMain (chave) */
    char    video[128];             /* SkillVideo (MediaSource '/Game/Bacchus/Movie/...') */
    char    script[128];            /* SkillScript ('/Game/Bacchus/EventScript/...') */
    char    reaction[128];          /* ReactionScript ('/Game/Bacchus/EventScript/...') */
    char    after_cheer[128];       /* AfterCheerScript */
} PkSkillMapEntry;

/* BCS_SkillItemDataAsset (DA_SkillItemV2_*) */
typedef struct {
    int             id;
    int             req_alcohol;
    int             rank_req[4], n_rank_req;
    uint8_t         req_is_pct, rank_req_mode;
    uint8_t         special, can_select, req_unopened, auto_remove, no_fade_finish, has_usable;
    char            path[128];
    char            item_name[48];
    char            icon[128];
    char            desc_image[128];/* DescriptionImage (WB_TrickList) */
    float           desc_scale;     /* DescriptionImageScale (ctor 0x144d11e70: 1,0) */
    PkSkillMapEntry active;         /* EBCS_SkillType::ActiveSkill (1) */
    PkSkillMapEntry buff;           /* EBCS_SkillType::BuffDebuff (2) */
    int             draw_rate;      /* RandomDrawRate */
    float           hand_decay;     /* HandCountDrawDecay */
    int             auto_turns;     /* AutoRemoveRemainTurn */
    PkTrickEff      eff[4][PKT_MAX_EFF], buff_eff[2];   /* SkillEffects por rank */
    uint8_t         neff[4], nbuff;
} PkSkillItem;

/* Instancia na mao (BCS_PlayerProgressSubsystem.CurrentSkillItems) */
typedef struct {
    int     skill_idx;              /* indice em PkMainGame.skills[] */
    uint8_t face_down, sealed;
    int     remain;                 /* RemainTurn (cartas 101..204) */
} PkHandCard;

/* UI de GA_MainGameState_SelectTrickCard (alocada no heap enquanto ativa) */
typedef struct {
    /* WB_MainGame_BeforeStart_V2 (ZOrder 10) */
    PkWidgetSys ws;
    int         has_ws;
    PkWAnim     frame_in;
    int         frame_in_ok, frame_in_on;
    float       frame_in_t;
    PkWNode    *card[PKM_MAX_HAND], *card_img[PKM_MAX_HAND], *card_nav[PKM_MAX_HAND];
    PkWAnim     c_anim[PKM_MAX_HAND][4];    /* 0 Start, 1 Focus, 2 UnFocus, 3 Error */
    uint8_t     c_ok[PKM_MAX_HAND][4];
    int         c_cur[PKM_MAX_HAND];        /* -1 nenhuma ou 0..3 */
    float       c_t[PKM_MAX_HAND];
    /* WB_ChoiseHandItem_Right */
    PkWNode    *hand_item, *hand_r, *hand_img, *hand_nav, *obi[2];
    PkChobiHand hand_anim;
    PkWAnim     h_focus, h_yes;
    uint8_t     h_focus_ok, h_yes_ok, h_focus_on, h_yes_on;
    int         h_focus_dir;
    float       h_focus_t, h_yes_t;
    int         hand_pressed;
    float       se_delay, sel_delay;
    /* WB_CommonDialogue */
    PkWNode    *dlg, *dlg_obi, *t_type, *t_head, *t_main, *sb_main, *sw_bot, *t_need0, *t_need1, *hb_cost, *t_cost;
    PkWAnim     dlg_in;
    uint8_t     dlg_in_ok, dlg_in_on;
    float       dlg_in_t;
    /* navegacao e eventos */
    int         ncards, focus;              /* 0..ncards-1 = Card[i], ncards = WB_ChoiseHandItem_Right, -1 = nenhum */
    float       tax_t;
    int         tax_done;
    int         ev_battle_start;            /* OnPressedHand */
    int         ev_selected;                /* indice na mao (0..ncards-1) ou -1 */
    /* FrameAfterSelectCard (WB_Common_Frame criado ao usar carta) */
    PkWidgetSys frame_ws;
    int         has_frame;
    PkWAnim     after_out;
    int         after_out_ok, after_out_on;
    float       after_out_t;
    /* WB_MainGame_RunSkill (video + SkillScript da carta usada) */
    PkWidgetSys run_ws;
    int         has_run, run_closing, run_has_video, run_done;
    PkWNode    *run_img, *run_dlg, *run_skip;
    uint8_t     run_script;         /* a carta tem SkillScript */
    PkWAnim     run_an[3];                  /* 0 Fade, 1 Start, 2 Finish */
    uint8_t     run_ok[3], run_on[3];
    float       run_t[3], run_spd[3];
    float       run_elapsed;
    /* ShowHandCards do DrawCard (view) e modo de descarte (0x144e6cc50) */
    int         check;              /* "Ver mao": so leitura */
    int         view, no_dlg, disc, disc_req, disc_ok, disc_done;
    uint8_t     disc_sel[PKM_MAX_HAND];
    float       disc_t;
    /* queima das cartas descartadas (pk_cardburn.h) */
    uint8_t    *burn_px;            /* padrao, montado aos poucos com a tela de descarte aberta */
    int         burn_rows, burning;
    float       burn_t;
} PkTrickUi;

/* UI de GA_MainGameState_Cheer (WB_MainGame_DrinkResult, alocada no heap enquanto ativa) */
typedef struct {
    PkWidgetSys ws;
    PkWNode    *img_fam[2], *img_pl[2], *num_fam[2], *num_pl[2];
    PkWAnim     fade_fam, fade_pl, num_fade[4];
    uint8_t     has_fade_fam, has_fade_pl, on_fade_fam, on_fade_pl;
    uint8_t     has_num_fade[4], on_num_fade[4];
    float       t_fade_fam, t_fade_pl, t_num_fade[4];
    char        icon_fam[2][160], icon_pl[2][160];
} PkDrinkResultUi;

/* UI de GA_MainGameState_DrawCard (WB_MainGame_DrawCard + WB_MainGame_SkillCard_Draw, no heap enquanto ativa) */
#define PKM_MAX_DRAW 8
typedef struct {
    PkWidgetSys ws;
    PkWNode    *card[PKM_MAX_DRAW], *img[PKM_MAX_DRAW];
    PkWAnim     an_change[PKM_MAX_DRAW], an_draw[PKM_MAX_DRAW], an_fadeout;
    uint8_t     ok_change[PKM_MAX_DRAW], ok_draw[PKM_MAX_DRAW], ok_fadeout;
    uint8_t     on_change[PKM_MAX_DRAW], on_draw[PKM_MAX_DRAW], on_fadeout;
    float       t_change[PKM_MAX_DRAW], t_draw[PKM_MAX_DRAW], t_fadeout;
    int         skill_idx[PKM_MAX_DRAW], drink_id[PKM_MAX_DRAW];
    int         ncards;
} PkDrawCardUi;

typedef struct {
    void *user;
    void (*cam_fade)(void *user, float from, float to, float dur);     /* StartCameraFade (preto) */
    void (*se)(void *user, const char *name);                           /* /Game/Bacchus/Audio/SE/<name> */
    void (*sub_level)(void *user, const char *level, int show);
    /* WB_MainGame_RunSkill: MediaSource '/Game/Bacchus/Movie/...' (chroma key, sem loop); NULL = fecha */
    void (*skill_video)(void *user, const char *source);
    int  (*skill_video_done)(void *user);                               /* 1 = video terminou */
    void (*on_save)(void *user);                                        /* AsyncSaveData -> grava save.dat */
    /* BCS_NegaPulseSubsystem: toca o pulso (escala 0,3 ou 1,0 se estoura). 0 = opcao SpecialScreenEffect desligada */
    int  (*nega_pulse)(void *user, float scale, float volume);
} PkMainGameHost;

typedef struct PkMainGame {
    PkSchema       *s;
    PkIoStore      *ios;
    const PkText   *text;
    PkChobi        *chobi;
    PkGlassSys     *gs;
    PkMainGameHost  host;
    PkWHost         whost;      /* medicao de texto para widgets criados pelos estados (SelectTrickCard) */
    int             has_whost;
    PkHud          *hud;        /* WB_MainGame (do host; pode ser NULL) */
    int             ok;
    /* DA_MainGameRule (padroes do ctor 0x144de8049 onde o asset nao muda) */
    int             initial_coins, max_coins, initial_alcohol_max, base_drink_min_rate, weak_special_w, strong_special_w;
    float           hard_fam_mult;
    int             unlocked[PKG_MAX_DRINKS];   /* indices do catalogo (InitialUnlockedDrinks) */
    int             nunlocked;
    int             init_unlocked[PKG_MAX_DRINKS], ninit_unlocked;
    int             overkill_coin, discard_coin;   /* OverkillCoinPerAlcohol, HandDiscardCoinPerCard */
    int             search_max, search_div;        /* MaxSearchAvailableCount, SearchAvailableCountDenominator */
    PkDrinkRule     rules[8];
    int             nrules;
    PkDeckPattern   pat[8];
    int             npat;
    /* catalogo de cartas de truque (DA_SkillItemV2_*) */
    PkSkillItem     skills[PKM_MAX_SKILLS];
    int             nskills;
    uint32_t        ld_file;    /* carga em partes (pk_maingame_init_step) */
    int             ld_stage;
    int             skill_ranks[PKM_MAX_SKILLS];
    int             soul_trick;   /* ID do 1o truque mudado pela ultima alma aceita (0 = nenhum) */
    int             skill_seen[PKM_MAX_SKILLS];   /* SeenSkillRanks: rank visto + 1; 0 = nunca */
    /* DA_GameLevel atual */
    PkRoundData     rounds[PKM_MAX_ROUNDS];
    int             nrounds, reroll_base;
    int             win_coin_mult;                 /* VictoryCoinMultiplier (+0x54) */
    PkSoulCtx       soul_ctx;                      /* SoulDropCount, UniqueSoulDrawRate, SoulSpotCandidates */
    uint8_t         adv_enabled, adv_script;       /* AdvanceCondition */
    int             adv_wins;
    uint32_t        adv_keys, lost_keys;           /* RequiredKeyItems, KeyItemsLostOnLevelStart (bits de PkSoulSys.key) */
    struct { int wins; uint32_t keys; } ret_keys[4];   /* KeyItemsReturnedOnWin */
    int             nret_keys;
    PkSoulSys       soul;
    PkFamSkillItem  fam_skills[PKM_MAX_FAM_SKILLS];
    int             nfam_skills;
    PkFamCombo      combos[PKT_MAX_COMBOS];
    int             ncombos, pair_cost_pct;        /* RandomFamSkillPairCostPercent */
    float           combo_chance;                  /* FamSkillComboBaseChance */
    uint32_t        hard_ignore;                   /* HardModifiers.FamSkillsIgnoringFamAlcoholCondition (bits) */
    float           hard_combo_mult[32];           /* FamSkillComboWeightMultipliers por SkillItemID */
    PkTrickState    tr, snap_tr;                   /* snap_*: estado antes da carta (Cancelar 0x144df96c0) */
    PkHandCard      snap_hand[PKM_MAX_HAND];
    int             snap_nhand, snap_coins, snap_first, sel_hand;
    uint32_t        snap_turn;
    /* progresso (BCS_PlayerProgressSubsystem) */
    int             coins, game_level, round_index, cleared_round, hard;
    int             level_wins;                    /* LevelWinCount (+0x274): vitorias no nivel atual */
    int             level_advanced;                /* condicao LevelAdvanced (+0x45a) */
    int             base_alcohol_max, base_hand_limit;   /* DT_PlayerLevelStatus, sem as almas */
    uint32_t        turn_tricks;                   /* bit = SkillItemID (< 32) usado no turno */
    int             total_xp, run_alcohol_consumed;
    uint32_t        endings_mask;
    uint32_t        tips_mask, paintings_mask;     /* AcquiredTipIDs / SeenPaintingIDs (pk_rabbit.h) */
    uint32_t        tips_seen;                     /* SeenTipIDs: recados abertos na lista */
    int             fam_in_room;                   /* bFamInRoom (+0x210) */
    /* quarto da Fam: bFamRoomMorningTalkPending (+0x25d), OneNightCount (+0x260; volta a 0 em one_night_max =
     * OneNightEndingCount), documentos lidos nesta busca (+0x211), finais vistos nesta partida */
    int             morning_talk, one_night, one_night_max, docs_read;
    uint32_t        endings_run;
    uint32_t        save_res[PK_SAVE_RESERVED];    /* PkSave.reserved: so carregado e devolvido */
    int             escape_soul[4];                /* DA_MainGameRule.EscapeSpecialSouls (indices em soul.def) */
    int             nescape;
    /* bebida do bar: bBarDrinkBonusPending, bBarDrinkUsed; bar_bonus = MainGameSubsystem +0x668 (rodada atual) */
    int             bar_pending, bar_used, bar_bonus;
    int             pv_on, pv_fam, pv_player, pv_gauge;   /* Prepare/EndBoardDrinkPreview (0x144e1b770/0x144e189a0) */
    int         trip_armed;    /* MainGameSubsystem +0x66b: queda na escada possivel (condicao TripDeath) */
    int             player_alcohol_max, hand_limit;
    PkHandCard      hand[PKM_MAX_HAND];
    int             nhand;
    /* MainGameSubsystem */
    int             deck[8], ndeck;              /* DrinkDeck (indices do catalogo) */
    int             options[3];                  /* DrinkBoard.DrinkOptions (ordenadas) */
    int             fam_alcohol_max, fam_alcohol, player_alcohol, current_phase, finished_1st_cheer;
    int             reroll_round, reroll_start;  /* +0x66c / +0x670 */
    int             trick_coin_cost;             /* +0x484 (regra da Fam; 0 sem regra) */
    int             first_trick_id;              /* +0x48c (-1 nenhum usado na rodada) */
    uint8_t         forbid_trick_below_fam;      /* +0x478 */
    uint8_t         only_same_trick;             /* +0x480 */
    char            pending_reaction[128];       /* +0x578 PendingTrickReactionScript */
    int             cam_mode;                    /* PKM_CAM_* */
    float           win_cam_t;                   /* > 0: camera da vitoria presa no placar (ReleaseWinCamera) */
    PkTrickFade     tf;                          /* fade do video da carta */
    /* estado (GA) */
    int             state, step, event_scene;
    float           t;
    int             reroll_cost, reroll_count;   /* variaveis do GA_MainGameState_PlayDrinkToBoard */
    int             glass_i;
    int             sh_active;                   /* GA_MainGameState_ShuffleDrinksOnBoard aguardando LS_GlassShuffle */
    /* GA_MainGameState_SelectTrickCard */
    PkTrickUi      *trick;
    int             sel_skill_idx;
    int             force_select_glass;
    int             tax_coin_shown;
    float           tax_coin_t;
    /* entrada do quadro para widgets de estado */
    int             in_dir, in_confirm, in_cancel, in_tap;
    float           in_tx, in_ty;
    int             player_glass;               /* copo escolhido pelo jogador (SelectGlassPlayer) ou -1 */
    float           pick_wait;                  /* GetPickDuration */
    int             fam_glass;                  /* copo escolhido pela Fam (SelectGlassBartender) ou -1 */
    /* GA_MainGameState_SelectedGlassBoth + GA_MainGameState_Cheer */
    PkDrinkResultUi *drink_res;
    PkDrawCardUi    *draw_card;
    PkSuggestRuleUi *suggest_ui;
    PkBoardUi       *board_ui;
    const PkProgress *prog;
    int             loaded_game_level;
    char            search_fam_tex[160];        /* BCS_GameLevelDataAsset.SearchFamTexture ("" = padrao do mapa) */
    int             want_title, want_retry;     /* host: OpenLevel(titulo) / ResetProgressForNewGame + OpenLevel */
    int             current_turn, fam_rule_gauge, fam_rule_gauge_max;
    int             fam_rule_seen;
    float           cost_coin_mult;
    int             drunk_gen;   /* +1 a cada GA Start: BP_DrunkEffectPostProcess novo */
    int             fam_won_once, lp, lp_max;
    int             fam_alcohol_carry;   /* DecreseFamAlcohol: alcool da Fam na proxima rodada depois de uma derrota */
    int             player_busted, fam_busted;
    int             ch_pl_drinks[3], ch_pl_alc[3], ch_pl_n, ch_pl_sum;
    int             ch_fam_drinks[3], ch_fam_alc[3], ch_fam_n, ch_fam_sum;
    int             ch_strong_fam, ch_strong_any, ch_after_played;
    int             ch_se_stage, ch_hide_pending;
    float           ch_se_t, ch_hide_t;
    int             nega_arm;    /* 1 armado, 2 armado e estoura */
    char            test_cards[48];   /* diagnostico: "4,8,6@50@3@2" = mao, alcool do jogador, rank, medidor da regra (1x) */
    int             nega_test;   /* diagnostico: arma com qualquer alcool */
    float           nega_t;      /* tempo que falta do pulso */
    float           rem_off[3];
    uint32_t        rng;
    /* telas (pk_growth.h) e comandos de script (pk_mgext.h) */
    struct PkGrowth *growth;
    struct PkEnding *ending;
    int             growth_res;     /* PKGR_* da tela de crescimento que terminou (0 = em andamento) */
    int             after_retry;    /* bStartFromRetry (+0x199) */
    struct { int min; char path[96]; } bgm[6];   /* BattleBGMByAlcohol (+0xb0 do DA_GameLevel) */
    int             nbgm, bgm_key;
    int             present_lv;                  /* SetPresentationLevel (0 = o do jogo) */
    int             cnt_from, cnt_to, cnt_step, cnt_snd, cnt_idx;  /* CountUpFamAlcoholMax, ShowBoardPlayerAlcoholMaxPreview */
    float           cnt_t0;
    unsigned        board_snaps;                 /* quantas vezes o placar mudou direto (liquido dos tubos) */
    int             board_snap;                  /* proxima mudanca do alcool no placar sem contagem (0x144dab010, 3o = 0) */
    int             board_back, board_watch, watch_glass;   /* !IsFront; Start/EndWatchGlassFocus; copo com foco */
    int             shake_req, face_req;         /* pedidos ao BP_Board (main.c): ShakeBoard; +1 Start / -1 End Face To Camera */
    char            search_bgm[96];              /* SearchBGM (+0xc0) */
} PkMainGame;

/* 0x144e05570 */
void pk_maingame_add_battle_xp(PkMainGame *m);
/* PKR_F_*: marca e salva na 1a vez */
void pk_maingame_mark(PkMainGame *m, uint32_t flag);
/* consome growth_res -> want_retry / want_title */
int  pk_maingame_hand_check(PkMainGame *m, int open);
/* textos da regra da Fam (indice em fam_skills) num WB_CommonDialogue */
void pk_maingame_rule_dialogue(PkMainGame *m, PkWidgetSys *ws, PkWNode *dlg, int item);
int  pk_maingame_fam_max(const PkMainGame *m);   /* alcool maximo da Fam no nivel e rodada atuais */
void pk_maingame_growth_end(PkMainGame *m);

int  pk_maingame_init_begin(PkMainGame *m, PkSchema *s, PkIoStore *ios, const PkText *text, PkChobi *chobi, PkGlassSys *gs,
                            const PkMainGameHost *host);
int  pk_maingame_init_step(PkMainGame *m);   /* 1 = falta, 0 = pronto, < 0 = erro */
int  pk_maingame_init(PkMainGame *m, PkSchema *s, PkIoStore *ios, const PkText *text, PkChobi *chobi, PkGlassSys *gs,
                      const PkMainGameHost *host);
void pk_maingame_set_ui_host(PkMainGame *m, const PkWHost *whost);
void pk_maingame_free(PkMainGame *m);
/* StartMainGame (sem EventScene): GA_MainGameState_Start */
void pk_maingame_start(PkMainGame *m);
void pk_maingame_update(PkMainGame *m, float dt);
/* Entrada do quadro (SelectTrickCard): dir 0 nada, 1 cima, 2 baixo, 3 esq, 4 dir; tap em 1920x1080 */
void pk_maingame_input(PkMainGame *m, int dir, int confirm, int cancel, int tap, float tx, float ty);
/* StartSearchMode sem EventScene: GA_SearchMode_Player_StartFromWin / StartFromLose */
void pk_maingame_search_start(PkMainGame *m, int won);
int  pk_maingame_camera_mode(const PkMainGame *m);
/* 1 = UI de truques tem WB_MainGame_DialogueText proprio na tela (esconder WB_SharedDialogue para nao duplicar) */
int  pk_maingame_has_dialogue_ui(const PkMainGame *m);
/* Mao de truques (CurrentSkillItems): indice no catalogo pelo SkillItemID, adicionar/limpar */
int  pk_maingame_find_skill(const PkMainGame *m, int skill_id);
int  pk_maingame_add_card(PkMainGame *m, int skill_id);
void pk_maingame_clear_cards(PkMainGame *m);
/* progresso dos truques (BCS_PlayerProgressSubsystem); si = indice em skills[]:
 * IsSkillItemUnlocked 0x144e0c620 (cartas das bebidas desbloqueadas, 0x144e0eb50), GetSkillRank 0x144e0b7f0,
 * IsSkillItemNew 0x144e0c590, IsSkillRankNew 0x144e0c670, MarkSkillItemSeen 0x144e0daf0, HasAnyNewSkillItem 0x144e0be50,
 * alcool exigido por rank 0x144dcfc10 */
int  pk_maingame_skill_unlocked(const PkMainGame *m, int si);
int  pk_maingame_skill_rank(const PkMainGame *m, int si);
int  pk_maingame_skill_new(const PkMainGame *m, int si);
int  pk_maingame_skill_rank_new(const PkMainGame *m, int si, int rank);
void pk_maingame_skill_mark_seen(PkMainGame *m, int si);
int  pk_maingame_any_new_skill(const PkMainGame *m);
void pk_maingame_skill_rank_reqs(const PkMainGame *m, int si, int out[4]);
/* almas: sorteio ao entrar na busca (0x144e2a3f0), nº de buscas (0x144e20da0) e compra. acquire: 0 = ok */
void pk_maingame_soul_draw(PkMainGame *m, int win);
int  pk_maingame_search_count(const PkMainGame *m);
int  pk_maingame_soul_acquire(PkMainGame *m, int soul);
/* textos do ponto (0 nome, 1 descricao curta, 2 descricao, 3 aceite) e valores do WB_SoulResult */
const char *pk_maingame_soul_text(const PkMainGame *m, int soul, int which);
int  pk_maingame_soul_result(PkMainGame *m, PkSoulResult *out);
uint32_t pk_maingame_key_spots(const PkMainGame *m);   /* bit = DisplaySpotID das chaves obtidas */
/* contexto para condicoes/ChooserTable: ctx 2 progresso, 3 MainGameSubsystem. 0 = achou */
int  pk_maingame_ctx_get(const PkMainGame *m, int ctx, const char *prop, double *out);
void pk_maingame_ctx_set(PkMainGame *m, int ctx, const char *prop, double v);
/* Save/Load (Marco 7): aplica/exporta PkSave (com PkProgress para recalcular AlcoholMax/LP/HandLimit) */
void pk_maingame_apply_save(PkMainGame *m, const PkSave *sv, const PkProgress *prog);
/* coelhos da busca: sorteio 0x144e1e490 com o progresso atual (present: PK_RABBIT_SPOTS) */
int  pk_maingame_rabbit_draw(PkMainGame *m, int win, const uint8_t *present, PkRabbitDraw *out);
void pk_maingame_export_save(const PkMainGame *m, PkSave *sv);

/* tools/pc/trick_test.c */
int  pk_maingame_eff_rank(const PkMainGame *m, int skill_idx);
int  pk_maingame_can_use(const PkMainGame *m, int hand, int *reason);
int  pk_maingame_test_pick(PkMainGame *m, int strong);
void pk_maingame_test_level(PkMainGame *m, int level);

#endif /* PK_MAINGAME_H */
