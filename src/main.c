#include <psp2/io/stat.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>
#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/touch.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

#include "pk_bench.h"
#include "pk_audio.h"
#include "pk_font.h"
#include "pk_iostore.h"
#include "pk_log.h"
#include "pk_light.h"
#include "pk_scene.h"
#include "pk_collide.h"
#include "pk_pilot.h"
#include "pk_tour.h"
#include "pk_shot.h"
#include "pk_watch.h"
#include "pk_trophy.h"
#include "pk_trophy_np.h"
#include "pk_trophyui.h"
#include "pk_post.h"
#include "pk_cammix.h"
#include "pk_player.h"
#include "pk_text.h"
#include "pk_ui.h"
#include "pk_hitch.h"
#include "pk_uifonts.h"
#include "pk_uimask.h"
#include "pk_uiw.h"
#include "pk_uprops.h"
#include "pk_pak.h"
#include "pk_smesh.h"   /* pk_game_path_to_ios */
#include "pk_video.h"
#include "pk_texture.h"
#include "pk_texpack.h"
#include "pk_prefetch.h"
#include "pk_widget.h"
#include "pk_confirm.h"
#include "pk_credits.h"
#include "pk_chobi.h"
#include "pk_settings.h"
#include "pk_shlab.h"
#include "pk_difficulty.h"
#include "pk_progress.h"
#include "pk_save.h"
#include "pk_resume.h"
#include "pk_puke.h"
#include "pk_world.h"
#include "pk_glass.h"
#include "pk_growth.h"
#include "pk_maingame.h"
#include "pk_mgext.h"
#include "pk_run.h"
#include "pk_scenefx.h"
#include "pk_check.h"
#include "pk_dirty.h"
#include "pk_msgscreen.h"
#include "pk_saver.h"
#include "pk_fammouth.h"
#include "pk_notice.h"
#include "pk_help.h"
#include "pk_hud.h"
#include "pk_interact.h"
#include "pk_gamemenu.h"

int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1 * 1024 * 1024;

#define SCREEN_W 960
#define SCREEN_H 544
#define PK_PAKS_DIR PK_DATA_DIR "/Paks/"
#define PK_UTOC PK_PAKS_DIR "PUKEY_GODDESS_SHOT_TRICK-Windows.utoc"
#define PK_GLOBAL_UTOC PK_PAKS_DIR "global.utoc"
#define PK_SCHEMA PK_DATA_DIR "/conv/schema.bin"
#define PK_PAK PK_PAKS_DIR "PUKEY_GODDESS_SHOT_TRICK-Windows.pak"
#define PK_CONV_FONT PK_DATA_DIR "/conv/Font"
#define PK_FAM_STANDBY PK_DATA_DIR "/conv/Movie/Fam/STANDBY_A_TYPEA_20261014/T_FAM_STANDBY_A_TYPEA_01/T_FAM_STANDBY_A_TYPEA_01.mp4"
#define PK_FAM_MATERIAL "/Game/Bacchus/Art/Character/Fam/MI_Fam_Movie"
#define PK_MAIN_MAP "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame"
#define PK_TITLE_UI "/Game/Bacchus/Art/UI/Title/WB_Title"
/* fundo da tela de titulo: o Image "Movie" usa M_EventScript (MediaPlayer MP_EventScript); o clipe e escolhido
 * pelo script BP (nao executado) -> T_PRERENDER_TITLE pelo nome */
#define PK_TITLE_MOVIE PK_DATA_DIR "/conv/Movie/Event/T_PRERENDER_TITLE.mp4"
/* abertura: WB_Boot (variaveis LogoMovieEN/JP/SC; pt-BR -> EN) com o SkipButton */
#define PK_BOOT_UI "/Game/Bacchus/Art/UI/Boot/WB_Boot"
#define PK_BOOT_MOVIE PK_DATA_DIR "/conv/Movie/Logo/T_PRERENDER_OP_EN.mp4"
/* aviso inicial (Attention) do WB_Boot: Fam em video com chroma key (MP_Boot_Fam, loop) */
#define PK_NOTICE_FAM PK_DATA_DIR "/conv/Movie/Fam/T_FAM_STANDBY_A_TYPEC_07.mp4"
#define PK_TITLE_BGM "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/BGM/bgm010.uasset"
/* BCS_BootNoticeWidget (C++ do jogo), construtor em 0x144cc9220: HoldTime 5.0, FadeInEndTime 0.5, MinInputTime 0.5.
 * NativeTick (0x144e48fd0): com a animacao Start tocando e tempo >= FadeInEndTime -> SetAnimationCurrentTime(HoldTime)
 * + PauseAnimation (segura). RequestStart (0x144e48290): aceita entrada com tempo >= MinInputTime; se segurando,
 * PlayAnimation a partir de HoldTime; senao salta para HoldTime. Fim da animacao -> video do logo. */
#define PK_NOTICE_HOLD_TIME 5.0f
#define PK_NOTICE_FADEIN_END 0.5f
#define PK_NOTICE_MIN_INPUT 0.5f

/* botoes do menu principal do WB_Title, na ordem do VerticalBox (Button_Challenge esta Collapsed) */
static const char *const k_title_buttons[] = { "Button_NewGame", "Button_Continue", "Button_Setting", "Button_Exit",
                                              "Button_Challenge", "Button_Credits", "Button_DeleteSaveGame",
                                              "Button_Discord", "Button_Twitter", "Button_Issue", "Button_StreamGuide" };
/* LaunchURL do WB_Title (ExecuteUbergraph 6743, 6809, 6848, 8716), na ordem dos botoes a partir de N_TITLE_WEB */
#define N_TITLE_WEB 7
static const struct { const char *key, *url; } k_title_web[] = {
    { "SYS_05BTN_TTL_040", "https://alliance-arts.co.jp/redirect/whoyou_discord/" }, { "SYS_05BTN_TTL_050", "https://x.com/pukeygoddess" },
    { "SYS_05BTN_TTL_060", "https://steamcommunity.com/app/4150720/discussions/" }, { "SYS_05BTN_TTL_063", "https://alliance-arts.co.jp/news-detail/2793/" } };
static const int k_title_left[] = { 7, 8, 9, 5, 10 };   /* coluna da esquerda, de cima para baixo */
static const int k_title_order[] = { 0, 1, 4, 2, 3 };   /* de cima para baixo */
static int g_has_save;   /* sem sistema de save ainda (marco 7): "Continuar" fica desabilitado */
#define N_TITLE_MAIN 5   /* coluna do meio; Creditos (5) fica na esquerda e Excluir dados (6) em cima, a direita */
#define N_TITLE_BUTTONS (int)(sizeof(k_title_buttons) / sizeof(k_title_buttons[0]))

static int g_diag;         /* existe ux0:data/pukey/diag: Triangulo (sem iluminacao) e SELECT (mips) de diagnostico no jogo */
static int g_debug_diff;   /* diagnostico: 1 normal, 2 dificil, 3 sair, 4 sair + Sim, 5 config., 6 idioma, 7 novo jogo + confirma */
static int g_debug_help;        /* diagnostico " +ajuda": abre os botoes "?" */
static int g_debug_lang;        /* diagnostico " +idioma" (com +pausa): 3 almas no menu e, na 1a pausa, passa para o ingles sem gravar */
static int g_debug_pause;       /* diagnostico " +pausa": abre e fecha o menu de pausa a cada 12 s */
static int g_debug_slow;        /* " +pula6": idem, respondendo as perguntas so depois de uns 6 s */
static int g_debug_title;       /* debug_diff "cred" = 1 (abre os creditos), "dele" = 2 (exclui os dados salvos), "webx" = 3 (botao do Discord) */
static int g_debug_tilt;        /* diagnostico " +tilt": inclina o placar 1,5 s depois de virar para a camera */
static int g_debug_skip;        /* diagnostico " +pula": pula os quadrinhos */
static int g_debug_cont;        /* diagnostico "cont"/"evt": 7 com Continuar em vez de Novo jogo */
static int g_debug_ch;          /* diagnostico "cont +desafio": botao Modo Desafio do titulo */
static int g_debug_again;       /* diagnostico " +denovo": "Continuar" na tela de crescimento */
static float g_debug_photo;      /* diagnostico " +foto=N": a cada N s grava a tela em ux0:data/pukey/foto_<n>.ppm (serve com a tela do PC bloqueada) */
static char g_debug_cards[48];  /* diagnostico "... +cartas=4,8,6@50@3@2" (PkMainGame.test_cards) */
static int g_debug_nega;        /* diagnostico "... +nega": pulso negativo com qualquer alcool */
static int g_debug_mouth;       /* diagnostico " +boca": boca da Fam sempre aberta (1 s pequena, 1 s grande), para conferir a posicao */
static int g_debug_bench;       /* arquivo ux0:data/pukey/bench: mede o desenho e fecha (pk_bench.h) */
static int g_debug_trophy;      /* diagnostico "trof": no titulo libera 3 conquistas e abre a lista; " +pausa +trofeu": abre na pausa */
static int g_debug_menu;        /* diagnostico "menu": Continuar + roteiro do menu de pausa */
static int g_debug_room;        /* " +quarto": o piloto entra no quarto da Fam (porta 2, 3a opcao) e sai pela porta 26 */
static int g_debug_door;        /* " +porta" no fim do gatilho: o piloto vai direto a porta/banco */
static int g_debug_sevt;        /* "sevt /Game/...": igual ao "evt", mas na fase de busca (StartSearchMode antes) */
static char g_debug_pose[256];  /* " +pose=x,y,yaw,pitch/...": na busca, camera em cada ponto por 4 s, em ciclo (sem andar) */
static char g_debug_evt[200];   /* diagnostico "evt /Game/...": roda esse script ao entrar no mundo (camera do jogo principal) */
#define PK_SE_OPEN_DIALOG "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/SE/Opendialog.uasset"
#define PK_QUIT_FADE 3.0f   /* WB_Title "Start Quit": StopAllBGM(3,0) */
#define PK_SETTINGS_FILE PK_DATA_DIR "/settings.ini"
#define PK_SAVE_FILE     PK_DATA_DIR "/save.dat"
#define PK_TROPHY_FILE   PK_DATA_DIR "/trophies.dat"
static PkUserSettings g_user;   /* configuracoes aplicadas (WB_Setting) */
static PkSave g_save;
static PkProgress *g_prog_ptr;
static int g_continue_mode;
static PkRetry g_retry;          /* "Continuar" depois de um final (pk_run.h) */
static int g_after_retry;        /* condicao AfterRetry da proxima entrada */
static int g_challenge;          /* Modo Desafio: g_save e o do outro arquivo */
#define PK_SAVE_CHALLENGE PK_DATA_DIR "/save_challenge.dat"
static PkTour g_tour;            /* passeio de medicao (pk_tour.h) */

/* as medicoes jogam sozinhas com saves inventados: nada vai ao disco */
static int save_write(const PkSave *sv, const char *path)
{
    if (g_tour.on || g_debug_bench) return 0;
    pk_saver_write(sv, path);   /* em outra thread; um erro aparece na tela (save_notice) */
    return 0;
}

static int save_load(PkSave *sv, const char *path)
{
    pk_saver_wait();
    int r = pk_save_load(sv, path);
    if (r != 0 && r != -2) pk_logf("[SAVE] %s ilegivel (%d) e sem copia boa; ele sera guardado como .ruim na proxima gravacao", path, r);
    else if (r == 0 && pk_save_source()) pk_logf("[SAVE] %s estragado ou ausente: usando a copia %s", path, pk_save_source() == 1 ? ".tmp" : ".bak (gravacao anterior)");
    return r;
}

static const char *save_path(void) { return g_challenge ? PK_SAVE_CHALLENGE : PK_SAVE_FILE; }
static void sw_export(void *u);
/* scripts de evento do titulo (ChobiScript) e sequencia de "Novo jogo" (WB_Title "Start New Game") */
#define PK_CS_SETTINGS "/Game/Bacchus/EventScript/Title/CS_Title_Settings"
#define PK_CS_EXIT "/Game/Bacchus/EventScript/Title/CS_Title_Exit"
#define PK_CS_NEWGAME "/Game/Bacchus/EventScript/Title/CS_Title_NewGame"
#define PK_FRAME_UI "/Game/Bacchus/Art/UI/Common/WB_Common_Frame"
#define PK_DOOR_MOVIE PK_DATA_DIR "/conv/Movie/Event/T_PRERENDER_DOOR_OPEN.mp4"
#define PK_SE_CLICK "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/SE/ClickButton.uasset"
#define PK_SE_DOORBELL "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/SE/DoorBell.uasset"
#define PK_QUIT_MAX 20.0f   /* seguranca: sai mesmo se o script nao terminar */
/* LV_Sandbox_MainGame (level script): BeginPlay = StartCameraFade(1, 1, 1/60, preto, segura) + WB_SharedDialogue no
 * PlayerScreen; From=NewGame -> RunScriptAsync(CS_EVENT_000_00) (prologo) */
#define PK_SHARED_DIALOGUE_UI "/Game/Bacchus/Art/UI/Common/WB_SharedDialogue"
#define PK_CS_PROLOGUE "/Game/Bacchus/EventScript/Event/EVENT_000/CS_EVENT_000_00"
#define PK_BGM_BASE 1.0f   /* todos os SoundWave, SoundClass e SoundMix do jogo tem volume 1 (censo); ver MONO_GAIN no pk_audio.c */

static int  g_voice_id = -1;      /* ultima fala pedida */
static char g_voice_path[256];
static int chobi_play(void *u, const char *path, float vol, int loop, int bus)
{
    (void)u;
    int id = pk_audio_play_bus(path, vol, loop, bus);
    if (bus == PK_AUDIO_BUS_VOICE) {   /* boca da Fam: de quem e a fala que esta tocando */
        g_voice_id = id;
        snprintf(g_voice_path, sizeof(g_voice_path), "%s", path);
    }
    return id;
}

static int chobi_play_from(void *u, const char *path, float vol, int loop, int bus, int from) { (void)u; return pk_audio_play_from(path, vol, loop, bus, from); }
/* Efeito "Abyss" nas falas: pedido do script (Set/ClearVoiceEffect) ou nivel 4 (DefaultGame.ini, BCS_DeveloperSettings_VoiceEffect:
 * ProfileByGameLevel ((4,"Abyss")), DefaultFadeSeconds 0,15; ligado com o visual do nivel 0x144e01ce0, solto em 0x144e00660). O do
 * script tem prioridade e, ao sair, volta o do nivel (0x144d52870) */
static int   g_vfx_script, g_vfx_on;
static float g_vfx_fade = 0.15f;
static void voice_effect_tick(int level)
{
    int on = g_vfx_script || level == 4;
    if (on != g_vfx_on) {
        g_vfx_on = on;
        pk_audio_voice_effect(on, g_vfx_fade);
        pk_logf("[AUDIO] efeito de voz Abyss: %s (nivel %d, script %d)", on ? "ligado" : "desligado", level, g_vfx_script);
    }
    g_vfx_fade = 0.15f;
}
static void chobi_voice_effect(void *u, int on, float fade) { (void)u; g_vfx_script = on; g_vfx_fade = fade; }

static int chobi_playing(void *u, int voice)
{
    (void)u;
    return pk_audio_is_playing(voice);
}

static void chobi_set_volume(void *u, int voice, float vol)
{
    (void)u;
    pk_audio_set_volume(voice, vol);
}

static void chobi_stop(void *u, int voice)
{
    (void)u;
    pk_audio_stop(voice);
}

/* Modo de exploracao (BP_Player_Search): jogador, colisao, pontos de warp e volumes de evento do mapa */
#define PK_SEARCH_FAM_MAP "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_SearchMode_Fam"
/* BP_SendEventVolume (kismet): OnComponentBeginOverlap(Box) -> DoOnce -> SendChobiEvent(Event010.00) */
#define PK_EVENT_VOLUME_TAG "Bacchus.Event.Script.Event010.00"
/* copos (2 quads cada) + garrafas do BP_DrinkBoard (icone + ate 2 digitos cada) */
#define PK_SW_QUADS (5 * PKG_MAX + 27 + PK_CANDLES + PK_RABBIT_MAX)   /* + 1: Fam 2D da busca, + 1: fantasma da alma, coelhos */
/* Fam 2D do modo de busca: textura do Plane no LV_Sandbox_SearchMode_Fam (MID_BaseM_UnLitMasked_RemovePostProcess) */
#define PK_SEARCH_FAM_TEX "/Game/Bacchus/Art/Character/Fam/Texture/T_FAM_STAND/T_FAM_STAND1_I_TYPEA"
typedef struct {
    PkScene   *scene;
    PkCollide *col;
    PkPlayer   pl;
    int        active;        /* camera = jogador (depois de WarpPlayer/StartSearchMode) */
    int        event_scene;   /* StartSearchMode.EventScene */
    int        lose_script;   /* CS_Search_StartFromLose: 1 = na fila, 2 = rodando */
    int        won;           /* BCS_SearchModeSubsystem.bIsWon (StartSearchMode.Win) */
    /* fase de busca ativa (BCS_SearchModeSubsystem): StartSearchMode -> OnStartGamePhase (0x144e200f0 -> 0x144e20410, com
     * ou sem EventScene); iniciar o jogo principal (0x144df81f0) encerra as outras fases -> OnEndGamePhase (0x144e18a70).
     * Na busca: BP_BT0000 (Fam em video/flipbook) escondida (kismet 224/283) e LV_Sandbox_SearchMode_Fam carregado
     * (BP_Player_Search 3024/6140, descarregado em End Search Mode 4782). */
    int        passage;         /* BP_Event000_PassageBlock ativo */
    unsigned   lvl_on;          /* niveis de luz e neblina visiveis (SW_L_*) */
    int        search_phase;
    PkCamFx    fx;            /* pos-processo dos scripts (pk_post.h) */
    PkCamMix   mix;           /* troca de camera da partida (pk_cammix.h) */
    int        drunk_gen;     /* ultimo PkMainGame.drunk_gen visto */
    int        fam_hidden;    /* BP_BT0000 escondida: 1 ao entrar na busca, Show/HideSearchFam trocam, 0 ao sair */
    int        look_loaded;   /* LV_Sandbox_SearchMode_Fam visivel (busca + Show/HideSubLevel) */
    int        look_fam;      /* BP_LookPlayerCamera na cena ou -1 */
    char       look_tex[160]; /* textura cujo tamanho ja foi lido */
    float      look_w, look_h;
    char       guide[48];     /* ShowInputGuide: chave do texto ("" = escondido) */
    int        guide_hide_on_move;
    float      guide_moved;
    uint8_t    vol_done[PK_SCENE_MAX_ACTORS];   /* DoOnce de cada volume */
    /* jogo principal (StartMainGame): camera do BP_Drinker_Player sentado */
    int        main_game, pawn;
    /* BCS_PlayerCameraManager: CameraPositionOffset/rotacao (0x144db60e0, tick 0x144db46f3) */
    float      off[6], off_from[6], off_to[6], off_t, off_dur;
    int        off_on[2], off_ease;
    /* BP_Board: Timeline Show (0,5 s, curva linear 0->1) -> VEase(Init + Hide Actor Offset (0,0,200), Init, a, Linear);
     * Show = SetPlayRate(Speed) + visivel + PlayFromStart; Hide = SetPlayRate(Speed) + ReverseFromEnd; ao terminar
     * para tras -> SetActorHiddenInGame(true) */
    PkWorld   *world;
    PkChobi   *chobi;
    /* PlayMovie: video do quadrinho (MP_Comic_Movie -> MT_Comic_Movie); "" = nenhum (volta a Fam) */
    char       movie[256];
    int        movie_loop, movie_pause;
    PkSceneFx  sfx;
    PkCheck    check;          /* "Ver status" / "Ver mao" */
    PkHelp     help;           /* botoes "?" */
    int        board, board_dir, board_hidden;
    float      board_t, board_rate;
    /* PlayFamAnim: video da Fam (MP_MainGame_Fam -> plano PlaneMovie); "" = STANDBY padrao em loop.
     * fam_gen muda a cada pedido (o mesmo video pedido de novo recomeca); fam_done = fim do video sem loop */
    char       fam[256];
    int        fam_loop, fam_gen, fam_done;
    float      fam_hold_req, fam_hold;   /* PlayFamAnim.HoldFirstFrame: s parado no 1o quadro */
    /* BCS_FamAnimationData_Flipbook (BP_BT0000: PaperFlipbook_Back [0] / PaperFlipbook_Front [1]) */
    PkFlipbook fam_fb[2];
    int        fam_fb_on, fam_fb_loop;
    float      fam_fb_t;
    const char *fam_q[64];      /* quadros do Flipbook da Fam na ordem em que aparecem; sobem um por quadro do jogo */
    int        fam_nq, fam_iq;
    int        warm;            /* telas da partida ainda por adiantar (sw_warm_ui) */
    double     phase;   /* saida CurrentPhase da ChooserTable (BCS_MainGameSubsystem) */
    /* copos (pk_glass): criado no 1o AddGlass; numeros = fatias do T2DA_Number */
    PkIoStore  *ios;
    PkSchema   *schema;
    PkGlassSys *glass;
    int         glass_failed;
    int         prep, prep_i, prep_nt;   /* sw_prep_step */
    PkGlassSys *pre_glass;
    struct PkMainGame *pre_mg;
    PkTexture   num[25];                   /* T2DA_Number + circulo do NS_Glass */
    int         nnum;
    PkGlassQuad *gq;   /* PK_SW_QUADS cada, no heap (static grande derruba o vita-elf-create) */
    PkWorldQuad *wq;
    /* jogo principal (pk_maingame): StartMainGame sem EventScene -> GA_MainGameState_Start depois do script atual */
    PkMainGame *mg;
    PkHud      *hud;        /* WB_MainGame (Init UI do GA_MainGameState_Start) */
    int         mg_pending;
    int         drink_board;   /* ator BP_DrinkBoard */
    char        skill_movie[256];   /* WB_MainGame_RunSkill: MediaSource em chroma key */
    int         skill_gen, skill_done;
    /* pontos de interacao da busca e botao WB_InteractInputButton (tambem o ShowInputGuide) */
    PkInteract *it;
    int         it_script;     /* o script de um ponto esta rodando: jogador parado (APROXIMACAO) */
    /* PlayFullscreenMovie: video por cima de tudo ("" = nenhum) */
    char        full[256];
    int         full_gen, full_done, full_keep, full_chroma;
    /* alma aberta (BP_InteractObjectReward): 0 nada, 1 CS_Search_InteractSoul + WB_Choise, 2 AcquireScript */
    int         soul_state, soul, soul_pt;
    PkFlipbook  soul_fb;
    float       soul_t, soul_a, soul_a_to, soul_a_dur;    /* ShowSoulWithFade 0,4 s / HideSoulWithFade 0,6 s (0x144dc83f0) */
    int         soul_voice;    /* SoulAura_Loop */
    float       soul_att;      /* atenuacao pela distancia */
    float       step_t;        /* passos */
    int         step_right;
    float       soul_vol;      /* 1 = tocando; < 1 = FadeOut(1,0) */
    float       cam_m[16];     /* camera do ultimo quadro */
    /* coelhos (BP_InteractObject_Rabbit): sorteados ao entrar na busca */
    struct { int pt, spot, memo, hidden, found; float smoke_t; } rab[PK_RABBIT_MAX];   /* smoke_t < 0 = sem fumaca */
    PkPuke     puke;          /* LS_PukePlayer e velas de vida (pk_puke.h) */
    int        resumed;       /* ResumeSearchMode em vez de StartSearchMode (pk_resume.h) */
    int         nrab, rab_cur;
    PkFlipbook  smoke;
    int         paint_shown;   /* quadros especiais liberados ja aplicados na cena (-1 = refazer) */
    int         board_face;    /* BoardFaceToCamera */
    int         pl_in_room;    /* SetPlayerInFamRoom (modo de busca +0x210) */
    float       fov_over;      /* SetCameraFOV (0 = sem) */
    int         keys_hidden, keys_shown;   /* SetKeyItemDisplayHidden; ultimo estado aplicado (-1 = refazer) */
    int         frag_hidden;               /* SetGoddessFragmentDisplayHidden 0x144d73d80 (some no EndBoardDrinkPreview) */
    PkBoardPose board_pose;                /* ShakeBoard, TiltBoard */
    PkLiquid    liq;                       /* tubos do placar */
    PkFx        part;                      /* SpawnEffect */
    PkFxPoint   pts[PK_WORLD_POINTS];
    int         liq_inst[2], liq_ok;       /* liq_ok: 0 a procurar, 1 achados, -1 nao ha */
    unsigned    liq_snaps;
    float       liq_unseen;
    int         eye_inst[3], halo_inst[3], eye_n, eye_shown;
    PkBoardEyes eyes;
    int         board_shakes, board_side;              /* PkMainGame.shake_req ja atendidos; verso do placar pedido */
    PkGlowState     glow;                     /* contorno do objeto em foco (pk_glow.h) */
    int         wn;                           /* quads em wq (sw_glass_tick) */
    PkMouth     mouth;                        /* boca da Fam (pk_fammouth.h) */
    int         mouth_ok, mouth_voice, mouth_seen;   /* mouth_ok: 0 a ler, 1 lida, -1 falhou */
    PkApproachText appr;                      /* mensagens das portas (pk_notice.h) */
    const char *appr_said;                    /* fala da Fam da porta em curso */
} SearchWorld;
static SearchWorld g_sw;

static void mg_se(void *u, const char *name);
static void mg_on_save(void *u);

static PkInteract *sw_interact(SearchWorld *w)
{
    if (w->it || !w->scene || !w->ios || !w->chobi) return w->it;
    w->it = (PkInteract *)calloc(1, sizeof(PkInteract));
    if (!w->it) return NULL;
    PkWHost wh = pk_uiw_host();
    PkInteractHost h = { w, mg_se };
    pk_interact_init(w->it, w->schema, w->ios, w->chobi->text, w->scene, &wh, &h);
    return w->it;
}

/* /Game/Bacchus/Movie/<pasta>/<nome> -> conv/Movie/<pasta>/<nome>.mp4 (tools/convert_videos.py). Tres assets tem nome
 * diferente do arquivo (T_PLAYER_LIGHTER_A_, T_PLAYER_HAMMER_A_, T_FAM_STANDBY_A_TYPEB_01): vale o FilePath deles. */
static int conv_movie(const SearchWorld *w, const char *source, char *out, size_t cap)
{
    const char *rel = source ? strstr(source, "/Movie/") : NULL;
    if (!rel) return -1;
    snprintf(out, cap, PK_DATA_DIR "/conv%s.mp4", rel);
    SceIoStat st;
    if (sceIoGetstat(out, &st) >= 0 || !w->schema || !w->ios) return 0;
    char fp[256];
    if (pk_media_file_path(w->schema, w->ios, source, fp, sizeof(fp)) == 0 && (rel = strstr(fp, "/Movie/")) != NULL)
        snprintf(out, cap, PK_DATA_DIR "/conv%s", rel);
    if (sceIoGetstat(out, &st) < 0) pk_logf("[VIDEO] %s: video convertido nao existe (%s)", source, out);
    return 0;
}

static void sw_fullscreen(void *u, const char *source, int keep, int chroma)
{
    SearchWorld *w = u;
    w->full_done = 1;
    w->full[0] = 0;
    if (!source) return;   /* HideFullscreenMovie */
    if (conv_movie(w, source, w->full, sizeof(w->full)) != 0) { pk_logf("[SEARCH] PlayFullscreenMovie: caminho inesperado %s", source); return; }
    w->full_gen++;
    w->full_done = 0;
    w->full_keep = keep;
    w->full_chroma = chroma;
}

static int sw_fullscreen_done(void *u) { return ((SearchWorld *)u)->full_done; }

static int sw_warp(void *u, const char *point)
{
    SearchWorld *w = u;
    int i = w->scene ? pk_scene_find_tag(w->scene, point) : -1;
    if (i < 0) return -1;
    const PkSceneActor *a = &w->scene->actors[i];
    /* BCS_ChobiCommand_WarpPlayer::Execute (0x144d71e90): rotacao da Camera do ponto (senao a do root), posicao do
     * root, Pawn->TeleportTo + Controller->SetControlRotation */
    float loc[3] = { a->m[12], a->m[13], a->m[14] }, rot[3];
    if (a->has_cam) memcpy(rot, a->cam_rot, sizeof(rot));
    else pk_ue_rotator(a->m, rot);
    pk_player_warp(&w->pl, w->col, loc, rot);
    w->active = 1;
    pk_logf("[SEARCH] warp %s -> (%.1f %.1f %.1f) yaw %.1f pitch %.1f%s", point, (double)w->pl.pos[0], (double)w->pl.pos[1],
            (double)w->pl.pos[2], (double)w->pl.yaw, (double)w->pl.pitch, w->pl.on_floor ? "" : " (sem chao!)");
    return 0;
}

static void sw_control(void *u, int on)
{
    SearchWorld *w = u;
    w->pl.control = on;
    /* o aceno so existe enquanto a Fam chama: andando, dava para ver o braco sozinho (pedido do usuario) */
    if (on) pk_scenefx_wave_off(&w->sfx);
}

/* ---- almas (BP_InteractObjectReward; regras em pk_soul.h, kismet em assets_test/ga/BP_InteractObjectReward.txt) ---- */
static int sw_mg_ready(SearchWorld *w);

static void sw_soul_hide(SearchWorld *w)
{
    w->soul_a_to = 0.0f;
    w->soul_a_dur = 0.6f;
}

static void sw_soul_aura_out(SearchWorld *w)
{
    if (w->soul_voice > 0 && w->soul_vol >= 1.0f) w->soul_vol = 0.999f;   /* FadeOut(1,0 s) no tick */
}

static void sw_soul_reset(SearchWorld *w)
{
    if (w->soul_voice > 0) pk_audio_stop(w->soul_voice);
    w->soul_voice = 0;
    w->soul_state = 0;
    w->soul_a = w->soul_a_to = 0.0f;
    pk_flipbook_free(&w->soul_fb);
}

/* Interacted com alma: SetFlipbook, UpdateSoulTransform(150, 15), ShowSoulWithFade, SE Soul_Interact */
static void sw_soul_open(SearchWorld *w, int pt)
{
    const PkInteractPoint *p = &w->it->pt[pt];
    sw_soul_reset(w);
    w->soul = p->soul - 1;
    w->soul_pt = pt;
    w->soul_state = 1;
    const PkSoulDef *d = &w->mg->soul.def[w->soul];
    if (pk_flipbook_load(w->schema, w->ios, d->icon, &w->soul_fb) != 0) pk_logf("[SOUL] flipbook %s nao carregou", d->icon);
    for (int i = 0; i < w->soul_fb.nspr; i++) pk_world_preload(w->world, w->soul_fb.spr[i].tex);
    w->soul_t = 0.0f;
    w->soul_a_to = 1.0f;
    w->soul_a_dur = 0.4f;
    mg_se(w, "Soul_Interact");
    pk_logf("[SOUL] ponto %d: %s (%d moedas, %d busca(s))", p->spot, d->id, pk_soul_cost(&w->mg->soul, w->soul), w->it->searches);
}

/* fim (aceita ou recusada): remove widgets, WB_Coin.End, aura FadeOut */
static void sw_soul_close(SearchWorld *w)
{
    pk_chobi_choice_remove(w->chobi);
    if (w->chobi->sui) pk_searchui_dialogue_close(w->chobi->sui);
    if (w->hud) pk_hud_coin_end(w->hud);
    sw_soul_aura_out(w);
    sw_soul_hide(w);
    w->soul_state = 0;
}

/* Passos (BP_Player_Search, bytecode 3637..4126): ao comecar a andar e a cada 0,5 s; SC_MainGame_Serach_FootStep: 1o pe = direito,
 * Type = !IsWon (0 bar, 1 banheiro; "Is Won" do pawn so e lido sem EventScene, entao o prologo usa o de banheiro); 2D, volume 1 */
static void sw_footstep(SearchWorld *w, float moved, float dt)
{
    if (moved <= 0.01f) { w->step_t = 0.0f; return; }
    w->step_t -= dt;
    if (w->step_t > 0.0f) return;
    w->step_t += 0.5f;
    if (w->step_t <= 0.0f) w->step_t = 0.5f;
    w->step_right = !w->step_right;
    char g[96], ip[256];
    snprintf(g, sizeof(g), "/Game/Bacchus/Audio/SE/Footstep/Footstep_%s_%c", w->won && !w->event_scene ? "Bar" : "Toilet", w->step_right ? 'R' : 'L');
    pk_game_path_to_ios(g, ip, sizeof(ip));
    pk_audio_play(ip, 1.0f, 0);
}

static void sw_soul_tick(SearchWorld *w, float dt)
{
    w->soul_t += dt;
    if (w->soul_a != w->soul_a_to && w->soul_a_dur > 0.0f) {
        float s = dt / w->soul_a_dur;
        if (w->soul_a < w->soul_a_to) w->soul_a = w->soul_a + s > w->soul_a_to ? w->soul_a_to : w->soul_a + s;
        else w->soul_a = w->soul_a - s < w->soul_a_to ? w->soul_a_to : w->soul_a - s;
    }
    if (w->soul_voice > 0 && w->soul_vol < 1.0f) {
        w->soul_vol -= dt;
        if (w->soul_vol <= 0.0f) { pk_audio_stop(w->soul_voice); w->soul_voice = 0; }
        else pk_audio_set_volume(w->soul_voice, w->soul_vol * w->soul_att);
    }
    if (w->soul_state == 1) {
        int e = pk_chobi_choice_poll(w->chobi);
        if (e & PKC_CHEV_RIGHT) {
            pk_chobi_clear_dialogue(w->chobi);
            pk_chobi_choice_remove(w->chobi);
            /* 0x144dcbe00: AcquireSoul primeiro, depois o AcquireScript da alma (ou o padrao) */
            if (pk_maingame_soul_acquire(w->mg, w->soul) == 0) {
                const char *sc = w->mg->soul.def[w->soul].script;
                if (!sc[0]) sc = "/Game/Bacchus/EventScript/Search/CS_Search_AcquireSoul";
                w->soul_state = 2;
                if (pk_chobi_run(w->chobi, sc) != 0) pk_logf("[SOUL] %s nao carregou", sc);
                return;
            }
            pk_logf("[SOUL] AcquireSoul falhou");
            sw_soul_close(w);
        } else if ((e & PKC_CHEV_LEFT) || (!w->chobi->running && !w->chobi->choice)) {
            pk_logf("[SOUL] recusada");
            pk_chobi_clear_dialogue(w->chobi);
            sw_soul_close(w);
        }
    } else if (w->soul_state == 2 && !w->chobi->running) {
        /* Reward Granted -> ReduceSearchCount (0x144d264f0: -1 e auto-save) + SetCanInteract(false) */
        w->it->pt[w->soul_pt].active = 0;
        if (--w->it->searches <= 0)
            for (int i = 0; i < w->it->npt; i++) if (w->it->pt[i].soul_pt) w->it->pt[i].active = 0;
        pk_logf("[SOUL] adquirida; %d busca(s) restante(s)", w->it->searches);
        sw_soul_close(w);
    }
}

/* PF_GHOST_A: 150 cm a frente da camera, +15 em z, SoulRoot olhando para ela; escala 0,1; yaw relativo 90 (o X do
 * sprite aponta para a esquerda de quem olha); BaseM_SpriteMaterial_DisableDepthTest */
static int sw_soul_quad(SearchWorld *w, const float cam[16], PkWorldQuad *o)
{
    const PkFlipbook *fb = &w->soul_fb;
    if (w->soul_a <= 0.0f || fb->nframes <= 0 || !fb->frame || !fb->spr) return 0;
    int si = fb->frame[(int)(w->soul_t * (fb->fps > 0.0f ? fb->fps : 24.0f)) % fb->nframes];
    if (si < 0 || si >= fb->nspr || !fb->spr[si].tex[0]) return 0;
    float p[3], f[3], l = 0.0f;
    for (int k = 0; k < 3; k++) p[k] = cam[12 + k] + cam[k] * 150.0f + (k == 2 ? 15.0f : 0.0f);
    for (int k = 0; k < 3; k++) { f[k] = cam[12 + k] - p[k]; l += f[k] * f[k]; }
    l = sqrtf(l);
    for (int k = 0; k < 3; k++) f[k] /= l;
    float h = sqrtf(f[0] * f[0] + f[1] * f[1]);
    if (h < 1e-3f) return 0;
    float r[3] = { -f[1] / h, f[0] / h, 0.0f };
    float u[3] = { f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0] };
    memset(o, 0, sizeof(*o));
    o->tex = fb->spr[si].tex;
    for (int v = 0; v < 6; v++) {
        const float *s = fb->spr[si].v[v];
        for (int k = 0; k < 3; k++) o->xyz[v][k] = p[k] + (r[k] * s[0] + u[k] * s[1]) * 0.1f;
        o->uv[v][0] = s[2];
        o->uv[v][1] = s[3];
    }
    o->color[0] = o->color[1] = o->color[2] = 1.0f;
    o->color[3] = w->soul_a;
    o->translucent = o->nodepth = 1;
    return 1;
}

static void sw_call_function(void *u, const char *name)
{
    SearchWorld *w = u;
    if (!strcmp(name, "HideSoul")) { sw_soul_hide(w); return; }
    if (!strcmp(name, "StopSoulLoopSE")) { sw_soul_aura_out(w); return; }
    if (!strcmp(name, "ShowCoinPanel")) { if (w->hud) pk_hud_coin_start(w->hud); return; }
    if (!strcmp(name, "HideCoinPanel")) { if (w->hud) pk_hud_coin_end(w->hud); return; }
    if (!strcmp(name, "PlayVanish") && w->rab_cur >= 0) {   /* 0x144d26310: esconde o coelho e toca a fumaca */
        w->rab[w->rab_cur].hidden = 1;
        w->rab[w->rab_cur].smoke_t = 0.0f;
        return;
    }
    if (strcmp(name, "ShowChoiseWidget") || !w->soul_state) { pk_logf("[UNIMPLEMENTED] CallFunction %s", name); return; }
    const PkSoulDef *d = &w->mg->soul.def[w->soul];
    const PkText *t = w->chobi->text;
    int cost = pk_soul_cost(&w->mg->soul, w->soul), can = pk_soul_can_acquire(&w->mg->soul, w->soul, w->mg->coins);
    pk_chobi_choice_open_soul(w->chobi, pk_text_get(t, d->no[0] ? d->no : "SYS_05BTN_DRK_SOUL_010"),
                              can ? pk_text_get(t, d->yes[0] ? d->yes : "SYS_05BTN_DRK_SOUL_000") : NULL, cost);
    char ip[256];
    pk_game_path_to_ios("/Game/Bacchus/Audio/SE/SoulAura_Loop", ip, sizeof(ip));
    /* SA_Seach_Soul: esfera de 50 cm + queda linear de 350 cm, do componente (no ator do ponto) ate a camera */
    w->soul_att = 1.0f;
    if (w->it && w->it->focus >= 0 && w->it->pt[w->it->focus].actor >= 0) {
        const PkSceneActor *a = &w->scene->actors[w->it->pt[w->it->focus].actor];
        float d = 0.0f, eye = w->pl.pos[2] + 90.0f;
        for (int k = 0; k < 3; k++) { float v = a->m[12 + k] - (k == 2 ? eye : w->pl.pos[k]); d += v * v; }
        d = (sqrtf(d) - 50.0f) / 350.0f;
        w->soul_att = d < 0.0f ? 1.0f : d > 1.0f ? 0.0f : 1.0f - d;
    }
    w->soul_voice = pk_audio_play(ip, w->soul_att, 1);
    w->soul_vol = 1.0f;
    if (cost > 0 && w->hud) pk_hud_coin_start(w->hud);
}

