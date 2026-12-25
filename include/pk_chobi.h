#ifndef PK_CHOBI_H
#define PK_CHOBI_H

/* ChobiScript (sistema de eventos do jogo, plugin "ChobiScript" + comandos BCS_ChobiCommand_*): roda um
 * CBS_ScriptAsset (/Game/Bacchus/EventScript/...). O asset e uma lista de UObjects de comando com propriedades
 * nao versionadas (Commands -> exports). Sem GL: o texto das falas vai para os widgets WB_MainGame_DialogueText
 * registrados como "vistas" (o BCS_DialogueSubsystem faz broadcast para todos); fade e volume da BGM ficam no
 * estado (o host desenha/aplica). Audio pelo host (PC sem som).
 *
 * Valores extraidos do executavel (enderecos no pk_chobi.c): revelacao do texto (GetTextRevealIntervalSeconds +
 * AdvanceTextReveal: 1 caractere a cada 0,1 s com a tabela vazia do jogo), fim da animacao = revelado + 1,0 s
 * (timer "Wait Finish Read" do WB_MainGame_DialogueText), padroes dos construtores dos comandos. */

#include <stdint.h>

#include "pk_chooser.h"
#include "pk_iostore.h"
#include "pk_searchui.h"
#include "pk_tipslist.h"
#include "pk_text.h"
#include "pk_uprops.h"
#include "pk_widget.h"
#include "pk_comickey.h"
#include "pk_confirm.h"
#include "pk_overlay.h"