static const char *sw_soul_text(void *u, int which)
{
    SearchWorld *w = u;
    return w->mg && w->soul_state ? pk_maingame_soul_text(w->mg, w->soul, which) : "";
}

static int sw_soul_result(void *u, PkSoulResult *r) { return pk_maingame_soul_result(((SearchWorld *)u)->mg, r); }
static void sw_key_display(void *u, int hidden) { ((SearchWorld *)u)->keys_hidden = hidden; }

/* chaves expostas no balcao (LV_Sandbox_MainGame_InteractObject): so as obtidas (RefreshKeyItemDisplays 0x144d26570) */
static void sw_keys_tick(SearchWorld *w)
{
    static const char *const k_mat[3] = { "MI_KEY_I_00", "MI_KEY_I_01", "MI_KEY_I_02" };
    int want = w->keys_hidden ? 0 : (int)(pk_maingame_key_spots(w->mg) >> 16 & (w->frag_hidden ? 3u : 7u)), n = 0;
    if (!w->world || !w->scene || want == w->keys_shown) return;
    static const float z0[3] = { 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < w->scene->nmeshes; i++)
        for (int k = 0; k < 3; k++)
            if (w->scene->meshes[i].nover > 0 && strstr(w->scene->meshes[i].over[0], k_mat[k]) && w->scene->meshes[i].owner)
                n += pk_world_set_actor(w->world, w->scene->meshes[i].owner, z0, !(want >> k & 1)) > 0;
    pk_logf("[SOUL] chaves a mostra: 0x%x (%d objetos)", want, n);
    w->keys_shown = want;
}

/* ---- coelhos e quadros especiais (regras em pk_rabbit.h) ---- */
#define PK_RABBIT_TEX   "/Game/Bacchus/Art/Prop/Skill/Texture/GUI_Item_340pxSQ_StuffedAnimal"
#define PK_RABBIT_SMOKE "/Game/Bacchus/Gameplay/Search/Rabbit/PF_RabbitSmoke_Temp"

static void sw_rabbits_draw(SearchWorld *w, int win)
{
    PkRabbitDraw d[PK_RABBIT_MAX];
    uint8_t present[PK_RABBIT_SPOTS] = { 0 };
    w->nrab = 0;
    w->rab_cur = -1;
    if (!w->mg) return;
    for (int i = 0; i < w->it->npt; i++)
        if (w->it->pt[i].rabbit && w->it->pt[i].spot < PK_RABBIT_SPOTS) present[w->it->pt[i].spot] = 1;
    PkResume rs = { 0 };
    int n;
    if (w->resumed && pk_resume_apply(&g_save, &w->mg->soul, &rs) == 0) {
        n = 0;
        for (int i = 0; i < rs.nrab; i++) if (present[rs.rab[i].spot]) { rs.found[n] = rs.found[i]; d[n++] = rs.rab[i]; }
    } else n = pk_maingame_rabbit_draw(w->mg, win, present, d);
    pk_interact_set_rabbits(w->it, win, d, n, pk_maingame_key_spots(w->mg));
    for (int i = 0; i < n; i++) {
        w->rab[i].pt = pk_interact_find(w->it, d[i].spot);
        w->rab[i].spot = d[i].spot;
        w->rab[i].memo = d[i].memo;
        w->rab[i].found = w->resumed ? rs.found[i] : 0;
        if (w->rab[i].found) w->it->pt[w->rab[i].pt].active = 0;
        w->rab[i].hidden = !w->it->pt[w->rab[i].pt].active;
        w->rab[i].smoke_t = -1.0f;
    }
    w->nrab = n;
    if (n && w->smoke.nframes <= 0) {
        if (pk_flipbook_load(w->schema, w->ios, PK_RABBIT_SMOKE, &w->smoke) != 0) pk_logf("[RABBIT] fumaca nao carregou");
        for (int i = 0; i < w->smoke.nspr; i++) pk_world_preload(w->world, w->smoke.spr[i].tex);
        pk_world_preload(w->world, PK_RABBIT_TEX);
    }
}

/* fim do CS_Search_Rabbit (0x144dcb370): bFound, esconde o ator, auto-save */
static void sw_rabbits_tick(SearchWorld *w, float dt)
{
    for (int i = 0; i < w->nrab; i++) if (w->rab[i].smoke_t >= 0.0f) w->rab[i].smoke_t += dt;
    if (w->rab_cur < 0 || w->chobi->running) return;
    int i = w->rab_cur;
    w->rab_cur = -1;
    w->rab[i].hidden = w->rab[i].found = 1;
    pk_trophy_unlock(32);   /* RABBIT_FOUND 0x144e1b010 */
    w->it->pt[w->rab[i].pt].active = 0;
    pk_logf("[RABBIT] coelho do ponto %d encontrado", w->rab[i].spot);
    mg_on_save(w);
}