enum {
    PKC_UNKNOWN = 0, PKC_SCRIPT, PKC_COMMENT, PKC_WAIT, PKC_RANDOM, PKC_WEIGHT, PKC_DIALOGUE, PKC_FADE_IN,
    PKC_FADE_OUT, PKC_PLAY_SE, PKC_SET_BGM_VOLUME,
    PKC_RUN_SCRIPT, PKC_IF, PKC_JUMP, PKC_LABEL, PKC_WAIT_NEXT, PKC_PLAY_BGM, PKC_STOP_BGM,
    PKC_START_COMIC, PKC_END_COMIC, PKC_CHANGE_COMIC_IMAGE, PKC_COMIC_BLACKOUT, PKC_HIDE_COMIC_BLACKOUT,
    PKC_COND,  /* CBS_Condition_* / BCS_ChobiCondition_*: b[0] bNegate, col[0] Op, f[0] Value */
    PKC_SWITCH, PKC_CASE,
    /* modo de exploracao (host do mundo, PkChobiWorld) */
    PKC_WARP_PLAYER,      /* key = Point (tag do BP_WarpPoint) */
    PKC_PLAYER_CONTROL,   /* b[0] = 1 Enable / 0 Disable */
    PKC_START_SEARCH_MODE,/* b[0] = EventScene, b[1] = Win */
    PKC_SUB_LEVEL,        /* path = nivel ("/Game/..."), b[0] = 1 Show / 0 Hide */
    PKC_WAIT_EVENT,       /* key = GameplayTag */
    PKC_INPUT_GUIDE,      /* b[1] = 1 Show (key = texto, b[0] HideOnMove) / 0 Hide */
    PKC_MAIN_GAME,        /* b[0] = 1 StartMainGame / 0 EndMainGame, b[1] = EventScene */
    PKC_CAMERA_OFFSET, PKC_CAMERA_FX,    /* Set/ResetCameraOffset: v[0..2] Location, v[3..5] Rotation, b[0] OverrideLocation,
                             b[1] OverrideRotation, f[0] Duration, col[0] Ease (0 Linear, 1 Smooth), col[1] Wait */
    PKC_BOARD,            /* Show/HideBoard: b[0] = 1 Show, f[0] = Speed (ctor 1,0) */
    PKC_MOVIE,            /* Play/Preload/StopMovie: b[0] 0 Play, 1 Preload, 2 Stop; path = MediaSource ('/Game/...'),
                             b[1] = Loop (MediaPlayerOptions: 0 padrao do player, 1 sim, 2 nao) */
    PKC_WAIT_CHOICE,      /* key = Choices[0] (mao esquerda), path = Choices[1] (direita), f[0] MaxWaitSeconds */
    PKC_FAM_ANIM,         /* PlayFamAnim: path = DA (CBS_AssetSource_Asset) ou tag (b[1] = 1, CBS_AssetSource_Tag);
                             b[0] Wait, f[0] MaxWaitSeconds, f[1] HoldFirstFrame (ctor 0x144d6a120: 1, 30, 0);
                             col[0] = 1 PlaySearchFamAnim (0x144d6c540: igual, mas sem fase de busca nao faz nada) */
    PKC_PLAYER_ANIM,      /* PlayPlayerAnim: path = Texture2DArray, b[0] Loop, b[1] AutoRemove, f[0] MaxFrame
                             (ctor 0x144d70c60: false, 0, true) */
    PKC_HIDE_PLAYER_ANIM,
    PKC_ADD_GLASS,        /* AddGlass: f[0] DrinkID, b[0] PlacedBy (enum: 0 nenhum, 1 jogador, 2 Fam) */
    PKC_WAIT_SELECT_GLASS,/* WaitSelectGlass: b[0] Remove (ctor 0x144d6def0: false) */
    PKC_REMOVE_GLASSES,   /* RemoveAllGlasses (Execute 0x144d6d3d0) */
    PKC_HIDE_FRAME,       /* HideFrame 0x144d7f270: ChobiPlayOut no WB_Common_Frame que estiver aberto (quadro da carta) */
    PKC_RESTART_MAIN_GAME,/* RestartMainGame (CS_Battle_Draw): reinicia o jogo principal */
    PKC_BATTLE_WIN_COIN,  /* BP_ChobiCommand_AddCoinBattleWin_C: PopCoinUI -> 0,5 s -> AddCoin(CalcVictoryCoinReward) */
    PKC_HIDE_COIN_UI,     /* BP_ChobiCommand_HideCoinUI_C: OutCoinUI */
    PKC_ACHIEVE_ENDING,   /* AchieveEnding: f[0] EndingID */
    PKC_SEARCH_FAM,       /* ShowSearchFam (0x144d6cb20) / HideSearchFam (0x144d6a0d0): b[0] = 1 Show */
    PKC_PLAYER_PLACE      /* SetPlayerLocation (0x144d71460) / SetPlayerRotation (0x144d714f0): v[0..2], b[0] = 1 rotacao */
    ,PKC_FULLSCREEN,      /* PlayFullscreenMovie (ctor 0x144d80f90, Execute 0x144d812a0): path = MediaSource, b[0] Wait (1),
                             b[1] KeepOnEnd (0), col[0] ChromaKey (0), f[0] MaxWaitSeconds (15) */
    PKC_BLACK_BELT,       /* ShowBlackBelt (0x144d84450): key = texto; WB_MessageBlackBelt, nao espera */
    PKC_PRELOAD_CLASS,    /* PreloadClass: so carga antecipada (sem efeito aqui) */
    /* almas e chaves da exploracao (telas em pk_searchui) */
    PKC_CALL_FUNCTION,    /* CallFunction: key = FunctionName (evento do BP_InteractObjectReward) */
    PKC_WHITE_OUT,        /* WhiteOut: b[1] = 1, col, f[0] Duration, b[0] Wait (0x144d8eed0: 1,0, branco, 1) / HideWhiteOut (0,5) */
    PKC_SCREEN_IMAGE,     /* ShowScreenImage: b[0] = 1, path, v[0..1] Position %, v[2] Height %, v[3] Angle, f[0] FadeSeconds
                             (0,3) / HideScreenImage: f[0] (0,2); nao esperam */
    PKC_WAIT_FULLSCREEN,  /* WaitFullscreenMovie: f[0] MaxWaitSeconds (ctor 0x144d8e590: 15) */
    PKC_HIDE_FULLSCREEN,
    PKC_ITEM_GET,         /* ShowItemGet: key = Title, list[0] = Text, path = Image, f[0] MaxWaitSeconds (0 = sem limite) */
    PKC_SOUL_RESULT,      /* ShowSoulResult */
    PKC_KEY_DISPLAY,      /* SetKeyItemDisplayHidden: b[0] bHidden (ctor 0x144d74100: 1) */
    PKC_APPROVE_LEVEL,    /* ApproveLevelAdvance */
    PKC_PICK_KEYS,        /* WaitPickKeyItems: list[] = KeyItemID */
    /* quadros especiais, coelhos e bebida do bar */
    PKC_ADD_COIN,         /* AddCoin: f[0] Amount */
    PKC_COMIC_DLG_POS,    /* SetComicDialoguePosition (ctor 0x144d83f20, 0x144d97200): v[0..1] Position %, b[0] Reset */
    PKC_COMIC_CHROMA,     /* ShowComicChromaKey: path = Image, list[0]+ = BackdropImage (FAM_SCRIPT), b[0] Backdrop */
    PKC_COMIC_FLIPBOOK,   /* ShowComicFlipbook: path, v[0..1] Center %, v[2] Height %, v[3] Angle, f[0] FadeSeconds */
    PKC_FAM_NIGHT,        /* key = SetFamRoomDocumentsRead (b[0]) / ClearFamRoomMorningTalk / RecordOneNight / ResumeSearchMode */
    PKC_MARK,             /* MarkTipAcquired (b[0] = 0) / MarkPaintingSeen (1): key = ID */
    PKC_TUTORIAL,         /* ShowTutorial (0x144d8b940): key Title, list[0] Text; ShowRabbitMemo (0x144d74860): b[0] = 1 */
    PKC_FAM_ROOM,         /* SetFamInRoom (0x144d73c80) / SetPlayerInFamRoom (0x144d74720, b[1] = 1): b[0] bInRoom */
    PKC_BAR_DRINK,        /* b[0]: 0 UseBarDrink, 1 Prepare, 2 Show, 3 End BoardDrinkPreview, 4 ApplyBattleStartBonus */
    PKC_BOARD_FACE,       /* BoardFaceToCamera (b[0] = 1) / BoardEndFaceToCamera */
    PKC_GLASS_LABEL,      /* SetGlassLabel (0x144d6d800): f[0] DrinkID, key = texto literal */
    PKC_CAMERA_FOV,       /* SetCameraFOV (0x144d67f00): f[0] FOV (0 = sem override) */
    PKC_GLASS_GUIDE,      /* BP_ChobiCommand_Show/HideSelectGlassGuide_C: b[0] = 1 Show */
    PKC_TIPS_LIST,        /* ShowTipsList (0x144d8b330): espera a lista fechar */
    PKC_EXT,              /* comandos por tabela (pk_chobi_ext.inc): ext = indice */
    PKC_NOP
};

#define PKC_MAX_CHOICES 6
#define PKC_MAX_CMDS  4096   /* limite de sanidade; CS_Search_BarDrinkTalk tem 1249 (memoria pelo tamanho real) */

typedef struct {
    uint8_t kind;
    char    cls[64];
    float   f[3];       /* Wait: Seconds | Weight: Weight | Dialogue: WaitTimeAfter, MaxWaitSeconds, TextSpeed |
                         * Fade: Duration | PlaySE: Volume, FadeInTime | SetBGMVolume: Volume, Duration |
                         * PlayBGM: FadeInTime, FadeOutTime | StopBGM: FadeOutTime | ComicBlackOut/Hide: Duration |
                         * ChangeComicImage: Duration */
    uint8_t b[2];       /* Dialogue: Auto | Fade/SetBGMVolume/BlackOut: Wait | PlaySE: Loop |
                         * PlayBGM: bKeepAfterScriptEnd | ChangeComicImage: FullMode, Wait */
    uint8_t col[4];     /* ComicBlackOut: Color (FColor R,G,B,A) | ChangeComicImage: col[0] Transition */
    float   v[6];       /* SetCameraOffset: Location, Rotation */
    char    key[48];    /* Dialogue: chave do texto (vazia = esconde a fala) | Label/Jump: nome */
    char    path[160];  /* PlaySE/PlayBGM: USoundWave no IoStore | RunScript/ChangeComicImage: '/Game/...' */
    /* listas (inicio no pool do script + tamanho), indices de export:
     * kids: Script/Weight/Case Commands, Random Candidates, If ThenCommands, Switch Cases; kids2: If ElseCommands;
     * conds: If/Case Conditions (avaliadas pelo nome da classe) */
    uint16_t kids, kids2, conds;
    uint16_t nkids, nkids2, nconds;
    /* WaitChoice com Widget = WB_ChoiseSimple (BCS_ChoiceListWidget): chaves de todas as escolhas */
    uint8_t  nlist;
    char     list[PKC_MAX_CHOICES][48];
    uint8_t  help[PKC_MAX_CHOICES];   /* WaitChoiceWithHelp: 0 sem ajuda; senao EBCS_HelpKind + 1 */
    uint8_t  ext;       /* PKC_EXT */
} PkChobiCmd;

/* zerar antes da 1a carga; liberar com pk_chobi_script_free */
typedef struct {
    char       name[64];
    PkChobiCmd *cmd;     /* [ncmd]; o buffer e reaproveitado entre cargas */
    int        ncmd, cap;
    int        root;    /* export do CBS_ScriptAsset */
    int16_t   *pool;     /* indices de filhos (listas de comandos) */
    int        npool, pool_cap;
} PkChobiScript;

/* audio do host (Vita: pk_audio; PC: nada). bus = PK_AUDIO_BUS_* */
typedef struct PkChobiAudio {
    void *user;
    int  (*play)(void *user, const char *ios_path, float volume, int loop, int bus);
    int  (*is_playing)(void *user, int voice);
    void (*set_volume)(void *user, int voice, float volume);
    void (*stop)(void *user, int voice);
    int  (*play_from)(void *user, const char *ios_path, float volume, int loop, int bus, int from);   /* pk_audio_play_from; pode ser NULL */
    void (*voice_effect)(void *user, int on, float fade);
} PkChobiAudio;