/* sprite virado para a camera (bFaceCamera, 0x144dcbab0: yaw e pitch); S_Rabbit_Temp = textura 340x340 cortada */
static int sw_rabbit_quads(SearchWorld *w, const float cam[16], PkWorldQuad *o, int max)
{
    /* BakedRenderData do S_Rabbit_Temp: x, y (cm), u, v */
    static const float lo[4] = { -21.4015f, -22.4206f, 0.067647f, 0.952941f }, hi[4] = { 24.0221f, 21.6926f, 0.985294f, 0.0617647f };
    static const uint8_t c[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
    int n = 0;
    for (int i = 0; i < w->nrab && n < max; i++) {
        const PkSprite *sp = NULL;
        if (w->rab[i].hidden) {
            int f = w->rab[i].smoke_t < 0.0f ? -1 : (int)(w->rab[i].smoke_t * w->smoke.fps);
            if (f < 0 || f >= w->smoke.nframes || w->smoke.frame[f] < 0) continue;
            sp = &w->smoke.spr[w->smoke.frame[f]];
        }
        const PkSceneActor *a = &w->scene->actors[w->it->pt[w->rab[i].pt].actor];
        const float *p = &a->m[12];
        float f[3], l = 0.0f;
        for (int k = 0; k < 3; k++) { f[k] = cam[12 + k] - p[k]; l += f[k] * f[k]; }
        l = sqrtf(l);
        if (l < 1.0f) continue;
        for (int k = 0; k < 3; k++) f[k] /= l;
        float h = sqrtf(f[0] * f[0] + f[1] * f[1]);
        if (h < 1e-3f) continue;
        float r[3] = { f[1] / h, -f[0] / h, 0.0f };   /* direita de quem olha */
        float up[3] = { -f[2] * f[0] / h, -f[2] * f[1] / h, h };
        PkWorldQuad *q = &o[n++];
        memset(q, 0, sizeof(*q));
        q->tex = sp ? sp->tex : PK_RABBIT_TEX;
        for (int v = 0; v < 6; v++) {
            float s[4];
            for (int k = 0; k < 4; k++) s[k] = sp ? sp->v[v][k] : c[v][k & 1] ? hi[k] : lo[k];
            for (int k = 0; k < 3; k++) q->xyz[v][k] = p[k] + r[k] * s[0] + up[k] * s[1];
            q->uv[v][0] = s[2];
            q->uv[v][1] = s[3];
        }
        float col[3] = { 1.0f, 1.0f, 1.0f };
        if (!sp) pk_rabbit_color(w->rab[i].spot, col);
        for (int k = 0; k < 3; k++) q->color[k] = powf(col[k], 1.0f / 2.2f);
        q->color[3] = 1.0f;
    }
    return n;
}

static uint32_t sw_paintings(const SearchWorld *w)
{
    return w->mg ? pk_painting_open(w->mg->paintings_mask, w->mg->endings_mask) : pk_painting_open(g_save.paintings_mask, g_save.endings_mask);
}

/* 0x144e1c1b0: quadro ainda bloqueado -> o material dele vira MI_SPECIALART_Blank (HiddenPaintingMaterial do
 * DA_InteractPoint_*), so nos objetos dentro da caixa do OutlineActor: MI_Picture02 tambem e de quadros comuns da parede */
static void sw_paintings_tick(SearchWorld *w)
{
#define PROP_MAT "/Game/Bacchus/Art/Enviroment/Prop/Material/"
    static const struct { int bit, spot; const char *mat; } k_src[3] = {
        { 1, 19, PROP_MAT "MI_SPECIALART_010" }, { 2, 31, PROP_MAT "MI_SPECIALART_020" }, { 2, 31, PROP_MAT "MI_Picture02" } };
    int open = (int)sw_paintings(w), n = 0;
    if (!w->world || !w->scene || open == w->paint_shown) return;
    int own[3] = { 0, 0, 0 };
    for (int i = 0; i < 3; i++)
        for (int a = 0; a < w->scene->nactors; a++)
            if (w->scene->actors[a].interact_id == k_src[i].spot && w->scene->actors[a].outline) own[i] = w->scene->actors[a].outline;
    for (int i = 0; i < 3; i++) n += pk_world_swap_material(w->world, own[i], k_src[i].mat, PROP_MAT "MI_SPECIALART_Blank", !(open >> k_src[i].bit & 1));
    pk_logf("[SEARCH] quadros especiais liberados: 0x%x (%d materiais trocados)", open, n);
    w->paint_shown = open;
}

/* eixos X (para a direita de quem olha) e Z do ator, com o yaw atual */
static void sw_board_axes(const SearchWorld *w, float ax[3], float az[3])
{
    const float *m = w->scene->actors[w->board].m;
    for (int k = 0; k < 3; k++) { ax[k] = m[k]; az[k] = m[8 + k]; }
    if (w->board_face) { ax[0] = cosf(10.0f * 0.0174532925f); ax[1] = sinf(10.0f * 0.0174532925f); ax[2] = 0.0f; }
}

#define PK_BOARD_SHOW_LEN 0.5f
#define PK_BOARD_HIDE_Z   200.0f

/* aplica Show/Hide + balanco + inclinacao nas malhas do BP_Board */
static int sw_board_pose(SearchWorld *w)
{
    if (w->board < 0 || !w->world || !w->scene) return 0;
    const PkSceneActor *b = &w->scene->actors[w->board];
    float ax[3], az[3], r[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, off[3] = { 0.0f, 0.0f, 0.0f };
    sw_board_axes(w, ax, az);
    for (int k = 0; k < 3; k++) pk_board_pose_apply(&w->board_pose, ax, az, &r[k * 3], 0);
    pk_board_pose_apply(&w->board_pose, ax, az, off, 1);
    off[2] += PK_BOARD_HIDE_Z * (1.0f - w->board_t / PK_BOARD_SHOW_LEN);
    return pk_world_pose_actor(w->world, b->id, &b->m[12], r, off, w->board_hidden);
}

/* BP_Board 4398/4459: K2_SetActorRotation((0,10,0)) / Init Actor Rotation */
static void sw_board_face(void *u, int on)
{
    SearchWorld *w = u;
    if (w->board < 0 || !w->world || w->board_face == on) return;
    const PkSceneActor *b = &w->scene->actors[w->board];
    float d = 10.0f - atan2f(b->m[1], b->m[0]) * 57.29578f;
    pk_world_rotate_actor(w->world, b->id, &b->m[12], on ? d : -d);
    w->board_face = on;
    if (on) pk_board_shake(&w->board_pose);
    sw_board_pose(w);
}

static void sw_camera_fov(void *u, float fov) { ((SearchWorld *)u)->fov_over = fov; }

/* niveis de luz/neblina: quem liga cada um esta em pk_light.h */
enum { SW_L_MAIN = 1, SW_L_SEARCH = 2, SW_L_EVENT = 4, SW_L_OPENING = 8, SW_F_MAIN = 16, SW_F_WIN = 32, SW_F_LOSE = 64,
       SW_F_EVENT = 128 };

static int sw_light_set(const SearchWorld *w)
{
    unsigned l = w->lvl_on;
    return l & SW_L_EVENT ? PKL_EVENT000 : l & SW_L_SEARCH ? PKL_SEARCH : l & SW_L_OPENING ? PKL_MAIN_OPENING : PKL_MAIN;
}

static void sw_light_tick(SearchWorld *w)
{
    unsigned l = w->lvl_on;
    int set = sw_light_set(w);
    int fog = l & SW_F_EVENT ? PKF_EVENT000 : l & SW_F_LOSE ? PKF_SEARCH_LOSE : l & SW_F_WIN ? PKF_SEARCH_WIN
              : l & SW_F_MAIN ? PKF_MAIN : PKF_NONE;
    static uint64_t s_retry;   /* leitura que falhou: tenta de novo a cada 5 s, nao a cada quadro */
    if (s_retry && sceKernelGetProcessTimeWide() < s_retry) return;
    s_retry = pk_world_set_light(w->world, w->scene, set, fog) == -2 ? sceKernelGetProcessTimeWide() + 5000000 : 0;
}

/* Set/ResetDepthOfField e Set/ResetVignette (regras no pk_post.h). O alvo de todos os scripts e o ator com a tag
 * MainGameFam = BP_BT0000, raiz em (0, -200, 0,1) */
static const float k_fam_root[3] = { 0.0f, -200.0f, 0.1f };
static void sw_camera_fx(void *u, int cmd, const char *target, float value, float dur, const float *v)
{
    SearchWorld *w = u;
    static const char *const nm[] = { "SetDepthOfField", "ResetDepthOfField", "SetVignette", "ResetVignette", "RadialBlur",
                                      "DrunkEffect: ator criado", "DrunkEffect: ator destruido", "EnableDrunkEffect", "SetDrunkEffectLevel" };
    if (cmd == PK_FX_DOF_SET && strcmp(target, "MainGameFam")) {   /* 0x144d68120: sem o ator, nada acontece */
        pk_logf("[UNIMPLEMENTED] SetDepthOfField: alvo '%s'", target);
        return;
    }
    if (cmd == PK_FX_RADIAL) {
        pk_camfx_radial(&w->fx, v[0], v[1], v[2], v[3], v[4]);
        pk_logf("[POST] RadialBlur %.2f, entra em %.2f s, sai em %.2f s", (double)v[0], (double)v[3], (double)v[4]);
        return;
    }
    pk_camfx_cmd(&w->fx, cmd, value, dur);
    pk_logf("[POST] %s %.2f em %.2f s", nm[cmd], (double)value, (double)dur);
}

/* contorno do ponto em foco e das almas ativas da busca */
static void sw_glow_tick(SearchWorld *w, float dt)
{
    PkGlow g[8];
    int n = 0, f = 0;
    float ex = pk_light_exposure(sw_light_set(w));
    const PkInteract *it = w->search_phase ? w->it : NULL;
    #define OUTL(i) (it->pt[i].actor >= 0 ? w->scene->actors[it->pt[i].actor].outline : 0)
    if (it && it->focus >= 0) f = OUTL(it->focus);
    pk_glow_tick(&w->glow, f, dt);
    if (w->glow.focus && pk_glow_eval(PK_GLOW_FOCUS, w->glow.t, w->glow.t_in, -1.0f, ex, &g[n])) g[n++].owner = w->glow.focus;
    if (w->glow.out && it && pk_glow_eval(PK_GLOW_FOCUS, w->glow.t, 1e3f, w->glow.t_out, ex, &g[n])) g[n++].owner = w->glow.out;
    else w->glow.out = 0;
    for (int i = 0; it && i < it->npt && n < 8; i++) {
        int o = it->pt[i].active && it->pt[i].soul ? OUTL(i) : 0;
        if (o && o != w->glow.focus && o != w->glow.out && pk_glow_eval(PK_GLOW_SOUL, w->glow.t, 0.0f, 0.0f, ex, &g[n])) g[n++].owner = o;
    }
    #undef OUTL
    pk_world_set_glow(w->world, g, n);
}

static void sw_post_tick(SearchWorld *w, const float cam[16], float fov, float dt)
{
    int set = sw_light_set(w), fx_on = g_user.v[PK_SET_SPECIAL_FX] != 0;
    w->fx.dark = w->lvl_on & SW_F_LOSE ? 2 : set == PKL_MAIN || set == PKL_MAIN_OPENING ? 1 : 0;
    int mode = w->main_game ? 1 : w->search_phase ? 2 : 0;
    if (pk_camfx_look(&w->fx, w->mg ? w->mg->present_lv > 0 ? w->mg->present_lv : w->mg->game_level : 1, mode, fx_on))
        pk_logf("[LOOK] nivel %d, %s, forca -> %.0f", w->fx.look, w->fx.look_mode == 1 ? "partida" : "busca", (double)w->fx.look_to);
    if (w->mg) {
        if (w->mg->drunk_gen != w->drunk_gen) {   /* GA_MainGame_UpdateDrunkEffect: ator novo (o antigo e destruido) */
            w->drunk_gen = w->mg->drunk_gen;
            pk_camfx_cmd(&w->fx, PK_FX_DRUNK_SPAWN, 0.0f, 0.0f);
            w->fx.drunk_ga = 1;
            w->fx.drunk_alc = -1;
        }
        /* na busca o alcool do jogador volta a 0 (0x144e200f0) */
        if (pk_camfx_alcohol(&w->fx, w->search_phase && !w->event_scene ? 0 : w->mg->player_alcohol, w->mg->player_alcohol_max))
            pk_logf("[POST] embriaguez nivel %d (alcool %d/%d)", w->fx.drunk_lv, w->mg->player_alcohol, w->mg->player_alcohol_max);
    }
    pk_scenefx_tick(&w->sfx, dt);
    pk_candles_tick(&w->puke, dt);
    w->fx.dark_ext = w->sfx.dark;
    pk_camfx_tick(&w->fx, dt);
    float d = 0.0f, l = 0.0f;
    for (int k = 0; k < 3; k++) { d += (k_fam_root[k] - cam[12 + k]) * cam[k]; l += cam[k] * cam[k]; }
    d = l > 0.0f ? d / sqrtf(l) : 1.0f;
    if (d < 1.0f) d = 1.0f;
    if (mode == 2 && w->fx.dof <= 0.0f) d = 100.0f;   /* sem desfoque o foco so serve de escala de profundidade (pk_look.c) */
    int q = g_user.v[PK_SET_QUALITY];
    /* VignetteIntensity dos volumes: so o do Event000 liga o valor (0,5); os outros ficam no padrao da UE (0,4) */
    float v = w->lvl_on & SW_L_EVENT ? 0.5f : 0.4f;
    pk_world_set_post(w->world, d, pk_camfx_coc(&w->fx, fov, (float)SCREEN_W / (float)SCREEN_H, d, q),
                      v + (w->fx.vig - v) * w->fx.wgt, q);
    /* MosaicOffStates do DA_LevelLook_L4: Cheer (dentro do SELECTED_BOTH) e Bust* */
    int st = w->mg ? w->mg->state : PKM_NONE;
    int mosaic = st != PKM_SELECTED_BOTH && st != PKM_BUST_PLAYER && st != PKM_BUST_BARTENDER && st != PKM_BUST_BOTH;
    /* MosaicOffCameraOffset 50 e bMosaicOffInStatusCheck (0x144e01410: |CameraPositionOffset| >= 50 cm) */
    if (w->off[0] * w->off[0] + w->off[1] * w->off[1] + w->off[2] * w->off[2] >= 2500.0f || w->check.mode == PK_CHECK_STATUS) mosaic = 0;
    w->fx.lens = w->mg && w->mg->trick && w->mg->trick->has_run ? pktf_lens(w->mg->trick->run_on, w->mg->trick->run_t) : 0.0f;
    float cf = w->chobi ? w->chobi->fade : 0.0f;
    pk_world_set_post_fx(w->world, &w->fx, cf < 0.0f ? 0.0f : cf > 1.0f ? 1.0f : cf, mosaic);
}

static void sw_search_mode(void *u, int win, int event_scene)
{
    SearchWorld *w = u;
    if (!event_scene) w->won = win;   /* 0x144e200f0: com EventScene o bIsWon nao muda */
    w->event_scene = event_scene;
    if (event_scene) w->resumed = 0;
    pk_camfx_look_restart(&w->fx);   /* SearchStarted */
    w->active = 1;
    w->search_phase = w->fam_hidden = w->look_loaded = 1;
    w->main_game = 0;   /* as fases sao exclusivas (0x144dd6b90) */
    if (sw_interact(w)) {
        if (event_scene) { pk_interact_deactivate(w->it); w->nrab = 0; }   /* CanInteract: !bIsEventScene */
        else {
            int searches = 0;
            if (sw_mg_ready(w)) {   /* 0x144e200f0: buscas pelo alcool do jogador antes de ele voltar a 0 */
                PkResume rs;
                if (w->resumed && pk_resume_apply(&g_save, &w->mg->soul, &rs) == 0) {   /* repoe tambem soul.assign */
                    searches = rs.left;
                    w->mg->fam_alcohol = w->mg->fam_alcohol_carry = rs.fam_alcohol;
                } else {
                    w->resumed = 0;
                    searches = pk_maingame_search_count(w->mg);
                    w->mg->save_res[PKR_SRCH_TOTAL] = (uint32_t)searches;
                    pk_maingame_soul_draw(w->mg, win);
                }
            } else pk_logf("[SOUL] sem jogo principal: nenhuma alma sorteada");
            sw_soul_reset(w);
            pk_interact_activate(w->it, win, w->mg ? w->mg->soul.assign : NULL, pk_maingame_key_spots(w->mg), searches,
                                 sw_paintings(w));
            sw_rabbits_draw(w, win);
        }
    }
    pk_logf("[SEARCH] fase de busca: Fam 2D visivel, BP_BT0000 escondida");
    /* BP_LPCandle.OnStartSearchMode: aparece se LPLine <= LP. Na derrota o LP ja caiu aqui, mas a vela perdida so apaga no evento
     * do LS_PukePlayer: acende com o LP de antes */
    int lp0 = w->mg ? w->mg->lp : 3;
    if (!event_scene) {
        if (!w->resumed) pk_maingame_search_start(w->mg, win);
        if (win) {
            /* StartFromWin (231): volta ao Save Spawn Transform = CollisionCylinder do BP_Player_Search no nivel GamePlay;
             * o CS_Search_StartFromWin tem um comando so, ResetDepthOfField em 0,1 s (na derrota o script dela faz o mesmo
             * em 0 s). Sem ele o desfoque da partida, focado na Fam, continuava ligado andando pelo bar */
            sw_camera_fx(w, PK_FX_DOF_RESET, "", 0.0f, 0.1f, NULL);
            static const float k_spawn[3] = { 0.0f, 0.0f, 94.00109f }, k_rot[3] = { 0.0f, -90.0f, 0.0f };
            pk_player_warp(&w->pl, w->col, k_spawn, k_rot);
        } else {
            if (w->resumed) {   /* o que o CS_Search_StartFromLose faz com SearchResumed; a tela ja esta preta */
                sw_warp(w, "Lose");
                sw_camera_fx(w, PK_FX_DOF_RESET, "", 0.0f, 0.0f, NULL);
            } else w->lose_script = 1;   /* roda quando o CS_Battle_Lose terminar (StartSearchMode e o ultimo comando dele) */
        }
    }
    pk_candles_set(&w->puke, lp0);
    /* BP_Player_Search.SetupLight. A neblina Fog_Seach_Win so entra em cena de evento (1956, 6002) e na vitoria
     * (GA_SearchMode_Player_StartFromWin 470); na derrota a da partida sai pelo script e o LS_PukePlayer roda sem neblina, ate a
     * Fog_Seach_Lose do fim do CS_Search_StartFromLose */
    w->lvl_on = (w->lvl_on & ~(unsigned)SW_L_MAIN) | SW_L_SEARCH;
    if (event_scene || win) w->lvl_on = (w->lvl_on & ~(unsigned)SW_F_MAIN) | SW_F_WIN;
    if (w->resumed && !win) w->lvl_on = (w->lvl_on & ~(unsigned)SW_F_MAIN) | SW_F_LOSE;
}

/* ResumeSearchMode (0x144e1e040), chamado pelo CS_Search_Continue */
static void sw_search_resume(SearchWorld *w)
{
    w->resumed = 1;
    pk_logf("[SEARCH] ResumeSearchMode: %s, %d busca(s), %d coelho(s)", g_save.srch_win ? "vitoria" : "derrota",
            (int)g_save.srch_left, (int)g_save.srch_nrab);
    sw_search_mode(w, g_save.srch_win != 0, 0);
    w->lose_script = 2;   /* o controle volta quando o CS_Search_Continue terminar */
}

/* BP_Event000_PassageBlock (LV_Sandbox_MainGame_Light_Event000), a armadura que tampa a passagem no prologo: BeginPlay esconde os
 * atores com a tag Event000_HideWhileEvent (a armadura do fundo e a espada dela), EndPlay mostra de novo. Blocker = BoxComponent
 * de meia-extensao (20, 80, 150), InvisibleWall, no DefaultSceneRoot (443, -158, 150) com yaw 90 */
static void sw_passage_block(SearchWorld *w, int on)
{
    static const float k_knight[3] = { 251.0f, -415.8f, 0.0f }, k_sword[3] = { 229.1f, -374.3f, 138.8f };
    static const float lo[3] = { 443.0f - 80.0f, -158.0f - 20.0f, 0.0f }, hi[3] = { 443.0f + 80.0f, -158.0f + 20.0f, 300.0f };
    if (on == w->passage) return;
    w->passage = on;
    int n = pk_world_hide_mesh_at(w->world, w->scene, "LV_Sandbox_MainGame_InteractObject", "SM_GothicKnight01", k_knight, on);
    n += pk_world_hide_mesh_at(w->world, w->scene, "LV_Sandbox_MainGame_Prop", "SM_GothicKnight_Sword01", k_sword, on);
    pk_collide_set_box(w->col, on ? lo : NULL, hi);
    pk_logf("[SEARCH] passagem %s; armadura do fundo %s (%d malhas, esperado 2)", on ? "bloqueada" : "livre", on ? "escondida" : "visivel", n);
    if (!on) pk_scenefx_wave_off(&w->sfx);
}

static void sw_sub_level(void *u, const char *level, int show)
{
    SearchWorld *w = u;
    if (!strcmp(level, "LV_Sandbox_SearchMode_Fam")) {   /* SetShouldBeVisible/Loaded (0x144d6f6b0, 0x144d6f8a0) */
        w->look_loaded = show;
        pk_logf("[SEARCH] Fam 2D %s", show ? "visivel" : "escondida");
        return;
    }
    static const struct { const char *name; unsigned bit; } k_lv[] = {
        { "LV_Sandbox_MainGame_Light_MainGame_Backup", SW_L_MAIN }, { "LV_Sandbox_MainGame_Light_Search_Backup", SW_L_SEARCH },
        { "LV_Sandbox_MainGame_Light_Event000", SW_L_EVENT }, { "LV_Sandbox_Opening_Light", SW_L_OPENING },
        { "LV_Sandbox_MainGame_Fog_MainGame", SW_F_MAIN }, { "LV_Sandbox_MainGame_Fog_Seach_Win", SW_F_WIN },
        { "LV_Sandbox_MainGame_Fog_Seach_Lose", SW_F_LOSE }, { "LV_Sandbox_MainGame_Fog_Event000", SW_F_EVENT } };
    for (size_t i = 0; i < sizeof(k_lv) / sizeof(k_lv[0]); i++)
        if (!strcmp(level, k_lv[i].name)) {
            w->lvl_on = show ? w->lvl_on | k_lv[i].bit : w->lvl_on & ~k_lv[i].bit;
            if (k_lv[i].bit == SW_L_EVENT) sw_passage_block(w, show);
            pk_logf("[LIGHT] %s %s", show ? "ShowSubLevel" : "HideSubLevel", level);
            return;
        }
    if (!show) { pk_logf("[LIGHT] HideSubLevel %s: nunca e carregado (LevelStreamingDynamic que nenhum script mostra)", level); return; }
    pk_logf("[UNIMPLEMENTED] %s %s: subnivel sem tratamento", show ? "ShowSubLevel" : "HideSubLevel", level);
}

/* Show/HideSearchFam -> SetActorHiddenInGame no BP_BT0000 (o pk_chobi ja conferiu a fase) */
static void sw_search_fam(void *u, int show)
{
    SearchWorld *w = u;
    w->fam_hidden = !show;
    pk_logf("[SEARCH] BP_BT0000 %s", show ? "visivel" : "escondida");
}

static int sw_search_active(void *u) { return ((SearchWorld *)u)->search_phase; }

/* SetActorLocation sem sweep/teleporte; rotacao na busca = yaw no ator + SetControlRotation completo */
static void sw_player_place(void *u, const float *loc, const float *rot)
{
    SearchWorld *w = u;
    if (!w->search_phase) {
        /* o pawn e o BP_PL0000 (fora da busca nenhum script do jogo usa estes comandos) */
        pk_logf("[UNIMPLEMENTED] SetPlayerLocation/Rotation fora da fase de busca");
        return;
    }
    if (loc) { memcpy(w->pl.pos, loc, sizeof(w->pl.pos)); w->pl.vz = 0.0f; }
    if (rot) { w->pl.pitch = rot[0]; w->pl.yaw = rot[1]; }
}

static void sw_input_guide(void *u, const char *text, int hide_on_move)
{
    SearchWorld *w = u;
    snprintf(w->guide, sizeof(w->guide), "%s", text ? text : "");
    w->guide_hide_on_move = hide_on_move;
    w->guide_moved = w->pl.moved;
    if (sw_interact(w)) pk_interact_guide(w->it, text);
    if (text) pk_logf("[SEARCH] ShowInputGuide %s", text);
}

static void sw_main_game(void *u, int start, int event_scene)
{
    SearchWorld *w = u;
    if (start && !event_scene) {   /* LastBattleSnapshot 0x144e08260: antes de a fase de busca terminar */
        sw_export(w);
        pk_run_battle(&g_retry, &g_save);
    }
    w->pawn = -1;
    for (int i = 0; w->scene && i < w->scene->nactors; i++)
        if (!strcmp(w->scene->actors[i].cls, "BP_Drinker_Player")) w->pawn = i;
    w->main_game = start && w->pawn >= 0;
    /* pular o prologo (CS_EVENT_000_00: WaitConfirm Sim) chega aqui sem Warp nem StartSearchMode: ficava a camera livre */
    if (w->main_game) w->active = 1;
    if (start) pk_camfx_look_restart(&w->fx);   /* GameStarted */
    sw_soul_reset(w);
    if (start && w->it) { pk_interact_set_focus(w->it, -1, 0); pk_interact_deactivate(w->it); }
    if (start) { w->nrab = w->pl_in_room = w->resumed = 0; w->rab_cur = -1; }
    if (start && w->search_phase) {
        w->search_phase = w->fam_hidden = w->look_loaded = 0;
        pk_logf("[SEARCH] fim da fase de busca: Fam 2D descarregada, BP_BT0000 visivel");
    }
    if (start)   /* BP_Drinker_Player (SetupLight) e EndSearch do BP_Player_Search */
        w->lvl_on = (w->lvl_on & ~(unsigned)(SW_L_SEARCH | SW_F_WIN | SW_F_LOSE)) | SW_L_MAIN | SW_F_MAIN;
    if (start && w->pawn < 0) pk_logf("[SEARCH] StartMainGame: BP_Drinker_Player nao esta na cena");
    if (start && !event_scene && w->pawn >= 0) {
        /* GA_MainGameState_Start: comeca quando o script que chamou StartMainGame terminar (o prologo segue com
         * ShowBoard etc.) */
        w->mg_pending = 1;
        pk_logf("[SEARCH] StartMainGame: fases do jogo depois do script atual");
    }
    if (!start) pk_logf("[SEARCH] EndMainGame: volta ao jogador da busca");
}

static void sw_camera_offset(void *u, const float *loc, const float *rot, float dur, int ease)
{
    SearchWorld *w = u;
    memcpy(w->off_from, w->off, sizeof(w->off));
    memcpy(w->off_to, w->off, sizeof(w->off));
    w->off_on[0] = loc != NULL;
    w->off_on[1] = rot != NULL;
    if (loc) memcpy(w->off_to, loc, 3 * sizeof(float));
    if (rot) memcpy(w->off_to + 3, rot, 3 * sizeof(float));
    w->off_ease = ease;
    w->off_t = 0.0f;
    w->off_dur = dur;
    if (dur <= 0.0f) memcpy(w->off, w->off_to, sizeof(w->off));
    pk_logf("[SEARCH] CameraOffset (%.0f %.0f %.0f) rot (%.0f %.0f %.0f) em %.2f s", (double)w->off_to[0], (double)w->off_to[1],
            (double)w->off_to[2], (double)w->off_to[3], (double)w->off_to[4], (double)w->off_to[5], (double)dur);
}

/* tamanho original de um MP4 do .pak (a MediaTexture tem o tamanho do video; o convertido e 960x540) pelo tkhd */
static int pak_mp4_size(const char *pak_path, const char *game_path, float *w, float *h)
{
    static PkPak s_pak;
    static int s_open = -1;
    if (s_open < 0) s_open = pk_pak_open(&s_pak, pak_path) == 0;
    if (!s_open) return -1;
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    size_t l = strlen(ip);
    if (l < 7) return -2;
    memcpy(ip + l - 7, ".mp4", 5);
    int idx = pk_pak_find(&s_pak, ip);
    if (idx < 0) return -3;
    int64_t size = s_pak.entries[idx].size, o = 0;
    while (o + 8 <= size) {
        uint8_t hd[16];
        if (pk_pak_read(&s_pak, (uint32_t)idx, (uint64_t)o, hd, 16) != 0) return -4;
        uint64_t bs = (uint64_t)hd[0] << 24 | (uint64_t)hd[1] << 16 | (uint64_t)hd[2] << 8 | hd[3];
        if (bs == 1) bs = (uint64_t)hd[8] << 56 | (uint64_t)hd[9] << 48 | (uint64_t)hd[10] << 40 | (uint64_t)hd[11] << 32 |
                          (uint64_t)hd[12] << 24 | (uint64_t)hd[13] << 16 | (uint64_t)hd[14] << 8 | hd[15];
        if (bs < 8) return -5;
        if (!memcmp(hd + 4, "moov", 4)) {
            size_t n = bs > 262144 ? 262144 : (size_t)bs;
            uint8_t *m = malloc(n);
            int rc = -6;
            if (m && pk_pak_read(&s_pak, (uint32_t)idx, (uint64_t)o, m, n) == 0) {
                for (size_t i = 4; i + 100 <= n && rc != 0; i++) {
                    if (memcmp(m + i, "tkhd", 4)) continue;
                    size_t wo = i + 4 + (m[i + 4] == 1 ? 88 : 76);   /* versao 1: tempos e duracao de 64 bits */
                    uint32_t fw = (uint32_t)m[wo] << 24 | (uint32_t)m[wo + 1] << 16 | (uint32_t)m[wo + 2] << 8 | m[wo + 3];
                    uint32_t fh = (uint32_t)m[wo + 4] << 24 | (uint32_t)m[wo + 5] << 16 | (uint32_t)m[wo + 6] << 8 | m[wo + 7];
                    if (fw && fh) { *w = (float)(fw >> 16); *h = (float)(fh >> 16); rc = 0; }
                }
            }
            free(m);
            return rc;
        }
        o += (int64_t)bs;
    }
    return -7;
}

static void sw_movie(void *u, const char *source, int loop)
{
    SearchWorld *w = u;
    if (!source || !source[0]) { w->movie[0] = 0; return; }
    if (conv_movie(w, source, w->movie, sizeof(w->movie)) != 0) { pk_logf("[SEARCH] PlayMovie: caminho inesperado %s", source); return; }
    w->movie_loop = loop;
    w->movie_pause = 0;
    float mw = 0.0f, mh = 0.0f;
    if (pak_mp4_size(PK_PAK, source, &mw, &mh) != 0) pk_logf("[SEARCH] PlayMovie: tamanho de %s nao lido (1920x1080)", source);
    if (w->chobi) {
        w->chobi->movie_w = mw > 0.0f ? mw : 1920.0f;
        w->chobi->movie_h = mh > 0.0f ? mh : 1080.0f;
    }
    pk_logf("[SEARCH] video do quadrinho %s (%.0fx%.0f)%s", w->movie, (double)mw, (double)mh, loop ? " loop" : "");
}

/* BCS_ChobiCommand_PlayFamAnim -> BCS_AsyncAction_PlayFamAnimation: MediaSource do DA no MediaPlayer da Fam.
 * Loop: MediaPlayerOptions 1 = sim; 0 (padrao do MP_MainGame_Fam, que nao liga Loop) e 2 = nao. Sem loop a
 * MediaTexture fica no ultimo quadro. */
static void sw_fam_anim(void *u, const char *source, int loop)
{
    SearchWorld *w = u;
    char path[sizeof(w->fam)];
    if (conv_movie(w, source, path, sizeof(path)) != 0) { pk_logf("[SEARCH] PlayFamAnim: caminho inesperado %s", source ? source : "(nulo)"); return; }
    w->fam_fb_on = 0;
    memcpy(w->fam, path, sizeof(path));
    w->fam_loop = loop == 1;
    w->fam_hold = w->fam_hold_req;
    w->fam_hold_req = 0.0f;
    w->fam_gen++;
    w->fam_done = 0;
    if (w->movie[0]) {
        /* um AvPlayer so: com o quadrinho em video na tela a Fam nao toca (no original sao 2 MediaPlayers) */
        pk_logf("[SEARCH] PlayFamAnim com quadrinho em video: fica para depois");
        w->fam_done = 1;
    }
}

/* Os quadros da Fam em 1080p sao 13 de 2 MB na vitoria: de uma vez so eram 2,4 s de tela parada no Vita real. O 1o de cada lado sobe na
 * hora; os outros sao lidos por outra thread, na ordem do Flipbook, e sobem um por quadro. Se um atrasar, o desenho espera por ele. */
static void sw_fam_queue(SearchWorld *w)
{
    w->fam_nq = w->fam_iq = 0;
    if (!w->world) return;
    int nf = w->fam_fb[0].nframes > w->fam_fb[1].nframes ? w->fam_fb[0].nframes : w->fam_fb[1].nframes;
    for (int f = 0; f < nf; f++)
        for (int k = 0; k < 2; k++) {
            const PkFlipbook *fb = &w->fam_fb[k];
            int si = fb->frame && fb->spr && f < fb->nframes ? fb->frame[f] : -1, dup = 0;
            if (si < 0 || si >= fb->nspr || !fb->spr[si].tex[0]) continue;
            for (int i = 0; i < w->fam_nq && !dup; i++) dup = !strcmp(w->fam_q[i], fb->spr[si].tex);
            if (dup || w->fam_nq >= 64) continue;
            w->fam_q[w->fam_nq++] = fb->spr[si].tex;
        }
    for (int i = 0; i < w->fam_nq && i < 4; i++) pk_world_feed(w->world, w->fam_q[i], 0);
}

static void sw_fam_feed(SearchWorld *w)
{
    int up = 0;
    for (int i = w->fam_iq; i < w->fam_nq && i < w->fam_iq + 4; i++) {
        int r = pk_world_feed(w->world, w->fam_q[i], !up);
        up |= r == 1;
        if (r && i == w->fam_iq) w->fam_iq++;
    }
}

/* BCS_FamAnimationData_Flipbook (BP_BT0000): PaperFlipbook_Back [0] / PaperFlipbook_Front [1] */
static void sw_fam_flipbook(void *u, const char *front, const char *back, int loop)
{
    SearchWorld *w = u;
    if (!w->schema || !w->ios) return;
    w->fam_nq = w->fam_iq = 0;   /* os nomes sao dos sprites que vao ser soltos */
    pk_flipbook_free(&w->fam_fb[0]);
    pk_flipbook_free(&w->fam_fb[1]);
    if (back && back[0]) pk_flipbook_load(w->schema, w->ios, back, &w->fam_fb[0]);
    if (front && front[0]) pk_flipbook_load(w->schema, w->ios, front, &w->fam_fb[1]);
    sw_fam_queue(w);
    w->fam_fb_on = (w->fam_fb[0].nframes > 0 || w->fam_fb[1].nframes > 0);
    w->fam_fb_loop = loop == 1;
    w->fam_fb_t = 0.0f;
    w->fam_done = w->fam_fb_on ? 0 : 1;
    pk_logf("[SEARCH] PlayFamAnim Flipbook: back=%d front=%d loop=%d",
            w->fam_fb[0].nframes, w->fam_fb[1].nframes, w->fam_fb_loop);
}

static int sw_fam_done(void *u) { return ((SearchWorld *)u)->fam_done; }

/* contexto da ChooserTable da Fam. Jogo principal (alcool da Fam, nivel, rodada) ainda nao portado: valores do inicio */
static int sw_ctx_get(void *u, int ctx, const char *prop, double *out)
{
    SearchWorld *w = u;
    int memo = w->rab_cur >= 0 ? w->rab[w->rab_cur].memo : -1;
    int got = memo >= 0 && w->mg && (w->mg->tips_mask >> memo & 1u);
    if (!strcmp(prop, "RabbitMemo")) { *out = memo; return 0; }
    if (!strcmp(prop, "SelectedDrinkID") && w->glass && w->glass->picked >= 0 && w->glass->picked < w->glass->n) {
        *out = w->glass->g[w->glass->picked].drink_id;
        return 0;
    }
    if (!strcmp(prop, "RabbitHasMemo")) { *out = memo >= 0 && !got; return 0; }   /* 0x144d92640 */
    if (!strcmp(prop, "RabbitMemoAcquired")) { *out = got; return 0; }
    if (!strcmp(prop, "CanResumeSearch")) { *out = g_save.srch_on != 0; return 0; }   /* 0x144e181a0 */
    if (!strcmp(prop, "SearchResumed")) { *out = w->resumed; return 0; }   /* 0x144d92880 */
    if (!strcmp(prop, "LoseSearch")) { *out = !w->event_scene && !w->won; return 0; }
    if (w->mg && w->mg->ok && pk_maingame_ctx_get(w->mg, ctx, prop, out) == 0) return 0;
    if (!strcmp(prop, "SeenFirstPlayHelp")) *out = (g_save.reserved[PKR_FLAGS] & PKR_F_FIRST_HELP) != 0;   /* prologo: sem jogo principal ainda */
    else if (!strcmp(prop, "AlcoholCurrent")) *out = 0.0;
    else if (!strcmp(prop, "CurrentGameLevel")) *out = 1.0;
    else if (!strcmp(prop, "bIsMultipleOfTenRound")) *out = 0.0;
    else return -1;
    return 0;
}

static void sw_ctx_set(void *u, int ctx, const char *prop, double v)
{
    SearchWorld *w = u;
    if (ctx == 3 && !strcmp(prop, "CurrentPhase")) w->phase = v;
    if (ctx == 3 && !strcmp(prop, "HoldFirstFrame")) { w->fam_hold_req = (float)v; return; }
    if (ctx == 3 && !strcmp(prop, "BoardPreviewEnd")) w->frag_hidden = 0;   /* 0x144e189a0 */
    if (!strcmp(prop, "ResumeSearchMode")) { sw_search_resume(w); return; }
    if (!strncmp(prop, "RetryFrom", 9)) {   /* 0x144d73880, 0x144d73790, 0x144d736a0 */
        sw_export(w);
        if (prop[9] == 'S') pk_run_retry_search(&g_retry, &g_save);
        else if (prop[9] == 'L') pk_run_retry_battle(&g_retry);
        else pk_run_retry_previous(&g_retry, &g_save);
        pk_logf("[SAVE] %s: modo %d (snapshots: partida %d, busca %d)", prop, g_retry.mode, g_retry.has_battle, g_retry.has_search);
        return;
    }
    if (!strcmp(prop, "PlayerInFamRoom")) { w->pl_in_room = v != 0.0; return; }
    if (!strcmp(prop, "UseBarDrink") && (!w->search_phase || w->event_scene)) {   /* 0x144d74ce0 */
        pk_logf("[SEARCH] UseBarDrink fora da busca: sem efeito");
        return;
    }
    if (w->mg && w->mg->ok) pk_maingame_ctx_set(w->mg, ctx, prop, v);
}

/* ---- copos (pk_glass.c): AddGlass / WaitSelectGlass / RemoveAllGlasses ---- */
static void se_play(const char *game_path)
{
    char ip[256];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    pk_audio_play(ip, 1.0f, 0);
}

/* Copos e jogo principal em partes (no Vita real, de uma vez so, eram 2 s de tela parada antes de a Fam chamar no prologo).
 * sw_prep_step faz uma parte (1 = ainda falta); enquanto nao termina, tudo fica em pre_* e o resto do jogo nao ve nada.
 * Quem precisar antes (sw_glass_ready, sw_mg_ready) faz na hora o que faltar. */
enum { PREP_GLASS = 0, PREP_SPRITES, PREP_NUMBERS, PREP_BOARD, PREP_ICONS, PREP_GLASS_OK, PREP_MG = PREP_GLASS_OK, PREP_MG_LOAD, PREP_MG_OK };

static void sw_prep_fail(SearchWorld *w, const char *why)
{
    pk_logf("[GLASS] %s", why);
    if (w->pre_glass) pk_glass_free(w->pre_glass);
    free(w->pre_glass);
    w->pre_glass = NULL;
    w->glass_failed = 1;
}

static void sw_prep_glass(SearchWorld *w)
{
    PkGlassSys *gs = w->pre_glass;
    switch (w->prep) {
    case PREP_GLASS: {
        if (gs) {
            int rc = pk_glass_init_step(gs);
            if (rc < 0) sw_prep_fail(w, "copos nao carregaram");
            else if (!rc) w->prep = PREP_SPRITES, w->prep_i = 0;
            return;
        }
        int h = pk_scene_find_class(w->scene, "BP_GrassPlacementHandler");
        if (!w->gq) w->gq = (PkGlassQuad *)calloc(PK_SW_QUADS, sizeof(PkGlassQuad));
        if (!w->wq) w->wq = (PkWorldQuad *)calloc(PK_SW_QUADS, sizeof(PkWorldQuad));
        gs = w->pre_glass = (PkGlassSys *)calloc(1, sizeof(PkGlassSys));
        if (!w->gq || !w->wq || !gs) { sw_prep_fail(w, "sem memoria"); return; }
        if (h < 0) { sw_prep_fail(w, "sem BP_GrassPlacementHandler na cena"); return; }
        const PkSceneActor *a = &w->scene->actors[h];
        float hp[3] = { a->m[12], a->m[13], a->m[14] };
        w->prep_nt = 0;
        if (pk_glass_init_begin(gs, w->ios, w->schema, hp, a->vec) < 0) sw_prep_fail(w, "BP_Glass nao carregou");
        return;
    }
    case PREP_SPRITES: {
        int i = w->prep_i++;
        for (int k = 0; k < PKG_FB_COUNT; k++) {
            if (i < gs->fb[k].nspr) { w->prep_nt += pk_world_preload(w->world, gs->fb[k].spr[i].tex) == 0; return; }
            i -= gs->fb[k].nspr;
        }
        w->prep = PREP_NUMBERS;
        return;
    }
    case PREP_NUMBERS: {
        char ip[256];
        pk_game_path_to_ios(PK_GLASS_NUMBER_ARRAY, ip, sizeof(ip));
        int n = pk_texture_load_array(w->ios, ip, 256, w->num, 24);
        w->nnum = n > 0 ? n : 0;
        pk_game_path_to_ios(PK_GLASS_RING_TEX, ip, sizeof(ip));   /* 128: aparece com ~100 pixels de largura */
        if (n == PK_GLASS_RING_SLICE && pk_texture_load_ex(w->ios, ip, 128, 0, &w->num[n]) == 0) w->nnum++;
        w->prep = PREP_BOARD;
        return;
    }
    case PREP_BOARD:
        w->drink_board = pk_scene_find_class(w->scene, "BP_DrinkBoard");
        w->prep_i = 0;
        w->prep = PREP_GLASS_OK;
        if (w->drink_board >= 0) {
            const PkSceneActor *b = &w->scene->actors[w->drink_board];
            float bp[3] = { b->m[12], b->m[13], b->m[14] };
            if (pk_glass_board_init(gs, bp) == 0) w->prep = PREP_ICONS;
        }
        return;
    case PREP_ICONS: {
        int i = w->prep_i++;
        if (i >= gs->ndrinks) {   /* aura das bebidas especiais */
            w->prep_nt += pk_world_preload(w->world, PK_BOTTLE_AURA_TEX) == 0;
            w->prep = PREP_GLASS_OK;
            return;
        }
        w->prep_nt += gs->drinks[i].icon[0] && pk_world_preload(w->world, gs->drinks[i].icon) == 0;
        return;
    }
    }
}

static int sw_glass_ready(SearchWorld *w)
{
    if (w->glass) return 1;
    if (w->glass_failed || !w->scene || !w->ios) return 0;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    while (!w->glass_failed && w->prep < PREP_GLASS_OK) sw_prep_glass(w);
    if (w->glass_failed) return 0;
    w->glass = w->pre_glass;
    w->pre_glass = NULL;
    pk_logf("[GLASS] pronto em %u ms: %d texturas de sprite, %d numeros",
            (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000), w->prep_nt, w->nnum);
    return 1;
}

static void sw_glass_add(void *u, int drink_id, int placed_by)
{
    SearchWorld *w = u;
    if (sw_glass_ready(w)) pk_glass_add(w->glass, drink_id, placed_by);
}

static void sw_glass_label(void *u, int drink_id, const char *text)
{
    SearchWorld *w = u;
    if (w->glass) pk_glass_label(w->glass, drink_id, text);
}

static void sw_glass_select_begin(void *u)
{
    SearchWorld *w = u;
    if (w->glass) pk_glass_wait_script(w->glass, w->mg && (w->mg->state == PKM_SELECT_GLASS_PLAYER || w->mg->state == PKM_SELECT_GLASS_BARTENDER));
}

static int sw_glass_selected(void *u)
{
    SearchWorld *w = u;
    return !w->glass || (!w->glass->waiting && w->glass->picked >= 0) || w->glass->n == 0;
}

static void sw_glass_remove_all(void *u)
{
    SearchWorld *w = u;
    if (w->glass) pk_glass_remove_all(w->glass);
}

/* BP_LookPlayerCamera (kismet): escala = tamanho da textura / 1000 (711), centro em z = altura/1000 * 50 (998), dentro do
 * root (escala 0,5); Tick: yaw = FindLookAt(camera -> ator, no plano xy) + 90. Material unlit masked. */
static int sw_look_fam_quad(SearchWorld *w, PkWorldQuad *o)
{
    const char *tex = w->mg && w->mg->search_fam_tex[0] ? w->mg->search_fam_tex : PK_SEARCH_FAM_TEX;
    if (!w->look_loaded || w->look_fam < 0) return 0;
    if (strcmp(tex, w->look_tex)) {
        snprintf(w->look_tex, sizeof(w->look_tex), "%s", tex);
        w->look_w = w->look_h = 0.0f;
        if (pk_chobi_tex_size(w->ios, tex, &w->look_w, &w->look_h) != 0) pk_logf("[SEARCH] Fam 2D: textura %s nao encontrada", tex);
        else pk_logf("[SEARCH] Fam 2D: %s %.0fx%.0f", tex, (double)w->look_w, (double)w->look_h);
    }
    if (w->look_w <= 0.0f || pk_world_preload(w->world, w->look_tex) != 0) return 0;
    const PkSceneActor *a = &w->scene->actors[w->look_fam];
    float s = sqrtf(a->m[0] * a->m[0] + a->m[1] * a->m[1] + a->m[2] * a->m[2]);
    float dx = a->m[12] - w->pl.pos[0], dy = a->m[13] - w->pl.pos[1], d = sqrtf(dx * dx + dy * dy);
    if (d < 1e-3f) { dx = 0.0f; dy = -1.0f; d = 1.0f; }
    /* eixo X do plano = direcao girada de +90 em yaw; meia largura = 50 cm (Plane) * escala */
    float hw = w->look_w / 1000.0f * 50.0f * s, hh = w->look_h / 1000.0f * 50.0f * s;
    float ax = -dy / d * hw, ay = dx / d * hw, zc = a->m[14] + hh;
    static const float k[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
    memset(o, 0, sizeof(*o));
    o->tex = w->look_tex;
    for (int v = 0; v < 6; v++) {
        float sx = k[v][0] * 2.0f - 1.0f;
        o->xyz[v][0] = a->m[12] + ax * sx;
        o->xyz[v][1] = a->m[13] + ay * sx;
        o->xyz[v][2] = zc + hh * (1.0f - 2.0f * k[v][1]);
        o->uv[v][0] = k[v][0];
        o->uv[v][1] = k[v][1];
    }
    o->color[0] = o->color[1] = o->color[2] = o->color[3] = 1.0f;
    return 1;
}

/* atualiza, toca os SEs do BP_Glass e monta os quads do mundo */
static void sw_glass_tick(SearchWorld *w, float dt, const float *cam)
{
    if (!w->world) return;
    int m = 0;
    if (w->glass) {
        PkGlassSys *gs = w->glass;
        pk_glass_update(gs, dt);
        if (gs->events & PKG_EV_PUT) se_play("/Game/Bacchus/Audio/SE/PutGlass");
        if (gs->events & PKG_EV_FOCUS) se_play("/Game/Bacchus/Audio/SE/FocusGlass");
        if (gs->events & PKG_EV_SELECT) se_play("/Game/Bacchus/Audio/SE/SelectGlass");
        if (gs->events & PKG_EV_RACK_DOWN) se_play("/Game/Bacchus/Audio/SE/RackDown");
        gs->events = 0;
        if (gs->board_ok && w->drink_board >= 0) {
            /* BP_DrinkBoard: prateleira (Board, +150 no BP) desce; SM_GodRays so aparecem com a prateleira embaixo */
            int id = w->scene->actors[w->drink_board].id;
            float off[3] = { 0.0f, 0.0f, pk_glass_board_offset(gs) }, z0[3] = { 0.0f, 0.0f, 0.0f };
            pk_world_set_actor_mesh(w->world, id, "SM_ChainShelf01", off, 0);
            pk_world_set_actor_mesh(w->world, id, "SM_GodRays", z0, !gs->board_rays);
        }
        int n = pk_glass_draw_list(gs, w->gq, PK_SW_QUADS);
        for (int i = 0; i < n; i++) {
            const PkGlassQuad *q = &w->gq[i];
            PkWorldQuad *o = &w->wq[m];
            o->tex = q->tex;
            o->gl_tex = 0;
            if (!q->tex) {
                if (q->slice < 0 || q->slice >= w->nnum) continue;
                o->gl_tex = w->num[q->slice].gl_id;
            }
            memcpy(o->xyz, q->xyz, sizeof(o->xyz));
            memcpy(o->uv, q->uv, sizeof(o->uv));
            memcpy(o->color, q->color, sizeof(o->color));
            o->translucent = q->translucent;
            o->nodepth = 0;
            o->stencil = q->tex && !q->translucent ? 2 : 0;
            m++;
            /* foco = cor x 2 (pk_glass.c); FocusGlow do DA_LevelLook_L3 */
            if (o->stencil && w->fx.look == 3 && w->fx.look_mode == 1 && q->color[0] > 1.05f && m + 8 < PK_SW_QUADS - (n - i))
                m += pk_look_focus_glow(o, &w->wq[m], w->fx.look_a);
        }
    }
    if (w->fam_fb_on) {
        if (!w->wq) w->wq = (PkWorldQuad *)calloc(PK_SW_QUADS, sizeof(PkWorldQuad));
        w->fam_fb_t += dt;
        sw_fam_feed(w);
        float max_dur = 0.0f;
        for (int k = 0; k < 2 && w->wq && m < PK_SW_QUADS; k++) {
            const PkFlipbook *fb = &w->fam_fb[k];
            if (fb->nframes <= 0 || !fb->frame || !fb->spr) continue;
            float fps = fb->fps > 0.0f ? fb->fps : 24.0f;
            float dur = (float)fb->nframes / fps;
            if (dur > max_dur) max_dur = dur;
            int fi = (int)(w->fam_fb_t * fps);
            if (w->fam_fb_loop) fi %= fb->nframes;
            else if (fi >= fb->nframes) fi = fb->nframes - 1;
            int si = fb->frame[fi];
            if (si < 0 || si >= fb->nspr || !fb->spr[si].tex[0]) continue;
            /* BP_BT0000: DefaultSceneRoot=(0,-200,0.1) Yaw=90, PaperFlipbook_Root=(0,0,170) Scale=0.075,
             * PaperFlipbook_Back/Front RelRot=(0,-90,0) -> Yaw total=0, X=sprite.x, Z=sprite.y */
            const PkSprite *sp = &fb->spr[si];
            if (w->fam_hidden) continue;
            PkWorldQuad *o = &w->wq[m++];
            o->tex = sp->tex;
            o->gl_tex = 0;
            float wy = k == 0 ? -200.0f : -199.0f;
            for (int v = 0; v < 6; v++) {
                o->xyz[v][0] = sp->v[v][0] * 0.075f;
                o->xyz[v][1] = wy;
                o->xyz[v][2] = 170.1f + sp->v[v][1] * 0.075f;
                o->uv[v][0] = sp->v[v][2];
                o->uv[v][1] = sp->v[v][3];
            }
            o->color[0] = o->color[1] = o->color[2] = o->color[3] = 1.0f;
            /* frente: BaseM_SpriteMaterial_DisableDepthTest_CustomDepth (translucido, sem teste de profundidade: as maos ficam
             * por cima do balcao); costas: MI_SpriteMaterialMask (recorte em 0,333) */
            o->translucent = o->nodepth = k;
            o->stencil = !k;
        }
        if (!w->fam_fb_loop && max_dur > 0.0f && w->fam_fb_t >= max_dur) w->fam_done = 1;
    }
    if ((w->look_loaded || w->soul_a > 0.0f || w->nrab) && !w->wq) w->wq = (PkWorldQuad *)calloc(PK_SW_QUADS, sizeof(PkWorldQuad));
    if (w->wq && m < PK_SW_QUADS) m += sw_look_fam_quad(w, &w->wq[m]);
    if (w->wq && cam && w->nrab) m += sw_rabbit_quads(w, cam, &w->wq[m], PK_SW_QUADS - m);
    if (w->wq && cam && m < PK_SW_QUADS) m += sw_soul_quad(w, cam, &w->wq[m]);
    if (!w->gq && (w->sfx.a[0].on || w->sfx.brk_n || w->sfx.wave_on)) w->gq = (PkGlassQuad *)calloc(PK_SW_QUADS, sizeof(PkGlassQuad));
    if (!w->wq && w->gq) w->wq = (PkWorldQuad *)calloc(PK_SW_QUADS, sizeof(PkWorldQuad));
    if (w->gq && w->wq && cam) {
        int n = pk_scenefx_quads(&w->sfx, cam, w->gq, PK_SW_QUADS - m);
        for (int i = 0; i < n; i++) {
            PkWorldQuad *o = &w->wq[m++];
            memset(o, 0, sizeof(*o));
            o->tex = w->gq[i].tex;
            memcpy(o->xyz, w->gq[i].xyz, sizeof(o->xyz));
            memcpy(o->uv, w->gq[i].uv, sizeof(o->uv));
            memcpy(o->color, w->gq[i].color, sizeof(o->color));
            o->translucent = w->gq[i].translucent;
        }
    }
    if (w->wq && cam && m + PK_CANDLES <= PK_SW_QUADS) {
        PkGlassQuad g[PK_CANDLES];
        int n = pk_candles_quads(&w->puke, w->schema, w->ios, cam, g, PK_CANDLES);
        for (int i = 0; i < n; i++) {
            PkWorldQuad *o = &w->wq[m++];
            memset(o, 0, sizeof(*o));
            o->tex = g[i].tex;
            memcpy(o->xyz, g[i].xyz, sizeof(o->xyz));
            memcpy(o->uv, g[i].uv, sizeof(o->uv));
            memcpy(o->color, g[i].color, sizeof(o->color));
        }
    }
    w->wn = m;
    if (w->wq) pk_world_set_quads(w->world, w->wq, m);
}

/* Boca da Fam por cima do video dela, na fala do dialogo (BCS_FamLipSyncComponent, regras no pk_fammouth.h). Depois do
 * pk_video_update: usa o numero do quadro que vai para a tela. */
static void sw_mouth_tick(SearchWorld *w, const PkVideoFrame *vf, const char *movie, int shown, float dt)
{
    if (!w->world || !w->schema) return;
    PkMouth *mo = &w->mouth;
    if (!w->mouth_ok) {
        int n = pk_mouth_init(mo, w->schema, w->ios);
        w->mouth_ok = n > 0 ? 1 : -1;
        w->mouth_voice = -1;
        pk_logf(n > 0 ? "[BOCA] %d clipes da Fam com boca" : "[BOCA] DA_FamMouthTable ilegivel (%d): a boca nao acompanha a voz", n);
    }
    if (w->mouth_ok < 0) return;
    int v = w->chobi && w->chobi->voice == g_voice_id ? g_voice_id : -1;
    float t = v >= 0 ? pk_audio_time(v) : -1.0f;
    if (v >= 0 && t >= 0.0f && v != w->mouth_voice) {   /* ja abriu: o .uasset esta na memoria (pk_prefetch.h) */
        int n = pk_mouth_voice(mo, w->schema, w->ios, g_voice_path);
        w->mouth_voice = v;
        if (n <= 0) pk_logf(strstr(g_voice_path, "/Voice/") ? "[BOCA] %s sem envelope (%d)" : "[BOCA] %s nao e fala gravada: sem boca (%d)", g_voice_path, n);
    }
    int st = pk_mouth_tick(mo, dt, v == w->mouth_voice ? t : -1.0f);
    if (g_debug_mouth) st = 1 + (int)(sceKernelGetProcessTimeWide() / 1000000 & 1);
    const PkMouthClip *c = shown && vf->tex && !vf->stale && vf->frame >= 0 ? pk_mouth_clip(mo, movie) : NULL;
    const char *tex;
    float uv[4], p[4][3];
    if (!c) return;
    int wait = 0;   /* as texturas do clipe sobem antes da 1a fala, uma por quadro */
    for (int k = 0; k < 2 && !wait; k++)
        for (int i = 0; i < c->s[k].ntex && !wait; i++) wait = pk_world_feed(w->world, c->s[k].tex[i], 1) != 2;
    if (!pk_mouth_rect(c, st, vf->frame, &tex, uv)) return;
    if (!w->wq) w->wq = (PkWorldQuad *)calloc(PK_SW_QUADS, sizeof(PkWorldQuad));
    if (!w->wq || w->wn >= PK_SW_QUADS || !pk_world_video_quad(w->world, uv, p)) return;
    PkWorldQuad *o = &w->wq[w->wn];
    static const int k_c[6] = { 0, 1, 3, 0, 3, 2 };
    memset(o, 0, sizeof(*o));
    o->tex = tex;
    for (int i = 0; i < 6; i++) {
        memcpy(o->xyz[i], p[k_c[i]], sizeof(o->xyz[i]));
        o->xyz[i][1] += 0.3f;   /* a frente do PlaneMovie, virado para +Y */
        o->uv[i][0] = (float)(k_c[i] & 1);
        o->uv[i][1] = (float)(k_c[i] >> 1);
    }
    /* Brightness 0,95 e Saturation -0,05 do MI_Fam_Movie sobre o tom medio da boca */
    o->color[0] = 0.940f; o->color[1] = 0.957f; o->color[2] = 0.956f; o->color[3] = 1.0f;
    o->stencil = 1;
    pk_world_set_quads(w->world, w->wq, w->wn + 1);
    if (w->mouth_seen != v) {
        w->mouth_seen = v;
        pk_logf("[BOCA] %s quadro %d estado %d em %.2f s de %s", c->movie, vf->frame, st, (double)t, strrchr(g_voice_path, '/') ? strrchr(g_voice_path, '/') + 1 : g_voice_path);
    }
}

/* mensagens das portas; shared = WB_SharedDialogue (NULL = sem tela) */
static void sw_approach_tick(SearchWorld *w, PkChobi *c, PkWidgetSys *shared, float dt)
{
    const char *key = NULL;
    int speech = 0;
    if (w->search_phase && w->active && w->scene) {
        PkApproachIn in = { { w->pl.pos[0], w->pl.pos[1], w->pl.pos[2] }, { w->cam_m[12], w->cam_m[13] }, { w->cam_m[0], w->cam_m[1] },
                            g_challenge || (w->mg && w->mg->fam_in_room), w->mg ? w->mg->game_level : 1, w->mg ? (unsigned)pk_maingame_key_spots(w->mg) : 0u };
        pk_approach_pick(w->scene, &in, &key, &speech);
    }
    const char *say = speech ? key : NULL;
    if (w->appr_said && w->appr_said != say) { pk_chobi_say_end(c); w->appr_said = NULL; }
    if (say && !c->said && pk_chobi_say(c, say)) w->appr_said = say;
    if (shared && pk_approach_text(&w->appr, shared, c->text, speech ? NULL : key, dt)) pk_widget_layout(shared, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* ---- jogo principal (pk_maingame.c) ---- */
static void mg_cam_fade(void *u, float from, float to, float dur)
{
    /* StartCameraFade: aqui o mesmo preto do FadeIn/FadeOut do ChobiScript (abaixo da UI) */
    PkChobi *c = ((SearchWorld *)u)->chobi;
    c->fade = c->fade_from = from;
    c->fade_to = to;
    c->fade_t = 0.0f;
    c->fade_dur = dur;
    if (dur <= 0.0f) c->fade = to;
}

static void mg_se(void *u, const char *name)
{
    (void)u;
    char p[160];
    snprintf(p, sizeof(p), "/Game/Bacchus/Audio/SE/%s", name);
    se_play(p);
}

static int mg_nega(void *u, float scale, float volume)
{
    SearchWorld *w = u;
    if (!g_user.v[PK_SET_SPECIAL_FX]) return 0;
    pk_camfx_nega(&w->fx, scale);
    char ip[256];
    pk_game_path_to_ios("/Game/Bacchus/Audio/SE/DrinkingReaction", ip, sizeof(ip));
    pk_audio_play(ip, volume, 0);
    pk_logf("[POST] NegaPulse: escala %.1f", (double)scale);
    return 1;
}

static void mg_skill_video(void *u, const char *source)
{
    SearchWorld *w = u;
    if (!source || !source[0]) { w->skill_movie[0] = 0; w->skill_done = 1; return; }
    if (conv_movie(w, source, w->skill_movie, sizeof(w->skill_movie)) != 0) { pk_logf("[MAIN] SkillVideo inesperado: %s", source); w->skill_done = 1; return; }
    w->skill_gen++;
    w->skill_done = 0;
}

static int mg_skill_video_done(void *u) { return ((SearchWorld *)u)->skill_done; }

#define PILOT_HOLD (g_tour.on ? 180 : 8 * 60)   /* quadros que o piloto segura a escolha das garrafas */

/* estado atual -> g_save (sem gravar) */
static void sw_export(void *u)
{
    SearchWorld *w = u;
    if (!w || !w->mg) return;
    pk_maingame_export_save(w->mg, &g_save);
    if (w->search_phase && !w->event_scene && w->it) {
        PkResume rs = { w->won, w->it->searches, w->mg->fam_alcohol_carry, w->nrab, { { 0, 0 } }, { 0 } };
        for (int i = 0; i < w->nrab; i++) {
            rs.rab[i].spot = w->rab[i].spot;
            rs.rab[i].memo = w->rab[i].memo;
            rs.found[i] = (uint8_t)w->rab[i].found;
        }
        pk_resume_export(&g_save, &w->mg->soul, &rs);
    }
}

static PkToast g_toast;          /* WB_AutoSaveToast (pk_notice.h) */
static int     g_toast_req, g_toast_base;
static void mg_on_save(void *u)
{
    SearchWorld *w = u;
    if (!w || !w->mg || g_debug_bench || g_tour.on) return;   /* a medicao nao mexe no save */
    sw_export(w);
    if (save_write(&g_save, save_path()) == 0) {
        if (!g_challenge) g_has_save = 1;
        if (g_prog_ptr) g_prog_ptr->total_xp = g_save.total_xp;
        if (!g_toast_req) { g_toast_req = 1; g_toast_base = pk_saver_done(); }   /* o aviso sai quando a gravacao terminar bem */
        pk_logf("[SAVE] gravando em %s (lv=%d rodada=%d xp=%d moedas=%d)", save_path(),
                g_save.game_level, g_save.cleared_round + 1, g_save.total_xp, g_save.coins);
    } else {
        pk_logf("[SAVE] erro ao gravar %s", save_path());
    }
}

/* cria o jogo principal na 1a vez (StartMainGame ou busca depois do Continuar) */
/* telas e texturas grandes da partida, adiantadas na entrada (tela preta) para nao travar no meio do turno */
/* leitura adiantada (pk_prefetch.h) das texturas que a partida usa logo: quem carrega e sobe continua sendo o codigo de sempre */
static void pf_texture(const char *game_path)
{
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    pk_texture_prefetch(g_sw.ios, ip, PK_TEXSMALL_UI);
}

static void pf_array(const char *game_path, int max_dim)
{
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    pk_texture_prefetch_array(g_sw.ios, ip, max_dim, 32);
}

#define PF_DIA "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_"
#define PF_HAND "/Game/Bacchus/Art/Character/Player/Media/T2DArray_"
static void sw_prefetch(int part)   /* 0 depois da carga do mundo (criacao da partida, 1a escolha), 1 partida criada (maos do turno) */
{
    static int s_done;
    if (s_done & 1 << part) return;
    s_done |= 1 << part;
    if (part == 0) {
        static const char *const k[] = {
            "/Game/Bacchus/Art/UI/Common/Texture/FRAME_HEADING_NORMAL", PF_DIA "01_DaialogueBASE-01_psd/Bacchus_GUI_01_DaialogueBASE-01_DialogueBox",
            "/Game/Bacchus/Art/UI/GameOver/daialgue_0316", "/Game/Bacchus/Art/UI/MainGame/RunSkill/T_MainGame_RunSkillFrame",
            PF_DIA "10_CoinFlip_psd/Bacchus_GUI_10_CoinFlip_coin_back", PF_DIA "08_Money_psd/Bacchus_GUI_08_Money_Money_obi",
            PF_DIA "06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_money_coin",
        };
        char p[256];
        pf_array("/Game/Bacchus/Art/UI/Common/Number/T2DA_Number", PK_TEXSMALL_NUM);
        for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) pf_texture(k[i]);
        for (int i = 0; i < 6; i++) {
            snprintf(p, sizeof(p), PF_DIA "06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_%dW_Dup_%d", i / 2 + 1, i & 1);
            pf_texture(p);
        }
        pf_array(PF_HAND "Choise_Wait", PK_TEXSMALL_ARR);
        pf_texture(PK_SFX_WAVE_TEX);
    } else {
        pf_array(PF_HAND "Choise_Yes", PK_TEXSMALL_ARR);
        pf_array(PF_HAND "Choise_No", PK_TEXSMALL_ARR);
        pf_array(PF_HAND "Player_WaitCheer", PK_TEXSMALL_ARR);
        pf_array(PF_HAND "Player_Cheer", PK_TEXSMALL_ARR);
        pf_array(PF_HAND "Player_Drink", PK_TEXSMALL_ARR);
    }
}

/* uma tela ou textura por chamada; 1 = ainda falta. So na 1a vez */
static int sw_warm_ui(SearchWorld *w)
{
    static const char *const k_ui[] = {
        "/Game/Bacchus/Art/UI/MainGame/WB_MainGame",
        "/Game/Bacchus/Art/UI/Choice/WB_Choise",
        "/Game/Bacchus/Art/UI/PlayerAnimation/WB_PlayerAnimation",
        "/Game/Bacchus/Art/UI/MainGame/WB_MainGame_DrinkDeckBonus",
        "/Game/Bacchus/Art/UI/MainGame/BeforeStart/WB_MainGame_BeforeStart_V2",
        "/Game/Bacchus/Art/UI/MainGame/DrawCard/WB_MainGame_DrawCard",
        "/Game/Bacchus/Art/UI/MainGame/DrinkResult/WB_MainGame_DrinkResult",
        "/Game/Bacchus/Art/UI/MainGame/DrawCard/WB_MainGame_SkillCard_Draw",
        "/Game/Bacchus/Art/UI/MainGame/DrinkResult/WB_MainGame_DrinkResult_Number",
        "/Game/Bacchus/Art/UI/MainGame/FamRule/WB_MainGame_SuggestFamRule",
        "/Game/Bacchus/Art/UI/MainGame/RunSkill/WB_MainGame_RunSkill",
        "/Game/Bacchus/Art/UI/GameMenu/WB_GameMenu",
    };
    static const char *const k_tex[] = {
        "/Game/Bacchus/Art/UI/MainGame/RunSkill/T_MainGame_RunSkillFrame",
        "/Game/Bacchus/Art/UI/Common/Texture/FRAME_HEADING_NORMAL",
        "/Game/Bacchus/Art/UI/GameOver/daialgue_0316",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_01_DaialogueBASE-01_psd/Bacchus_GUI_01_DaialogueBASE-01_DialogueBox",
        /* as que no Vita real travavam a 1a escolha (475 ms), o foco (50 a 60), o placar (62) e as maos (100 a 150 cada) */
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_2W_Dup_0",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_1W_Dup_0",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_money_coin",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_psd/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_2W_Dup_0",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_psd/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_1W_Dup_0",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_10_CoinFlip_psd/Bacchus_GUI_10_CoinFlip_coin_back",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_08_Money_psd/Bacchus_GUI_08_Money_Money_obi",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_01_DaialogueBASE-02_psd/Bacchus_GUI_01_DaialogueBASE-02_Fam_Obi",
        "/Game/Bacchus/Art/UI/MainGame/BeforeStart/daialgue_0316",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_09_BOARDlayout_02_psd/Bacchus_GUI_09_BOARDlayout_02_shikiri",
        "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_09_BOARDlayout_02_psd/Bacchus_GUI_09_BOARDlayout_02_line_Dup_0",
        "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Choise_Wait",
        "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Choise_No",
        "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Choise_Yes",
        "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Player_WaitCheer",
        "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Player_Cheer",
        "/Game/Bacchus/Art/Character/Player/Media/T2DArray_Player_Drink",
    };
    static int s_i;
    const int nui = (int)(sizeof(k_ui) / sizeof(k_ui[0])), ntex = (int)(sizeof(k_tex) / sizeof(k_tex[0]));
    if (s_i >= nui + ntex) return 0;
    if (s_i < nui) pk_widget_precache(w->schema, w->ios, w->chobi->text, &k_ui[s_i], 1);
    else pk_uiw_preload(&k_tex[s_i - nui], 1);
    s_i++;
    return 1;
}

static void sw_prep_mg(SearchWorld *w, PkGlassSys *gs)
{
    if (w->prep == PREP_MG) {
        PkMainGameHost h = { w, mg_cam_fade, mg_se, sw_sub_level, mg_skill_video, mg_skill_video_done, mg_on_save, mg_nega };
        w->pre_mg = (PkMainGame *)calloc(1, sizeof(PkMainGame));
        w->prep = PREP_MG_OK;
        if (!w->pre_mg) { pk_logf("[MAIN] sem memoria"); return; }
        w->pre_mg->rng = (uint32_t)sceKernelGetProcessTimeWide();
        if (pk_maingame_init_begin(w->pre_mg, w->schema, w->ios, w->chobi->text, w->chobi, gs, &h) > 0) w->prep = PREP_MG_LOAD;
        else pk_logf("[MAIN] jogo principal nao carregou");
    } else if (w->prep == PREP_MG_LOAD) {
        int rc = pk_maingame_init_step(w->pre_mg);
        if (rc <= 0) w->prep = PREP_MG_OK;
        if (rc < 0) pk_logf("[MAIN] jogo principal nao carregou");
    }
}

static int sw_prep_step(SearchWorld *w)
{
    if (w->mg || w->glass_failed || !w->scene || !w->ios || !w->chobi) return 0;
    if (w->prep < PREP_GLASS_OK) { sw_prep_glass(w); return 1; }
    if (w->prep < PREP_MG_OK) { sw_prep_mg(w, w->glass ? w->glass : w->pre_glass); return 1; }
    return sw_warm_ui(w);
}

/* pergunta "quer pular?" ou quadrinhos do prologo com a imagem parada: uma parte a cada 2 quadros, para a fala e o START continuarem respondendo */
static void sw_prep_tick(SearchWorld *w)
{
    static int s_n, s_steps;
    static unsigned s_max;
    if (w->mg || !w->chobi || !pk_chobi_comic_idle(w->chobi) || (++s_n & 1)) return;
    int st = w->prep;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    int more = sw_prep_step(w);
    static int s_wave;
    if (!more && !s_wave && w->chobi->comic) {   /* folha do aceno (BP_Event000_FamWave): 0,45 s no Vita real quando ele aparecia */
        more = s_wave = 1;
        pk_world_preload(w->world, PK_SFX_WAVE_TEX);
    }
    if (!more) {
        if (s_steps) { pk_logf("[PREP] partida adiantada em %d partes, a maior de %u ms", s_steps, s_max); sw_prefetch(1); }
        s_steps = 0;
        s_max = 0;
        return;
    }
    unsigned ms = (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000);
    s_steps++;
    if (ms > s_max) s_max = ms;
    if (ms > 60) pk_logf("[PREP] parte %d (etapa %d) em %u ms", s_steps, st, ms);
}

static int sw_mg_ready(SearchWorld *w)
{
    if (!w->mg && sw_glass_ready(w)) {
        uint64_t t0 = sceKernelGetProcessTimeWide();
        while (w->prep < PREP_MG_OK) sw_prep_mg(w, w->glass);
        w->mg = w->pre_mg;
        w->pre_mg = NULL;
        if (w->mg) {
            PkWHost wh = pk_uiw_host();
            pk_maingame_apply_save(w->mg, &g_save, g_prog_ptr);
            w->mg->after_retry = g_after_retry;
            g_after_retry = 0;
            pk_maingame_set_ui_host(w->mg, &wh);
            w->mg->nega_test = g_debug_nega;
            snprintf(w->mg->test_cards, sizeof(w->mg->test_cards), "%s", g_debug_cards);
            w->hud = (PkHud *)calloc(1, sizeof(PkHud));
            if (w->hud) {
                PkHudHost hh = { w, mg_se };
                if (pk_hud_init(w->hud, w->schema, w->ios, w->chobi->text, &wh, &hh, w->mg->coins) == 0) w->mg->hud = w->hud;
                else { free(w->hud); w->hud = NULL; }
            }
            sw_prefetch(1);
            w->warm = 1;   /* o que faltar das telas: sw_warm_tick */
            pk_logf("[MAIN] jogo principal em %u ms", (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000));
        }
    }
    return w->mg != NULL && w->mg->ok;
}

/* telas da partida que os quadrinhos do prologo nao adiantaram (prologo pulado, "Continuar"): juntas eram 1,4 s de tela parada no Vita real.
 * Uma a cada 2 quadros; quem abrir uma tela antes da vez dela carrega na hora, como sempre. */
static void sw_warm_tick(SearchWorld *w)
{
    static int s_n, s_steps;
    static unsigned s_max, s_sum;
    if (!w->warm || !w->mg || (++s_n & 1)) return;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    if (!sw_warm_ui(w)) {
        w->warm = 0;
        if (s_steps) pk_logf("[MAIN] %d telas adiantadas, %u ms no total, a maior de %u ms", s_steps, s_sum / 1000, s_max / 1000);
        s_steps = 0;
        return;
    }
    unsigned us = (unsigned)(sceKernelGetProcessTimeWide() - t0);
    s_steps++;
    s_sum += us;
    if (us > s_max) s_max = us;
}

static void sw_main_tick(SearchWorld *w, float dt)
{
    if (w->lose_script && w->chobi && !w->chobi->running) {
        if (w->lose_script == 1) {
            w->lose_script = 2;
            if (pk_chobi_run(w->chobi, "/Game/Bacchus/EventScript/Search/CS_Search_StartFromLose") != 0)
                pk_logf("[SEARCH] CS_Search_StartFromLose nao carregou");
        } else {
            w->lose_script = 0;
            sw_control(w, 1);   /* SetupCommon (195): IMC_Search ativo; aqui so depois do fade (APROXIMACAO) */
        }
    }
    if (w->mg_pending && w->chobi && !w->chobi->running) {
        w->mg_pending = 0;
        sw_mg_ready(w);
        if (w->mg) pk_maingame_start(w->mg);
    }
    if (w->mg) {
        pk_maingame_update(w->mg, dt);
        /* 0x144d4c090: busca vencida ou de evento = SearchBGM; perdida = LoseSearchBGM; partida = pelo alcool da Fam.
         * Depois do StopAllBGM do brinde (alguem estourou) so volta na partida seguinte */
        if (w->mg->ok && !w->mg_pending && !(w->main_game && (w->mg->fam_busted || w->mg->player_busted)))
            pk_mgext_bgm(w->mg, w->main_game ? 0 : !w->search_phase ? -1 : w->won || w->event_scene ? 1 : 2);
    }
    if (w->hud) pk_hud_update(w->hud, dt);
}

/* comandos com tela e efeitos de cena (pk_chobi_ext.inc) */
static int sw_script_ext(void *u, const PkChobiCmd *k, int phase, float t, int next)
{
    SearchWorld *w = u;
    if (!strcmp(k->cls + 17, "PauseMovie")) { w->movie_pause = 1; return 1; }
    if (!strcmp(k->cls + 17, "TiltBoard")) {   /* 0x144d74c60 */
        if (phase) return 1;
        pk_board_tilt(&w->board_pose, k->b[0]);
        if (!k->b[0]) se_play("/Game/Bacchus/Audio/SE/Bodyfall");   /* TiltSound do CDO do BP_Board */
        pk_logf("[SEARCH] TiltBoard%s", k->b[0] ? " (volta)" : "");
        return 1;
    }
    if (!strcmp(k->cls + 17, "SetGoddessFragmentDisplayHidden")) {
        w->frag_hidden = k->b[0];
        pk_logf("[SOUL] fragmento da deusa %s", k->b[0] ? "escondido" : "a mostra");
        return 1;
    }
    if (!strcmp(k->cls + 17, "PlaySequence")) {
        PkChobi *c = w->chobi;
        if (!phase) return pk_puke_start(&w->puke, w->schema, w->ios, k->path) != 0;
        int ev = pk_puke_tick(&w->puke, t);
        if (ev & PK_PUKE_SE) se_play("/Game/Bacchus/Audio/SE/PlayerVomit_Toilet");
        if (ev & PK_PUKE_SE_OUT) {
            pk_candles_out(&w->puke, w->mg ? w->mg->lp : 3);
            se_play("/Game/Bacchus/Audio/SE/ExtinguishLife");
        }
        c->fade = pk_curve_eval(&w->puke.fade, w->puke.t);   /* acaba em 1; o FadeIn do script vem depois */
        c->fade_from = c->fade_to = c->fade;
        c->fade_dur = 0.0f;
        return (ev & PK_PUKE_END) != 0;
    }
    const char *cn = k->cls + 17;
    if (!strcmp(cn, "SpawnEffect")) {
        if (!phase && !pk_fx_spawn(&w->part, k->path, k->key, k->v)) pk_logf("[UNIMPLEMENTED] SpawnEffect %s", k->path);
        else if (!phase) pk_logf("[SEARCH] SpawnEffect %s em (%.0f, %.0f, %.0f)", k->key, (double)k->v[0], (double)k->v[1], (double)k->v[2]);
        return 1;
    }
    if (!strcmp(cn, "StopEffect") || !strcmp(cn, "StopEffectImmediate")) {
        if (!phase) pk_fx_stop(&w->part, k->key, cn[10] != 0);
        return 1;
    }
    int rc = pk_scenefx_cmd(&w->sfx, k, phase, w->glass, w->schema, w->ios);
    if (rc >= 0) {
        if (!phase && k->path[0] && strstr(k->path, "/Audio/")) se_play(k->path);
        return rc;
    }
    return sw_mg_ready(w) ? pk_mgext_cmd(w->mg, k, phase, t, next) : -1;
}

static void sw_board(void *u, int show, float speed)
{
    SearchWorld *w = u;
    if (w->board < 0) { pk_logf("[SEARCH] %sBoard: BP_Board nao esta na cena", show ? "Show" : "Hide"); return; }
    w->board_rate = speed > 0.0f ? speed : 1.0f;
    if (show) { w->board_t = 0.0f; w->board_dir = 1; w->board_hidden = 0; }
    else { w->board_t = PK_BOARD_SHOW_LEN; w->board_dir = -1; }
    w->board_hidden = 0;
    int n = sw_board_pose(w);
    pk_logf("[SEARCH] %sBoard: %d instancias, %.2f s", show ? "Show" : "Hide", n, (double)(PK_BOARD_SHOW_LEN / w->board_rate));
}

/* malhas do liquido (LiquidMesh_Left/Right em x -20/+20) e olhos (EyeMesh_* e o EyeHalo_* de cada um) do BP_Board */
static void sw_board_find(SearchWorld *w)
{
    static const float k_eye[3][2] = { { 3.0f, 26.0f }, { -3.0f, 26.0f }, { 0.0f, 29.0f } };   /* EyeMeshs: Right, Left, Center */
    const PkSceneActor *b = &w->scene->actors[w->board];
    float ax[3], az[3], oz = PK_BOARD_HIDE_Z * (1.0f - w->board_t / PK_BOARD_SHOW_LEN);
    sw_board_axes(w, ax, az);
    w->liq_inst[0] = w->liq_inst[1] = -1;
    for (int e = 0; e < 3; e++) w->eye_inst[e] = w->halo_inst[e] = -1;
    w->eye_n = 0;
    w->eye_shown = -1;
    for (int n = 0, i; (i = pk_world_find(w->world, b->id, NULL, n)) >= 0; n++) {
        const float *m = pk_world_inst_matrix(w->world, i);
        float d[3] = { m[12] - b->m[12], m[13] - b->m[13], m[14] - b->m[14] - oz };
        float x = d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2], z = d[0] * az[0] + d[1] * az[1] + d[2] * az[2];
        for (int e = 0; e < 3; e++)
            if (fabsf(x - k_eye[e][0]) < 1.4f && fabsf(z - k_eye[e][1]) < 1.4f) {
                int halo = strstr(pk_world_inst_mesh(w->world, i), "Plane") != NULL;
                (halo ? w->halo_inst : w->eye_inst)[e] = i;
                w->eye_n++;
                break;
            }
    }
    for (int n = 0, i; (i = pk_world_find(w->world, b->id, "SM_BoardLiquid_Wave", n)) >= 0; n++) {
        const float *m = pk_world_inst_matrix(w->world, i);
        w->liq_inst[(m[12] - b->m[12]) * ax[0] + (m[13] - b->m[13]) * ax[1] > 0.0f] = i;
        pk_world_inst_off(w->world, i, 1);   /* o pk_world desenha a malha do liquido */
    }
    for (int e = 0; e < 3; e++) if (w->halo_inst[e] >= 0) pk_world_inst_off(w->world, w->halo_inst[e], 1);   /* o halo sai como particula */
    w->liq_ok = w->liq_inst[0] >= 0 && w->liq_inst[1] >= 0 ? 1 : -1;
    pk_logf("[BOARD] liquido %d %d, %d malhas de olhos", w->liq_inst[0], w->liq_inst[1], w->eye_n);
}

/* nivel dos tubos e olhos (medidor da regra da Fam: Update Eye Mesh Visiablity(NewGauge), bytecode 4691..5187) */
static void sw_board_liquid(SearchWorld *w, float dt)
{
    if (!w->liq_ok) sw_board_find(w);
    const PkMainGame *m = w->mg;
    int eyes = m ? m->fam_rule_gauge : 0;
    if (eyes > 3) eyes = 3;
    if (eyes != w->eye_shown) {
        pk_board_eyes_set(&w->eyes, eyes, w->eye_shown < 0 || !m || w->board_hidden);
        static int s_streak;
        if (w->eyes.streak && !s_streak++) pk_logf("[UNIMPLEMENTED] BP_Board: risco de luz (Streak) do 3o olho");
        if (w->eye_shown >= 0 && m) se_play("/Game/Bacchus/Audio/SE/GainTP");
        w->eye_shown = eyes;
    }
    pk_board_eyes_tick(&w->eyes, dt);
    for (int i = 0; i < 3; i++) {
        float c[3], sc;
        if (w->eye_inst[i] < 0) continue;
        int on = pk_board_eye(&w->eyes, i, c, &sc);
        pk_world_inst_off(w->world, w->eye_inst[i], !on);
        if (on) pk_world_inst_emissive(w->world, w->eye_inst[i], c, sc);
    }
    if (w->liq_ok < 0) return;
    /* fora da tela por 0,2 s, escondido ou troca sem contagem: direto no nivel */
    w->liq_unseen = pk_world_liquid_seen(w->world) ? 0.0f : w->liq_unseen + dt;
    int snap = !m || w->board_hidden || w->liq_unseen > 0.2f || m->board_snaps != w->liq_snaps;
    if (m) w->liq_snaps = m->board_snaps;
    PkLiqOut o[2];
    for (int i = 0; i < 2; i++) {
        const float *im = pk_world_inst_matrix(w->world, w->liq_inst[i]);
        int a = !m ? 0 : i ? m->player_alcohol : m->fam_alcohol, mx = !m ? 1 : i ? m->player_alcohol_max : m->fam_alcohol_max;
        pk_liquid_goal(&w->liq, i, a, mx, snap);
        pk_liquid_tick(&w->liq, i, im, dt);
        pk_liquid_out(&w->liq, i, im, &o[i]);
    }
    pk_world_set_liquid(w->world, w->liq_inst, o, w->liq.time);
}

/* particulas do quadro: bolhas dos tubos + SpawnEffect */
static void sw_points(SearchWorld *w, float dt)
{
    int n = 0;
    if (!w->world) return;
    if (w->liq_ok > 0 && w->mg && !w->board_hidden)
        for (int i = 0; i < 2; i++)
            n += pk_liquid_points(&w->liq, i, pk_world_inst_matrix(w->world, w->liq_inst[i]), &w->cam_m[12], &w->pts[n], PK_WORLD_POINTS - n);
    for (int i = 0; i < 3 && w->mg && !w->board_hidden && n < PK_WORLD_POINTS; i++) {
        float c[3], k = w->eye_inst[i] >= 0 ? pk_board_eye_halo(&w->eyes, i, c) : 0.0f;
        if (k <= 0.0f) continue;
        PkFxPoint *p = &w->pts[n++];
        const float *im = pk_world_inst_matrix(w->world, w->eye_inst[i]), ex = 12.0f / 16.0f;   /* HaloStrength x exposicao da partida */
        for (int j = 0; j < 3; j++) { p->pos[j] = im[12 + j]; c[j] *= ex; }
        pk_light_tonemap(c, p->color);
        p->color[3] = k;
        p->size = 1.6f * PK_EYE_HALO_DIAM;   /* Sphere da engine (raio 160) x 0,005 = 1,6 cm */
    }
    pk_fx_tick(&w->part, dt);
    n += pk_fx_points(&w->part, &w->pts[n], PK_WORLD_POINTS - n);
    pk_world_set_points(w->world, w->pts, n);
}

static void sw_board_tick(SearchWorld *w, float dt)
{
    if (w->board < 0 || !w->world) { sw_points(w, dt); return; }
    sw_board_liquid(w, dt);
    sw_points(w, dt);
    if (w->mg) {
        if (w->board_shakes != w->mg->shake_req) { w->board_shakes = w->mg->shake_req; pk_board_shake(&w->board_pose); pk_liquid_slosh(&w->liq, &w->cam_m[4], 1.0f); }
        if (w->board_side != w->mg->board_back) { w->board_side = w->mg->board_back; pk_board_rotate(&w->board_pose); }
        if (w->mg->face_req) { sw_board_face(w, w->mg->face_req > 0); w->mg->face_req = 0; }
    }
    if (g_debug_tilt && w->board_face) {
        static float s_t;
        if (s_t < 1.5f && (s_t += dt) >= 1.5f) pk_board_tilt(&w->board_pose, 0);
    }
    if (!pk_board_pose_tick(&w->board_pose, dt) && !w->board_dir) return;
    w->board_t += (float)w->board_dir * w->board_rate * dt;
    if (w->board_t >= PK_BOARD_SHOW_LEN) { w->board_t = PK_BOARD_SHOW_LEN; w->board_dir = 0; }
    if (w->board_t <= 0.0f) { w->board_t = 0.0f; if (w->board_dir < 0) w->board_hidden = 1; w->board_dir = 0; }
    sw_board_pose(w);
}

static void sw_offset_tick(SearchWorld *w, float dt)
{
    if (w->off_dur <= 0.0f || w->off_t >= w->off_dur) return;
    w->off_t += dt;
    float t = w->off_t >= w->off_dur ? 1.0f : w->off_t / w->off_dur;
    if (w->off_ease == 1) t = t * t * (3.0f - 2.0f * t);   /* EBCS_ChobiEase::Smooth */
    for (int k = 0; k < 6; k++) w->off[k] = w->off_from[k] + (w->off_to[k] - w->off_from[k]) * t;
}

/* Camera do jogo principal = rig CR_FirstPerson_MainGame (CDE_PlayerCamera escolhe o filho por
 * BCS_MainGameSubsystem::GetCameraMode 0x144de7320: tags Bacchus.MainGame.Camera.Mode.WatchBoard -> 2, BeforeStart -> 3,
 * Near -> 1, senao 0 Far): AttachToPlayerPawn (posicao + rotacao do ator), Offset (0,50,10) em World, Offset das
 * variaveis do CSV_PlayerCamera_MainGame (Far (0,10,-10); Near (0,-28,-15); WatchBoard (60,-65,10)+(0,-28,-15);
 * BeforeStart (0,10,-10) + rotacao (0,0,-15)) em World, Offset CSV_PlayerCamera_Effect (= CameraPositionOffset) no
 * espaco da camera, FOV = FloatCameraVariable 70. */
static const float k_main_rig[4][6] = {
    { 0, 10, -10, 0, 0, 0 }, { 0, -28, -15, 0, 0, 0 }, { 60, -93, -5, 0, 0, 0 }, { 0, 10, -10, 0, 0, -15 } };
#define PK_MAIN_FOV 70.0f

static void main_camera(const SearchWorld *w, const float rig[6], float m[16])
{
    const PkSceneActor *a = &w->scene->actors[w->pawn];
    float b[9];
    for (int c = 0; c < 3; c++) {
        float l = sqrtf(a->m[c * 4] * a->m[c * 4] + a->m[c * 4 + 1] * a->m[c * 4 + 1] + a->m[c * 4 + 2] * a->m[c * 4 + 2]);
        for (int k = 0; k < 3; k++) b[c * 3 + k] = l > 0 ? a->m[c * 4 + k] / l : 0;
    }
    float p[3] = { a->m[12], a->m[13] + 50.0f, a->m[14] + 10.0f };
    for (int k = 0; k < 3; k++) p[k] += rig[k];
    if (rig[3] || rig[4] || rig[5]) {
        /* rotacao em World: R' = Roff * R */
        float z3[3] = { 0, 0, 0 }, one[3] = { 1, 1, 1 }, r[16], nb[9];
        pk_ue_transform(z3, rig + 3, one, r);
        for (int c = 0; c < 3; c++)
            for (int k = 0; k < 3; k++) nb[c * 3 + k] = r[k] * b[c * 3] + r[4 + k] * b[c * 3 + 1] + r[8 + k] * b[c * 3 + 2];
        memcpy(b, nb, sizeof(b));
    }
    if (w->off[3] || w->off[4] || w->off[5]) {
        /* rotacao do CameraManager: aplicada no espaco da camera (aproximacao; o prologo so usa posicao) */
        float z3[3] = { 0, 0, 0 }, one[3] = { 1, 1, 1 }, r[16], nb[9];
        pk_ue_transform(z3, w->off + 3, one, r);
        for (int c = 0; c < 3; c++)
            for (int k = 0; k < 3; k++) nb[c * 3 + k] = b[k] * r[c * 4] + b[3 + k] * r[c * 4 + 1] + b[6 + k] * r[c * 4 + 2];
        memcpy(b, nb, sizeof(b));
    }
    for (int k = 0; k < 3; k++) p[k] += b[k] * w->off[0] + b[3 + k] * w->off[1] + b[6 + k] * w->off[2];
    for (int c = 0; c < 3; c++) {
        for (int k = 0; k < 3; k++) m[c * 4 + k] = b[c * 3 + k];
        m[c * 4 + 3] = 0;
    }
    memcpy(m + 12, p, sizeof(p));
    m[15] = 1;
}

/* Camera da busca (CDE_PlayerCamera): bIsWon || bIsEventScene -> CR_FirstPerson_Search; senao (derrota)
 * CR_FirstPerson_Search_Toilet = o mesmo rig + Offset (0,0,-40) no espaco da camera. O SetCameraOffset entra depois do
 * rig, pelo C++ do PlayerCameraManager (0x144db4c12..0x144db4f45, so com a fase de busca ativa): posicao +=
 * rotacao.RotateVector(offset); rotacao = Q(camera) * Q(offset). */
static void search_camera(const SearchWorld *w, float m[16])
{
    float o[3] = { w->off[0], w->off[1], w->off[2] };
    pk_player_camera(&w->pl, m);
    if (!w->won && !w->event_scene) o[2] -= 40.0f;
    for (int k = 0; k < 3; k++) m[12 + k] += m[k] * o[0] + m[4 + k] * o[1] + m[8 + k] * o[2];
    if (w->off[3] || w->off[4] || w->off[5]) {
        float z3[3] = { 0, 0, 0 }, one[3] = { 1, 1, 1 }, r[16], nb[9];
        pk_ue_transform(z3, w->off + 3, one, r);
        for (int c = 0; c < 3; c++)
            for (int k = 0; k < 3; k++) nb[c * 3 + k] = m[k] * r[c * 4] + m[4 + k] * r[c * 4 + 1] + m[8 + k] * r[c * 4 + 2];
        for (int c = 0; c < 3; c++) memcpy(m + c * 4, nb + c * 3, 3 * sizeof(float));
    }
}

/* volumes de evento: capsula do jogador x caixa (OBB) do Box */
static void sw_volumes(SearchWorld *w, PkChobi *c)
{
    if (!w->scene) return;
    for (int i = 0; i < w->scene->nactors; i++) {
        const PkSceneActor *a = &w->scene->actors[i];
        if (!a->has_box || w->vol_done[i] || strcmp(a->cls, "BP_SendEventVolume")) continue;
        const float *m = a->box_m;
        float d[3] = { w->pl.pos[0] - m[12], w->pl.pos[1] - m[13], w->pl.pos[2] - m[14] };
        int in = 1;
        for (int k = 0; k < 3 && in; k++) {
            const float *ax = m + k * 4;
            float l = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
            if (l <= 0) { in = 0; break; }
            float proj = (d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2]) / l;
            float he = a->box_ext[k] * l + (k == 2 ? PK_PLAYER_HALF_HEIGHT : PK_PLAYER_RADIUS);
            if (fabsf(proj) > he) in = 0;
        }
        if (!in) continue;
        w->vol_done[i] = 1;
        pk_logf("[SEARCH] jogador entrou no volume %d", i);
        pk_chobi_send_event(c, PK_EVENT_VOLUME_TAG);
    }
}

/* copo sob o toque: retangulo do sprite na tela (13 cm para os lados = metade do espaco, -10 a +16 cm na altura) */
static int glass_under(const PkGlassSys *gs, const float cam[16], float fov_deg, float tx, float ty)
{
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < gs->n; i++) {
        const PkGlass *g = &gs->g[i];
        if (!g->alive || g->hidden) continue;
        float d[3] = { g->pos[0] - cam[12], g->pos[1] - cam[13], g->pos[2] + 3.0f - cam[14] };
        float z = d[0] * cam[0] + d[1] * cam[1] + d[2] * cam[2];
        if (z < 1.0f) continue;
        float k = PK_W_LAYOUT_W * 0.5f / (z * tanf(fov_deg * 0.5f * 0.0174532925f));
        float x = PK_W_LAYOUT_W * 0.5f + (d[0] * cam[4] + d[1] * cam[5] + d[2] * cam[6]) * k;
        float y = PK_W_LAYOUT_H * 0.5f - (d[0] * cam[8] + d[1] * cam[9] + d[2] * cam[10]) * k;
        float ax = fabsf(tx - x);
        if (ax < 13.0f * k && fabsf(ty - y) < 13.0f * k && ax < bd) { bd = ax; best = i; }
    }
    return best;
}

/* garrafa do BP_DrinkBoard sob o toque: planos de 60 cm presos a mesa a cada 15 cm, entao vale a meia distancia */
static int bottle_under(const PkGlassSys *gs, const float cam[16], float fov_deg, float tx, float ty)
{
    for (int i = 0; i < pk_glass_board_count(gs); i++) {
        float d[3], sx[2], sy[2];
        for (int e = 0; e < 2; e++) {   /* cantos: base esquerda, topo direito */
            d[0] = gs->board_root[0] + gs->b[i].rel[0] - cam[12];
            d[1] = gs->board_root[1] + gs->b[i].rel[1] - cam[13];
            d[2] = gs->board_root[2] + gs->b[i].rel[2] + (e ? 55.0f : 0.0f) - cam[14];
            float z = d[0] * cam[0] + d[1] * cam[1] + d[2] * cam[2];
            if (z < 1.0f) return -1;
            float k = PK_W_LAYOUT_W * 0.5f / (z * tanf(fov_deg * 0.5f * 0.0174532925f));
            sx[e] = PK_W_LAYOUT_W * 0.5f + (d[0] * cam[4] + d[1] * cam[5] + d[2] * cam[6] + (e ? 7.5f : -7.5f)) * k;
            sy[e] = PK_W_LAYOUT_H * 0.5f - (d[0] * cam[8] + d[1] * cam[9] + d[2] * cam[10]) * k;
        }
        if (tx >= sx[0] && tx <= sx[1] && ty >= sy[1] && ty <= sy[0]) return i;
    }
    return -1;
}

/* Projeta o WidgetComponent BoardWidget do BP_Board (DrawSize 512x512, RelativeLocation (0,4,5), Scale 0,075 ->
 * 38,4 cm) pela camera atual (m = matriz da camera UE: col 0 fwd, col 1 right, col 2 up, col 3 pos) em 1920x1080. */
static void draw_board_ui(const SearchWorld *w, const float cam_m[16], float fov_deg)
{
    if (!w || !w->scene || w->board < 0 || w->board_hidden || !w->mg || !w->mg->board_ui) return;
    const PkSceneActor *b = &w->scene->actors[w->board];
    float zoff = PK_BOARD_HIDE_Z * (1.0f - w->board_t / PK_BOARD_SHOW_LEN);
    /* centro do BoardWidget no mundo: b->m * (0, 4, 5) + (0, 0, zoff); virado para a camera = yaw 10 */
    float bx[3], bz[3], rx[3], rz[3], rc[3], ey[3];   /* eixos do ator; os mesmos, a normal e o centro com a pose */
    int back = pk_board_back(&w->board_pose);
    if (back && !w->mg->board_ui->back_ok) return;
    /* BoardWidgetBack: (0, -2, 0), yaw -90, escala 0,046875, bDrawAtDesiredSize (664 x 604) */
    float sg = back ? -1.0f : 1.0f, us = back ? 0.046875f : 0.075f, hw = back ? 332.0f : 256.0f, hh = back ? 302.0f : 256.0f;
    sw_board_axes(w, bx, bz);
    memcpy(rx, bx, sizeof(rx));
    memcpy(rz, bz, sizeof(rz));
    ey[0] = -bx[1]; ey[1] = bx[0]; ey[2] = 0.0f;
    for (int k = 0; k < 3; k++) {
        rc[k] = back ? ey[k] * -2.0f : bz[k] * 5.0f + ey[k] * 4.0f;
        rx[k] *= sg;
        ey[k] *= sg;
    }
    pk_board_pose_apply(&w->board_pose, bx, bz, ey, 0);
    pk_board_pose_apply(&w->board_pose, bx, bz, rx, 0);
    pk_board_pose_apply(&w->board_pose, bx, bz, rz, 0);
    pk_board_pose_apply(&w->board_pose, bx, bz, rc, 1);
    float wp[3] = { b->m[12] + rc[0], b->m[13] + rc[1], b->m[14] + rc[2] + zoff };
    float d[3] = { wp[0] - cam_m[12], wp[1] - cam_m[13], wp[2] - cam_m[14] };
    float cz = d[0] * cam_m[0] + d[1] * cam_m[1] + d[2] * cam_m[2];
    if (ey[0] * d[0] + ey[1] * d[1] >= 0.0f) return;   /* de costas (WidgetComponent sem bIsTwoSided) */
    /* plano do widget: direita (para quem olha) e baixo, 0,075 cm por unidade; perspectiva exata (uma transformacao so com
     * a inclinacao do centro virava uma faixa gigante quando o jogador passava colado no placar) */
    float ax[3][3] = { { d[0], d[1], d[2] }, { us * rx[0], us * rx[1], us * rx[2] },
                       { -us * rz[0], -us * rz[1], -us * rz[2] } };
    float f = 0.5f * PK_W_LAYOUT_W / tanf(fov_deg * 0.5f * 0.0174532925f), h[3][3];   /* {centro, x, y} -> (X, Y, W) */
    for (int i = 0; i < 3; i++) {
        float vx = ax[i][0] * cam_m[4] + ax[i][1] * cam_m[5] + ax[i][2] * cam_m[6];
        float vy = -(ax[i][0] * cam_m[8] + ax[i][1] * cam_m[9] + ax[i][2] * cam_m[10]);
        float vz = ax[i][0] * cam_m[0] + ax[i][1] * cam_m[1] + ax[i][2] * cam_m[2];
        h[i][0] = f * vx + 0.5f * PK_W_LAYOUT_W * vz;
        h[i][1] = f * vy + 0.5f * PK_W_LAYOUT_H * vz;
        h[i][2] = vz;
    }
    int out[5] = { 0, 0, 0, 0, 0 };   /* cantos fora de cada lado do que a camera ve */
    for (int c = 0; c < 4; c++) {
        float q[3];
        for (int k = 0; k < 3; k++) q[k] = h[0][k] + (c & 1 ? hw : -hw) * h[1][k] + (c & 2 ? hh : -hh) * h[2][k];
        out[0] += q[2] <= 1.0f; out[1] += q[0] < 0.0f; out[2] += q[1] < 0.0f;
        out[3] += q[0] > PK_W_LAYOUT_W * q[2]; out[4] += q[1] > PK_W_LAYOUT_H * q[2];
    }
    for (int k = 0; k < 5; k++) if (out[k] == 4) return;
    if (w->search_phase && w->col) {   /* andando: a parede tampa (o placar e desenhado por cima da cena) */
        float to[3] = { wp[0] + ey[0] * 20.0f, wp[1] + ey[1] * 20.0f, wp[2] };
        if (pk_collide_segment(w->col, cam_m + 12, to)) return;
    }
    float m[9];
    for (int k = 0; k < 3; k++) { m[k] = h[1][k]; m[3 + k] = h[2][k]; m[6 + k] = h[0][k] - hw * h[1][k] - hh * h[2][k]; }
    /* tamanho das letras no atlas: o que aparece na tela, com teto (colado no placar elas so ficam um pouco menos nitidas) */
    float sc = us * f / (cz > 1.0f ? cz : 1.0f);
    pk_ui_set_lens(pk_post_on() ? w->fx.lens * 4.0f : 0.0f);
    pk_uiw_draw_persp(back ? &w->mg->board_ui->back : &w->mg->board_ui->ws, m, sc > 1.5f ? 1.5f : sc);
    pk_ui_set_lens(0.0f);
}

/* UI por cima do mundo: fala (WB_SharedDialogue), HUD, truques (SelectTrickCard), quadrinhos e escolha (WB_Choise) */
static void draw_world_ui(PkWidgetSys *shared, const PkChobi *c, const PkHud *hud, const PkMainGame *mg,
                          const PkVideoFrame *comic_vf, const PkVideoFrame *skill_vf)
{
    if (g_sw.check.mode) {   /* 0x144e8d7c0: esconde o HUD */
        pk_uiw_draw(&g_sw.check.ws, 0, 0, 0);
        if (mg && mg->trick && mg->trick->has_ws && g_sw.check.mode == PK_CHECK_HAND) pk_uiw_draw(&mg->trick->ws, 0, 0, 0);
        return;
    }
    if (shared && !pk_maingame_has_dialogue_ui(mg)) pk_uiw_draw(shared, 0, 0, 0);
    /* WB_MainGame e WB_MainGame_DrinkDeckBonus: AddToPlayerScreen(0) depois da fala -> por cima dela */
    if (hud && hud->ok) {
        pk_uiw_draw(&hud->ws, 0, 0, 0);
        for (int i = 0; i < 2; i++)
            if (hud->bonus[i].used) pk_uiw_draw(&hud->bonus[i].ws, 0, 0, 0);
    }
    if (mg && mg->trick) {
        if (mg->trick->has_frame) pk_uiw_draw(&mg->trick->frame_ws, 0, 0, 0);
        if (mg->trick->has_run)
            pk_uiw_draw(&mg->trick->run_ws, skill_vf ? skill_vf->tex : 0, skill_vf ? skill_vf->u1 : 0,
                        skill_vf ? skill_vf->v1 : 0);
        if (mg->trick->has_ws) pk_uiw_draw(&mg->trick->ws, 0, 0, 0);
        if (pkt_coin_view(mg)) pk_uiw_draw(pkt_coin_view(mg), 0, 0, 0);
    }
    if (mg && mg->drink_res) pk_uiw_draw(&mg->drink_res->ws, 0, 0, 0);
    if (mg && mg->draw_card) pk_uiw_draw(&mg->draw_card->ws, 0, 0, 0);
    if (mg && mg->suggest_ui) pk_uiw_draw(&mg->suggest_ui->ws, 0, 0, 0);
    /* maos do jogador (AddToViewport) por cima da fala (AddToPlayerScreen), abaixo do quadrinho */
    if (c->panim) pk_uiw_draw(&c->panim->ws, 0, 0, 0);
    if (c->comic)
        pk_uiw_draw(&c->comic->ws, comic_vf ? comic_vf->tex : 0, comic_vf ? comic_vf->u1 : 0, comic_vf ? comic_vf->v1 : 0);
    PkMainGame *gm = (PkMainGame *)mg;
    if (mg && pk_ending_ws(gm)) pk_uiw_draw(pk_ending_ws(gm), 0, 0, 0);
    if (mg && pk_growth_ws(gm)) pk_uiw_draw(pk_growth_ws(gm), 0, 0, 0);
    if (mg && pk_growth_ok_ws(gm)) pk_uiw_draw(pk_growth_ok_ws(gm), 0, 0, 0);
    if (c->ov && c->ov->ws.ndraws) pk_uiw_draw(&c->ov->ws, 0, 0, 0);
    if (c->sui && c->sui->dlg) pk_uiw_draw(c->sui->dlg, 0, 0, 0);
    if (c->choice) pk_uiw_draw(&c->choice->ws, 0, 0, 0);
    if (c->list) pk_uiw_draw(&c->list->ws, 0, 0, 0);
    if (c->tips) pk_uiw_draw(&c->tips->ws, 0, 0, 0);
    if (c->msg) pk_uiw_draw(&c->msg->ws, 0, 0, 0);
    if (c->cfm) pk_uiw_draw(&c->cfm->ws, 0, 0, 0);
    if (g_sw.help.dlg_on) pk_uiw_draw(&g_sw.help.dlg, 0, 0, 0);
}

/* camada com um retangulo liso opaco do tamanho da tela (fundo BK dos quadrinhos, finais): o mundo atras nao aparece */
static int ws_covers(const PkWidgetSys *ws)
{
    for (int i = 0; ws && i < ws->ndraws; i++) {
        const PkWDraw *d = &ws->draws[i];
        if (d->kind == 0 && d->res_kind == PKW_RES_NONE && !d->px && !d->has_rot && d->rgba[3] == 255 && d->x <= 0.0f && d->y <= 0.0f &&
            d->x + d->w >= 1920.0f && d->y + d->h >= 1080.0f) return 1;
    }
    return 0;
}

/* so o que o draw_world_ui desenha sempre; as camadas que faltam aqui so deixam de economizar */
static int world_covered(const PkChobi *c, PkMainGame *mg, int menu_open)
{
    if (c->fade >= 1.0f) return 1;
    /* ShowScreenImage, WhiteOut, ItemGet/SoulResult: desenhados a parte, menos com o menu aberto */
    if (!menu_open && c->sui && (ws_covers(&c->sui->scr) || ws_covers(&c->sui->white) || ws_covers(c->sui->modal))) return 1;
    if (g_sw.check.mode) return 0;
    if (c->comic && ws_covers(&c->comic->ws)) return 1;
    if (c->ov && ws_covers(&c->ov->ws)) return 1;
    return mg && (ws_covers(pk_ending_ws(mg)) || ws_covers(pk_growth_ws(mg)) || ws_covers(pk_growth_ok_ws(mg)));
}

/* animacao de UI tocando (t avanca em 'speed' por segundo; speed < 0 = reverso) */
typedef struct {
    PkWAnim a;
    int     ok, on;
    float   t, speed;
} UiAnim;

static void ui_anim_start(UiAnim *u, float speed)
{
    if (!u->ok) return;
    u->on = 1;
    u->speed = speed;
    u->t = speed < 0.0f ? u->a.length : 0.0f;
    pk_widget_anim_apply(&u->a, u->t);
}

/* 1 se mudou algo */
static int ui_anim_tick(UiAnim *u, float dt)
{
    if (!u->on) return 0;
    u->t += dt * u->speed;
    if (u->t <= 0.0f) { u->t = 0.0f; u->on = 0; }
    if (u->t >= u->a.length) { u->t = u->a.length; u->on = 0; }
    pk_widget_anim_apply(&u->a, u->t);
    return 1;
}

/* volumes do usuario -> barramentos do mixer (SC_Master/SC_BGM/SC_SE/SC_Voice) */
static void apply_user_audio(const PkUserSettings *u)
{
    pk_chobi_set_text_speed(u->v[PK_SET_TEXT_SPEED]);
    pk_audio_set_bus_gain(PK_AUDIO_BUS_MASTER, (float)u->v[PK_SET_VOL_MASTER] / 100.0f);
    pk_audio_set_bus_gain(PK_AUDIO_BUS_BGM, (float)u->v[PK_SET_VOL_BGM] / 100.0f);
    pk_audio_set_bus_gain(PK_AUDIO_BUS_SE, (float)u->v[PK_SET_VOL_SE] / 100.0f);
    pk_audio_set_bus_gain(PK_AUDIO_BUS_VOICE, (float)u->v[PK_SET_VOL_VOICE] / 100.0f);
}

/* LaunchURL: abre o navegador do sistema (o jogo fica suspenso atras dele) */
static void open_browser(const char *url)
{
    SceAppUtilInitParam ip;
    SceAppUtilBootParam bp;
    memset(&ip, 0, sizeof(ip));
    memset(&bp, 0, sizeof(bp));
    int ri = sceAppUtilInit(&ip, &bp);   /* ja iniciado = erro sem efeito */
    SceAppUtilWebBrowserParam p = { url, (SceSize)strlen(url), 0, 0 };
    int r = sceAppUtilLaunchWebBrowser(&p);
    pk_logf("[PK] navegador: %s (init 0x%08x, 0x%08x)", url, (unsigned)ri, (unsigned)r);
}

/* esquerda/direita: botao da coluna da esquerda mais perto na vertical */
static int title_left_near(PkWidgetSys *ws, int from)
{
    PkWNode *a = pk_widget_find(ws, k_title_buttons[from]);
    int best = 5;
    float bd = 1e9f;
    for (int i = 0; a && i < 5; i++) {
        PkWNode *n = pk_widget_find(ws, k_title_buttons[k_title_left[i]]);
        float d = n ? fabsf(n->ay + n->ah * 0.5f - a->ay - a->ah * 0.5f) : 1e9f;
        if (d < bd) { bd = d; best = k_title_left[i]; }
    }
    return best;
}

#define CHALLENGE_ON ((g_save.endings_mask >> 10 & 1u) != 0)

static void title_focus(PkWidgetSys *ws, int focus)
{
    for (int i = 0; i < N_TITLE_BUTTONS; i++) {
        PkWNode *n = pk_widget_find(ws, k_title_buttons[i]);
        if (n) {
            n->hovered = (uint8_t)(i == focus);
            if (i == 1) n->disabled = (uint8_t)!g_has_save;
        }
    }
    /* RefreshChallengeButton (0x144e0df60): com o final ChallengeUnlockEndingID (10); selo ate o 1o clique */
    PkWNode *ch = pk_widget_find(ws, "Button_Challenge"), *cn = pk_widget_find(ws, "ChallengeNewBadge");
    if (ch) ch->vis = CHALLENGE_ON ? 0 : 1;
    if (cn) cn->vis = CHALLENGE_ON && !(g_save.reserved[PKR_FLAGS] & PKR_F_CHALLENGE) ? 3 : 1;
    pk_widget_layout(ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* Camera livre (marco 4): posicao + pitch/yaw em graus, espaco UE */
typedef struct {
    float pos[3];
    float pitch, yaw;
} FreeCam;

static void cam_from_matrix(FreeCam *c, const float m[16])
{
    float fz = m[2];
    if (fz > 1.0f) fz = 1.0f;
    if (fz < -1.0f) fz = -1.0f;
    c->pitch = asinf(fz) * 180.0f / 3.14159265f;
    c->yaw = atan2f(m[1], m[0]) * 180.0f / 3.14159265f;
    memcpy(c->pos, &m[12], sizeof(c->pos));
}

static float stick(unsigned char v)
{
    float f = ((float)v - 128.0f) / 127.0f;
    return fabsf(f) < 0.2f ? 0.0f : f;
}

/* carrega o mapa principal (subniveis AlwaysLoaded) e cria o mundo; camera inicial = 1a do mapa */
static PkWorld *load_world(PkIoStore *ios, PkSchema *schema, PkScene *scene, FreeCam *cam)
{
    uint64_t t0 = sceKernelGetProcessTimeWide();
    pk_scene_add_level(scene, ios, schema, PK_MAIN_MAP, PK_SCENE_ALWAYS_LOADED);
    /* carregado pelo BP_Player_Search ao entrar no modo de busca (LoadStreamLevelBySoftObjectPtr) */
    pk_scene_add_level(scene, ios, schema, PK_SEARCH_FAM_MAP, 0);
    uint64_t tc = sceKernelGetProcessTimeWide();
    g_sw.scene = scene;
    g_sw.col = pk_collide_load(PK_DATA_DIR "/conv/collide.bin", scene);
    if (!g_sw.col) g_sw.col = pk_collide_build(ios, schema, scene);
    pk_logf("[PK] colisao em %u ms", (unsigned)((sceKernelGetProcessTimeWide() - tc) / 1000));
    pk_light_add_levels(scene, ios, schema);   /* depois da colisao; mesma ordem do light_bake */
    pk_world_light_file(PK_DATA_DIR "/conv/light.bin");
    pk_texture_pack_open(PK_DATA_DIR "/conv/worldtex.bin");
    PkWorld *w = pk_world_create(ios, schema, scene, 512);
    pk_texture_pack_close();
    g_sw.lvl_on = SW_L_OPENING;
    g_sw.world = w;
    g_sw.ios = ios;
    g_sw.schema = schema;
    g_sw.board = pk_scene_find_class(scene, "BP_Board");
    g_sw.keys_shown = -1;
    for (int i = 0; i < scene->nactors; i++)
        if (!strcmp(scene->actors[i].cls, "BP_LPCandle")) pk_candles_add(&g_sw.puke, &scene->actors[i].m[12], scene->actors[i].lp_line);
    g_sw.look_fam = pk_scene_find_class(scene, "BP_LookPlayerCamera");
    if (g_sw.look_fam < 0) pk_logf("[SEARCH] BP_LookPlayerCamera nao esta na cena");
    else if (w) {
        /* o Plane do mapa nunca e desenhado como mesh: na busca vira quad (sw_look_fam_quad), fora dela nao existe */
        const float z0[3] = { 0.0f, 0.0f, 0.0f };
        pk_world_set_actor(w, scene->actors[g_sw.look_fam].id, z0, 1);
        pk_world_preload(w, PK_SEARCH_FAM_TEX);   /* sem travada ao entrar na busca */
    }
    {
        /* BP_DrinkBoard BeginPlay: SM_GodRays escondidos ate a prateleira descer */
        int db = pk_scene_find_class(scene, "BP_DrinkBoard");
        float z0[3] = { 0.0f, 0.0f, 0.0f };
        if (w && db >= 0) pk_world_set_actor_mesh(w, scene->actors[db].id, "SM_GodRays", z0, 1);
    }
    g_sw.board_t = PK_BOARD_SHOW_LEN;
    if (scene->ncams > 0) cam_from_matrix(cam, scene->cams[0].m);
    pk_logf("[PK] mundo carregado em %u ms", (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000));
    return w;
}

/* Sai do mapa (OpenLevel do titulo): solta o estado do jogo; cena, colisao e malhas ficam carregadas para a proxima
 * entrada (a carga leva ~13 s no Vita real) e os atores voltam a posicao do mapa */
/* StartChallengeFromTitle 0x144e0e010: save separado, dificuldade 1, 300 moedas, nivel 5 */
static void challenge_new(void)
{
    PkSave n;
    pk_run_challenge(&n, &g_save);
    save_write(&n, PK_SAVE_CHALLENGE);
    g_challenge = g_continue_mode = 1;
}

/* sai do desafio: volta o save normal. APROXIMACAO: finais, conquistas, recados e XP ganhos no desafio passam para ele */
static void challenge_leave(PkProgress *prog)
{
    PkSave c = g_save;
    if (!g_challenge) return;
    g_challenge = 0;
    if (save_load(&g_save, PK_SAVE_FILE) != 0) { pk_save_default(&g_save); return; }
    g_save.endings_mask |= c.endings_mask;
    g_save.tips_mask |= c.tips_mask;
    g_save.tips_seen |= c.tips_seen;
    g_save.reserved[PKR_ACHIEVEMENTS] |= c.reserved[PKR_ACHIEVEMENTS];
    if (c.total_xp > g_save.total_xp) g_save.total_xp = c.total_xp;
    prog->total_xp = g_save.total_xp;
    prog->difficulty = g_save.difficulty;
    save_write(&g_save, PK_SAVE_FILE);
}

/* memoria: com a VRAM cheia as texturas vao para o heap; quadrinhos e Flipbooks da Fam (2 a 4 MB cada) ficavam la ate fechar o
 * jogo e faltava espaco para o visual por nivel (Vita real, 2026-12-24: 95 de 128 MB em uso, 122 pedidos) */
#define MEM_HIGH (84u << 20)
static void mem_trim(PkWorld *w, uint32_t idle, const char *why)
{
    unsigned a = (unsigned)mallinfo().uordblks;
    int n = pk_uiw_trim(idle) + pk_world_trim(w, idle);
    if (n) pk_logf("[MEM] %s: %d texturas soltas, heap %u -> %u KB em uso", why, n, a >> 10, (unsigned)mallinfo().uordblks >> 10);
}

static void sw_leave(SearchWorld *w)
{
    mem_trim(w->world, 2, "saida da partida");
    pk_scenefx_reset(&w->sfx);
    w->puke.on = 0;
    pk_candles_set(&w->puke, -1);
    pk_check_close(&w->check);
    w->movie_pause = 0;
    w->drunk_gen = 0;
    memset(&w->part, 0, sizeof(w->part));   /* OpenLevel: outro PlayerCameraManager */
    static const float z0[3] = { 0.0f, 0.0f, 0.0f };
    pk_chobi_stop_voice(w->chobi);
    pk_chobi_stop_bgm(w->chobi, 0.0f);
    pk_chobi_free(w->chobi);
    if (w->world) pk_world_set_quads(w->world, w->wq, 0);
    if (w->mg) { pk_maingame_free(w->mg); free(w->mg); w->mg = NULL; }
    pk_help_free(&w->help);
    if (w->hud) { pk_hud_free(w->hud); free(w->hud); w->hud = NULL; }
    if (w->glass) { pk_glass_free(w->glass); free(w->glass); w->glass = NULL; }
    if (w->pre_mg) { pk_maingame_free(w->pre_mg); free(w->pre_mg); w->pre_mg = NULL; }
    if (w->pre_glass) { pk_glass_free(w->pre_glass); free(w->pre_glass); w->pre_glass = NULL; }
    w->prep = 0;
    for (int i = 0; i < w->nnum; i++) pk_texture_free(&w->num[i]);
    w->nnum = 0;
    w->glass_failed = 0;
    pk_flipbook_free(&w->fam_fb[0]);
    pk_flipbook_free(&w->fam_fb[1]);
    w->fam_fb_on = 0;
    sw_board_face(w, 0);
    memset(&w->board_pose, 0, sizeof(w->board_pose));
    w->board_shakes = w->frag_hidden = 0;
    memset(&w->liq, 0, sizeof(w->liq));
    memset(&w->part, 0, sizeof(w->part));
    if (w->world) pk_world_set_points(w->world, w->pts, 0);
    w->board_t = PK_BOARD_SHOW_LEN;
    w->board_dir = w->board_hidden = 0;
    sw_board_pose(w);
    int db = w->scene ? pk_scene_find_class(w->scene, "BP_DrinkBoard") : -1;
    if (w->world && db >= 0) {
        pk_world_set_actor_mesh(w->world, w->scene->actors[db].id, NULL, z0, 0);
        pk_world_set_actor_mesh(w->world, w->scene->actors[db].id, "SM_GodRays", z0, 1);
    }
    if (w->it) { pk_interact_free(w->it); free(w->it); w->it = NULL; }
    sw_soul_reset(w);
    w->keys_hidden = 0;
    w->keys_shown = w->paint_shown = -1;
    w->it_script = 0;
    w->nrab = w->pl_in_room = 0;
    w->rab_cur = -1;
    w->fov_over = 0.0f;
    w->full[0] = 0;
    w->lose_script = 0;
    sw_passage_block(w, 0);
    w->lvl_on = SW_L_OPENING;
    w->active = w->event_scene = w->main_game = w->mg_pending = w->search_phase = w->fam_hidden = w->look_loaded = 0;
    w->movie[0] = w->fam[0] = w->skill_movie[0] = w->guide[0] = 0;
    w->fam_done = w->skill_done = 0;
    w->phase = 0.0;
    memset(w->off, 0, sizeof(w->off));
    memset(w->off_to, 0, sizeof(w->off_to));
    w->off_t = w->off_dur = 0.0f;
    memset(w->vol_done, 0, sizeof(w->vol_done));
    pk_player_init(&w->pl);
}

/* idioma trocado com o mundo aberto: os widgets ja criados apontam para as strings antigas -> ficam guardadas ate a
 * volta ao titulo */
static PkText g_old_text[8];
static int g_nold_text;

static void old_text_free(void)
{
    for (int i = 0; i < g_nold_text; i++) pk_text_free(&g_old_text[i]);
    g_nold_text = 0;
}

/* textos e fontes do idioma; as faces antigas so saem depois que a GPU terminou de usar o atlas (pk_ui_fonts_changed) */
static PkUiFonts g_uifonts;
static void load_language(PkText *text, PkIoStore *ios, int lang)
{
    pk_text_load(text, ios, pk_settings_culture(lang));
    pk_trophyui_set_lang(lang);
    if (pk_uifonts_set_lang(&g_uifonts, pk_settings_culture(lang))) pk_ui_fonts_changed();
}

/* telas do mundo que estao abertas: textos no idioma novo (as mesmas de draw_world_ui) */
static void relang_world(const PkText *from, const PkText *to, PkWidgetSys *shared, PkChobi *c)
{
    PkWidgetSys *w[40];
    int n = 0, k = 0;
    PkMainGame *m = g_sw.mg;
    if (shared) w[n++] = shared;
    if (g_toast.ok) w[n++] = &g_toast.ws;
    if (g_sw.hud && g_sw.hud->ok) {
        w[n++] = &g_sw.hud->ws;
        for (int i = 0; i < 2; i++) if (g_sw.hud->bonus[i].used) w[n++] = &g_sw.hud->bonus[i].ws;
    }
    if (g_sw.it && g_sw.it->ui_ok) w[n++] = &g_sw.it->ws;
    if (g_sw.check.mode) w[n++] = &g_sw.check.ws;
    if (g_sw.help.dlg_on) w[n++] = &g_sw.help.dlg;
    if (m) {
        if (m->trick) {
            if (m->trick->has_frame) w[n++] = &m->trick->frame_ws;
            if (m->trick->has_run) w[n++] = &m->trick->run_ws;
            if (m->trick->has_ws) w[n++] = &m->trick->ws;
            if (pkt_coin_view(m)) w[n++] = (PkWidgetSys *)pkt_coin_view(m);
        }
        if (m->drink_res) w[n++] = &m->drink_res->ws;
        if (m->draw_card) w[n++] = &m->draw_card->ws;
        if (m->suggest_ui) w[n++] = &m->suggest_ui->ws;
        if (m->board_ui) w[n++] = &m->board_ui->ws;
        if (pk_ending_ws(m)) w[n++] = (PkWidgetSys *)pk_ending_ws(m);
        if (pk_growth_ws(m)) w[n++] = (PkWidgetSys *)pk_growth_ws(m);
        if (pk_growth_ok_ws(m)) w[n++] = (PkWidgetSys *)pk_growth_ok_ws(m);
    }
    if (c->comic) w[n++] = &c->comic->ws;
    if (c->choice) w[n++] = &c->choice->ws;
    if (c->list) w[n++] = &c->list->ws;
    if (c->tips) w[n++] = &c->tips->ws;
    if (c->msg) w[n++] = &c->msg->ws;
    if (c->cfm) w[n++] = &c->cfm->ws;
    if (c->sui && c->sui->dlg) w[n++] = c->sui->dlg;
    if (c->sui && c->sui->modal) w[n++] = c->sui->modal;
    for (int i = 0; i < n; i++) k += pk_widget_translate(w[i], from, to);
    pk_chobi_translate(c, from, to);
    pk_logf("[PK] idioma trocado no jogo: %d textos em %d telas", k, n);
}

/* Configuracoes -> Taxa de quadros: 60 = so o vsync; 30 = cada quadro fica pelo menos 2 vblanks na tela */
static void frame_swap(void)
{
    static int s_last;
    if (!g_bench.on && !g_tour.on && !g_debug_bench && g_user.v[PK_SET_FRAME_RATE] == 0)
        while ((unsigned)(sceDisplayGetVcount() - s_last) < 2u) sceDisplayWaitVblankStart();
    s_last = sceDisplayGetVcount();
    vglSwapBuffers(GL_FALSE);
    pk_msgscreen_release();
}

/* depois de suspender o aparelho o sistema pode voltar com os clocks menores: so sobe, nunca baixa (o usuario pode usar um plugin) */
static void clocks_check(void)
{
    const int a = scePowerGetArmClockFrequency(), g = scePowerGetGpuClockFrequency();
    if (scePowerGetGpuXbarClockFrequency() < 166) scePowerSetGpuXbarClockFrequency(166);
    if (a >= 444 && g >= 222) return;
    if (a < 444) scePowerSetArmClockFrequency(444);
    if (g < 222) scePowerSetGpuClockFrequency(222);
    static int s_n;
    if (s_n++ < 10) pk_logf("[PERF] clocks estavam em arm %d, gpu %d MHz; agora arm %d, gpu %d", a, g, scePowerGetArmClockFrequency(), scePowerGetGpuClockFrequency());
}

#define TOUR_REPORT PK_DATA_DIR "/relatorio_fps.txt"
#define TOUR_SHOTS  PK_DATA_DIR "/teste"
#define TOUR_SAVE   PK_DATA_DIR "/teste/save_teste.dat"
static uint32_t g_tour_files;
static int g_tour_stress, g_tour_quit;
static uint32_t tour_soul(const char *id)   /* FNV-1a do SoulID, como hash_id do pk_soul.c */
{
    uint32_t h = 2166136261u;
    for (; *id; id++) h = (h ^ (uint8_t)*id) * 16777619u;
    return h;
}

/* saves e configuracoes do jogador: o teste nao pode mexer neles */
static uint32_t tour_files_hash(void)
{
    static const char *const k[] = { PK_SAVE_FILE, PK_SAVE_CHALLENGE, PK_SETTINGS_FILE };
    uint32_t h = 2166136261u;
    for (int i = 0; i < 3; i++) {
        FILE *f = fopen(k[i], "rb");
        int c;
        if (f) { while ((c = fgetc(f)) != EOF) h = (h ^ (uint32_t)c) * 16777619u; fclose(f); }
        h = (h ^ (uint32_t)(f ? 256 : 257)) * 16777619u;
    }
    return h;
}

/* save inventado e gatilhos do piloto para o trecho atual; acabaram os trechos -> medicao detalhada do pk_bench */
static void tour_setup(PkProgress *prog)
{
    const PkTourSeg *sg = pk_tour_seg(&g_tour);
    PkSave n;
    g_challenge = g_after_retry = 0;
    memset(&g_retry, 0, sizeof(g_retry));
    pk_save_default(&n);
    g_debug_evt[0] = 0;
    g_debug_skip = g_debug_menu = g_debug_room = g_debug_help = 0;
    g_debug_pose[0] = g_debug_cards[0] = 0;
    g_debug_diff = 7;
    g_debug_cont = 1;
    g_has_save = 1;
    if (!sg) {
        g_tour.on = 0;
        g_debug_bench = 1;   /* antes de qualquer gravacao: save_write continua bloqueado */
        g_tour_quit = g_tour.npass < 2;   /* " uma": sem a medicao detalhada, fecha no fim deste quadro */
        pk_tour_out(&g_tour, tour_files_hash() == g_tour_files ? "arquivos do jogador (saves e configuracoes): intactos"
                                                               : "arquivos do jogador (saves e configuracoes): MUDARAM durante o teste");
        g_save = n;
        g_save.fam_won_once = 1;
        pk_logf("[BENCH] medicao: entrando na partida sozinho");
        return;
    }
    if (sg->level == 5) { pk_run_challenge(&g_save, &n); g_challenge = 1; }
    else { g_save = n; g_save.game_level = sg->level; g_save.fam_won_once = sg->kind != PK_TOUR_NEWGAME; }
    if (sg->kind == PK_TOUR_NEWGAME) { g_debug_cont = g_has_save = 0; g_debug_skip = 1; }
    if (sg->script) snprintf(g_debug_evt, sizeof(g_debug_evt), "%s", sg->script);
    if (sg->flags & PK_TF_MENU) g_debug_menu = 1;
    if (sg->flags & PK_TF_CARDS) snprintf(g_debug_cards, sizeof(g_debug_cards), "4,8,6,1@50@3@2");   /* mao @ alcool @ nivel @ medidor da regra */
    if (sg->flags & PK_TF_SEARCH) { g_save.srch_on = g_save.srch_win = 1; g_save.srch_left = 2; }
    if (sg->flags & PK_TF_SOUL) {   /* gramofone, quadro da esquerda e armadura; o SpotID e o indice */
        g_save.srch_left = 3;
        g_save.coins = 500;
        g_save.srch_soul[3] = tour_soul("SOULS_UNIQUE_SLOTH01");
        g_save.srch_soul[8] = tour_soul("SOULS_COMMON_BLESSED01");
        g_save.srch_soul[9] = tour_soul("SOULS_SPECIAL_SILVER01");
    }
    if (sg->flags & PK_TF_HELP) { g_debug_help = 1; g_save.bar_pending = 1; }
    if (sg->flags & PK_TF_KEY) g_save.keys_owned = g_save.keys_ever = 2;   /* ouro */
    if (sg->flags & PK_TF_DOOR) snprintf(g_debug_pose, sizeof(g_debug_pose), "-320,22,180,0/600,-115,0,0");   /* banheiro / entrada */
    if (sg->flags & PK_TF_ROOM) g_save.fam_in_room = g_debug_room = 1;
    prog->total_xp = g_save.total_xp;
    prog->difficulty = g_save.difficulty;
    pk_logf("[PASSEIO] %s, trecho %d de %d: %s", pk_tour_res(g_tour.pass), g_tour.seg + 1, pk_tour_count(), sg->name);
}

static int tour_phase(const PkChobi *c)
{
    const PkMainGame *m = g_sw.mg;
    if (c->comic) return PKT_COMIC;
    if (g_sw.main_game && m) {
        if (m->trick && (m->trick->has_ws || m->trick->has_run)) return PKT_CARDS;
        switch (m->state) {
        case PKM_START: case PKM_PLAY_DRINK: case PKM_SHUFFLE: return PKT_BOTTLES;
        case PKM_SELECT_TRICK: return PKT_CARDS;
        case PKM_SELECT_GLASS_PLAYER: case PKM_SELECT_GLASS_BARTENDER: return PKT_GLASS;
        case PKM_SELECTED_BOTH: return PKT_CHEER;
        case PKM_DRAW_CARD: case PKM_SUGGEST_RULES: return PKT_DRAW;
        case PKM_BUST_PLAYER: case PKM_BUST_BARTENDER: case PKM_BUST_BOTH: case PKM_GAME_OVER: return PKT_END;
        default: return PKT_SCENE;
        }
    }
    return g_sw.pl.control && !g_sw.it_script ? PKT_WALK : PKT_SCENE;
}

/* gravacao que falhou: aviso por 8 s por cima de tudo (o jogo segue) */
/* conquistas: lista (SELECT no titulo e no menu de pausa) e aviso, por cima de tudo */
static void trophy_draw(int hint, float hx, float hy)
{
    static uint64_t s_t;
    uint64_t now = sceKernelGetProcessTimeWide();
    float dt = s_t ? (float)(now - s_t) * 1e-6f : 0.0f;
    s_t = now;
    if (!g_uifonts.main.nfaces) return;
    if (hint) pk_trophyui_hint(&g_uifonts.main, hx, hy);
    pk_trophyui_draw(&g_uifonts.main, g_uifonts.head.nfaces ? &g_uifonts.head : &g_uifonts.main, dt);
}

static void trophy_input(const SceCtrlData *pad, unsigned pressed, const SceTouchData *td)
{
    static uint64_t s_t;
    uint64_t now = sceKernelGetProcessTimeWide();
    float dt = (float)(now - s_t) * 1e-6f;
    s_t = now;
    PkTrophyIn in = { 0 };
    in.up = (pressed & SCE_CTRL_UP) != 0;
    in.down = (pressed & SCE_CTRL_DOWN) != 0;
    in.left = (pressed & (SCE_CTRL_LEFT | SCE_CTRL_LTRIGGER)) != 0;
    in.right = (pressed & (SCE_CTRL_RIGHT | SCE_CTRL_RTRIGGER)) != 0;
    in.held = (pad->buttons & SCE_CTRL_DOWN) || pad->ly > 200 ? 1 : (pad->buttons & SCE_CTRL_UP) || pad->ly < 56 ? -1 : 0;
    in.close = (pressed & (SCE_CTRL_CIRCLE | SCE_CTRL_SELECT)) != 0;
    in.touch = td->reportNum > 0;
    if (in.touch) { in.tx = (float)td->report[0].x * 0.5f; in.ty = (float)td->report[0].y * 0.5f; }
    pk_trophyui_input(&in, dt > 0.1f ? 0.1f : dt);
    if (in.close) se_play("/Game/Bacchus/Audio/SE/ClickButton");
}

static void save_notice(void)
{
    static uint64_t s_until;
    uint64_t now = sceKernelGetProcessTimeWide();
    if (pk_saver_error()) s_until = now + 8000000;
    if (now >= s_until || !g_uifonts.main.nfaces) return;
    const char *t = !strncmp(pk_settings_culture(g_user.v[PK_SET_LANGUAGE]), "pt", 2)
        ? "Não foi possível gravar o progresso: confira o espaço livre no cartão de memória."
        : "Could not save your progress: check the free space on the memory card.";
    float px = pk_ui_points_to_px(24.0f), w = pk_ui_text_width(&g_uifonts.main, px, t);
    pk_ui_begin();
    pk_ui_rect(0, SCREEN_H - 40, SCREEN_W, 40, 0x000000D8u);
    pk_ui_text(&g_uifonts.main, px, (SCREEN_W - w) * 0.5f, SCREEN_H - 13, 0xFFD070FFu, t);
    pk_ui_end();
}

/* +foto: no Vita3K so le a tela com disable-surface-sync: false (tools/foto_vita3k.sh) */
static void photo_tick(void)
{
    static uint64_t s_next;
    static int s_n;
    uint64_t now = sceKernelGetProcessTimeWide();
    if (g_debug_photo <= 0.0f || now < s_next || s_n >= 60) return;
    if (g_debug_photo < 0.1f && !(g_sw.mg && g_sw.mg->trick && g_sw.mg->trick->has_run)) return;   /* +foto=0.05: so durante o video da carta */
    s_next = now + (uint64_t)(g_debug_photo * 1e6f);
    uint8_t *px = (uint8_t *)malloc(SCREEN_W * SCREEN_H * 4);
    char path[64];
    snprintf(path, sizeof(path), PK_DATA_DIR "/foto_%02d.ppm", s_n);
    FILE *f = px ? fopen(path, "wb") : NULL;
    if (f) {
        glFinish();
        glReadPixels(0, 0, SCREEN_W, SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, px);
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++) memmove(px + i * 3, px + i * 4, 3);
        fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
        fwrite(px, 3, SCREEN_W * SCREEN_H, f);
        fclose(f);
        pk_logf("[FOTO] %s", path);
        s_n++;
    }
    free(px);
}

/* --- teste automatico: o que nao aparece sozinho no log --- */
static void tour_photo(int k)
{
    uint8_t *px = (uint8_t *)malloc(SCREEN_W * SCREEN_H * 4), *q = px ? (uint8_t *)malloc(PK_QOI_MAX(SCREEN_W, SCREEN_H)) : NULL;
    if (q) {
        char path[80];
        glFinish();
        glReadPixels(0, 0, SCREEN_W, SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, px);
        int lo = 255, hi = 0, n = pk_qoi_encode(px, SCREEN_W, SCREEN_H, q);
        for (int i = 0; i < SCREEN_W * SCREEN_H; i += 37) { int v = px[i * 4 + 1]; if (v < lo) lo = v; if (v > hi) hi = v; }
        snprintf(path, sizeof(path), TOUR_SHOTS "/%s_%02d_%d.qoi", pk_tour_res(g_tour.pass), g_tour.seg + 1, k);
        FILE *f = fopen(path, "wb");
        int ok = f && fwrite(q, 1, (size_t)n, f) == (size_t)n;
        if (f) fclose(f);
        pk_logf("[TESTE] foto %s: %s", hi - lo > 40 ? "com imagem" : "lisa ou escura", ok ? path : "nao gravou");
    }
    free(q);
    free(px);
}

static void tour_mem(void)
{
    struct mallinfo mi = mallinfo();
    snprintf(g_tour.note, sizeof(g_tour.note), "   memoria: heap %u de 128 MB em uso, vram livre %u KB", (unsigned)mi.uordblks >> 20, (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10));   /* no Vita3K o numero da vram nao vale */
    pk_logf("[TESTE] memoria %s: %u MB", (unsigned)mi.uordblks > (100u << 20) ? "ALTA" : "no fim do trecho", (unsigned)mi.uordblks >> 20);
}

static int tour_title(PkWidgetSys *ws, const char *what)   /* 1 = o titulo da moldura esta na tela */
{
    PkWNode *r = pk_widget_find(ws, "HeadingRoot"), *t = r ? pk_widget_find_in(r, "HeadingTextBlock") : NULL;
    if (!t || r->vis == 1 || !t->text || !t->text[0]) return 0;
    pk_logf("[TESTE] titulo da moldura (%s): %s", what, t->text);
    return 1;
}

/* no fim de cada quadro do mundo, durante o teste */
static void tour_probe(PkChobi *c, PkWidgetSys *shared, PkGameMenu *gm, int menu_open)
{
    static int s_gen = -1, s_seen, s_shot, s_save;
    static float s_next;
    const PkTourSeg *sg = pk_tour_seg(&g_tour);
    if (!sg || !g_tour.entered) return;
    if (s_gen != g_tour.gen) { s_gen = g_tour.gen; s_seen = s_shot = s_save = 0; s_next = 10.0f; }
    if (!(s_seen & 1) && g_tour.t > 5.0f) {
        int w, h;
        pk_post_size(&w, &h);
        s_seen |= 1;
        pk_logf("[TESTE] cena %s: %dx%d", w == (g_tour.pass ? 960 : 720) ? "na resolucao pedida" : "em OUTRA resolucao", w, h);
    }
    if (!(s_seen & 2) && shared) {   /* legenda: SkewAmount 0,15 e halo do MI_FontGlow_Outline */
        PkWNode *n = pk_widget_find(shared, "TextBlock_1Line"), *n2 = pk_widget_find(shared, "TextBlock_2Line_0");
        for (int i = 0; i < 2; i++, n = n2)
            if (n && n->text && n->text[0] && n->skew > 0.1f && n->glow >= 1.0f && !(s_seen & 2)) {
                s_seen |= 2;
                pk_logf("[TESTE] legenda inclinada (%.2f) com contorno (%.1f)", (double)n->skew, (double)n->glow);
            }
    }
    if (!(s_seen & 4) && g_sw.mg && g_sw.mg->board_ui && c->text) {
        PkWNode *a = pk_widget_find(&g_sw.mg->board_ui->ws, "Score_Fam"), *b = pk_widget_find(&g_sw.mg->board_ui->ws, "Score_Player");
        a = a ? pk_widget_find_in(a, "TextBlock_Name") : NULL;
        b = b ? pk_widget_find_in(b, "TextBlock_Name") : NULL;
        const char *x = pk_text_get(c->text, "SYS_05BTN_BOARD_000"), *y = pk_text_get(c->text, "SYS_05BTN_BOARD_010");
        if (a && b && x && y && a->text && b->text) {
            s_seen |= 4;
            pk_logf("[TESTE] placar com %s: %s / %s", !strcmp(a->text, x) && !strcmp(b->text, y) ? "os nomes certos" : "nome errado", a->text, b->text);
        }
    }
    if (!(s_seen & 8) && g_sw.pl_in_room) { s_seen |= 8; pk_logf("[TESTE] dentro do quarto da Fam"); }
    if (!(s_seen & 16) && g_toast.st == 1) { s_seen |= 16; pk_logf("[TESTE] aviso de salvamento na tela"); }
    if (!(s_seen & 32) && pk_trophyui_is_open()) { s_seen |= 32; if (pk_trophyui_ready()) pk_logf("[TESTE] lista de conquistas aberta (pausa)"); }
    if (menu_open && !(s_seen & 64) && gm->tl_open && tour_title(&gm->tl.ws, "lista de truques")) s_seen |= 64;
    if (menu_open && !(s_seen & 128) && gm->set_open && tour_title(&gm->set.ws, "configuracoes")) s_seen |= 128;
    if ((sg->flags & (PK_TF_DOOR | PK_TF_KEY)) == PK_TF_DOOR && g_tour.t > 6.0f && s_save < 2) {
        /* gravacao de verdade, pela mesma thread do jogo, num arquivo so do teste */
        static PkSave s_sv;
        if (!s_save) {
            s_save = 1;
            s_sv = g_save;
            s_sv.coins = 777;
            s_sv.total_xp = 12345;
            s_sv.endings_mask = 0x2A;
            g_toast_base = pk_saver_done();
            g_toast_req = 1;
            pk_saver_write(&s_sv, TOUR_SAVE);
        } else if (g_tour.t > 12.0f) {
            PkSave r;
            s_save = 2;
            pk_saver_wait();
            int e = pk_save_load(&r, TOUR_SAVE), same = !e && r.coins == 777 && r.total_xp == 12345 && r.endings_mask == 0x2A &&
                    r.game_level == s_sv.game_level && r.srch_on == s_sv.srch_on && r.srch_left == s_sv.srch_left && !pk_saver_error();
            pk_logf("[TESTE] save de teste %s (%d)", same ? "gravado e relido igual" : "DIFERENTE do gravado", e);
            pk_save_delete(TOUR_SAVE);
        }
    }
    if (g_tour.t >= s_next) {
        s_next += sg->flags || sg->script ? 20.0f : 45.0f;
        tour_photo(s_shot++);
        g_tour.prev = 0;      /* a foto nao conta como travada */
        pk_hitch_reset();
    }
}

int main(void) {
    pk_log_init();
    pk_logf("[PK] PUKEY GODDESS VITA - boot");
    pk_msgscreen_install();   /* antes do vitaGL: sem o libshacccg ele nao liga */

    scePowerSetArmClockFrequency(444);
    scePowerSetGpuClockFrequency(222);
    if (scePowerGetGpuXbarClockFrequency() < 166) scePowerSetGpuXbarClockFrequency(166);   /* medido em 25/12 sem plugin: vinha em 111 */
    pk_logf("[PERF] clocks: arm %d, bus %d, gpu %d, xbar %d MHz", scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
            scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());

    /* O decodificador do AvPlayer no Vita real precisa de memoria fisicamente contigua (CDRAM/phycont):
     * com vglInit o vitaGL fica com toda a CDRAM e phycont e o player nunca fica ativo.
     * Limiares = memoria deixada livre em cada pool: RAM 16 MB, CDRAM 32 MB, phycont 16 MB. */
    /* os 128 KB padrao estouram com ~250 desenhos numa cena do GXM: era a queda do Vita3K no 1o quadro do "Novo jogo"
     * (leitura em 0x280 ou heap corrompido, conforme a rodada) */
    vglSetVDMBufferSize(512 * 1024);
    /* Memoria das janelas do sistema: com limiar 0 o vitaGL fica com ela toda e nem chama sceCommonDialogUpdate (vgl_mem_init, vgl_has_cdlg_support);
     * a janela dos trofeus era recusada com 0x800204C4. So fica livre na vez em que o conjunto precisa ser registrado */
    const int cdlg = pk_trophy_np_check() ? 64 * 1024 * 1024 : 0;   /* acima do total = o vitaGL nao pega nada */
    pk_look_dialog_free(cdlg != 0);
    vglInitWithCustomThreshold(0x800000, SCREEN_W, SCREEN_H, 16 * 1024 * 1024, 32 * 1024 * 1024,
                               16 * 1024 * 1024, cdlg, SCE_GXM_MULTISAMPLE_NONE);
    vglWaitVblankStart(GL_TRUE);
    if (pk_shlab_run()) { pk_log_flush(); sceKernelExitProcess(0); return 0; }
    pk_trophy_np_open();
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    glViewport(0, 0, SCREEN_W, SCREEN_H);

    PkIoStore ios, gios;
    PkSchema schema;
    PkScene scene;
    memset(&scene, 0, sizeof(scene));
    PkWorld *world = NULL;
    int have_ios = 0, have_schema = 0;
    int have_utoc = pk_ios_open(&ios, PK_UTOC) == 0;
    if (have_utoc && pk_ios_open(&gios, PK_GLOBAL_UTOC) == 0) {
        have_ios = 1;
        if (pk_pf_start(&ios) != 0) pk_logf("[PF] leitura adiantada desligada");
        g_sw.ios = &ios;
        pk_pf_texture_fn = pf_texture;
        pk_audio_init(&ios);   /* musica do titulo so entra no titulo */
        if (pk_schema_load(&schema, PK_SCHEMA, &gios) == 0) {
            have_schema = 1;
            /* mipmaps ligados por padrao; ux0:data/pukey/mips_off desliga (diagnostico) */
            pk_texture_swizzle_selftest();
            FILE *mf = fopen(PK_DATA_DIR "/diag", "rb");
            if (mf) { fclose(mf); g_diag = 1; }
            mf = fopen(PK_DATA_DIR "/mips_off", "rb");
            if (mf) fclose(mf);
            pk_world_enable_mips(mf == NULL);
        } else {
            pk_logf("[PK] sem schema: rode tools/convert_all.py --only schema e copie para %s", PK_SCHEMA);
            pk_msgscreen_fatal(PK_SCHEMA, PK_INST_CONV);
        }
    } else {
        pk_logf("[PK] sem dados do jogo: copie Content/Paks para %s", PK_PAKS_DIR);
        pk_msgscreen_fatal(have_utoc ? PK_GLOBAL_UTOC : PK_UTOC, PK_INST_PAKS);
    }

    /* UI (marco 5): Font_Main = Oswald-Medium (+ NotoSansSymbols), Font_Heading = NotoSerif-Black (faces padrao
     * dos CompositeFont do jogo para idiomas latinos). Textos pt-BR do proprio jogo. */
    static PkFont f_glyph;
    static PkUiFamily fam_glyph;   /* promptfont: icones de botao */
    PkText text;
    memset(&text, 0, sizeof(text));
    int ui_ok = pk_ui_init(SCREEN_W, SCREEN_H) == 0;
    if (ui_ok) {
        pk_uifonts_init(&g_uifonts, PK_PAK, PK_CONV_FONT);
        for (int i = 0; i < PK_LANG_COUNT; i++)
            pk_settings_set_lang_supported(i, pk_uifonts_available(&g_uifonts, pk_settings_culture(i)));
        if (pk_font_load(&f_glyph, "promptfont/promptfont", PK_PAK, PK_CONV_FONT) == 0) fam_glyph.faces[fam_glyph.nfaces++] = &f_glyph;
        pk_settings_load(&g_user, PK_SETTINGS_FILE);
        apply_user_audio(&g_user);
        pk_trophyui_init("app0:trophy.bin");
        int lang = g_user.v[PK_SET_LANGUAGE];
        if (!pk_settings_lang_supported(lang)) lang = PK_LANG_DEFAULT;
        if (have_ios) load_language(&text, &ios, lang);
        pk_logf("[PK] idioma %s, volumes %d/%d/%d/%d", pk_settings_culture(lang), g_user.v[PK_SET_VOL_MASTER],
                g_user.v[PK_SET_VOL_BGM], g_user.v[PK_SET_VOL_SE], g_user.v[PK_SET_VOL_VOICE]);
    }
    /* tela de titulo (WB_Title): arvore UMG lida dos pacotes, layout como o Slate */
    static PkWidgetSys wsys, bsys;
    int title = 0, boot = 0, focus = 0;   /* boot: 1 aviso, 2 video do logo */
    /* progresso do jogador (tabela de niveis) e dialogo de dificuldade ("Novo jogo" sem save) */
    static PkProgress progress;
    static PkDifficultyDlg diff_dlg;
    int diff_open = 0;
    /* confirmacao Sim/Nao (WB_Setting_Confirm): "Sair" e "Novo jogo" com save */
    static PkConfirmDlg conf_dlg;
    int conf_open = 0, quitting = 0, cred_open = 0;
    static PkCredits cred;
    /* configuracoes (BCS_UserSettingsSubsystem::OpenSettingMenu -> WB_Setting) */
    static PkSettingsMenu set_menu;
    int set_open = 0;
    /* menu de pausa (WB_GameMenu) */
    static PkGameMenu gmenu;
    int menu_open = 0, menu_n = 0;
    float menu_can_t = 0.0f, menu_closed_t = 1.0f, menu_dbg_t = 0.0f;
    float quit_t = 0.0f;
    if (have_schema) pk_progress_load(&progress, &schema, &ios);
    g_prog_ptr = &progress;
    if (save_load(&g_save, PK_SAVE_FILE) == 0) {
        g_has_save = 1;
        progress.total_xp = g_save.total_xp;
        progress.difficulty = g_save.difficulty;
        pk_logf("[SAVE] carregado de %s (lv=%d rodada=%d xp=%d moedas=%d)", PK_SAVE_FILE,
                g_save.game_level, g_save.cleared_round + 1, g_save.total_xp, g_save.coins);
    } else {
        pk_save_default(&g_save);
    }
    /* ChobiScript: falas da Fam no titulo (o texto vai para os WB_MainGame_DialogueText do titulo e do menu) */
    /* no heap: relocacoes MOVW/MOVT com deslocamento grande dentro de um static enorme derrubam o vita-elf-create */
    PkChobi *chobi = (PkChobi *)calloc(1, sizeof(PkChobi));
    if (!chobi) { pk_logf("[PK] sem memoria para o ChobiScript"); pk_log_flush(); sceKernelExitProcess(0); }
    PkChobiAudio chobi_audio = { NULL, chobi_play, chobi_playing, chobi_set_volume, chobi_stop, chobi_play_from, chobi_voice_effect };
    pk_chobi_init(chobi, &schema, &ios, &text, &chobi_audio);
    chobi->bgm_base = PK_BGM_BASE;
    pk_player_init(&g_sw.pl);
    {
        PkChobiWorld cw = { &g_sw, sw_warp, sw_control, sw_search_mode, sw_sub_level, sw_input_guide, sw_main_game,
                            sw_camera_offset, sw_board, sw_movie, sw_fam_anim, sw_fam_flipbook, sw_fam_done, sw_ctx_get,
                            sw_ctx_set, sw_glass_add, sw_glass_select_begin, sw_glass_selected, sw_glass_remove_all,
                            sw_search_fam, sw_search_active, sw_player_place, sw_fullscreen, sw_fullscreen_done,
                            sw_call_function, sw_soul_text, sw_soul_result, sw_key_display,
                            sw_glass_label, sw_board_face, sw_camera_fov,
                            sw_camera_fx, sw_script_ext };
        g_sw.board = g_sw.rab_cur = g_sw.paint_shown = -1;
        g_sw.chobi = chobi;
        pk_chobi_set_world(chobi, &cw);
    }
    PkWidgetSys *shared_ui = NULL;   /* WB_SharedDialogue (fala no mundo) */
    int newgame = 0;            /* sequencia "Start New Game" rodando */
    float newgame_t = 0.0f;
    static UiAnim title_fadev2, frame_fadeout;
    PkWHost ui_host = { 0 };
    static PkWAnim notice_anim;
    int notice_ok = 0, notice_held = 0, notice_started = 0;
    float notice_t = 0.0f;
    if (ui_ok && have_schema && g_uifonts.main.nfaces) {
        pk_texture_small_open(PK_DATA_DIR "/conv/smalltex.bin");
        pk_texture_lz_open(PK_DATA_DIR "/conv/texlz.bin");
        if (!pk_texture_lz_on()) pk_texture_lz_open(PK_DATA_DIR "/texlz.bin");   /* teste, sem mexer em conv/ */
        int um = pk_uimask_open(PK_DATA_DIR "/conv/uimask.bin");
        if (um < 0) um = pk_uimask_open(PK_DATA_DIR "/uimask.bin");   /* teste, sem mexer em conv/ */
        if (um > 0) pk_logf("[UIW] partes visiveis de %d texturas (uimask.bin)", um);
        else pk_logf("[UIW] sem conv/uimask.bin (%d): molduras e maos desenhadas inteiras (mais lento)", um);
        pk_look_reserve();
        pk_uiw_init(&ios, &g_uifonts.main, &g_uifonts.head);
        pk_uiw_set_glyph_family(&fam_glyph);
        PkWHost host = pk_uiw_host();
        ui_host = host;
        pk_chobi_set_ui_host(chobi, &host);
        pk_widget_init(&wsys, &schema, &ios, &text, &host);
        uint64_t tw = sceKernelGetProcessTimeWide();
        if (pk_widget_load(&wsys, PK_TITLE_UI) == 0) {
            title = 1;
            title_focus(&wsys, focus);
            if (pk_chobi_add_view(chobi, &wsys) != 0) pk_logf("[PK] titulo sem WB_MainGame_DialogueText");
            pk_logf("[PK] titulo: %d widgets, %d comandos de desenho, %u ms", wsys.nnodes, wsys.ndraws,
                    (unsigned)((sceKernelGetProcessTimeWide() - tw) / 1000));
            pk_widget_init(&bsys, &schema, &ios, &text, &host);
            if (pk_widget_load(&bsys, PK_BOOT_UI) == 0) {
                /* fase 1: aviso (animacao Start); o SkipButton so aparece no video do logo */
                notice_ok = pk_widget_anim_load(&bsys, "Start", &notice_anim) == 0;
                PkWNode *b = pk_widget_find(&bsys, "SkipButton");
                if (b) b->vis = 1;
                pk_widget_anim_apply(&notice_anim, 0.0f);
                pk_widget_layout(&bsys, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
                boot = notice_ok ? 1 : 2;
                /* diagnostico (Vita3K nao aperta botoes): ux0:data/pukey/debug_diff pula a abertura e abre a
                 * escolha de dificuldade; o conteudo "hard" seleciona o card Dificil */
                FILE *dbg = fopen(PK_DATA_DIR "/debug_diff", "rb");
                if (dbg) {
                    char m[480] = "";
                    size_t k = fread(m, 1, sizeof(m) - 1, dbg);
                    m[k] = 0;
                    fclose(dbg);
                    m[strcspn(m, "\r\n")] = 0;
                    g_debug_sevt = !strncmp(m, "sevt ", 5);
                    if (g_debug_sevt) snprintf(g_debug_evt, sizeof(g_debug_evt), "%.199s", m + 5);
                    if (!strncmp(m, "evt ", 4)) snprintf(g_debug_evt, sizeof(g_debug_evt), "%.199s", m + 4);
                    g_debug_menu = !strncmp(m, "menu", 4);
                    g_debug_nega = strstr(m, "+nega") != NULL;
                    g_debug_door = strstr(m, "+porta") != NULL;
                    g_debug_skip = strstr(m, "+pula") != NULL;
                    g_debug_tilt = strstr(m, "+tilt") != NULL;
                    g_debug_mouth = strstr(m, "+boca") != NULL;
                    g_debug_slow = strstr(m, "+pula6") != NULL;
                    g_debug_lang = strstr(m, "+idioma") != NULL;
                    g_debug_trophy = !strncmp(m, "trof", 4) ? 1 : strstr(m, "+trofeu") ? 2 : 0;
                    g_debug_pause = strstr(m, "+pausa") ? strstr(m, "+pausa4") ? 2 : 1 : 0;   /* 4: na 4a vez volta ao titulo */
                    g_debug_ch = strstr(m, "+desafio") != NULL;
                    if (strstr(m, "+foto=")) g_debug_photo = (float)atof(strstr(m, "+foto=") + 6);
                    g_debug_again = strstr(m, "+denovo") != NULL;
                    g_debug_room = strstr(m, "+quarto") != NULL;
                    if (strstr(m, "+cartas=")) snprintf(g_debug_cards, sizeof(g_debug_cards), "%.47s", strstr(m, "+cartas=") + 8);
                    if (strstr(m, "+pose=")) snprintf(g_debug_pose, sizeof(g_debug_pose), "%.255s", strstr(m, "+pose=") + 6);
                    g_debug_evt[strcspn(g_debug_evt, " ")] = 0;
                    g_debug_cont = g_debug_evt[0] || g_debug_menu || !strncmp(m, "cont", 4);
                    g_debug_diff = g_debug_cont ? 7 : !strncmp(m, "hard", 4) ? 2 : !strncmp(m, "exit", 4) ? 3 : !strncmp(m, "quit", 4) ? 4 : !strncmp(m, "sett", 4) ? 5 : !strncmp(m, "lang", 4) ? 6 : !strncmp(m, "newg", 4) ? 7 : 1;
                    g_debug_title = !strncmp(m, "cred", 4) ? 1 : !strncmp(m, "dele", 4) ? 2 : !strncmp(m, "webx", 4) ? 3 : 0;
                    if (g_debug_title || g_debug_trophy == 1) g_debug_diff = 0;
                    g_debug_help = strstr(m, "+ajuda") != NULL;
                    boot = 0;
                    pk_logf("[PK] diagnostico: abrindo a escolha de dificuldade (%s)", m);
                }
                FILE *bf = fopen(PK_DATA_DIR "/bench", "rb");
                if (bf) {
                    fclose(bf);
                    sceIoRemove(PK_DATA_DIR "/bench");
                    g_debug_bench = g_debug_cont = 1;
                    g_debug_diff = 7;
                    boot = 0;
                    pk_logf("[BENCH] medicao: entrando na partida sozinho");
                }
                FILE *tf = fopen(PK_DATA_DIR "/passeio", "rb");
                if (tf) {
                    char m[64] = "";
                    m[fread(m, 1, sizeof(m) - 1, tf)] = 0;
                    fclose(tf);
                    sceIoRemove(PK_DATA_DIR "/passeio");
                    sceIoMkdir(TOUR_SHOTS, 0777);
                    g_tour_files = tour_files_hash();
                    pk_tour_begin(&g_tour, TOUR_REPORT, m);
                    g_tour_stress = strstr(m, "solta") != NULL;
                    g_bench_report = TOUR_REPORT;
                    tour_setup(&progress);
                    boot = 0;
                }
                if (!notice_ok) pk_logf("[UNIMPLEMENTED] aviso inicial sem animacao: indo direto ao video do logo");
            }
        }
    }

    if (!title) {   /* os arquivos abrem mas nao servem (copia estragada, conversao de outra versao) */
        if (!ui_ok || !g_uifonts.main.nfaces) pk_msgscreen_fatal(PK_CONV_FONT, PK_INST_CONV);
        pk_msgscreen_fatal(PK_PAKS_DIR "PUKEY_GODDESS_SHOT_TRICK-Windows.ucas", PK_INST_PAKS);
    }

    /* Fam = video com chroma key num plano do mapa (MI_Fam_Movie); a escolha do clipe vira logica no marco 6 */
    int video_ok = pk_video_init() == 0;
    pk_video_set_sync(1);   /* telas de UI: tela cheia, tearing visivel; no mundo desliga (custo de GPU) */
    const char *video_path = boot == 1 ? PK_NOTICE_FAM : boot == 2 ? PK_BOOT_MOVIE : title ? PK_TITLE_MOVIE : PK_FAM_STANDBY;
    int video_loop = boot != 2;
    int bgm_voice = -1;
    if (!boot && title) bgm_voice = pk_audio_play_bus(PK_TITLE_BGM, PK_BGM_BASE, 1, PK_AUDIO_BUS_BGM);
    uint64_t ui_t_prev = sceKernelGetProcessTimeWide();

    FreeCam cam = { { 0.0f, 0.0f, 160.0f }, 0.0f, -90.0f };
    int cam_idx = 0;
    /* o mundo (12,8 s no Vita real) so carrega ao entrar no jogo; sem tela de titulo, carrega ja */
    if (have_schema && !title) world = load_world(&ios, &schema, &scene, &cam);

    /* conquistas: registro do aparelho, o que os saves antigos ja provam e o conjunto do sistema (pk_trophy_np.h) */
    pk_trophy_open(PK_TROPHY_FILE);
    pk_trophy_enable(!g_tour.on && !g_debug_bench);
    if (!g_tour.on && !g_debug_bench) {
        PkSave cs;
        if (g_has_save) pk_trophy_from_save(&g_save);
        if (save_load(&cs, PK_SAVE_CHALLENGE) == 0) pk_trophy_from_save(&cs);
    }
    pk_trophy_np_start();

    if (have_schema) pk_logf("[PF] partida: %d pacotes na fila", pk_pf_main_game());
    if (world) { pk_world_prefetch_light(world); sw_prefetch(0); }
    pk_logf("[PK] main loop (START+SELECT sai; L/R troca camera; analogicos movem)");
    unsigned frame = 0, old_buttons = 0, fps_frames = 0, old_touch = 0;
    int touched = 0, lighting = 1, video_retries = 0, mip_only0 = 0;
    int mip_chains = world ? pk_world_mip_debug(world, 0) : 0;
    unsigned video_t0 = 0;
    int video_gen = 0;   /* g_sw.fam_gen do video da Fam aberto */
    uint64_t fps_t0 = sceKernelGetProcessTimeWide(), draw_us_sum = 0;
    for (;;) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if ((pad.buttons & SCE_CTRL_START) && (pad.buttons & SCE_CTRL_SELECT)) break;
        pk_watch_beat();
        PK_AT("entrada e logica");
        if (g_tour.on || g_debug_bench) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);   /* sem botoes o aparelho dormiria */
        /* quadro longo (carga em partes): um toque curto podia comecar e acabar entre dois quadros -> le tambem as amostras
         * do meio (16 = ~0,27 s). Depois de uma carga grande (> 0,6 s) nao: seriam toques de outra tela */
        static uint64_t s_in_t;
        uint64_t in_now = sceKernelGetProcessTimeWide();
        int in_mid = in_now - s_in_t > 25000 && in_now - s_in_t < 600000;
        s_in_t = in_now;
        static uint64_t s_pad_ts;
        unsigned pressed = 0, in_prev = old_buttons;
        if (in_mid) {
            SceCtrlData ps[16];
            memset(ps, 0, sizeof(ps));
            int n = sceCtrlPeekBufferPositive(0, ps, 16);
            int rev = n > 1 && ps[0].timeStamp > ps[n - 1].timeStamp;
            for (int i = 0; i < n && i < 16; i++) {
                const SceCtrlData *s = &ps[rev ? n - 1 - i : i];
                if (s->timeStamp <= s_pad_ts || s->timeStamp > pad.timeStamp) continue;
                pressed |= s->buttons & ~in_prev;
                in_prev = s->buttons;
            }
        }
        s_pad_ts = pad.timeStamp;
        pressed |= pad.buttons & ~in_prev;
        /* toque frontal (1920x1088) -> espaco da UI (1920x1080); tap = dedo novo na tela */
        SceTouchData td;
        memset(&td, 0, sizeof(td));
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1);
        static uint64_t s_td_ts;
        SceTouchData tn = td;
        if (in_mid && !td.reportNum && !old_touch) {   /* idem para o toque na tela */
            SceTouchData ts[16];
            memset(ts, 0, sizeof(ts));
            int n = sceTouchPeek(SCE_TOUCH_PORT_FRONT, ts, 16);
            for (int i = 0; i < n && i < 16; i++)
                if (ts[i].reportNum && ts[i].timeStamp > s_td_ts && ts[i].timeStamp <= tn.timeStamp) td = ts[i];
        }
        s_td_ts = tn.timeStamp;
        int tap = td.reportNum > 0 && old_touch == 0;
        old_touch = tn.reportNum;
        float tap_x = tap ? (float)td.report[0].x : -1.0f;
        float tap_y = tap ? (float)td.report[0].y * (float)PK_W_LAYOUT_H / 1088.0f : -1.0f;
        if (g_debug_trophy == 1 && title && !boot) {
            if (frame == 200) pk_trophy_unlock(1);
            if (frame == 600) { pk_trophy_unlock(5); pk_trophy_unlock(20); }
            if (frame == 1500) pressed |= SCE_CTRL_SELECT;
            if (frame == 1900 || frame == 2100) pressed |= SCE_CTRL_RIGHT;
            if (frame == 2400) pressed |= SCE_CTRL_CIRCLE;
        }
        if (g_tour.on && title && !boot && g_debug_menu && !newgame) {
            /* teste: telas do titulo antes de entrar (uma tecla a cada 0,9 s). C/K/N = foco em Configuracoes/Creditos/Novo jogo, s = conquistas */
            static const char k_ts[] = "..C.x...R..R..o....K..x....R..o...N..x....o...s...r..d..o....";
            static int s_g = -1, s_i, s_f;
            if (s_g != g_tour.gen) { s_g = g_tour.gen; s_i = s_f = 0; }
            if (s_i < (int)sizeof(k_ts) - 1) {
                if (frame > 40) frame = 40;   /* o piloto so aperta "Continuar" no quadro 45 */
                if (++s_f >= 54) {
                    char k = k_ts[s_i++];
                    s_f = 0;
                    if (k == 'C' || k == 'K' || k == 'N') { focus = k == 'C' ? 2 : k == 'K' ? 5 : 0; title_focus(&wsys, focus); }
                    pressed |= k == 'x' ? SCE_CTRL_CROSS : k == 'o' ? SCE_CTRL_CIRCLE : k == 'R' ? SCE_CTRL_RTRIGGER : k == 's' ? SCE_CTRL_SELECT
                             : k == 'r' ? SCE_CTRL_RIGHT : k == 'd' ? SCE_CTRL_DOWN : 0;
                    if (set_open && k == 'R') { pk_logf("[TESTE] configuracoes abertas no titulo"); tour_title(&set_menu.ws, "configuracoes"); }
                    if (cred_open && k == 'R') tour_title(&cred.ws, "creditos");
                    if (pk_trophyui_is_open() && k == 'r' && pk_trophyui_ready()) pk_logf("[TESTE] lista de conquistas aberta (titulo)");
                }
            }
        }
        if (pk_trophyui_is_open()) {
            trophy_input(&pad, pressed, &tn);
            pressed = 0;
            tap = 0;
        }
        if (boot || title) {
            int video_end = 0;
            /* menu do titulo: D-pad navega (pula desabilitados), X confirma (so "Novo jogo" leva ao mundo) */
            if (g_debug_diff == 4 && conf_open && frame == 55) pressed |= SCE_CTRL_CROSS;   /* Sim */
            if (g_debug_diff == 7 && conf_open && frame == 50) pressed |= SCE_CTRL_DOWN;    /* Novo jogo com save: Sim */
            if (g_debug_diff == 7 && conf_open && frame == 55) pressed |= SCE_CTRL_CROSS;
            if (g_debug_cont && title && !boot && frame == 44) { focus = g_debug_ch ? 4 : 1; g_has_save = 1; title_focus(&wsys, focus); }
            if (g_debug_diff == 7 && diff_open && (frame == 60 || frame == 70)) pressed |= SCE_CTRL_CROSS;   /* card -> Sim -> confirma */
            if ((g_debug_diff == 5 || g_debug_diff == 6) && title && !boot && !set_open && (frame == 40 || (frame == 42 && focus == 1))) pressed |= SCE_CTRL_DOWN;   /* -> Config. */
            if (g_debug_diff == 6) {   /* idioma: aba Idioma (L), English (X), Voltar (O) -> Sim */
                if (set_open && frame == 50) pressed |= SCE_CTRL_LTRIGGER;
                if (set_open && frame == 60) pressed |= SCE_CTRL_CROSS;
                if (set_open && frame == 65) pressed |= SCE_CTRL_CIRCLE;
                if (set_open && frame == 70) pressed |= SCE_CTRL_DOWN;
                if (set_open && frame == 75) pressed |= SCE_CTRL_CROSS;
            }
            if (g_debug_diff >= 3 && g_debug_diff <= 4 && title && !boot && !conf_open && frame == 40) pressed |= SCE_CTRL_UP;  /* -> Sair */
            if (g_debug_diff && title && !boot && !diff_open && !conf_open && !set_open && frame == 45) {
                pressed |= SCE_CTRL_CROSS;   /* botao com foco */
            }
            if (g_debug_diff >= 2 && g_debug_diff <= 5 && (diff_open || conf_open || set_open) && frame == 50)
                pressed |= SCE_CTRL_DOWN;
            if (g_debug_diff == 5 && set_open && frame == 55) pressed |= SCE_CTRL_RIGHT;   /* muda o valor */
            if (g_debug_title && title && !boot) {
                if (frame == 40) { focus = g_debug_title == 1 ? 5 : g_debug_title == 2 ? 6 : 7; title_focus(&wsys, focus); }
                if (frame == 45 || (g_debug_title >= 2 && conf_open && frame == 460)) pressed |= SCE_CTRL_CROSS;
                if (g_debug_title == 3 && !conf_open && !set_open && frame == 700) { focus = 2; title_focus(&wsys, focus); pressed |= SCE_CTRL_CROSS; }   /* Configuracoes: desfoque */
                if (g_debug_title >= 2 && conf_open && frame == 300) pressed |= SCE_CTRL_DOWN;
                if (cred_open && frame == 900) pressed |= SCE_CTRL_CIRCLE;
            }
            int title_ok = title && !boot && !diff_open && !cred_open && !conf_open && !set_open && !quitting && !newgame && !chobi->list;   /* titulo por tras: sem entrada */
            int new_game_go = 0;
            if (title_ok && !pk_trophyui_is_open() && (pressed & SCE_CTRL_SELECT) && pk_trophyui_open() == 0) {
                pressed = 0;
                tap = 0;
            }
            if (diff_open) {
                int dir = (pressed & SCE_CTRL_UP) ? 1 : (pressed & SCE_CTRL_DOWN) ? 2 : (pressed & SCE_CTRL_LEFT) ? 3
                        : (pressed & SCE_CTRL_RIGHT) ? 4 : 0;
                int r = pk_difficulty_input(&diff_dlg, dir, (pressed & SCE_CTRL_CROSS) != 0,
                                            (pressed & SCE_CTRL_CIRCLE) != 0, tap, tap_x, tap_y);
                if (r != PK_DLG_NONE) {
                    pk_logf("[PK] dificuldade: %s", r == PK_DLG_CONFIRM ? (diff_dlg.selected ? "Dificil" : "Normal")
                                                                        : "cancelada");
                    if (r == PK_DLG_CONFIRM) {
                        progress.difficulty = diff_dlg.selected;   /* StartNewGameWithDifficulty */
                        new_game_go = 1;
                    }
                    pk_difficulty_close(&diff_dlg);
                    diff_open = 0;
                }
                pressed = 0;
                tap = 0;
            }
            if (cred_open) {
                float ax = (pad.buttons & SCE_CTRL_DOWN) ? 1.0f : (pad.buttons & SCE_CTRL_UP) ? -1.0f : 0.0f;
                ax += stick(pad.ly) + stick(pad.ry);
                if (g_debug_title == 1 && frame > 300) ax = 1.0f;
                ax = ax > 1.0f ? 1.0f : ax < -1.0f ? -1.0f : ax;
                float cdt = (float)(sceKernelGetProcessTimeWide() - ui_t_prev) * 1e-6f;
                if (pk_credits_input(&cred, cdt > 0.1f ? 0.1f : cdt, ax,
                                     (pressed & SCE_CTRL_RTRIGGER) ? 1 : (pressed & SCE_CTRL_LTRIGGER) ? -1 : 0,
                                     (pressed & (SCE_CTRL_CIRCLE | SCE_CTRL_CROSS)) != 0, tap, td.reportNum > 0,
                                     (float)td.report[0].x, (float)td.report[0].y * (float)PK_W_LAYOUT_H / 1088.0f)) {
                    pk_credits_close(&cred);
                    cred_open = 0;
                    pk_audio_play(PK_SE_CLICK, 1.0f, 0);
                }
                pressed = 0;
                tap = 0;
            }
            if (conf_open) {
                int dir = (pressed & SCE_CTRL_UP) ? 1 : (pressed & SCE_CTRL_DOWN) ? 2 : 0;
                int r = pk_confirm_input(&conf_dlg, 1.0f / 60.0f, dir, (pressed & SCE_CTRL_CROSS) != 0,
                                         (pressed & SCE_CTRL_CIRCLE) != 0, tap, tap_x, tap_y);
                if (r != PK_DLG_NONE) {
                    /* OnConfirmDialogResult(RequestId, bConfirmed) do WB_Title */
                    pk_logf("[PK] confirmacao '%s': %s", conf_dlg.request, r == PK_DLG_CONFIRM ? "sim" : "nao");
                    if (!strcmp(conf_dlg.request, "Web") && r == PK_DLG_CONFIRM && focus >= N_TITLE_WEB) open_browser(k_title_web[focus - N_TITLE_WEB].url);
                    int is_exit = !strcmp(conf_dlg.request, "Exit"), is_new = !strcmp(conf_dlg.request, "NewGame"),
                        is_chal = !strcmp(conf_dlg.request, "Challenge"), is_del = !strcmp(conf_dlg.request, "DeleteSaveData");
                    pk_confirm_close(&conf_dlg);
                    conf_open = 0;
                    if (r == PK_DLG_CONFIRM && is_exit) {
                        /* "Start Quit": StopAllBGM(3,0) + WB_Common_Frame FadeOut + CS_Title_Exit -> (OnCompleted)
                         * QuitGame */
                        quitting = 1;
                        quit_t = 0.0f;
                        frame_fadeout.ok = pk_widget_anim_load_in(&wsys, PK_FRAME_UI, pk_widget_find(&wsys, "WB_Common_Frame"),
                                                                  "FadeOut", &frame_fadeout.a) == 0;
                        ui_anim_start(&frame_fadeout, 1.0f);
                        if (pk_chobi_run(chobi, PK_CS_EXIT) != 0) pk_logf("[PK] CS_Title_Exit nao carregou");
                    } else if (r == PK_DLG_CONFIRM && is_del) {
                        /* "Clear SaveData" -> DeleteSaveData 0x144e09660: apaga o save normal e o do desafio e zera o progresso.
                         * O original tambem esquece o idioma (DeleteSavedLanguage); aqui as configuracoes ficam (ESCOLHA do port) */
                        pk_saver_wait();
                        pk_save_delete(PK_SAVE_FILE);
                        pk_save_delete(PK_SAVE_CHALLENGE);
                        PkSave left;
                        g_has_save = save_load(&left, PK_SAVE_FILE) == 0;
                        if (!g_has_save) {
                            pk_save_default(&g_save);
                            progress.total_xp = g_save.total_xp;
                        }
                        pk_logf("[SAVE] dados salvos excluidos%s",
                                g_has_save ? ": FALHOU, o save continua" : "");
                        title_focus(&wsys, focus);
                        pk_audio_play("PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/SE/ClickButton_Important.uasset", 1.0f, 0);
                    } else if (r == PK_DLG_CONFIRM && is_chal) {
                        challenge_new();
                        new_game_go = 1;
                    } else if (r == PK_DLG_CONFIRM && is_new) {
                        if (pk_difficulty_open(&diff_dlg, &schema, &ios, &text, &ui_host, &progress) == 0) diff_open = 1;
                    }
                }
                pressed = 0;
                tap = 0;
            }
            if (set_open) {
                int dir = (pressed & SCE_CTRL_UP) ? 1 : (pressed & SCE_CTRL_DOWN) ? 2 : (pressed & SCE_CTRL_LEFT) ? 3
                        : (pressed & SCE_CTRL_RIGHT) ? 4 : 0;
                int tdir = (pressed & SCE_CTRL_LTRIGGER) ? -1 : (pressed & SCE_CTRL_RTRIGGER) ? 1 : 0;
                int r = pk_settings_menu_input(&set_menu, 1.0f / 60.0f, dir, tdir, (pressed & SCE_CTRL_CROSS) != 0,
                                               (pressed & SCE_CTRL_CIRCLE) != 0, tap, tap_x, tap_y);
                if (r != PK_SETMENU_NONE) {
                    int lang_changed = set_menu.cur.v[PK_SET_LANGUAGE] != g_user.v[PK_SET_LANGUAGE];
                    if (memcmp(&set_menu.cur, &g_user, sizeof(g_user)) != 0) {
                        g_user = set_menu.cur;
                        if (!g_tour.on) pk_settings_save(&g_user, PK_SETTINGS_FILE);
                        apply_user_audio(&g_user);
                        pk_logf("[PK] configuracoes aplicadas (idioma %s)", pk_settings_culture(g_user.v[PK_SET_LANGUAGE]));
                    }
                    int reopen = r == PK_SETMENU_APPLIED;
                    if (r == PK_SETMENU_CLOSED || lang_changed) {
                        pk_chobi_remove_view(chobi, &set_menu.ws);
                        pk_settings_menu_close(&set_menu);
                        set_open = 0;
                    }
                    if (lang_changed) {
                        /* textos ficam no PkText: recarrega o idioma e remonta o titulo (e o menu, se ficou aberto) */
                        pk_chobi_abort(chobi);
                        pk_chobi_remove_view(chobi, &wsys);
                        pk_widget_free(&wsys);
                        pk_text_free(&text);
                        load_language(&text, &ios, g_user.v[PK_SET_LANGUAGE]);
                        pk_chobi_set_text(chobi, &text);
                        pk_widget_init(&wsys, &schema, &ios, &text, &ui_host);
                        if (pk_widget_load(&wsys, PK_TITLE_UI) == 0) {
                            title_focus(&wsys, focus);
                            pk_chobi_add_view(chobi, &wsys);
                        }
                        if (reopen && pk_settings_menu_open(&set_menu, &schema, &ios, &text, &ui_host, &g_user, 2) == 0) {
                            set_open = 1;
                            pk_chobi_add_view(chobi, &set_menu.ws);
                        }
                    }
                }
                pressed = 0;
                tap = 0;
            }
            if (title && chobi->list) {   /* desafio com save: WB_ChoiseSimple [Continuar, Novo jogo]; O fecha */
                int r = pk_chobi_list_poll(chobi);
                if (r == 1) { new_game_go = 1; g_continue_mode = 1; g_challenge = 1; }
                else if (r == 2) {
                    if (pk_confirm_open(&conf_dlg, &schema, &ios, &text, &ui_host, "SYS_05BTN_TTL_081", "Challenge") == 0) {
                        conf_open = 1;
                        pk_audio_play(PK_SE_OPEN_DIALOG, 1.0f, 0);
                    }
                } else if (pressed & SCE_CTRL_CIRCLE) pk_chobi_list_close(chobi);
                pk_chobi_input(chobi, (pressed & SCE_CTRL_UP) ? 1 : (pressed & SCE_CTRL_DOWN) ? 2 : 0,
                               (pressed & SCE_CTRL_CROSS) != 0, tap, tap_x, tap_y);
                pressed = 0;
                tap = 0;
            }
            if (title_ok && tap) {   /* toque num botao do menu = foco + confirmar */
                for (int i = 0; i < N_TITLE_BUTTONS; i++)
                    if ((i != 1 || g_has_save) && (i != 4 || CHALLENGE_ON) && pk_widget_hit(&wsys, k_title_buttons[i], tap_x, tap_y)) {
                        if (focus != i) { focus = i; title_focus(&wsys, focus); }
                        pressed |= SCE_CTRL_CROSS;
                    }
            }
            if (title_ok && (pressed & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT))) {   /* pela posicao dos botoes (navegacao do Slate) */
                static int s_main;
                int right = (pressed & SCE_CTRL_RIGHT) != 0, was = focus;
                if (focus < N_TITLE_MAIN) { s_main = focus; focus = right ? 6 : title_left_near(&wsys, focus); }
                else if (right == (focus != 6)) focus = (s_main == 1 && !g_has_save) || (s_main == 4 && !CHALLENGE_ON) ? 0 : s_main;
                if (focus != was) title_focus(&wsys, focus);
            } else if (title_ok && focus >= N_TITLE_MAIN) {
                if (focus == 6 && (pressed & SCE_CTRL_DOWN)) { focus = 0; title_focus(&wsys, focus); }
                else if (focus != 6 && (pressed & (SCE_CTRL_UP | SCE_CTRL_DOWN))) {
                    int at = 0;
                    while (at < 4 && k_title_left[at] != focus) at++;
                    at += (pressed & SCE_CTRL_DOWN) ? 1 : -1;
                    if (at >= 0 && at < 5) { focus = k_title_left[at]; title_focus(&wsys, focus); }
                }
            } else if (title_ok && (pressed & (SCE_CTRL_UP | SCE_CTRL_DOWN))) {
                int dir = (pressed & SCE_CTRL_DOWN) ? 1 : N_TITLE_MAIN - 1;
                int at = 0;
                while (k_title_order[at] != focus) at++;
                do { at = (at + dir) % N_TITLE_MAIN; focus = k_title_order[at]; }
                while ((focus == 1 && !g_has_save) || (focus == 4 && !CHALLENGE_ON));
                title_focus(&wsys, focus);
            }
            uint64_t ui_now = sceKernelGetProcessTimeWide();
            float dt = (float)(ui_now - ui_t_prev) * 1e-6f;
            ui_t_prev = ui_now;
            if (dt > 0.1f) dt = 0.1f;
            unsigned confirm = pressed & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_START);
            /* aviso (RequestStart): qualquer botao ou toque na tela; abertura: toque no "Pular" */
            if (boot == 1 && (pressed || tap)) confirm = 1;
            if (boot == 2 && tap && pk_widget_hit(&bsys, "SkipButton", tap_x, tap_y)) confirm = 1;
            if (boot == 1) {
                /* BCS_BootNoticeWidget: NativeTick + RequestStart (valores do executavel) */
                if (!notice_held || notice_started) notice_t += dt;
                if (!notice_held && !notice_started && notice_t >= PK_NOTICE_FADEIN_END) {
                    notice_t = PK_NOTICE_HOLD_TIME;
                    notice_held = 1;
                }
                if (confirm && !notice_started && notice_t >= PK_NOTICE_MIN_INPUT) {
                    notice_started = 1;
                    if (!notice_held) notice_t = PK_NOTICE_HOLD_TIME;
                    pk_logf("[PK] aviso: entrada -> fim da animacao");
                }
                pk_widget_anim_apply(&notice_anim, notice_t);
                pk_widget_layout(&bsys, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
                if (notice_started && notice_t >= notice_anim.length) {
                    /* fase 2: video do logo no AA_logo, com o SkipButton */
                    PkWNode *b = pk_widget_find(&bsys, "AA_logo");
                    if (b) b->vis = 0;
                    b = pk_widget_find(&bsys, "SkipButton");
                    if (b) b->vis = 0;
                    pk_widget_layout(&bsys, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
                    boot = 2;
                    pk_video_close();
                    video_path = PK_BOOT_MOVIE;
                    video_loop = 0;
                    video_t0 = 0;
                    video_retries = 0;
                    frame = 0;
                    confirm = 0;
                }
            }
            if (boot == 2 && confirm) {
                pk_logf("[PK] abertura pulada");
                video_end = 1;
            }
            if (title_ok && (pressed & SCE_CTRL_CROSS)) {
                /* WB_Title (bytecode): Novo jogo -> com save OpenConfirmDialog(NewGameConfirmMessage), sem save
                 * OpenDifficultySelect(WB_DifficultySelect, ZOrder 120) */
                if (focus == 0 && have_schema && !g_has_save) {
                    g_continue_mode = 0;
                    if (pk_difficulty_open(&diff_dlg, &schema, &ios, &text, &ui_host, &progress) == 0) diff_open = 1;
                    else pk_logf("[PK] dialogo de dificuldade nao carregou");
                } else if (focus == 1 && have_schema && g_has_save) {
                    pk_logf("[PK] titulo -> Continuar (save lv=%d rodada=%d)", g_save.game_level, g_save.cleared_round + 1);
                    g_continue_mode = 1;
                    new_game_go = 1;
                } else if (focus == 2 && have_schema) {
                    /* OpenSettingMenu + RunSettingMenuScript(CS_Title_Settings) */
                    if (pk_settings_menu_open(&set_menu, &schema, &ios, &text, &ui_host, &g_user, 0) == 0) {
                        set_open = 1;   /* WB_Setting nao define OpenSound no CDO */
                        pk_chobi_add_view(chobi, &set_menu.ws);
                        pk_chobi_run(chobi, PK_CS_SETTINGS);
                    } else {
                        pk_logf("[PK] menu de configuracoes nao carregou");
                    }
                } else if (focus == 5 && have_schema) {
                    if (pk_credits_open(&cred, &schema, &ios, &text, &ui_host) == 0) {   /* OpenCreditsDialog(WB_Credits, 120) */
                        cred_open = 1;
                        pk_audio_play(PK_SE_OPEN_DIALOG, 1.0f, 0);
                    } else pk_logf("[PK] creditos nao carregaram");
                } else if (focus == 6 && have_schema) {   /* DeleteSaveConfirmMessage (CDO do WB_Title) */
                    if (pk_confirm_open(&conf_dlg, &schema, &ios, &text, &ui_host, "SYS_05BTN_TTL_071", "DeleteSaveData") == 0) {
                        conf_open = 1;
                        pk_audio_play(PK_SE_OPEN_DIALOG, 1.0f, 0);
                    } else pk_logf("[PK] dialogo de confirmacao nao carregou");
                } else if ((focus == 0 || focus == 3) && have_schema) {
                    /* OpenConfirmDialog(WB_Setting_Confirm, NewGame/ExitConfirmMessage (CDO do WB_Title), ZOrder 120) */
                    const char *key = focus == 0 ? "SYS_05BTN_TTL_080" : "SYS_05BTN_TTL_090";
                    if (pk_confirm_open(&conf_dlg, &schema, &ios, &text, &ui_host, key,
                                        focus == 0 ? "NewGame" : "Exit") == 0) {
                        conf_open = 1;
                        pk_audio_play(PK_SE_OPEN_DIALOG, 1.0f, 0);   /* OpenSound do CDO */
                    } else {
                        pk_logf("[PK] dialogo de confirmacao nao carregou");
                    }
                } else if (focus == 4 && have_schema) {
                    if (!(g_save.reserved[PKR_FLAGS] & PKR_F_CHALLENGE)) {   /* bHasPressedChallengeButton */
                        g_save.reserved[PKR_FLAGS] |= PKR_F_CHALLENGE;
                        save_write(&g_save, PK_SAVE_FILE);
                        title_focus(&wsys, focus);
                    }
                    PkSave cs;
                    static const char *const k_opt[] = { "SYS_05BTN_TTL_010", "SYS_05BTN_TTL_000" };
                    if (save_load(&cs, PK_SAVE_CHALLENGE) == 0) pk_chobi_list_run(chobi, k_opt, 2);
                    else { challenge_new(); new_game_go = 1; }
                } else if (focus >= N_TITLE_WEB && have_schema) {   /* o original abre direto; aqui pergunta antes, mostrando o endereco */
                    char msg[320];
                    snprintf(msg, sizeof(msg), "%s\n%s", pk_text_get(&text, k_title_web[focus - N_TITLE_WEB].key),
                             k_title_web[focus - N_TITLE_WEB].url);
                    if (pk_confirm_open(&conf_dlg, &schema, &ios, &text, &ui_host, k_title_web[focus - N_TITLE_WEB].key, "Web") == 0) {
                        conf_open = 1;
                        pk_widget_set_text(&conf_dlg.ws, pk_widget_find(&conf_dlg.ws, "MessageText"), msg);
                        pk_widget_layout(&conf_dlg.ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
                        pk_audio_play(PK_SE_OPEN_DIALOG, 1.0f, 0);
                    } else pk_logf("[PK] dialogo de confirmacao nao carregou");
                } else {
                    pk_logf("[UNIMPLEMENTED] menu do titulo: %s", k_title_buttons[focus]);
                }
            }
            if (new_game_go) {
                /* "Start New Game" / "Continue" (WB_Title): SE DoorBell, AsyncSaveData, FadeInV2 reverso a 1,5x,
                 * "Play Movie OpenDoor", WB_Common_Frame FadeOut, CS_Title_NewGame -> OpenLevel(LV_Sandbox_MainGame) */
                pk_logf("[PK] titulo -> %s (sequencia da porta)", g_continue_mode ? "Continuar" : "Novo jogo");
                if (g_challenge && !g_tour.on) {
                    if (save_load(&g_save, PK_SAVE_CHALLENGE) != 0) { pk_logf("[SAVE] save do desafio ilegivel"); challenge_new(); }
                    pk_logf("[MAIN] Modo Desafio: rodada %d, %d moedas", g_save.level_wins + 1, g_save.coins);
                } else if (!g_continue_mode && !g_tour.on) {
                    g_save.total_xp = progress.total_xp;
                    pk_save_new_run(&g_save, progress.difficulty);   /* finais, recados e quadros ficam */
                    if (save_write(&g_save, PK_SAVE_FILE) == 0) g_has_save = 1;
                }
                newgame = 1;
                newgame_t = 0.0f;
                pk_audio_play(PK_SE_DOORBELL, 1.0f, 0);
                title_fadev2.ok = pk_widget_anim_load(&wsys, "FadeInV2", &title_fadev2.a) == 0;
                ui_anim_start(&title_fadev2, -1.5f);
                frame_fadeout.ok = pk_widget_anim_load_in(&wsys, PK_FRAME_UI, pk_widget_find(&wsys, "WB_Common_Frame"),
                                                          "FadeOut", &frame_fadeout.a) == 0;
                ui_anim_start(&frame_fadeout, 1.0f);
                pk_video_close();
                video_path = PK_DOOR_MOVIE;
                video_loop = 0;
                video_t0 = 0;
                video_retries = 0;
                frame = 0;
                if (pk_chobi_run(chobi, PK_CS_NEWGAME) != 0) pk_logf("[PK] CS_Title_NewGame nao carregou");
            }
            int enter_world = 0;
            if (newgame) {
                newgame_t += 1.0f / 60.0f;
                if (!chobi->running || newgame_t > PK_QUIT_MAX) enter_world = 1;
            }
            if (enter_world) {
                {
                    pk_logf("[PK] Novo jogo: OpenLevel(LV_Sandbox_MainGame, From=NewGame) apos %.1f s", (double)newgame_t);
                    newgame = 0;
                    /* carga do mundo trava a tela: um quadro preto antes (o original tambem fica em preto no OpenLevel) */
                    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    vglSwapBuffers(GL_FALSE);
                    pk_video_close();   /* libera a memoria do video antes da carga */
                    if (!world) {
                        world = load_world(&ios, &schema, &scene, &cam);
                        if (!world) pk_msgscreen_fatal(PK_PAKS_DIR "PUKEY_GODDESS_SHOT_TRICK-Windows.ucas", PK_INST_PAKS);
                        mip_chains = pk_world_mip_debug(world, 0);
                        pk_world_prefetch_light(world);
                        sw_prefetch(0);
                        pk_world_warm(world, g_continue_mode && g_user.v[PK_SET_SPECIAL_FX] ? g_save.game_level : 1);   /* depois dos pedidos: a outra thread vai lendo enquanto isto compila */
                    }
                    title = 0;
                    pk_tour_enter(&g_tour);
                    pk_hitch_reset();   /* o tempo no titulo e a carga nao sao um quadro */
                    touched = 0;
                    pk_video_set_sync(0);
                    frame = 0;
                    pk_video_close();
                    if (bgm_voice >= 0) { pk_audio_stop(bgm_voice); bgm_voice = -1; }
                    video_path = PK_FAM_STANDBY;
                    video_loop = 1;
                    video_t0 = 0;
                    video_retries = 0;
                    /* BeginPlay do mapa: tela preta segurada + WB_SharedDialogue; From=NewGame -> prologo */
                    pk_chobi_abort(chobi);
                    pk_chobi_remove_view(chobi, &wsys);
                    chobi->is_show = 0;   /* a fala do titulo ficava "aberta" e calava a fala da porta (pk_chobi_say) no Continuar */
                    chobi->fade = 1.0f;
                    chobi->fade_dur = 0.0f;
                    chobi->bgm = chobi->bgm_to = 1.0f;
                    chobi->bgm_dur = 0.0f;
                    pk_toast_init(&g_toast, &schema, &ios, &text, &ui_host);
                    g_toast_req = 0;
                    memset(&g_sw.appr, 0, sizeof(g_sw.appr));
                    g_sw.appr_said = NULL;
                    g_vfx_script = 0;
                    shared_ui = (PkWidgetSys *)calloc(1, sizeof(PkWidgetSys));
                    if (shared_ui) {
                        pk_widget_init(shared_ui, &schema, &ios, &text, &ui_host);
                        if (pk_widget_load(shared_ui, PK_SHARED_DIALOGUE_UI) == 0) {
                            if (pk_chobi_add_view(chobi, shared_ui) != 0) pk_logf("[PK] WB_SharedDialogue sem fala");
                            pk_widget_layout(shared_ui, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
                        } else {
                            pk_widget_free(shared_ui);
                            free(shared_ui);
                            shared_ui = NULL;
                        }
                    }
                    if (world && g_continue_mode) {
                        g_continue_mode = 0;
                        chobi->fade = 0.0f;
                        if (g_debug_sevt) { sw_search_mode(&g_sw, 1, 0); sw_warp(&g_sw, "AfterInteractGlass"); }
                        else if (g_save.srch_on && !g_debug_evt[0]) {   /* a busca salva continua de onde parou */
                            chobi->fade = 1.0f;
                            if (pk_chobi_run(chobi, "/Game/Bacchus/EventScript/Search/CS_Search_Continue") != 0) {
                                pk_logf("[SEARCH] CS_Search_Continue nao carregou: vai para a partida");
                                chobi->fade = 0.0f;
                                sw_main_game(&g_sw, 1, 0);
                            }
                        } else sw_main_game(&g_sw, 1, g_debug_evt[0] != 0);
                        g_sw.active = 1;
                        if (g_debug_evt[0] && pk_chobi_run(chobi, g_debug_evt) != 0)
                            pk_logf("[PK] diagnostico: %s nao carregou", g_debug_evt);
                    } else if (world && pk_chobi_run(chobi, PK_CS_PROLOGUE) != 0) {
                        pk_logf("[PK] prologo nao carregou: sem fade");
                        chobi->fade = 0.0f;
                    }
                    ui_t_prev = sceKernelGetProcessTimeWide();
                }
            }
            if (title && !boot) {
                /* ChobiScript + animacoes da sequencia de saida/novo jogo; "proxima fala" = X */
                pk_chobi_update(chobi, dt, chobi->waiting_next && (pressed & SCE_CTRL_CROSS));
                int a1 = ui_anim_tick(&title_fadev2, dt);
                int a2 = ui_anim_tick(&frame_fadeout, dt);
                if (a1 || a2) pk_widget_layout(&wsys, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
                float qk = quitting ? quit_t / PK_QUIT_FADE : 0.0f;   /* StopAllBGM(3,0) */
                if (qk > 1.0f) qk = 1.0f;
                if (bgm_voice >= 0) pk_audio_set_volume(bgm_voice, PK_BGM_BASE * (1.0f - qk) * chobi->bgm);
            }
            old_buttons = pad.buttons;
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            pk_uiw_frame_begin();
            /* aviso: abre o video da Fam ja no 1o quadro (aparece durante o fade-in de 0,5 s) */
            if (video_ok && frame == (boot == 1 ? 1u : 30u)) { pk_video_open(video_path, video_loop); video_t0 = frame; }
            PkVideoFrame tvf = { 0 };
            int playing = pk_video_update(&tvf);
            if (tvf.stale) tvf.tex = 0;
            {
                static int s_first;
                if (tvf.tex && !s_first) {
                    s_first = 1;
                    pk_logf("[PK] 1o quadro de video na UI em %u ms apos abrir", (frame - video_t0) * 1000u / 60u);
                }
            }
            if (boot == 2 && video_t0 && !playing) { pk_logf("[PK] abertura terminou"); video_end = 1; }
            /* aviso: clipe curto em loop, reabre mais cedo (3 s) */
            unsigned wd_frames = boot == 1 ? 180u : 480u;
            if (!video_end && video_t0 && !tvf.tex && frame - video_t0 > wd_frames && video_retries < 5) {
                pk_logf("[VIDEO] sem quadro em %u s, reabrindo (%d)", wd_frames / 60u, ++video_retries);
                pk_video_close();
                pk_video_open(video_path, video_loop);
                video_t0 = frame;
            }
            pk_uiw_draw(boot ? &bsys : &wsys, tvf.tex, tvf.u1, tvf.v1);
            if (diff_open) pk_uiw_draw(&diff_dlg.ws, 0, 0, 0);
            if (chobi->list) pk_uiw_draw(&chobi->list->ws, 0, 0, 0);
            if (cred_open) {   /* as linhas sao recortadas no RollArea */
                pk_uiw_draw(&cred.ws, 0, 0, 0);
                glEnable(GL_SCISSOR_TEST);
                glScissor((int)(cred.area[0] * 0.5f), SCREEN_H - (int)((cred.area[1] + cred.area[3]) * 0.5f), (int)(cred.area[2] * 0.5f) + 80,
                          (int)(cred.area[3] * 0.5f));
                pk_uiw_draw(&cred.roll->ws, 0, 0, 0);
                glScissor(0, 0, SCREEN_W, SCREEN_H);
                glDisable(GL_SCISSOR_TEST);
            }
            if (conf_open) pk_uiw_draw(&conf_dlg.ws, 0, 0, 0);
            if (set_open) {
                pk_uiw_draw(&set_menu.ws, 0, 0, 0);
                if (set_menu.conf_open) pk_uiw_draw(&set_menu.conf.ws, 0, 0, 0);
            }
            if (quitting) quit_t += dt;
            {
                /* fade do ChobiScript (FadeOut/FadeIn); sem o script, a saida escurece em 3 s */
                float k = chobi->fade;
                if (quitting && !chobi->loaded && quit_t / PK_QUIT_FADE > k) k = quit_t / PK_QUIT_FADE;
                if (k > 1.0f) k = 1.0f;
                if (k > 0.0f) {
                    pk_ui_begin();
                    pk_ui_rect(0, 0, 960, 544, (uint32_t)(k * 255.0f));
                    pk_ui_end();
                }
            }
            pk_uiw_frame_end();
            trophy_draw(title_ok, 944.0f, 532.0f);
            save_notice();
            /* o desfoque desenha num FBO: sem isto a tela fica preta no titulo (mesmo caso do fim do quadro do mundo) */
            glEnable(GL_SCISSOR_TEST);
            glScissor(0, 0, SCREEN_W, SCREEN_H);
            glClear(GL_DEPTH_BUFFER_BIT);
            glDisable(GL_SCISSOR_TEST);
            frame_swap();
            if (quitting && ((quit_t >= PK_QUIT_FADE && !chobi->running) || quit_t >= PK_QUIT_MAX)) {
                pk_logf("[PK] titulo -> Sair (QuitGame)");
                break;
            }
            if (video_end) {
                /* abertura -> titulo */
                boot = 0;
                title = 1;
                pk_video_close();
                video_path = PK_TITLE_MOVIE;
                video_loop = 1;
                video_t0 = 0;
                video_retries = 0;
                frame = 0;
                if (bgm_voice < 0) bgm_voice = pk_audio_play_bus(PK_TITLE_BGM, PK_BGM_BASE, 1, PK_AUDIO_BUS_BGM);
                continue;
            }
            frame++;
            fps_frames++;
            uint64_t now = sceKernelGetProcessTimeWide();
            if (now - fps_t0 >= 5000000) {
                pk_logf("[PERF] titulo %.1f FPS", (double)(fps_frames * 1e6f / (float)(now - fps_t0)));
                fps_t0 = now;
                fps_frames = 0;
            }
            continue;
        }
        /* triangulo: diagnostico "sem iluminacao" (so a cor da textura, chapado). Nao e uma luz do jogo:
         * as luzes reais do mapa (Spot/Point) ainda nao foram portadas. */
        if (g_diag && (pressed & SCE_CTRL_TRIANGLE)) {
            lighting = !lighting;
            pk_world_set_lighting(world, lighting);
            pk_logf("[PK] iluminacao %s", lighting ? "normal" : "DESLIGADA (diagnostico, textura pura)");
        }
        /* SELECT: diagnostico de mips (quadrado no canto: verde = cadeia completa, vermelho = so nivel 0) */
        if (g_diag && (pressed & SCE_CTRL_SELECT) && !(pad.buttons & SCE_CTRL_START) && world && mip_chains > 0) {
            mip_only0 = !mip_only0;
            pk_world_mip_debug(world, mip_only0);
        }
        old_buttons = pad.buttons;
        {
            /* ChobiScript no mundo (prologo); "proxima" = X ou toque */
            uint64_t ui_now = sceKernelGetProcessTimeWide();
            float wdt = (float)(ui_now - ui_t_prev) * 1e-6f;
            ui_t_prev = ui_now;
            if (wdt > 0.1f) wdt = 0.1f;
            int to_title = 0, to_quit = 0;
            static int s_tgen;
            const int tour_new = s_tgen != g_tour.gen;   /* trecho novo do teste: o piloto recomeca as contagens */
            s_tgen = g_tour.gen;
            if (tour_new) menu_n = 0;
            static float s_dpz;   /* diagnostico +pausa: abre a cada 12 s e fecha 4 s depois */
            if (menu_open) {
                /* jogo pausado (SetGamePaused): so o menu e a fala dele andam */
                int mdir = (pressed & SCE_CTRL_UP) ? 1 : (pressed & SCE_CTRL_DOWN) ? 2 : (pressed & SCE_CTRL_LEFT) ? 3
                         : (pressed & SCE_CTRL_RIGHT) ? 4 : 0;
                int tdir = (pressed & SCE_CTRL_LTRIGGER) ? -1 : (pressed & SCE_CTRL_RTRIGGER) ? 1 : 0;
                if (g_debug_trophy == 2 && s_dpz > 1.0f && s_dpz - wdt <= 1.0f) pressed |= SCE_CTRL_SELECT;
                if (g_debug_trophy == 2 && s_dpz > 3.0f) pk_trophyui_close();
                if (!g_diag && (pressed & SCE_CTRL_SELECT) && gmenu.chobi.fade <= 0.0f) pk_trophyui_open();
                int ok = (pressed & SCE_CTRL_CROSS) != 0, back = (pressed & (SCE_CTRL_CIRCLE | SCE_CTRL_START)) != 0;
                int leave4 = g_debug_pause == 2 && menu_n == 4, lang_to = -1;
                static int s_lang0;
                if ((g_debug_menu && menu_n < 3) || leave4) {
                    /* roteiro: u d l r, x, o; um passo por segundo. 1a abertura: lista de truques (niveis, navegacao);
                     * 2a: titulo -> Sim; 3a: fica aberto */
                    static const char *const k_dbg[2] = { "..x...r..x.....o..d.r.r.u..o...o", "...d.d.x..d..x" };
                    /* teste: abas das configuracoes, conquistas (s/S), japones e volta (J/P), titulo */
                    static const char *const k_tour[2] = { "..x...r..x.....o..d.r.r.u..o...o", "..d.x..R..R..R..o...s..r..S...J.....P.....d.x..d..x" };
                    const char *const *k_seq = g_tour.on ? k_tour : k_dbg;
                    int i0 = (int)menu_dbg_t, i1 = (int)(menu_dbg_t + wdt);
                    menu_dbg_t += wdt;
                    if (i1 > i0 && i0 < (int)strlen(k_seq[leave4 ? 1 : menu_n - 1])) {
                        char k = k_seq[leave4 ? 1 : menu_n - 1][i0];
                        if (k != '.') pk_logf("[PK] menu (diagnostico): tecla %c t=%.1f s", k, (double)ui_now * 1e-6);
                        if (k == 'R') tdir = 1;
                        if (k == 's') pk_trophyui_open();
                        if (k == 'S') pk_trophyui_close();
                        if (k == 'J') {
                            s_lang0 = g_user.v[PK_SET_LANGUAGE];
                            for (int i = 0; i < 15; i++) if (!strcmp(pk_settings_culture(i), strcmp(pk_settings_culture(s_lang0), "ja") ? "ja" : "en")) lang_to = i;
                        }
                        if (k == 'P') lang_to = s_lang0;
                        mdir = k == 'u' ? 1 : k == 'd' ? 2 : k == 'l' ? 3 : k == 'r' ? 4 : 0;
                        ok = k == 'x';
                        back = k == 'o';
                    }
                }
                if (g_debug_pause && !leave4 && (s_dpz += wdt) >= 4.0f) { s_dpz = 0.0f; back = 1; }
                if (g_debug_lang && s_dpz > 1.0f && s_dpz - wdt <= 1.0f) mdir = 3;
                int r = pk_gamemenu_input(&gmenu, wdt, mdir, tdir, ok, back, tap, tap_x, tap_y);
                chobi->bgm = gmenu.chobi.bgm;   /* SetBGMVolume do CS_Menu_Exit */
                pk_chobi_apply_bgm(chobi);
                if (g_debug_lang == 1 && s_dpz > 3.0f) {
                    g_debug_lang = 2;
                    gmenu.set.cur = g_user;
                    for (int i = 0; i < 15; i++) if (!strcmp(pk_settings_culture(i), "en")) gmenu.set.cur.v[PK_SET_LANGUAGE] = i;
                    r = PK_GMENU_SETTINGS;
                }
                if (lang_to >= 0 && gmenu.ws.root) {
                    gmenu.set.cur = g_user;
                    gmenu.set.cur.v[PK_SET_LANGUAGE] = lang_to;
                    r = PK_GMENU_SETTINGS;
                }
                if (r == PK_GMENU_SETTINGS) {
                    int lang_changed = gmenu.set.cur.v[PK_SET_LANGUAGE] != g_user.v[PK_SET_LANGUAGE];
                    g_user = gmenu.set.cur;
                    if (!g_debug_lang && !g_tour.on) pk_settings_save(&g_user, PK_SETTINGS_FILE);
                    apply_user_audio(&g_user);
                    pk_logf("[PK] configuracoes aplicadas (idioma %s)", pk_settings_culture(g_user.v[PK_SET_LANGUAGE]));
                    if (lang_changed) {
                        /* 0x144e60950: a cultura mudou -> menu refeito; o resto das telas troca os textos no lugar */
                        PkText was = text;
                        pk_gamemenu_close(&gmenu);
                        if (g_nold_text < 8) g_old_text[g_nold_text++] = text;   /* cheio: vaza de proposito */
                        memset(&text, 0, sizeof(text));
                        load_language(&text, &ios, g_user.v[PK_SET_LANGUAGE]);
                        pk_chobi_set_text(chobi, &text);
                        relang_world(&was, &text, shared_ui, chobi);
                        if (pk_gamemenu_open(&gmenu, &schema, &ios, &text, &ui_host, chobi, g_sw.mg, &g_user) == 0)
                            pk_gamemenu_input(&gmenu, 0.0f, 2, 0, 0, 0, 0, 0.0f, 0.0f);   /* foco em Configuracoes */
                        else r = PK_GMENU_CLOSED;
                    }
                }
                if (r == PK_GMENU_CLOSED || r == PK_GMENU_TITLE || r == PK_GMENU_QUIT) {
                    if (gmenu.ws.root) pk_gamemenu_close(&gmenu);
                    menu_open = 0;
                    pk_audio_pause(0);
                    pk_video_pause(0);
                    menu_closed_t = 0.0f;
                    menu_can_t = 0.0f;
                    to_title = r == PK_GMENU_TITLE;
                    to_quit = r == PK_GMENU_QUIT;
                    pk_logf("[PK] menu de pausa fechado (%s)", to_title ? "titulo" : to_quit ? "sair" : "voltar");
                }
                if (to_quit) break;
            } else {
                /* menu de pausa: START ou toque no GameMenuOpenButton, com CanOpen continuo por 0,3 s */
                menu_closed_t += wdt;
                menu_can_t = g_sw.main_game && pk_gamemenu_can_open(g_sw.mg, chobi) == 0 ? menu_can_t + wdt : 0.0f;
                int can = menu_can_t >= PK_GMENU_REOPEN_DELAY && menu_closed_t >= PK_GMENU_REOPEN_DELAY;
                if (g_sw.hud) pk_hud_menu_button(g_sw.hud, menu_can_t >= PK_GMENU_REOPEN_DELAY);
                /* "Ver status" (escolha do copo) e "Ver mao" (escolha do jogo com cartas na mao): Triangulo ou toque */
                PkCheck *ck = &g_sw.check;
                PkTrickUi *cu = g_sw.main_game && g_sw.mg && !chobi->choice ? g_sw.mg->trick : NULL;   /* "Ver status" da tela de cartas */
                if (cu && (!cu->has_ws || cu->has_run || cu->view || cu->disc || cu->hand_pressed || pkt_coin_view(g_sw.mg))) cu = NULL;
                can |= cu != NULL;
                int hand_ok = g_sw.main_game && g_sw.mg && g_sw.mg->nhand > 0 && chobi->choice && chobi->choice->ext && chobi->choice->pressed < 0;
                if (ck->mode) {
                    static float s_ck;
                    s_ck = g_debug_diff == 7 ? s_ck + wdt : 0.0f;
                    int back = (pressed & (SCE_CTRL_CIRCLE | SCE_CTRL_TRIANGLE)) != 0 || s_ck > 4.0f;
                    if (pk_check_input(ck, wdt, back, (pressed & SCE_CTRL_CROSS) != 0, tap, tap_x, tap_y) || !(ck->mode == PK_CHECK_HAND ? hand_ok : can)) {
                        if (ck->mode == PK_CHECK_HAND) pk_maingame_hand_check(g_sw.mg, 0);
                        pk_check_close(ck);
                        s_ck = 0.0f;
                        se_play("/Game/Bacchus/Audio/SE/ClickButton");
                    } else if (ck->mode == PK_CHECK_HAND) {
                        int d = (pressed & SCE_CTRL_LEFT) ? 3 : (pressed & SCE_CTRL_RIGHT) ? 4 : 0;
                        pk_maingame_input(g_sw.mg, d, 0, 0, tap, tap_x, tap_y);
                    }
                    pressed = 0;
                    tap = 0;
                } else {
                    static int s_dbg;
                    static float hand_t;
                    if (tour_new) s_dbg = 0;
                    hand_t = hand_ok ? hand_t + wdt : 0.0f;
                    pk_chobi_choice_hand_button(chobi, hand_ok);
                    int md = hand_ok ? PK_CHECK_HAND : can ? PK_CHECK_STATUS : 0;
                    int hit = tap && (hand_ok ? pk_widget_hit(&chobi->choice->ws, "HandCheckButton", tap_x, tap_y)
                                              : cu ? pk_widget_hit(&cu->ws, "StatusCheckButton", tap_x, tap_y)
                                              : g_sw.hud && g_sw.hud->ok && pk_widget_hit(&g_sw.hud->ws, "StatusCheckButton", tap_x, tap_y));
                    int dbg = g_debug_diff == 7 && md && !(s_dbg >> md & 1) && (md == PK_CHECK_HAND ? hand_t > 3.0f : menu_can_t > 1.0f);
                    if (md && (hit || dbg || (pressed & SCE_CTRL_TRIANGLE)) &&
                        (md != PK_CHECK_HAND || pk_maingame_hand_check(g_sw.mg, 1) == 0)) {
                        s_dbg |= 1 << md;
                        if (pk_check_open(ck, md, &schema, &ios, &text, &ui_host) != 0 && md == PK_CHECK_HAND) pk_maingame_hand_check(g_sw.mg, 0);
                        se_play("/Game/Bacchus/Audio/SE/ClickButton");
                        pressed = 0;
                        tap = 0;
                    }
                }
                /* no Vita a pausa vale a qualquer momento; no quadrinho START segurado pula, entao o toque curto (ao soltar) pausa */
                static int s_arm;
                static float s_st;
                if (pressed & SCE_CTRL_START) { s_arm = 1; s_st = 0.0f; }
                int st_up = !(pad.buttons & SCE_CTRL_START), st_tap = s_arm && st_up && s_st < 0.5f;
                if (st_up) s_arm = 0;
                s_st += wdt;
                int any = menu_closed_t >= PK_GMENU_REOPEN_DELAY && !chobi->cfm && !ck->mode;
                int start = pk_chobi_can_skip(chobi) ? st_tap : (pressed & SCE_CTRL_START) != 0;
                int want_menu = start ||
                                (tap && g_sw.hud && g_sw.hud->ok && pk_widget_hit(&g_sw.hud->ws, "GameMenuOpenButton", tap_x, tap_y)) ||
                                (tap && cu && pk_widget_hit(&cu->ws, "GameMenuOpenButton", tap_x, tap_y));
                if (g_debug_menu && menu_n < 3 && menu_can_t >= 3.0f) want_menu = 1;   /* 3 s com o botao na tela */
                if (g_debug_pause && any && (s_dpz += wdt) >= 12.0f) { s_dpz = 0.0f; want_menu = 1; }
                if (want_menu && any && sw_mg_ready(&g_sw)) {
                    s_arm = 0;
                    if (g_debug_lang && !g_sw.mg->soul.nrecent) for (int i = 0; i < 3; i++) g_sw.mg->soul.recent[g_sw.mg->soul.nrecent++] = i * 15 + 3;
                    if (pk_gamemenu_open(&gmenu, &schema, &ios, &text, &ui_host, chobi, g_sw.mg, &g_user) == 0) {
                        menu_open = 1;
                        pk_audio_pause(1);   /* o original pausa o som do mundo */
                        pk_video_pause(1);
                        menu_n++;
                        menu_dbg_t = 0.0f;
                        pk_logf("[PK] menu de pausa aberto t=%.1f s", (double)ui_now * 1e-6);
                    }
                }
            }
            if (!menu_open && !to_title) {
                int nx = (pressed & SCE_CTRL_CROSS) || tap;
                if (g_debug_diff == 7 && frame % 180 == 179 && !chobi->tips && !(chobi->list && chobi->list->age < 10 * 60)) nx = 1;   /* diagnostico: "proxima" a cada 3 s */
                int cdir = (pressed & SCE_CTRL_UP) ? 1 : (pressed & SCE_CTRL_DOWN) ? 2 : (pressed & SCE_CTRL_LEFT) ? 3
                         : (pressed & SCE_CTRL_RIGHT) ? 4 : 0;
                if (g_debug_diff == 7 && chobi->choice && chobi->choice->ext) {
                    /* diagnostico (escolha do jogo principal): 8 s aberta (print), troca as bebidas 1 vez e depois aceita */
                    static int s_mo, s_mn, s_mg, s_bt;
                    if (s_mg != g_tour.gen) { s_mg = g_tour.gen; s_mo = s_mn = s_bt = 0; }
                    if (g_sw.mg && g_sw.mg->state == PKM_PLAY_DRINK && !g_debug_help && s_bt < 480 && g_sw.glass && pk_glass_board_count(g_sw.glass)) {
                        /* uma vez: sobe ate as garrafas (cima ate chegar), passa por elas e volta com O */
                        int k = s_bt++;
                        if (g_sw.help.bottle < 0 && k >= 60 && k < 240) { if (k % 20 == 0) cdir = 1; }
                        else if (g_sw.help.bottle >= 0 && (k == 300 || k == 360)) cdir = k == 300 ? 3 : 4;
                        else if (g_sw.help.bottle >= 0 && k == 420) pressed |= SCE_CTRL_CIRCLE;
                        if (g_tour.on && k == 440) { tap = 1; tap_x = 960.0f; tap_y = 60.0f; nx = 1; }   /* toque no vazio: nada pode mudar */
                        if (g_tour.on && k == 460) pk_logf("[TESTE] toque no vazio%s", chobi->choice->pressed < 0 ? ": nada mudou" : " DIFERENTE: a mao foi acionada");
                    }
                    if (chobi->choice->pressed >= 0 || g_sw.help.focus >= 0 || g_sw.help.bottle >= 0 || pk_chobi_modal_open(chobi)) s_mo = 0;
                    else if (++s_mo == PILOT_HOLD) {
                        cdir = g_debug_again ? 4 : g_sw.soul_state ? (chobi->choice->off[1] ? 3 : 4) : s_mn++ == 0 && !g_debug_menu ? 3 : 4;
                        pk_logf("[PK] escolha do jogo (diagnostico): %s", cdir == 3 ? "troca" : "aceita");
                    }
                    nx = s_mo == PILOT_HOLD + 20;
                } else if (g_debug_diff == 7 && chobi->choice && chobi->choice->pressed < 0) {
                    /* diagnostico: segura a escolha 20 s (print); foca a esquerda (recusa) e confirma 3 s depois */
                    static int s_open;
                    const int s_hold = g_tour.on ? 180 : 20 * 60;
                    s_open++;
                    if (s_open == s_hold) cdir = g_debug_again ? 4 : 3;
                    if (nx && s_open < s_hold + 180) nx = 0;
                }
                if (g_debug_diff == 7 && g_sw.movie[0] && chobi->comic) {
                    /* diagnostico: segura o quadrinho em video 20 s (print) */
                    static int s_mov;
                    if (++s_mov < 20 * 60) nx = 0;
                    if (s_mov == 1) pk_logf("[PK] quadrinho em video na tela (diagnostico) t=%.1f s", (double)sceKernelGetProcessTimeWide() * 1e-6);
                }
                if (!g_sw.check.mode) {   /* botoes "?" */
                    int hok = (pressed & SCE_CTRL_CROSS) != 0, hback = (pressed & SCE_CTRL_CIRCLE) != 0;
                    static float s_ht;
                    static int s_htc, s_hg;
                    if (s_hg != g_tour.gen) { s_hg = g_tour.gen; s_ht = 0.0f; s_htc = 0; }
                    if (g_debug_help && !s_htc && g_sw.mg && g_sw.mg->trick && g_sw.mg->trick->has_ws) { s_htc = 1; s_ht = 0.0f; }   /* de novo nas cartas */
                    if (g_debug_help && s_ht < 12.5f && (g_sw.help.focus >= 0 || g_sw.help.dlg_on || pk_chobi_modal_open(chobi) ||
                        (chobi->choice && (chobi->choice->ext || g_sw.soul_state)) || (g_sw.mg && g_sw.mg->trick && g_sw.mg->trick->has_ws))) {
                        /* diagnostico " +ajuda": sobe ate o "?", abre, fecha */
                        int a = (int)(s_ht * 60.0f), b = (int)((s_ht += wdt) * 60.0f);
                        cdir = nx = 0;
                        if (a / 180 != b / 180) switch (b / 180 % 4) { case 1: cdir = 1; break; case 2: case 3: hok = nx = 1; break; default: hback = 1; }
                    }
                    g_sw.help.soul = g_sw.soul_state ? g_sw.soul + 1 : 0;
                    g_sw.help.tap_bottle = tap && g_sw.glass ? bottle_under(g_sw.glass, g_sw.cam_m, PK_MAIN_FOV, tap_x, tap_y) : -1;
                    if (pk_help_tick(&g_sw.help, g_sw.mg, g_sw.hud, chobi, wdt, cdir, hok, hback, tap, tap_x, tap_y)) {
                        cdir = nx = tap = 0;
                        pressed &= ~(unsigned)(SCE_CTRL_CROSS | SCE_CTRL_CIRCLE);
                    }
                }
                if (g_sw.glass && g_sw.glass->waiting) {
                    /* WaitSelectGlass: esquerda/direita troca o copo focado, X escolhe (o X nao vai para o script) */
                    int gdir = cdir == 3 ? -1 : cdir == 4 ? 1 : 0, gok = (pressed & SCE_CTRL_CROSS) != 0;
                    if (g_debug_diff == 7 && !g_debug_menu) {
                        /* diagnostico: segura o copo focado 8 s (print) e escolhe */
                        static int s_gl;
                        if (g_sw.glass->sh_active) s_gl = 0;   /* conta so depois do embaralhar */
                        gok = ++s_gl == (g_debug_cards[0] || g_tour.on ? 3 : 8) * 60;
                        if (gok) s_gl = 0;                     /* proxima espera de copo comeca do zero */
                        if (s_gl == 1) pk_logf("[PK] espera do copo (diagnostico) t=%.1f s", (double)sceKernelGetProcessTimeWide() * 1e-6);
                    }
                    if (tap) pk_glass_tap(g_sw.glass, glass_under(g_sw.glass, g_sw.cam_m, PK_MAIN_FOV, tap_x, tap_y));
                    else pk_glass_input(g_sw.glass, gdir, gok);
                    cdir = 0;
                    nx = 0;
                }
                if (g_sw.mg && (pk_growth_ws(g_sw.mg) || pk_growth_ok_ws(g_sw.mg)) && !chobi->choice && !pk_chobi_modal_open(chobi)) {
                    pk_maingame_input(g_sw.mg, cdir, (pressed & SCE_CTRL_CROSS) != 0 || (g_debug_diff == 7 && nx),
                                      (pressed & SCE_CTRL_CIRCLE) != 0, tap, tap_x, tap_y);
                    nx = 0;
                }
                if (g_sw.mg && !g_sw.check.mode && ((g_sw.mg->trick && (g_sw.mg->trick->has_ws || g_sw.mg->trick->has_run)) || pkt_coin_view(g_sw.mg))) {
                    /* SelectTrickCard: WB_MainGame_BeforeStart_V2 / WB_MainGame_RunSkill consome D-pad, X e O */
                    int tok = (pressed & SCE_CTRL_CROSS) != 0, tcancel = (pressed & SCE_CTRL_CIRCLE) != 0, tdir = cdir;
                    if (g_debug_diff == 7 && g_sw.mg->trick && g_sw.mg->trick->has_ws && g_sw.mg->trick->disc) {
                        static int s_dc;   /* descarte: marca a carta focada a cada 3 s e confirma */
                        if (++s_dc % 180 == 0) tok = 1;
                        else if (s_dc % 180 == 90 && !g_sw.mg->trick->disc_ok) tdir = 4;
                    } else if (g_debug_diff == 7 && pkt_coin_view(g_sw.mg)) {
                        static int s_cn;
                        if (++s_cn % 180 == 0) tok = 1;
                    } else if (g_debug_diff == 7 && g_sw.mg->trick && g_sw.mg->trick->has_ws && !g_sw.mg->trick->view &&
                               !g_sw.mg->trick->hand_pressed) {
                        static int s_tk;
                        s_tk++;
                        PkMainGame *tm = g_sw.mg;
                        if (g_debug_cards[0] && tm->trick->focus < tm->nhand) {   /* usa cada carta que puder */
                            if (s_tk % 150 == 149) {
                                if (pk_maingame_can_use(tm, tm->trick->focus, NULL)) { tok = 1; s_tk = 0; }
                                else tdir = 4;
                            }
                        } else if (s_tk >= (g_debug_cards[0] ? 2 : 6) * 60 && s_tk % 60 == 0) {
                            if (g_sw.mg->trick->focus < g_sw.mg->trick->ncards) tdir = 4;
                            else { tok = 1; s_tk = 0; }
                        }
                    }
                    pk_maingame_input(g_sw.mg, tdir, tok, tcancel, tap, tap_x, tap_y);
                    cdir = 0;
                    if (!chobi->waiting_next) nx = 0;
                }
                if (g_debug_diff == 7 && (chobi->tips || (chobi->list && chobi->list->age < 10 * 60))) {
                    /* diagnostico: lista de recados (3 s parada, direita, baixo, abre, fecha com O) e o '?' do banco */
                    int age = chobi->tips ? chobi->tips->age : chobi->list->age;
                    static int s_age;
                    if (chobi->sui && chobi->sui->modal) nx = chobi->sui->modal_t > 4.0f;
                    else if (age != s_age && chobi->tips) {
                        if (age == 180) cdir = 4;
                        if (age == 200) cdir = 2;
                        if (age == 380) nx = 1;
                        if (age == 560) pk_chobi_input_cancel(chobi);
                    } else if (age != s_age) {
                        if (age == 120 && chobi->list->help[chobi->list->focus]) cdir = 4;
                        if (age == 300 && chobi->list->on_help) nx = 1;
                        if (age == 480) cdir = 3;
                    }
                    if (cdir || nx) pk_logf("[PK] diagnostico: tecla %d x=%d t=%.1f s", cdir, nx, (double)ui_now * 1e-6);
                    s_age = age;
                }
                if (g_debug_diff == 7 && chobi->sui && chobi->sui->tl) {   /* diagnostico, WB_SoulTrickResult: abre a carta, volta, OK */
                    static int s_tl;
                    int q = s_tl++ % 660;
                    nx = q == 180 || q == 600;
                    cdir = q == 540 || q == 560 ? 2 : 0;
                    if (q == 420) pk_chobi_input_cancel(chobi);
                }
                if (pk_chobi_can_skip(chobi)) {   /* SkipButton: START segurado 0,5 s (0x144e65e50) ou toque */
                    static float s_hold;
                    s_hold = pad.buttons & SCE_CTRL_START ? s_hold + wdt : 0.0f;
                    if (s_hold >= 0.5f || (tap && pk_widget_hit(&chobi->comic->ws, "SkipButton", tap_x, tap_y)) ||
                        (g_debug_skip && frame % 120 == 60)) {
                        s_hold = 0.0f;
                        tap = nx = 0;
                        pk_chobi_ask_skip(chobi);
                    }
                }
                if (g_debug_skip && chobi->cfm) cdir = frame % 60 == 20, nx = g_debug_slow ? frame % 360 == 340 : frame % 60 == 40;
                pk_chobi_input(chobi, cdir, nx, tap, tap_x, tap_y);
                if (pressed & SCE_CTRL_CIRCLE) pk_chobi_input_cancel(chobi);
                /* diagnostico: no banco escolhe a bebida do bar (ultima de 3 ou penultima opcao) enquanto ela nao foi usada */
                if (g_debug_diff == 7 && chobi->list && chobi->list->age == 60 && chobi->list->n >= 3 && g_sw.it_script &&
                    g_sw.search_phase && g_sw.mg && !g_sw.mg->bar_used) {
                    chobi->list->focus = chobi->list->n == 3 ? 2 : chobi->list->n - 2;
                    pk_logf("[PK] bebida do bar (diagnostico): opcao %d de %d", chobi->list->focus + 1, chobi->list->n);
                }
                if (g_debug_diff == 7 && chobi->list && chobi->list->age == 1)
                    pk_logf("[PK] lista de escolhas aberta (diagnostico) t=%.1f s", (double)ui_now * 1e-6);
                if (g_debug_diff == 7 && chobi->choice && chobi->choice->pressed < 0 && frame % 600 == 0)
                    pk_logf("[PK] escolha aberta (diagnostico) t=%.1f s, %d comandos de desenho", (double)sceKernelGetProcessTimeWide() * 1e-6,
                            chobi->choice->ws.ndraws);
                PK_AT("pk_chobi_update"); pk_chobi_update(chobi, wdt, nx);
                PK_AT("sw_board_tick"); sw_board_tick(&g_sw, wdt);   /* placar: tambem fora do modo de busca (HideBoard no inicio do prologo) */
                PK_AT("sw_main_tick"); sw_main_tick(&g_sw, wdt);
                PK_AT("sw_prep_tick"); sw_prep_tick(&g_sw);
                PK_AT("sw_warm_tick"); sw_warm_tick(&g_sw);
                PK_AT("sw_soul_tick"); sw_soul_tick(&g_sw, wdt);
                sw_keys_tick(&g_sw);
                sw_paintings_tick(&g_sw);
                sw_rabbits_tick(&g_sw, wdt);
                PK_AT("sw_glass_tick"); sw_glass_tick(&g_sw, wdt, g_sw.cam_m);
            }
            int relaunch = 0;
            if (g_sw.mg && (g_sw.mg->want_title || g_sw.mg->want_retry)) {
                /* WB_GameOver 1252: ResetProgressForNewGame + AsyncSaveData; GetRetryOpenLevelOptions */
                to_title = 1;
                relaunch = g_sw.mg->want_retry;
                sw_export(&g_sw);
                int from = pk_run_reset(&g_retry, &g_save, g_challenge);
                save_write(&g_save, save_path());
                progress.total_xp = g_save.total_xp;
                if (relaunch) { g_continue_mode = from != PK_FROM_NEWGAME; g_after_retry = 1; }
                pk_logf("[PK] %s: partida nova (%s, lv=%d rodada=%d moedas=%d)", relaunch ? "continuar" : "titulo",
                        from == PK_FROM_NEWGAME ? "NewGame" : from == PK_FROM_CONTINUE ? "Continue" : "ultima partida",
                        g_save.game_level, g_save.cleared_round + 1, g_save.coins);
            }
            if (g_tour.on) {
                if (to_title) { tour_mem(); pk_tour_next(&g_tour, "a rodada acabou antes"); }
                else if (pk_tour_frame(&g_tour, ui_now, tour_phase(chobi))) {
                    tour_mem();
                    pk_tour_next(&g_tour, "tempo completo");
                    to_title = 1;
                }
                if (to_title) { relaunch = 0; g_continue_mode = 0; tour_setup(&progress); }
            }
            if (to_title) {
                /* OpenLevel(titulo): solta o jogo e refaz o WB_Title (as animacoes de saida mexeram nele) */
                pk_toast_free(&g_toast);
                g_toast_req = g_vfx_script = 0;
                voice_effect_tick(0);
                if (shared_ui) {
                    pk_chobi_remove_view(chobi, shared_ui);
                    pk_widget_free(shared_ui);
                    free(shared_ui);
                    shared_ui = NULL;
                }
                sw_leave(&g_sw);
                chobi->fade = chobi->fade_to = 0.0f;
                chobi->fade_dur = chobi->bgm_dur = 0.0f;
                chobi->bgm = chobi->bgm_to = 1.0f;
                chobi->is_show = 0;
                pk_widget_free(&wsys);
                old_text_free();
                title_fadev2.on = frame_fadeout.on = 0;
                pk_widget_init(&wsys, &schema, &ios, &text, &ui_host);
                if (pk_widget_load(&wsys, PK_TITLE_UI) != 0) { pk_logf("[PK] titulo nao recarregou"); break; }
                focus = 0;
                title_focus(&wsys, focus);
                pk_chobi_add_view(chobi, &wsys);
                title = 1;
                newgame = relaunch;   /* Retry: OpenLevel do mesmo mapa, sem passar pelo titulo */
                newgame_t = PK_QUIT_MAX + 1.0f;
                if (!relaunch && !g_tour.on && !g_debug_bench) challenge_leave(&progress);
                title_focus(&wsys, focus);
                touched = 0;
                frame = 0;
                pk_video_close();
                pk_video_set_hold_last(0);
                pk_video_set_sync(1);
                video_path = PK_TITLE_MOVIE;
                video_loop = 1;
                video_t0 = 0;
                video_retries = 0;
                video_gen = g_sw.fam_gen;
                if (relaunch) continue;
                bgm_voice = pk_audio_play_bus(PK_TITLE_BGM, PK_BGM_BASE, 1, PK_AUDIO_BUS_BGM);
                pk_logf("[PK] retornando ao menu de titulo");
                continue;
            }
        }
        if (pad.buttons || stick(pad.lx) || stick(pad.ly) || stick(pad.rx) || stick(pad.ry)) touched = 1;
        float m[16], fov = 90.0f;
        if (g_sw.active) {
            /* modo de exploracao: IA_Move (esquerdo) / IA_Look (direito), zona morta radial 0,2; y para cima positivo */
            float mx = ((float)pad.lx - 128.0f) / 127.0f, my = -((float)pad.ly - 128.0f) / 127.0f;
            float lx = ((float)pad.rx - 128.0f) / 127.0f, ly = -((float)pad.ry - 128.0f) / 127.0f;
            pk_deadzone_radial(&mx, &my, 0.2f, 1.0f);
            pk_deadzone_radial(&lx, &ly, 0.2f, 1.0f);
            /* sensibilidade: no original nao muda nada (tabela vazia); aqui 50 = velocidade original (ESCOLHA do port) */
            lx *= (float)g_user.v[PK_SET_LOOK_SENS] / 5.0f;
            ly *= (float)g_user.v[PK_SET_LOOK_SENS] / 5.0f;
            if (g_user.v[PK_SET_LOOK_INVERT]) ly = -ly;
            if (g_debug_diff == 7 && g_sw.pl.control && g_sw.scene) {
                /* diagnostico (Vita3K sem botoes): anda sozinho ate o 1o volume de evento ainda nao disparado */
                for (int i = 0; i < g_sw.scene->nactors; i++) {
                    const PkSceneActor *a = &g_sw.scene->actors[i];
                    if (!a->has_box || g_sw.vol_done[i] || strcmp(a->cls, "BP_SendEventVolume")) continue;
                    if (g_sw.search_phase && !g_sw.event_scene) break;
                    float dyaw = atan2f(a->box_m[13] - g_sw.pl.pos[1], a->box_m[12] - g_sw.pl.pos[0]) * 57.29578f - g_sw.pl.yaw;
                    while (dyaw > 180.0f) dyaw -= 360.0f;
                    while (dyaw < -180.0f) dyaw += 360.0f;
                    lx = dyaw > 3.0f ? 0.6f : dyaw < -3.0f ? -0.6f : 0.0f;
                    my = fabsf(dyaw) < 30.0f ? 1.0f : 0.0f;
                    mx = 0.0f;
                    break;
                }
            }
            int can_it = g_sw.it && g_sw.search_phase && !g_sw.event_scene && !menu_open && !chobi->running &&
                         !g_sw.lose_script && !g_sw.mg_pending && !g_sw.soul_state && g_sw.pl.control;
            if (!chobi->running) g_sw.it_script = 0;
            int it_press = (pressed & SCE_CTRL_CROSS) || tap;
            if (g_debug_diff == 7 && can_it && !g_debug_pose[0]) {
                /* diagnostico: derrota -> porta do bar (15); vitoria -> banco (13): anda, mira na caixa e aperta 3 s depois do foco */
                static float s_foc, s_walk;
                static uint8_t s_skip[PK_INTERACT_MAX];
                static int s_gen;
                if (s_gen != g_tour.gen) { s_gen = g_tour.gen; memset(s_skip, 0, sizeof(s_skip)); }
                const PkTourSeg *tseg = pk_tour_seg(&g_tour);
                int k = g_sw.won && !(tseg && (tseg->flags & PK_TF_SOUL)) ? pk_interact_find(g_sw.it, 5) : -1;   /* primeiro a pilha de livros (lista de recados) */
                if (k >= 0 && (s_skip[k] || !g_sw.it->pt[k].active)) k = -1;
                /* antes, coelhos, quadros e almas sorteadas (as recusadas ou fora de alcance em 12 s ficam para tras) */
                for (int i = 0; i < g_sw.it->npt && k < 0; i++)
                    if (g_sw.it->pt[i].active && !s_skip[i] && ((g_sw.it->pt[i].soul && !g_sw.nrab) || g_sw.it->pt[i].rabbit ||
                                                               g_sw.it->pt[i].spot == (g_sw.won ? 31 : 19))) k = i;
                if (k >= 0 && (s_walk += 1.0f / 60.0f) > 25.0f) {
                    pk_logf("[PK] ponto %d fora de alcance (diagnostico)", g_sw.it->pt[k].spot);
                    s_skip[k] = 1;
                    s_walk = 0.0f;
                    k = -1;
                }
                if (k < 0 || g_debug_door) k = pk_interact_find(g_sw.it, g_sw.won ? 13 : 15);
                if (g_debug_room && g_sw.pl_in_room) k = pk_interact_find(g_sw.it, 26);
                else if (g_debug_room && g_sw.mg && g_sw.mg->fam_in_room) k = pk_interact_find(g_sw.it, 2);
                const PkSceneActor *a = k >= 0 && g_sw.it->pt[k].actor >= 0 ? &g_sw.scene->actors[g_sw.it->pt[k].actor] : NULL;
                if (a) {
                    float dx = a->box_m[12] - g_sw.pl.pos[0], dy = a->box_m[13] - g_sw.pl.pos[1];
                    float dz = a->box_m[14] - (g_sw.pl.pos[2] + PK_INTERACT_UP), dd = sqrtf(dx * dx + dy * dy);
                    if (pk_pilot_way(g_sw.pl.pos, a->box_m[12], a->box_m[13], &dx, &dy)) dz = 0.0f;   /* pelo arco */
                    g_sw.pl.yaw = atan2f(dy, dx) * 57.29578f;
                    g_sw.pl.pitch = atan2f(dz, dd) * 57.29578f;
                    my = g_sw.it->focus == k ? 0.0f : 1.0f;
                    mx = lx = ly = 0.0f;
                    static int s_pn;
                    if (s_pn++ % 300 == 0) pk_logf("[PK] piloto: ponto %d (caixa %.0f %.0f %.0f) pos %.0f %.0f %.0f foco %d ativo %d", g_sw.it->pt[k].spot, (double)a->box_m[12],
                        (double)a->box_m[13], (double)a->box_m[14], (double)g_sw.pl.pos[0], (double)g_sw.pl.pos[1], (double)g_sw.pl.pos[2], g_sw.it->focus, g_sw.it->pt[k].active);
                }
                s_foc = g_sw.it->focus >= 0 ? s_foc + 1.0f / 60.0f : 0.0f;
                it_press = s_foc >= 3.0f;
                if (it_press && k >= 0) { s_foc = s_walk = 0.0f; s_skip[k] = 1; pk_logf("[PK] interacao (diagnostico) t=%.1f s", (double)sceKernelGetProcessTimeWide() * 1e-6); }
            }
            /* GA_SearchMode_Player_SearchInteractObject: foco pela mira; X (IA_Interact) roda o script do ponto */
            int in_room = g_sw.mg && g_sw.mg->fam_in_room;
            if (g_sw.it) {
                if (can_it && g_sw.it->focus >= 0 && it_press) {
                    const char *sp = pk_interact_use(g_sw.it);
                    int used = g_sw.it->used;
                    if (used >= 0 && g_sw.it->pt[used].soul && g_sw.mg) sw_soul_open(&g_sw, used);
                    for (int i = 0; i < g_sw.nrab; i++) if (g_sw.rab[i].pt == used) g_sw.rab_cur = i;
                    if (sp && pk_chobi_run(chobi, sp) == 0) g_sw.it_script = 1;
                    else pk_logf("[SEARCH] script do ponto nao carregou: %s", sp ? sp : "(vazio)");
                } else {
                    pk_interact_set_focus(g_sw.it, can_it ? pk_interact_target(g_sw.it, g_sw.col, g_sw.pl.pos, g_sw.pl.yaw,
                                                                              g_sw.pl.pitch, g_sw.pl_in_room) : -1, in_room);
                }
            }
            if (menu_open || g_sw.it_script || g_sw.soul_state || g_sw.main_game) mx = my = lx = ly = 0.0f;
            g_sw.pl.speed_pct = (float)g_user.v[PK_SET_MOVE_SPEED];
            uint64_t pt = sceKernelGetProcessTimeWide();
            static uint64_t pl_prev;
            float pdt = pl_prev ? (float)(pt - pl_prev) * 1e-6f : 1.0f / 60.0f;
            pl_prev = pt;
            if (g_debug_pose[0] && g_sw.search_phase && g_sw.pl.control) {
                static float s_pt;
                static int   s_last = -1;
                int n = 1, k;
                for (const char *c = g_debug_pose; *c; c++) n += *c == '/';
                k = (int)(s_pt / 4.0f) % n;
                s_pt += pdt;
                const char *c = g_debug_pose;
                for (int i = 0; i < k; i++) c = strchr(c, '/') + 1;
                float q[4];
                if (sscanf(c, "%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3]) == 4) {
                    g_sw.pl.pos[0] = q[0]; g_sw.pl.pos[1] = q[1]; g_sw.pl.pos[2] = 94.0f; g_sw.pl.yaw = q[2]; g_sw.pl.pitch = q[3];
                    if (g_sw.mg && !g_sw.mg->board_ui) g_sw.mg->pv_on = 1;   /* cria o texto do placar sem partida */
                    if (k != s_last) pk_logf("[PK] pose %d: %.0f %.0f yaw %.0f pitch %.0f", k, q[0], q[1], q[2], q[3]);
                    s_last = k;
                }
            } else {
                const float was = g_sw.pl.moved;
                pk_player_update(&g_sw.pl, g_sw.col, pdt, mx, my, lx, ly);
                if (!menu_open && pdt > 0.0f) sw_footstep(&g_sw, g_sw.pl.moved - was, pdt);
            }
            sw_volumes(&g_sw, chobi);
            if (!menu_open) sw_approach_tick(&g_sw, chobi, shared_ui, pdt);
            if (g_sw.guide[0] && g_sw.guide_hide_on_move && g_sw.pl.moved - g_sw.guide_moved > 10.0f) {
                g_sw.guide[0] = 0;
                if (g_sw.it) pk_interact_guide(g_sw.it, NULL);
            }
            if (g_sw.it && !menu_open) pk_interact_update(g_sw.it, pdt);
            if (!menu_open) sw_offset_tick(&g_sw, pdt);
            if (g_sw.main_game) {
                float rig[6];
                pk_cammix_tick(&g_sw.mix, g_sw.check.mode == PK_CHECK_STATUS ? 2 : g_sw.mg && g_sw.mg->ok ? pk_maingame_camera_mode(g_sw.mg) : 0,
                               menu_open ? 0.0f : pdt, k_main_rig, rig);
                main_camera(&g_sw, rig, m);
                fov = PK_MAIN_FOV;
            } else {
                pk_cammix_reset(&g_sw.mix);
                search_camera(&g_sw, m);
                fov = (float)g_user.v[PK_SET_FOV];
                if (fov < 30.0f || fov > 140.0f) fov = 80.0f;
            }
            if (g_sw.fov_over > 0.0f) fov = g_sw.fov_over;
            if (g_sw.puke.on && !g_sw.main_game) {   /* Camera Cut do LS_PukePlayer (0,033 s em diante; antes a tela esta preta) */
                static const float one[3] = { 1.0f, 1.0f, 1.0f };
                float p[3], r[3];
                pk_puke_camera(&g_sw.puke, p, r);
                pk_ue_transform(p, r, one, m);
                fov = g_sw.puke.fov;
            }
            float shk = pk_scenefx_shake(&g_sw.sfx);   /* CameraShake: eixo Y da camera */
            for (int i = 0; i < 3 && shk != 0.0f; i++) m[12 + i] += m[4 + i] * shk;
        } else {
            /* tour automatico ate a primeira entrada: proxima camera a cada 6 s (360 frames) */
            int tour = !touched && scene.ncams > 0 && frame > 0 && frame % 360 == 0;
            if (scene.ncams > 0 && (tour || (pressed & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)))) {
                cam_idx = (cam_idx + ((tour || (pressed & SCE_CTRL_RTRIGGER)) ? 1 : scene.ncams - 1)) % scene.ncams;
                cam_from_matrix(&cam, scene.cams[cam_idx].m);
                pk_logf("[CAM] %d: %s (%s)", cam_idx, scene.cams[cam_idx].name, scene.levels[scene.cams[cam_idx].level]);
            }
            /* analogico esquerdo: anda; direito: olha; D-pad cima/baixo: sobe/desce; quadrado: rapido */
            cam.yaw += stick(pad.rx) * 2.0f;
            cam.pitch -= stick(pad.ry) * 2.0f;
            if (cam.pitch > 89.0f) cam.pitch = 89.0f;
            if (cam.pitch < -89.0f) cam.pitch = -89.0f;
            float rot[3] = { cam.pitch, cam.yaw, 0.0f }, one[3] = { 1, 1, 1 };
            pk_ue_transform(cam.pos, rot, one, m);
            float spd = (pad.buttons & SCE_CTRL_SQUARE) ? 12.0f : 4.0f;
            float fwd = -stick(pad.ly) * spd, right = stick(pad.lx) * spd;
            for (int k = 0; k < 3; k++) cam.pos[k] += m[k] * fwd + m[4 + k] * right;
            if (pad.buttons & SCE_CTRL_UP) cam.pos[2] += spd;
            if (pad.buttons & SCE_CTRL_DOWN) cam.pos[2] -= spd;
            pk_ue_transform(cam.pos, rot, one, m);
        }

        /* medicao: comeca 5 s depois de a escolha das garrafas abrir; o piloto para e a cena fica parada */
        if (g_debug_bench == 1 && g_sw.main_game && g_sw.mg && g_sw.mg->state == PKM_PLAY_DRINK && chobi->choice && chobi->fade <= 0.0f) {
            static uint64_t s_b0;
            g_debug_diff = 0;
            if (!s_b0) s_b0 = sceKernelGetProcessTimeWide();
            else if (sceKernelGetProcessTimeWide() - s_b0 > 5000000) { g_debug_bench = 2; pk_bench_start(); }
        }
        if (pk_bench_view() == 1) {   /* salao: ponto OP_EnterBar (1,36 M triangulos no prologo) */
            static const float k_eye[3] = { 539.6f, 17.7f, 184.0f }, k_rot[3] = { 0.0f, -160.0f, 0.0f }, k_one[3] = { 1, 1, 1 };
            pk_ue_transform(k_eye, k_rot, k_one, m);
            fov = 80.0f;
        }
        memcpy(g_sw.cam_m, m, sizeof(m));
        /* depois de 8 quadros cobertos (as texturas e os programas da cena nova ja foram usados) o mundo deixa de ser desenhado */
        static int s_cov, s_full_on = -1;   /* video em tela cheia desenhado no quadro anterior (full_gen) */
        int full_now = g_sw.full[0] && !g_sw.full_chroma && !g_sw.full_done && s_full_on == g_sw.full_gen;
        s_cov = world && !g_bench.on && (full_now || world_covered(chobi, g_sw.mg, menu_open)) ? s_cov + 1 : 0;
        pk_world_set_covered(world, s_cov > 8);
        if (s_cov > 8) glClearColor(0.0f, 0.0f, 0.0f, 1.0f);   /* a UI cobre 540 das 544 linhas: as 4 ultimas ficam pretas */
        else glClearColor(0.05f, 0.03f, 0.06f, 1.0f);
        if (!world || s_cov > 8 || !pk_post_on() || (g_bench.on && (g_bench.flags & BF_NOPOST)))   /* senao o ultimo passe do pk_post cobre a tela inteira */
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        /* abre depois do aquecimento (shaders compilam nos 1os quadros): o clipe tem 2 s e, se o 1o quadro
         * atrasa demais, o AvPlayer do Vita3K nunca entrega quadros */
        if (video_ok && world && frame == 60) { pk_video_open(video_path, 1); video_t0 = frame; }
        /* um AvPlayer so: com o quadrinho em video aberto (PlayMovie) ele toca o video do quadrinho (a Fam fica atras
         * do quadrinho); quadrinho fechado -> volta a Fam */
        if (g_sw.movie[0] && !chobi->comic) g_sw.movie[0] = 0;
        if (g_sw.skill_movie[0] && (!g_sw.mg || !g_sw.mg->trick || !g_sw.mg->trick->has_run)) g_sw.skill_movie[0] = 0;
        if (g_sw.full[0] && g_sw.full_done && (!g_sw.full_keep || !chobi->running)) g_sw.full[0] = 0;
        int full_movie = g_sw.full[0] != 0;   /* PlayFullscreenMovie: por cima de tudo */
        int comic_movie = !full_movie && g_sw.movie[0] != 0;
        int skill_movie = !full_movie && !comic_movie && g_sw.skill_movie[0] != 0;
        int fam_movie = !full_movie && !comic_movie && !skill_movie;
        static int s_skill_gen, s_full_gen;
        static unsigned int s_full_t0;
        static int s_vkind;              /* de que tela e o quadro que o decodificador mostra (1 = Fam) */
        static PkVideoFrame s_famk;      /* Fam atras do video da carta (no original outro player, MP_MainGame_Runskill_Video); APROXIMACAO: parada */
        PK_AT("video");
        pk_hitch_mark(PK_HP_LOGIC);
        /* Fam: video do ultimo PlayFamAnim (STANDBY padrao em loop ate o 1o); o mesmo video pedido de novo recomeca */
        const char *fam_path = g_sw.fam[0] ? g_sw.fam : PK_FAM_STANDBY;
        int fam_loop = g_sw.fam[0] ? g_sw.fam_loop : 1;
        const char *want = full_movie ? g_sw.full : comic_movie ? g_sw.movie : skill_movie ? g_sw.skill_movie : fam_path;
        int want_loop = full_movie ? 0 : comic_movie ? g_sw.movie_loop : skill_movie ? 0 : fam_loop;
        if (video_ok && world && frame > 60 && !menu_open &&
            (strcmp(video_path, want) || (fam_movie && video_gen != g_sw.fam_gen) ||
             (full_movie && s_full_gen != g_sw.full_gen) ||
             (skill_movie && s_skill_gen != g_sw.skill_gen))) {
            if (skill_movie && s_vkind == 1 && pk_video_keep(&s_famk) != 0) { s_famk.tex = 0; pk_logf("[VIDEO] Fam some durante o video da carta (AvPlayer)"); }
            pk_video_close();
            video_path = want;
            if (skill_movie) s_skill_gen = g_sw.skill_gen;
            else if (full_movie) { s_full_gen = g_sw.full_gen; s_full_t0 = frame; }
            else if (!comic_movie) video_gen = g_sw.fam_gen;
            pk_video_set_hold_last(!want_loop);   /* MediaTexture fica no ultimo quadro sem loop */
            pk_video_open(video_path, want_loop);
            video_t0 = frame;
            video_retries = 0;
        }
        PkVideoFrame vf = { 0 };
        if (world) {
            static PkVideoFrame s_paused;   /* PauseMovie: segura o quadro atual do quadrinho */
            static int s_hold_gen;
            int fhold = fam_movie && g_sw.fam_hold > 0.0f && s_hold_gen == g_sw.fam_gen;   /* 1o quadro ja mostrado */
            static uint64_t s_hold_t;
            static int s_hold_log;
            uint64_t hnow = sceKernelGetProcessTimeWide();
            if (fhold && s_hold_log != s_hold_gen) { s_hold_log = s_hold_gen; pk_logf("[SEARCH] HoldFirstFrame: 1o quadro parado por %.2f s", (double)g_sw.fam_hold); }
            if (fhold && !menu_open) g_sw.fam_hold -= (float)(hnow - s_hold_t) * 1e-6f;
            s_hold_t = hnow;
            int hold = (menu_open || fhold || (comic_movie && g_sw.movie_pause)) && s_paused.tex;
            if (menu_open) s_full_t0++;
            int vplaying = hold ? 1 : pk_video_update(&vf);
            if (hold) vf = s_paused;
            else s_paused = vf;
            if (fam_movie && vf.tex && !vf.stale && video_gen == g_sw.fam_gen) s_hold_gen = g_sw.fam_gen;
            /* ate o 1o quadro do clipe novo fica o ultimo do anterior, mas so se os dois forem da mesma tela */
            int vkind = full_movie ? 4 : comic_movie ? 3 : skill_movie ? 2 : 1;
            if (!vf.stale && vf.tex) s_vkind = vkind;
            if (s_famk.tex && !skill_movie && (!fam_movie || (!vf.stale && vf.tex))) { pk_video_keep(NULL); s_famk.tex = 0; }
            else if (s_vkind != vkind) vf.tex = 0;
            if (skill_movie && g_sw.mg && vf.tex && !vf.stale && s_skill_gen == g_sw.skill_gen && !g_sw.mg->tf.first) {
                g_sw.mg->tf.first = 1;
                g_sw.mg->tf.video_s = pk_video_length();
            }
            {   /* fluidez do video da carta: quanto cada quadro (41,7 ms) ficou na tela */
                static int s_fn, s_fi = -1, s_ft, s_fk;
                static uint64_t s_f0, s_fl;
                static uint32_t s_fmax, s_fmin;
                if (skill_movie && !vf.stale && vf.tex) {
                    s_ft++;
                    if (vf.frame != s_fi) {
                        if (!s_fn) { s_f0 = hnow; s_fmax = 0; s_fmin = ~0u; s_ft = 0; }
                        else {
                            uint32_t d = (uint32_t)(hnow - s_fl);
                            if (d > s_fmax) s_fmax = d;
                            if (d < s_fmin) s_fmin = d;
                        }
                        s_fi = vf.frame;
                        s_fk = s_ft;
                        s_fl = hnow;
                        s_fn++;
                    }
                } else if (!skill_movie && s_fn) {
                    if (s_fn > 1) pk_logf("[VIDEO] carta: %d quadros em %.2f s, cada um na tela de %u a %u ms; jogo a %.1f FPS", s_fn, (double)(s_fl - s_f0) * 1e-6,
                                          (unsigned)s_fmin / 1000, (unsigned)s_fmax / 1000, s_fk * 1e6 / (double)(s_fl - s_f0 + 1));
                    s_fn = 0;
                    s_fi = -1;
                }
            }
            /* fim do video da Fam ou do truque sem loop (OnEndReached -> HandleFinished) */
            if (skill_movie && !vplaying && vf.tex && !g_sw.skill_done && s_skill_gen == g_sw.skill_gen) g_sw.skill_done = 1;
            if (full_movie && s_full_gen == g_sw.full_gen && !g_sw.full_done) {
                if (!vplaying && vf.tex) g_sw.full_done = 1;
                else if (frame - s_full_t0 > 15 * 60) {   /* MaxWaitSeconds padrao */
                    pk_logf("[SEARCH] PlayFullscreenMovie: sem fim em 15 s, fechando");
                    g_sw.full_done = 1;
                }
                if (g_sw.full_done) pk_logf("[SEARCH] PlayFullscreenMovie terminou");
            }
            if (fam_movie && !vplaying && vf.tex && !g_sw.fam_done && video_gen == g_sw.fam_gen)
                g_sw.fam_done = 1;
            /* so o AvPlayer: as vezes nao entrega quadro nenhum numa abertura; reabrir resolve (ate 5x) */
            if (video_t0 && !vf.tex && frame - video_t0 > 180 && video_retries < 5) {
                pk_logf("[VIDEO] sem quadro em %u quadros, reabrindo (%d)", frame - video_t0, ++video_retries);
                pk_video_close();
                pk_video_open(video_path, want_loop);
                video_t0 = frame;
            }
            static float s_vr[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
            if (fam_movie && vf.tex && !vf.stale) pk_famrect(video_path, s_vr);   /* stale: ainda e o clipe anterior */
            pk_world_set_video_rect(world, s_vr);
            const PkVideoFrame *wf = s_famk.tex ? &s_famk : &vf;
            pk_world_set_video(world, PK_FAM_MATERIAL, ((!fam_movie && !s_famk.tex) || g_sw.fam_fb_on || g_sw.fam_hidden) ? 0 : wf->tex, wf->u1, wf->v1);
            static uint64_t s_mt;
            PK_AT("boca"); sw_mouth_tick(&g_sw, &vf, video_path, fam_movie && !g_sw.fam_fb_on && !g_sw.fam_hidden, menu_open || !s_mt ? 0.0f : (float)(hnow - s_mt) * 1e-6f);
            s_mt = hnow;
            voice_effect_tick(g_sw.mg ? g_sw.mg->game_level : 0);
        }
        PK_AT("luz e pos");
        pk_hitch_mark(PK_HP_VIDEO);
        pk_uiw_frame_begin();
        uint64_t t0 = sceKernelGetProcessTimeWide();
        if (world) {
            static uint64_t s_pt;
            sw_light_tick(&g_sw);
            sw_glow_tick(&g_sw, menu_open || !s_pt ? 0.0f : (float)(t0 - s_pt) * 1e-6f);
            sw_post_tick(&g_sw, m, fov, menu_open || !s_pt ? 0.0f : (float)(t0 - s_pt) * 1e-6f);
            s_pt = t0;
        }
        uint32_t b_cpu = 0, b_gpu = 0;
        uint64_t b_t = 0;
        if (g_bench.on) { glFinish(); b_t = sceKernelGetProcessTimeWide(); }
        pk_uimask_enable(!(g_bench.on && (g_bench.flags & BF_UIFULL)));
        pk_post_set_low(g_bench.on ? (g_bench.flags & BF_LOW) != 0 : g_tour.on ? !g_tour.pass : g_user.v[PK_SET_RESOLUTION] != 0);
        PK_AT("mundo");
        if (world) pk_world_draw(world, m, fov, (float)SCREEN_W / (float)SCREEN_H);
        draw_us_sum += sceKernelGetProcessTimeWide() - t0;
        if (g_bench.on) {
            b_cpu = (uint32_t)(sceKernelGetProcessTimeWide() - b_t);
            glFinish();
            uint64_t t = sceKernelGetProcessTimeWide();
            b_gpu = (uint32_t)(t - b_t);
            b_t = t;
        }
        PK_AT("interface");
        pk_hitch_mark(PK_HP_WORLD);
        /* fade de camera (abaixo da UI), fala (WB_SharedDialogue) e quadrinhos (WB_ComicEvent) */
        if (chobi->fade > 0.0f) {
            pk_ui_begin();
            pk_ui_rect(0, 0, 960, 544, (uint32_t)((chobi->fade > 1.0f ? 1.0f : chobi->fade) * 255.0f));
            pk_ui_end();
        }
        draw_board_ui(&g_sw, m, fov);
        draw_world_ui(menu_open ? NULL : shared_ui, chobi, g_sw.hud, g_sw.mg, comic_movie ? &vf : NULL, skill_movie ? &vf : NULL);
        if (g_sw.it && g_sw.it->ui_ok && !menu_open) pk_uiw_draw(&g_sw.it->ws, 0, 0, 0);
        s_full_on = full_movie && vf.tex && s_full_gen == g_sw.full_gen ? g_sw.full_gen : -1;
        if (full_movie && vf.tex && s_full_gen == g_sw.full_gen) {
            pk_ui_begin();
            if (g_sw.full_chroma) pk_ui_image_chroma(vf.tex, 0, 0, SCREEN_W, SCREEN_H, 0, 0, vf.u1, vf.v1, 0xFFFFFFFFu);
            else pk_ui_image(vf.tex, 0, 0, SCREEN_W, SCREEN_H, 0, 0, vf.u1, vf.v1, 0xFFFFFFFFu);
            pk_ui_end();
        }
        if (chobi->sui && !menu_open) {   /* ShowScreenImage, WhiteOut, ItemGet/SoulResult */
            if (chobi->sui->scr.ndraws) pk_uiw_draw(&chobi->sui->scr, 0, 0, 0);
            if (chobi->sui->white.ndraws) pk_uiw_draw(&chobi->sui->white, 0, 0, 0);
            if (chobi->sui->modal) pk_uiw_draw(chobi->sui->modal, 0, 0, 0);
        }
        if (g_sw.mg && g_sw.mg->tf.a > 0.0f && !menu_open) {   /* fade do video da carta: acima de toda a UI */
            pk_ui_begin();
            pk_ui_rect(0, 0, SCREEN_W, SCREEN_H, (uint32_t)(g_sw.mg->tf.a * 255.0f));
            pk_ui_end();
        }
        if (menu_open) {
            const PkWidgetSys *ly[4];
            int nl = pk_gamemenu_layers(&gmenu, ly);
            for (int i = 0; i < nl; i++) {
                if (i == nl - 1 && gmenu.chobi.fade > 0.0f) {   /* FadeOut do CS_Menu_Exit: abaixo da fala da saida */
                    pk_ui_begin();
                    pk_ui_rect(0, 0, 960, 544, (uint32_t)((gmenu.chobi.fade > 1.0f ? 1.0f : gmenu.chobi.fade) * 255.0f));
                    pk_ui_end();
                }
                pk_uiw_draw(ly[i], 0, 0, 0);
            }
        }
        if (world) {   /* salvamento automatico: aviso quando o arquivo esta no cartao */
            static uint64_t s_tt;
            uint64_t tn = sceKernelGetProcessTimeWide();
            if (g_toast_req && pk_saver_done() != g_toast_base) { g_toast_req = 0; pk_toast_show(&g_toast); }
            if (pk_toast_tick(&g_toast, s_tt ? (float)(tn - s_tt) * 1e-6f : 0.0f)) pk_uiw_draw(&g_toast.ws, 0, 0, 0);
            s_tt = tn;
        }
        if (g_diag && mip_chains > 0) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(SCREEN_W - 28, SCREEN_H - 28, 20, 20);
            glClearColor(mip_only0 ? 1.0f : 0.0f, mip_only0 ? 0.0f : 1.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            glDisable(GL_SCISSOR_TEST);
        }
        pk_uiw_frame_end();
        trophy_draw(menu_open, 944.0f, 532.0f);
        save_notice();
        photo_tick();
        PK_AT("teste");
        if (g_tour.on) tour_probe(chobi, shared_ui, &gmenu, menu_open);
        /* Sem um desenho na tela com o scissor ligado, nada chega a ela depois dos FBO do pk_post (ficam quadros velhos; o log
         * nao acusa). Causa exata no vitaGL desconhecida; testado no Vita3K em 2026-12-23: glDisable, ligar/desligar sem
         * desenhar e glClear sem scissor nao resolvem, este sim. Antes o quadradinho de diagnostico fazia isso sem querer */
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, SCREEN_W, SCREEN_H);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        int b_end = 0;
        if (g_bench.on) {
            glFinish();
            PkWorldStats bs = { 0 };
            pk_world_stats(world, &bs);
            b_end = pk_bench_frame(b_cpu, b_gpu, (uint32_t)(sceKernelGetProcessTimeWide() - b_t), bs.draws, bs.tris);
        }
        PK_AT("troca de buffers");
        pk_hitch_mark(PK_HP_UI);
        frame_swap();
        pk_hitch_mark(PK_HP_SWAP);
        pk_hitch_frame();
        pk_uiw_tick();
        if (b_end || g_tour_quit) break;
        PK_AT("limpeza de memoria");
        if (g_tour_stress) { if (frame % 45 == 44) mem_trim(world, 30, "teste"); }   /* " solta": libera e recarrega o tempo todo */
        else if (frame % 300 == 299 && (unsigned)mallinfo().uordblks > MEM_HIGH) mem_trim(world, 600, "memoria alta");
        PK_AT("fim do quadro");

        frame++;
        fps_frames++;
        uint64_t now = sceKernelGetProcessTimeWide();
        if (now - fps_t0 >= 5000000) {
            PkWorldStats st = { 0 };
            if (world) pk_world_stats(world, &st);
            pk_logf("[PERF] %.1f FPS (limite %d), draw (CPU) %u us/frame, %d draws, %d tris, %d culled",
                    (double)(fps_frames * 1e6f / (float)(now - fps_t0)), !g_bench.on && !g_tour.on && !g_debug_bench && g_user.v[PK_SET_FRAME_RATE] == 0 ? 30 : 60, (unsigned)(draw_us_sum / fps_frames), st.draws,
                    st.tris, st.culled);
            pk_hitch_perf();
            pk_logf("[PERF] mixer de som: %u us por grao de 21 ms (pior %u)", pk_audio_recent_mix_us(), pk_audio_worst_mix_us());
            pk_pf_stats();
            clocks_check();
            fps_t0 = now;
            fps_frames = 0;
            draw_us_sum = 0;
        }
    }

    if (g_tour.on) {
        pk_tour_tables(&g_tour, "INTERROMPIDO antes do fim");
        pk_tour_out(&g_tour, tour_files_hash() == g_tour_files ? "arquivos do jogador (saves e configuracoes): intactos" : "arquivos do jogador (saves e configuracoes): MUDARAM");
    }
    pk_watch_stop();
    pk_pf_stop();   /* antes de soltar o mundo e os pacotes que a thread le */
    pk_video_close();
    if (menu_open) pk_gamemenu_close(&gmenu);
    pk_uiw_shutdown();
    pk_widget_free(&wsys);
    pk_widget_free(&bsys);
    pk_chobi_free(chobi);
    free(chobi);
    pk_toast_free(&g_toast);
    pk_mouth_free(&g_sw.mouth);
    if (shared_ui) { pk_widget_free(shared_ui); free(shared_ui); }
    pk_world_destroy(world);
    pk_collide_free(g_sw.col);
    pk_scene_free(&scene);
    if (have_ios) pk_audio_shutdown();
    pk_saver_wait();
    pk_trophy_np_finish();
    pk_logf("[PK] exit");
    pk_log_flush(); sceKernelExitProcess(0);
    return 0;
}