#define PKC_MAX_VIEWS 4

typedef struct {
    PkWidgetSys *ws;
    PkWNode     *node;          /* instancia de WB_MainGame_DialogueText */
    PkWNode     *t1, *t2[2], *sw, *wait_img;
    PkWAnim      fade_in, fade_out, wait_loop;
    uint8_t      has_in, has_out, has_loop;
    int          anim;          /* 0 nenhuma, 1 FadeIn, 2 FadeOut */
    float        anim_t, loop_t;
    uint8_t      loop_on, dirty;
} PkChobiView;

/* quadrinhos (BCS_ChobiCommand_StartComic: WB_ComicEvent na tela, por cima do mundo) */
enum { PKC_CA_IN = 0, PKC_CA_OUT, PKC_CA_CHANGE, PKC_CA_FRAME_IN, PKC_CA_FRAME_OUT, PKC_CA_COUNT };

typedef struct {
    PkWidgetSys ws;
    PkWNode    *img, *full, *shadow, *black, *frame;
    uint8_t     full_mode, closing;
    PkWAnim     anim[PKC_CA_COUNT];
    uint8_t     has[PKC_CA_COUNT], on[PKC_CA_COUNT];
    float       t[PKC_CA_COUNT];
    float       black_a, black_from, black_to, black_t, black_dur;   /* BCS_InnerBlackImage: alfa 0..1 */
    float       black_col[4];
    /* SetComicDialoguePosition: centro da fala em % da tela, pela RenderTranslation do widget */
    uint8_t     dlg_on, shadow_vis;
    float       dlg_pos[2];
    PkComicKey  key;            /* KeyLayer (pk_comickey) */
} PkChobiComic;

typedef struct { int voice; float lvl, rate; char path[160]; } PkChobiBgm;
#define PKC_NAMED_SE 4
typedef struct { int voice; float lvl, rate, vol; char name[48]; } PkChobiSe;   /* PlaySE com Name (StopSE) */

/* Mundo (main.c): comandos do modo de exploracao. Ponteiros NULL = UNIMPL no log. */
typedef struct {
    void *user;
    int  (*warp)(void *user, const char *point);                 /* 0 ok */
    void (*player_control)(void *user, int on);
    void (*search_mode)(void *user, int win, int event_scene);
    void (*sub_level)(void *user, const char *level, int show);  /* nome curto do nivel */
    void (*input_guide)(void *user, const char *text, int hide_on_move);   /* text NULL = esconde */
    void (*main_game)(void *user, int start, int event_scene);  /* Start/EndMainGame */
    /* BCS_PlayerCameraManager (0x144db60e0): loc/rot = NULL nao mexe; dur 0 = na hora; ease 0 Linear, 1 Smooth */
    void (*camera_offset)(void *user, const float *loc, const float *rot, float dur, int ease);
    /* BP_Board.ChobiShowBoard/ChobiHideBoard(SpeedRate) */
    void (*board)(void *user, int show, float speed);
    /* BCS_ChobiCommand_PlayMovie: MediaSource '/Game/Bacchus/Movie/...' no MediaPlayer do quadrinho (MT_Comic_Movie);
     * source NULL = StopMovie */
    void (*movie)(void *user, const char *source, int loop);
    /* BCS_ChobiCommand_PlayFamAnim: MediaSource da Fam (MP_MainGame_Fam no plano PlaneMovie); loop 0 padrao/1/2 nao */
    void (*fam_anim)(void *user, const char *source, int loop);
    /* BCS_FamAnimationData_Flipbook: PaperFlipbook_Front / PaperFlipbook_Back no BP_BT0000 */
    void (*fam_flipbook)(void *user, const char *front, const char *back, int loop);
    int  (*fam_anim_done)(void *user);   /* 1 = o video sem loop chegou ao fim (OnEndReached -> HandleFinished) */
    /* contexto da ChooserTable da Fam: 1 = BCS_DrinkerStatusComponent (AlcoholCurrent), 2 = PlayerProgressSubsystem
     * (CurrentGameLevel, bIsMultipleOfTenRound), 3 = MainGameSubsystem (saida CurrentPhase). 0 = achou */
    int  (*ctx_get)(void *user, int ctx, const char *prop, double *out);
    void (*ctx_set)(void *user, int ctx, const char *prop, double v);
    /* copos (pk_glass): AddGlass, WaitSelectGlass (begin + poll: 1 = escolhido), RemoveAllGlasses */
    void (*glass_add)(void *user, int drink_id, int placed_by);
    void (*glass_select_begin)(void *user);
    int  (*glass_selected)(void *user);
    void (*glass_remove_all)(void *user);
    /* Show/HideSearchFam: BP_BT0000 visivel/escondida, so com a fase de busca ativa */
    void (*search_fam)(void *user, int show);
    int  (*search_active)(void *user);   /* fase de busca (0x144d573c0): PlaySearchFamAnim so toca com ela */
    /* SetPlayerLocation / SetPlayerRotation (pitch, yaw, roll); NULL = nao mexe */
    void (*player_place)(void *user, const float *loc, const float *rot);
    /* PlayFullscreenMovie: '/Game/Bacchus/Movie/...' por cima de tudo; done = fim do video (ou nada tocando) */
    void (*fullscreen)(void *user, const char *source, int keep_on_end, int chroma);
    int  (*fullscreen_done)(void *user);
    /* CallFunction no BP_InteractObjectReward (ShowChoiseWidget, HideSoul, StopSoulLoopSE) */
    void (*call_function)(void *user, const char *name);
    /* chave de texto da alma do ponto: 0 SoulName, 1 DescriptionSub, 2 Description (ChoiceDialogue), 3 AcceptDescription */
    const char *(*soul_text)(void *user, int which);
    int  (*soul_result)(void *user, PkSoulResult *out);   /* 0 = ok */
    void (*key_display)(void *user, int hidden);
    /* bebida do bar: SetGlassLabel nos copos com o DrinkID, BP_Board virado para a camera, FOV forcado (0 = nao) */
    void (*glass_label)(void *user, int drink_id, const char *text);
    void (*board_face)(void *user, int on);
    void (*camera_fov)(void *user, float fov);
    /* DepthOfField, Vignette, RadialBlur, DrunkEffect: cmd = PK_FX_* (pk_post.h); value = Fstop, Intensity, Enabled ou Level;
     * v = RadialBlur {Strength, CenterX, CenterY, In, Duration} */
    void (*camera_fx)(void *user, int cmd, const char *target, float value, float dur, const float *v);
    /* comandos com tela (pk_mgext_cmd): phase 0 comeca / 1 a cada quadro; 1 terminou, 0 espera, -1 nao tratado */
    int  (*ext)(void *user, const PkChobiCmd *k, int phase, float t, int next);
} PkChobiWorld;

/* escolha (BCS_ChobiCommand_WaitChoice -> ChoiceWidgetClass WB_Choise: duas maos com os textos) */
enum { PKC_CH_FADE_IN = 0, PKC_CH_FADE_OUT, PKC_CH_FOCUS_L, PKC_CH_FOCUS_R, PKC_CH_YES, PKC_CH_NO, PKC_CH_NO_LOOP, PKC_CH_COUNT };
#define PKC_HAND_FRAMES 64

typedef struct {
    char    arr[160];               /* Texture2DArray atual ('/Game/...') */
    char    res[176];               /* recurso do brush: "<arr>#<fatia>" (pk_uiw) */
    uint8_t map[PKC_HAND_FRAMES];   /* BCS_TextureArrayFrameMap.FrameToSlice */
    int     nmap, frame, max_frame;
    uint8_t loop, playing, finished;
    float   acc;
} PkChobiHand;

typedef struct {
    PkWidgetSys ws;
    PkWNode    *hand[2], *himg[2], *nav[2], *obi[2][2], *sw_img[2], *sw_txt[2], *coin[2];
    PkChobiHand h[2];
    PkWAnim     anim[PKC_CH_COUNT];
    uint8_t     has[PKC_CH_COUNT], on[PKC_CH_COUNT];
    int8_t      dir[PKC_CH_COUNT];  /* 1 para frente, -1 reverso */
    float       t[PKC_CH_COUNT];
    int         focus;              /* -1 nenhum, 0 esquerda, 1 direita */
    int         pressed;            /* -1 ou o lado apertado (DoOnce) */
    int         result;             /* OnChoiceSelected: 1 esquerda, 2 direita (0 = ainda nao) */
    float       sel_delay;          /* direita: OnFinished do Yes -> Delay 0,15 -> OnPressedRight */
    float       se_delay;           /* 2o SE do clique (ClickLeftHand2 0,25 s / ClickRightHand2 0,3 s) */
    int         se_side;
    uint8_t     closing;
    /* aberta pelo jogo (pk_chobi_choice_open), nao por WaitChoice: eventos em 'ev' (PKC_CHEV_*) */
    uint8_t     ext, no_loop, use_money, off[2], ret_left;   /* ret_left: bReturnPressesLeft (O = esquerda) */
    int         ev;
} PkChobiChoice;

/* eventos do WB_Choise aberto pelo jogo (pk_chobi_choice_poll) */
#define PKC_CHEV_LEFT_FAST  1   /* OnPressedLeftFast (no clique) */
#define PKC_CHEV_LEFT       2   /* OnPressedLeft (IsNoLoop: no clique; senao no fim da animacao No) */
#define PKC_CHEV_RIGHT_FAST 4   /* OnPressedRightFast */
#define PKC_CHEV_RIGHT      8   /* OnPressedRight (fim do Yes + 0,15 s) */

/* PlayPlayerAnim: WB_PlayerAnimation (PlayerAnimWidgetClass) por cima da fala, abaixo do quadrinho */
typedef struct {
    PkWidgetSys ws;
    PkWNode    *img, *rev;
    PkChobiHand h;
    uint8_t     auto_remove, use_rev, fade_on;
    PkWAnim     fade;
    float       fade_t;
} PkChobiPAnim;

/* WB_ChoiseSimple (BCS_ChoiceListWidget, C++ 0x144e4dc70): coluna de botoes, o 1o focado; resultado = indice 1..N */
typedef struct {
    PkWidgetSys ws;
    PkWNode    *btn[PKC_MAX_CHOICES];
    PkWNode    *help[PKC_MAX_CHOICES];   /* botao '?' da escolha ou NULL */
    uint8_t     help_kind[PKC_MAX_CHOICES];
    int         n, focus, result, age;
    int         on_help;                 /* foco no '?' da escolha 'focus' */
} PkChobiList;

/* WB_MessageBlackBelt: toca a animacao Start e sai. WB_SearchLevelRoundBanner: In, fica 'hold' s e sai com Out */
typedef struct {
    PkWidgetSys ws;
    PkWAnim     anim, out;
    float       t, hold;
    int         leaving;
} PkChobiMsg;

#define PKC_STACK   12
#define PKC_SCRIPTS 6

/* contexto de execucao (pilha). O 2o contexto roda o Script do PlayFamAnimNoVoice/KeepCamera em paralelo */
typedef struct {
    struct { int8_t sc; uint8_t which; int16_t list; uint16_t pos; } stack[PKC_STACK];   /* which 1 = Else */
    int   sp;
    int   cur, cur_sc; /* comando em execucao (indice, script) ou -1 */
    float t;
} PkChobiRun;

typedef struct {
    PkSchema      *s;
    PkIoStore     *ios;
    const PkText  *text;
    PkChobiAudio   audio;
    PkWHost        host;        /* medicao de texto para os widgets criados pelo script (quadrinhos) */
    PkChobiScript *scs[PKC_SCRIPTS];   /* [0] = script principal; RunScript carrega nos outros */
    char           name[64];    /* script principal */
    int            loaded;      /* o principal carregou */
    int            running;
    PkChobiRun     r;           /* contexto atual */
    PkChobiRun     par;         /* script paralelo (trocado com 'r' so durante o passo dele) */
    int            par_on;
    int            tip;         /* ShowRabbitMemo: dica na tela ou -1 */
    /* fala atual (estado do widget + do comando BCS_ChobiCommand_Dialogue) */
    char           goal[512];
    int            goal_len, shown, use2, line0_len;
    float          reveal_acc, since_revealed, after_t;
    uint8_t        revealed, anim_done, is_show, waiting_next;
    int            said, said_voice;     /* pk_chobi_say */
    int            voice;
    /* efeitos globais */
    float          fade, fade_from, fade_to, fade_t, fade_dur;   /* preto 0..1 */
    float          bgm, bgm_from, bgm_to, bgm_t, bgm_dur;        /* multiplicador da BGM (SetBGMVolume) */
    /* BGM tocada pelo script (PlayBGM/StopBGM): faixa atual + a que sai em fade */
    PkChobiBgm     bgm_cur, bgm_old;
    float          bgm_base;    /* volume base da BGM do host (multiplica tudo) */
    PkChobiComic  *comic;       /* NULL = sem quadrinhos */
    PkChobiChoice *choice;      /* NULL = sem escolha na tela (desenhar c->choice->ws) */
    PkChobiList   *list;        /* NULL = sem lista de escolhas (desenhar c->list->ws) */
    PkTipsList    *tips;        /* NULL = sem lista de recados (desenhar c->tips->ws) */
    PkChobiMsg    *msg;         /* NULL = sem mensagem (desenhar c->msg->ws, por cima) */
    PkSearchUi    *sui;         /* telas da exploracao (NULL = nenhuma usada ainda) */
    PkChobiPAnim  *panim;       /* NULL = sem maos do jogador (desenhar c->panim->ws) */
    PkChooser     *fam_ct;      /* CT_MovieSource_Fam_V3 (carregada no 1o PlayFamAnim por tag) */
    int            fam_ct_failed;
    float          movie_w, movie_h;   /* tamanho do video do quadrinho (MediaTexture), informado pelo host */
    /* entrada do quadro para widgets do script (escolha): pk_chobi_input antes do pk_chobi_update */
    int            in_dir, in_confirm, in_tap, in_cancel;
    float          in_tx, in_ty;
    PkChobiView    views[PKC_MAX_VIEWS];
    int            nviews;
    uint32_t       rng;
    int            result;      /* ResultIndex do ultimo WaitConfirm/escolha */
    PkChobiWorld   world;
    char           event[64];   /* ultimo SendChobiEvent recebido enquanto um WaitEvent esperava */
    PkConfirmDlg  *cfm;         /* WaitConfirm (desenhar c->cfm->ws, por cima) */
    char           base_bgm[256];   /* camada 0: trilha da fase (IoStore, "" = nenhuma) */
    uint8_t        base_keep;   /* bKeepPlaybackPosition da trilha da fase */
    float          base_in;
    PkOverlay     *ov;          /* imagens/textos avulsos (desenhar ov->ws depois dos quadrinhos) */
    PkChobiSe      se[PKC_NAMED_SE];
    float          script_t, movie_t, lock_t;
    float          mv_from[3], mv_to[3], mv_at[3], mv_t, mv_dur;   /* MoveComicImage */
    int            mv_cover;
    uint8_t        mv_on, mv_ease, skipping, no_skip, cfm_skip;
    int            bgm_evt;     /* camada 1 ativa: 1 ate o fim do script, 2 ate o StopBGM */
} PkChobi;

/* Carrega o script '/Game/...'. 0 ou <0. */
void pk_chobi_script_free(PkChobiScript *sc);
int  pk_chobi_load(PkChobiScript *sc, const PkSchema *s, PkIoStore *ios, const char *game_path);

void pk_chobi_init(PkChobi *c, PkSchema *s, PkIoStore *ios, const PkText *text, const PkChobiAudio *audio);
/* host de widgets (medicao de texto) para os quadrinhos */
void pk_chobi_set_ui_host(PkChobi *c, const PkWHost *host);
void pk_chobi_set_world(PkChobi *c, const PkChobiWorld *w);
/* BCS_ChobiLibrary.SendChobiEvent: libera o WaitEvent com a mesma tag (sem espera, o evento se perde) */
void pk_chobi_send_event(PkChobi *c, const char *tag);
/* trilha da fase (camada 0; "" = nenhuma); a dos scripts (PlayBGM) toca por cima ate o StopBGM */
void pk_chobi_set_base_bgm(PkChobi *c, const char *game_path, float fade_in, float fade_out, int keep);
/* WB_TutorialDialog (0 = abriu); 1 = dialogo do script na tela; FadeOut da escolha aberta */
int  pk_chobi_tutorial(PkChobi *c, const char *title_key, const char *text_key);
int  pk_chobi_modal_open(const PkChobi *c);
int  pk_chobi_comic_idle(const PkChobi *c);   /* quadrinho parado numa fala ou a espera do jogador */
/* botao "Ver mao" do WB_Choise */
int  pk_chobi_choice_hand_button(PkChobi *c, int show);
/* SkipButton dos quadrinhos: pode pular / abre a confirmacao (ComicSkipConfirm) */
int  pk_chobi_can_skip(const PkChobi *c);
void pk_chobi_ask_skip(PkChobi *c);
/* WB_ChoiseSimple fora de script (titulo): poll = 0 esperando, 1..n escolhido (fecha), -1 sem lista */
int  pk_chobi_list_run(PkChobi *c, const char *const *keys, int n);
int  pk_chobi_list_poll(PkChobi *c);
void pk_chobi_list_close(PkChobi *c);
void pk_chobi_choice_fade_out(PkChobi *c);
/* StopAllBGM (fade em s; 0 = na hora) */
void pk_chobi_stop_bgm(PkChobi *c, float fade);
/* aplica o multiplicador c->bgm nas faixas do script (jogo pausado: sem pk_chobi_update) */
void pk_chobi_apply_bgm(PkChobi *c);
/* libera scripts e quadrinhos */
void pk_chobi_free(PkChobi *c);
/* Registra a instancia de WB_MainGame_DialogueText de um widget (busca pelo nome dentro de 'ws'). 0 ou <0. */
int  pk_chobi_add_view(PkChobi *c, PkWidgetSys *ws);
void pk_chobi_remove_view(PkChobi *c, PkWidgetSys *ws);
void pk_chobi_set_text(PkChobi *c, const PkText *text);
/* Carrega e comeca (interrompe o anterior). 0 ou <0. */
int  pk_chobi_run(PkChobi *c, const char *game_path);
void pk_chobi_abort(PkChobi *c);
/* para a voz da fala atual (o abort nao para) */
/* opcao Velocidade do texto (0 lenta .. 3 max) */
void pk_chobi_set_text_speed(int opt);
void pk_chobi_stop_voice(PkChobi *c);
/* fala com voz fora de script (portas, pk_notice.h): 1 = comecou, 0 = a fala esta ocupada. Fica ate pk_chobi_say_end */
int  pk_chobi_say(PkChobi *c, const char *key);
void pk_chobi_say_end(PkChobi *c);
/* Avanca dt segundos. 'next' = entrada "proxima fala" (IA_Common_Next). Retorna 1 enquanto o script roda.
 * Refaz o layout das vistas que mudaram (e dos quadrinhos: desenhar c->comic->ws se c->comic != NULL). */
int  pk_chobi_update(PkChobi *c, float dt, int next);
/* WB_Choise criado pelo jogo (GA_MainGameState_*): textos ja resolvidos, UseMoney/UseMoneyCount (moeda na mao esquerda;
 * coins < custo desabilita a esquerda no Construct), IsNoLoop (a esquerda volta a esperar depois do No). 0 ou <0. */
int  pk_chobi_choice_open(PkChobi *c, const char *left, const char *right, int use_money, int money, int coins, int no_loop);
/* ShowChoiseWidget da alma: O = esquerda; right NULL = sem mao direita; cost > 0 = moeda na mao direita */
int  pk_chobi_choice_open_soul(PkChobi *c, const char *left, const char *right, int cost);
void pk_chobi_choice_money(PkChobi *c, int money);           /* Update Use Money Count */
void pk_chobi_choice_disable(PkChobi *c, int side);          /* Disable Press Left (0) / DisablePressRight (1) */
int  pk_chobi_choice_poll(PkChobi *c);                       /* eventos PKC_CHEV_* desde a ultima chamada */
void pk_chobi_choice_remove(PkChobi *c);                     /* RemoveFromParent (sem FadeOut) */

/* BCS_AsyncAction_PlayFamAnimation por tag (FamAnimationChooserTable) fora de script. 0 ou <0. */
int  pk_chobi_fam_anim_tag(PkChobi *c, const char *tag);
/* WB_PlayerAnimation criado pelo codigo (GA): Texture2DArray '/Game/...', Loop, MaxFrame, AutoRemove */
int  pk_chobi_player_anim(PkChobi *c, const char *arr, int loop, int max_frame, int auto_remove);
int  pk_chobi_player_anim_ex(PkChobi *c, const char *arr, int loop, int max_frame, int auto_remove,
                             int use_reverse, float off_x, float off_y, float rev_x, float rev_y);
void pk_chobi_player_anim_fade_in(PkChobi *c);
/* idioma trocado com a fala na tela: a fala recomeca no idioma novo */
void pk_chobi_translate(PkChobi *c, const PkText *from, const PkText *to);
void pk_chobi_ui_se(PkChobi *c, const char *game_path);
void pk_chobi_choice_set_focus(PkChobi *c, int side);   /* mao focada do WB_Choise; -1 = nenhuma */
int  pk_chobi_player_anim_done(const PkChobi *c);
void pk_chobi_player_anim_hide(PkChobi *c);

/* Entrada do quadro (escolha WB_Choise): dir 0 nada, 1 cima, 2 baixo, 3 esquerda, 4 direita; tap em 1920x1080 */
void pk_chobi_input(PkChobi *c, int dir, int confirm, int tap, float tx, float ty);
void pk_chobi_input_cancel(PkChobi *c);          /* O apertado neste quadro */
void pk_chobi_clear_dialogue(PkChobi *c);        /* ClearChoiceDialogueText */

/* WB_PlayerAnimation embutido em outros widgets (ex. WB_ChoiseHandItem_Right): Texture2DArray + FrameToSlice */
void pk_chobi_hand_load(PkChobi *c, PkChobiHand *h, PkWNode *img, const char *arr, int loop, int max_frame);
int  pk_chobi_hand_step(PkChobiHand *h, PkWNode *img, float dt);

/* tamanho (px) da textura '/Game/...' (SetBrushFromTexture com bMatchSize); 0 ou <0 */
int pk_chobi_tex_size(PkIoStore *ios, const char *game_path, float *w, float *h);

/* FilePath de um FileMediaSource ('./Bacchus/Movie/...mp4'): em alguns o nome do asset difere do arquivo. 0 ou < 0. */
int pk_media_file_path(const PkSchema *s, PkIoStore *ios, const char *game_path, char *out, size_t cap);

#endif /* PK_CHOBI_H */
