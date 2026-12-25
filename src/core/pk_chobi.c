/* ChobiScript: ver pk_chobi.h.
 *
 * Do executavel (PUKEY_GODDESS_SHOT_TRICK-Win64-Shipping.exe):
 * - BCS_ChobiCommand_Dialogue: ctor 0x144d7bee0 (WaitTimeAfterFinishTextAnimation 0, Auto false, MaxWaitSeconds 30,
 *   TextSpeed 1); Execute 0x144d7c790 (liga HandleTextAnimationFinished 0x144d7d7e0 e HandleTextRevealed
 *   0x144d7d920 aos eventos do BCS_DialogueSubsystem). Voz: BCS_ChobiSettings.DialogueVoiceDirectory
 *   (/Game/Bacchus/Audio/Voice) + chave do texto; DialogueNextSound = SE/TextNext.
 * - Revelacao: BCS_GameUserSettings.GetTextRevealIntervalSeconds 0x144db7e00 / AdvanceTextReveal 0x144db6bf0 com os
 *   parametros por TextSpeedType de BCS_DeveloperSettings_UserSettings (CDO +0xc0, ctor 0x144db1f30). O array vem
 *   vazio (nao ha entrada no DefaultGame.ini) -> padrao {0,1 s, 1 caractere, nao instantaneo} e escala 1,0
 *   (DialogueTextSpeedScale, ctor 0x144d0e3f0) -> 1 caractere a cada 0,1 s.
 * - WB_MainGame_DialogueText (bytecode): texto com "\r\n" usa 2 linhas (WidgetSwitcher 1); FadeIn ao mostrar,
 *   FadeOut quando o texto fica vazio; ao revelar tudo: timer de 1,0 s -> BroadcastFinishDialogueTextAnimation;
 *   esperando "proxima" -> anima WaitLoop (inicio 0,7 s, loop infinito).
 * - Padroes dos construtores: CBS_Command_Weight.Weight 1,0 (0x14448f210); FadeIn/FadeOut Duration 1,0 e Wait true
 *   (0x144d65ed0 / 0x144d661b0); PlaySE Volume 1,0 (0x144d64c20); SetBGMVolume Volume 1,0, Duration 0,5, Wait false
 *   (0x144d65230); PlayBGM FadeInTime 1, FadeOutTime 1, bKeepAfterScriptEnd false (0x144d646d0); StopBGM FadeOutTime
 *   1 (0x144d65760, Execute 0x144d65790 = StopBGM(true, max(FadeOut,0))); ComicBlackOut Duration 0,5, Color FColor
 *   (0,0,0,255), Wait true (0x144d7b590); HideComicBlackOut Duration 0,5, Wait false (0x144d7eab0); ChangeComicImage
 *   Duration 0,4, Wait false, Transition 0 (0x144d7a7c0).
 * - Quadrinhos (BCS_ComicEventWidget / WB_ComicEvent): StartComic Execute 0x144d8be60 cria o widget e chama
 *   ChobiPlayIn (FadeIn + WB_Common_Frame.FadeIn), sem esperar; EndComic 0x144d7e8a0 chama ChobiPlayOut (FadeOut +
 *   frame FadeOut; no fim RemoveFromParent), sem esperar. ChangeComicImage 0x144d7ad20 -> ChobiChangeImage(tex, full)
 *   (bytecode: Update Display Image + SetBrushFromTexture(tex, true) + DrawAs 3 + anim ChangeImage); espera Duration
 *   so com Wait. ComicBlackOut 0x144d7b680 / Hide 0x144d7eb50 -> 0x144d94c90: cria "BCS_InnerBlackImage" no
 *   CanvasPanel raiz (ancoras 0..1, ZOrder = ZOrder do slot do BCS_CommonFrameWidget - 5) e anima o alfa (cor x alfa,
 *   visibilidade 3 se > 0, senao 1) ate 1 (BlackOut) ou 0 (Hide) em Duration; 0x144d96840 mantem a moldura por cima
 *   (ZOrder = maior dos outros + 100). */
#include "pk_chobi.h"
#include "pk_rabbit.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_audio.h"
#include "pk_post.h"
#include "pk_prefetch.h"
#include "pk_oodle.h"   /* PK_OODLE_SAFE_SPACE */
#include "pk_smesh.h"   /* pk_game_path_to_ios */
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define CH_LOG pk_logf
#else
#define CH_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define DIALOGUE_PKG   "/Game/Bacchus/Art/UI/MainGame/WB_MainGame_DialogueText"
#define DIALOGUE_NODE  "WB_MainGame_DialogueText"
#define COMIC_PKG      "/Game/Bacchus/Art/UI/Comic/WB_ComicEvent"
#define FRAME_PKG      "/Game/Bacchus/Art/UI/Common/WB_Common_Frame"
#define VOICE_DIR      "/Game/Bacchus/Audio/Voice/"
#define NEXT_SOUND     "/Game/Bacchus/Audio/SE/TextNext"
#define REVEAL_FINISH_WAIT 1.0f   /* "Wait Finish Read Timer" */
#define WAITLOOP_START     0.7f

static int32_t rd32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

/* ---------------------------------------------------------------- carga */

/* PlayFamAnimNoVoice/KeepCamera: PlayerAnim e Script guardados na area da lista de escolhas (192 bytes) */
#define FAM_XLEN 96
#define FAM_PANIM(k)  ((char *)(k)->list)
#define FAM_SCRIPT(k) ((char *)(k)->list + FAM_XLEN)

static const struct { const char *cls; uint8_t kind; } k_kinds[] = {
    { "CBS_ScriptAsset", PKC_SCRIPT }, { "CBS_Command_Comment", PKC_COMMENT }, { "CBS_Command_Wait", PKC_WAIT },
    { "CBS_Command_Random", PKC_RANDOM }, { "CBS_Command_Weight", PKC_WEIGHT },
    { "BCS_ChobiCommand_Dialogue", PKC_DIALOGUE }, { "BCS_ChobiCommand_FadeIn", PKC_FADE_IN },
    { "BCS_ChobiCommand_FadeOut", PKC_FADE_OUT }, { "BCS_ChobiCommand_PlaySE", PKC_PLAY_SE },
    { "BCS_ChobiCommand_SetBGMVolume", PKC_SET_BGM_VOLUME },
    { "CBS_Command_RunScript", PKC_RUN_SCRIPT }, { "CBS_Command_If", PKC_IF }, { "CBS_Command_Jump", PKC_JUMP },
    { "CBS_Command_Label", PKC_LABEL }, { "BCS_ChobiCommand_WaitNext", PKC_WAIT_NEXT },
    { "BCS_ChobiCommand_PlayBGM", PKC_PLAY_BGM }, { "BCS_ChobiCommand_StopBGM", PKC_STOP_BGM },
    { "BCS_ChobiCommand_VoiceSyncDialogue", PKC_DIALOGUE },
    { "BCS_ChobiCommand_StartComic", PKC_START_COMIC }, { "BCS_ChobiCommand_EndComic", PKC_END_COMIC },
    { "BCS_ChobiCommand_ChangeComicImage", PKC_CHANGE_COMIC_IMAGE },
    { "BCS_ChobiCommand_ComicBlackOut", PKC_COMIC_BLACKOUT },
    { "BCS_ChobiCommand_HideComicBlackOut", PKC_HIDE_COMIC_BLACKOUT },
    { "CBS_Command_Switch", PKC_SWITCH }, { "CBS_Command_Case", PKC_CASE },
    { "BCS_ChobiCommand_WarpPlayer", PKC_WARP_PLAYER },
    { "BCS_ChobiCommand_EnablePlayerControl", PKC_PLAYER_CONTROL },
    { "BCS_ChobiCommand_DisablePlayerControl", PKC_PLAYER_CONTROL },
    { "BCS_ChobiCommand_StartSearchMode", PKC_START_SEARCH_MODE },
    { "BCS_ChobiCommand_ShowSubLevel", PKC_SUB_LEVEL }, { "BCS_ChobiCommand_HideSubLevel", PKC_SUB_LEVEL },
    { "BCS_ChobiCommand_WaitEvent", PKC_WAIT_EVENT },
    { "BCS_ChobiCommand_ShowInputGuide", PKC_INPUT_GUIDE }, { "BCS_ChobiCommand_HideInputGuide", PKC_INPUT_GUIDE },
    { "BCS_ChobiCommand_StartMainGame", PKC_MAIN_GAME }, { "BCS_ChobiCommand_EndMainGame", PKC_MAIN_GAME },
    { "BCS_ChobiCommand_SetCameraOffset", PKC_CAMERA_OFFSET }, { "BCS_ChobiCommand_ResetCameraOffset", PKC_CAMERA_OFFSET },
    { "BCS_ChobiCommand_SetDepthOfField", PKC_CAMERA_FX }, { "BCS_ChobiCommand_ResetDepthOfField", PKC_CAMERA_FX },
    { "BCS_ChobiCommand_RadialBlur", PKC_CAMERA_FX }, { "BCS_ChobiCommand_EnableDrunkEffect", PKC_CAMERA_FX },
    { "BCS_ChobiCommand_SetDrunkEffectLevel", PKC_CAMERA_FX },
    { "BCS_ChobiCommand_SetVignette", PKC_CAMERA_FX }, { "BCS_ChobiCommand_ResetVignette", PKC_CAMERA_FX },
    { "BCS_ChobiCommand_ShowBoard", PKC_BOARD }, { "BCS_ChobiCommand_HideBoard", PKC_BOARD },
    { "BCS_ChobiCommand_WaitChoice", PKC_WAIT_CHOICE }, { "BCS_ChobiCommand_WaitChoiceWithHelp", PKC_WAIT_CHOICE },
    { "BCS_ChobiCommand_PlayFullscreenMovie", PKC_FULLSCREEN }, { "BCS_ChobiCommand_ShowBlackBelt", PKC_BLACK_BELT },
    { "BCS_ChobiCommand_PreloadClass", PKC_PRELOAD_CLASS },
    { "BCS_ChobiCommand_PlayMovie", PKC_MOVIE }, { "BCS_ChobiCommand_PreloadMovie", PKC_MOVIE },
    { "BCS_ChobiCommand_StopMovie", PKC_MOVIE },
    { "BCS_ChobiCommand_ShowSearchFam", PKC_SEARCH_FAM }, { "BCS_ChobiCommand_HideSearchFam", PKC_SEARCH_FAM },
    { "BCS_ChobiCommand_SetPlayerLocation", PKC_PLAYER_PLACE }, { "BCS_ChobiCommand_SetPlayerRotation", PKC_PLAYER_PLACE },
    { "BCS_ChobiCommand_PlaySearchFamAnim", PKC_FAM_ANIM },
    { "BCS_ChobiCommand_PlayFamAnim", PKC_FAM_ANIM }, { "BCS_ChobiCommand_PlayPlayerAnim", PKC_PLAYER_ANIM },
    { "BCS_ChobiCommand_HidePlayerAnim", PKC_HIDE_PLAYER_ANIM },
    { "BCS_ChobiCommand_AddGlass", PKC_ADD_GLASS }, { "BCS_ChobiCommand_WaitSelectGlass", PKC_WAIT_SELECT_GLASS },
    { "BCS_ChobiCommand_RemoveAllGlasses", PKC_REMOVE_GLASSES },
    { "BCS_ChobiCommand_HideFrame", PKC_HIDE_FRAME },
    { "BCS_ChobiCommand_RestartMainGame", PKC_RESTART_MAIN_GAME },
    { "BP:BP_ChobiCommand_AddCoinBattleWin_C", PKC_BATTLE_WIN_COIN },
    { "BP:BP_ChobiCommand_HideCoinUI_C", PKC_HIDE_COIN_UI },
    { "BCS_ChobiCommand_AchieveEnding", PKC_ACHIEVE_ENDING },
    { "BCS_ChobiCommand_ChoiceDialogue", PKC_DIALOGUE }, { "BCS_ChobiCommand_AcceptDialogue", PKC_DIALOGUE },
    { "CBS_Command_CallFunction", PKC_CALL_FUNCTION },
    { "BCS_ChobiCommand_WhiteOut", PKC_WHITE_OUT }, { "BCS_ChobiCommand_HideWhiteOut", PKC_WHITE_OUT },
    { "BCS_ChobiCommand_ShowScreenImage", PKC_SCREEN_IMAGE }, { "BCS_ChobiCommand_HideScreenImage", PKC_SCREEN_IMAGE },
    { "BCS_ChobiCommand_WaitFullscreenMovie", PKC_WAIT_FULLSCREEN },
    { "BCS_ChobiCommand_HideFullscreenMovie", PKC_HIDE_FULLSCREEN },
    { "BCS_ChobiCommand_PlaySkillMovie", PKC_FULLSCREEN },
    { "BCS_ChobiCommand_ShowItemGet", PKC_ITEM_GET }, { "BCS_ChobiCommand_ShowSoulResult", PKC_SOUL_RESULT },
    { "BCS_ChobiCommand_SetKeyItemDisplayHidden", PKC_KEY_DISPLAY },
    { "BCS_ChobiCommand_ApproveLevelAdvance", PKC_APPROVE_LEVEL },
    { "BCS_ChobiCommand_WaitPickKeyItems", PKC_PICK_KEYS },
    { "BCS_ChobiCommand_AddCoin", PKC_ADD_COIN }, { "BCS_ChobiCommand_DialogueNoVoice", PKC_DIALOGUE },
    { "BCS_ChobiCommand_SetComicDialoguePosition", PKC_COMIC_DLG_POS },
    { "BCS_ChobiCommand_ShowComicChromaKey", PKC_COMIC_CHROMA }, { "BCS_ChobiCommand_ShowComicFlipbook", PKC_COMIC_FLIPBOOK },
    { "BCS_ChobiCommand_SetFamRoomDocumentsRead", PKC_FAM_NIGHT }, { "BCS_ChobiCommand_ClearFamRoomMorningTalk", PKC_FAM_NIGHT },
    { "BCS_ChobiCommand_RecordOneNight", PKC_FAM_NIGHT }, { "BCS_ChobiCommand_ResumeSearchMode", PKC_FAM_NIGHT },
    { "BCS_ChobiCommand_MarkTipAcquired", PKC_MARK }, { "BCS_ChobiCommand_MarkPaintingSeen", PKC_MARK },
    { "BCS_ChobiCommand_ShowTipsList", PKC_TIPS_LIST }, { "BCS_ChobiCommand_ShowTutorial", PKC_TUTORIAL }, { "BCS_ChobiCommand_ShowRabbitMemo", PKC_TUTORIAL },
    { "BCS_ChobiCommand_SetFamInRoom", PKC_FAM_ROOM }, { "BCS_ChobiCommand_SetPlayerInFamRoom", PKC_FAM_ROOM },
    { "BCS_ChobiCommand_UseBarDrink", PKC_BAR_DRINK }, { "BCS_ChobiCommand_PrepareBoardDrinkPreview", PKC_BAR_DRINK },
    { "BCS_ChobiCommand_ShowBoardDrinkPreview", PKC_BAR_DRINK }, { "BCS_ChobiCommand_EndBoardDrinkPreview", PKC_BAR_DRINK },
    { "BCS_ChobiCommand_ApplyBattleStartBonus", PKC_BAR_DRINK },
    { "BCS_ChobiCommand_BoardFaceToCamera", PKC_BOARD_FACE }, { "BCS_ChobiCommand_BoardEndFaceToCamera", PKC_BOARD_FACE },
    { "BCS_ChobiCommand_SetGlassLabel", PKC_GLASS_LABEL }, { "BCS_ChobiCommand_SetCameraFOV", PKC_CAMERA_FOV },
    { "BP:BP_ChobiCommand_ShowSelectGlassGuide_C", PKC_GLASS_GUIDE },
    { "BP:BP_ChobiCommand_HideSelectGlassGuide_C", PKC_GLASS_GUIDE },
    { "BCS_ChobiCommand_PlayFamAnimNoVoice", PKC_FAM_ANIM }, { "BCS_ChobiCommand_PlayFamAnimKeepCamera", PKC_FAM_ANIM },
    { "CBS_Command_Log", PKC_NOP },
    { "BP:BP_ChobiCommand_StopInteractAura_C", PKC_NOP },   /* aura Niagara: nao desenhada */
};

static float fval(const PkPropVal *v, int n, const char *name, float def)
{
    const PkPropVal *p = pk_uprops_find(v, n, name);
    return p ? pk_prop_f32(p) : def;
}

static uint8_t bval(const PkPropVal *v, int n, const char *name, uint8_t def)
{
    const PkPropVal *p = pk_uprops_find(v, n, name);
    return p ? (uint8_t)pk_prop_bool(p) : def;
}

/* TArray<UObject*> de exports -> indices no pool do script (*off = inicio); devolve o tamanho */
static uint16_t refs(PkChobiScript *sc, const PkSchema *s, const PkPropVal *v, int n, const char *name, uint16_t *off,
                     const char *who)
{
    *off = (uint16_t)sc->npool;
    const PkPropVal *p = pk_uprops_find(v, n, name);
    if (!p || p->zero) return 0;
    static const uint8_t *el[PKC_MAX_CMDS];
    int k = pk_prop_array(s, p, el, PKC_MAX_CMDS);   /* devolve o total (pode passar de max) */
    if (k > PKC_MAX_CMDS) { CH_LOG("[CHOBI] %s.%s: %d itens (limite %d)", who, name, k, PKC_MAX_CMDS); k = PKC_MAX_CMDS; }
    int m = 0;
    for (int i = 0; i < k; i++) {
        int32_t x = rd32(el[i]);
        if (x <= 0) continue;
        if (sc->npool >= sc->pool_cap) {
            int nc = sc->pool_cap ? sc->pool_cap * 2 : 256;
            int16_t *np = (int16_t *)realloc(sc->pool, (size_t)nc * sizeof(*np));
            if (!np) { CH_LOG("[CHOBI] %s: sem memoria para as listas", sc->name); break; }
            sc->pool = np;
            sc->pool_cap = nc;
        }
        sc->pool[sc->npool++] = (int16_t)(x - 1);
        m++;
    }
    return (uint16_t)m;
}

/* FText: u32 flags, i8 historico; 11 = StringTableEntry (FName tabela + FString chave) */
static void text_key(const PkPropVal *p, char *out, size_t cap)
{
    out[0] = 0;
    if (!p || p->zero || p->size < 5) return;
    int8_t hist = (int8_t)p->data[4];
    if (hist == 11 && p->size >= 5 + 8 + 4) {
        int32_t len = rd32(p->data + 13);
        if (len > 1 && (uint32_t)(17 + len) <= p->size) {
            snprintf(out, cap, "%.*s", (int)(len - 1), (const char *)p->data + 17);
            return;
        }
    }
    if (hist != -1) CH_LOG("[UNIMPLEMENTED] ChobiScript: FText com historico %d", hist);
}

/* FText literal (historico 0 = Base): u32 flags, i8 0, FString namespace, chave, texto de origem (ASCII) */
static void text_literal(const PkPropVal *p, char *out, size_t cap)
{
    out[0] = 0;
    if (!p || p->zero || p->size < 5 || p->data[4] != 0) return;
    uint32_t o = 5;
    for (int k = 0; k < 3; k++) {
        if (o + 4 > p->size) return;
        int32_t len = rd32(p->data + o);
        o += 4;
        if (len < 0 || (uint32_t)len > p->size - o) { CH_LOG("[UNIMPLEMENTED] ChobiScript: FText literal em UTF-16"); return; }
        if (k == 2 && len > 1) snprintf(out, cap, "%.*s", (int)(len - 1), (const char *)p->data + o);
        o += (uint32_t)len;
    }
}

/* InstancedStruct: i32 struct, i32 tamanho, dados = propriedades do struct (aqui: u16 cabecalho + SoftObjectPath:
 * FName pacote (u32 indice, u32 numero), FName asset, FString sub) -> '/Game/...' do pacote (ios != 0: caminho no IoStore) */
static void soft_path(const PkZenPackage *z, const PkPropVal *p, int ios, char *out, size_t cap, const char *who)
{
    out[0] = 0;
    if (!p || p->zero || p->size < 8 + 2 + 8) return;
    int32_t sz = rd32(p->data + 4);
    const uint8_t *d = p->data + 8;
    if (sz < 2 + 8 || (uint32_t)(8 + sz) > p->size) return;
    uint32_t ni = (uint32_t)rd32(d + 2), num = (uint32_t)rd32(d + 6);
    const char *nm0 = ni < z->name_count ? z->names[ni] : NULL;
    if (nm0 && (!strncmp(nm0, "/Game/", 6) || !strncmp(nm0, "/Engine/", 8))) {   /* ex. /Engine/EngineResources/Black */
        /* FName com numero: k > 0 -> sufixo _{k-1} (ex. bgm150 + 3 = bgm150_2) */
        char nm[160];
        int k = snprintf(nm, sizeof(nm), "%.140s", nm0);
        if (num) snprintf(nm + k, sizeof(nm) - (size_t)k, "_%u", num - 1);
        if (ios) pk_game_path_to_ios(nm, out, cap);
        else snprintf(out, cap, "%.150s", nm);
    } else {
        CH_LOG("[UNIMPLEMENTED] ChobiScript: %s com referencia em formato desconhecido", who);
    }
}

static void soft_obj_pkg(const PkZenPackage *z, const PkPropVal *p, char *out, size_t cap)
{
    out[0] = 0;
    if (!p || p->zero || p->size < 16) return;
    uint32_t ni = (uint32_t)rd32(p->data), num = (uint32_t)rd32(p->data + 4);
    if (ni >= z->name_count) return;
    int k = snprintf(out, cap, "%s", z->names[ni]);
    if (num && k > 0 && (size_t)k + 12 < cap) snprintf(out + k, cap - (size_t)k, "_%u", num - 1);
}

/* DA_ComicMovie_* / DA_FamAnim_* (BCS_FamAnimationDataAsset): FamAnimationData = InstancedStruct
 * BCS_FamAnimationData_MediaSource (ret 0 -> out=MediaSource) ou BCS_FamAnimationData_Flipbook
 * (ret 1 -> out=FlipbookFront, out2=FlipbookBack, loop=bLooping?1:2). <0 = erro. */
static int fam_anim_source(const PkSchema *s, PkIoStore *ios, const char *da, char *out, size_t cap,
                           char *out2, size_t cap2, uint8_t *loop)
{
    char ip[320];
    out[0] = 0;
    if (out2 && cap2) out2[0] = 0;
    *loop = 0;
    pk_game_path_to_ios(da, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) return -1;
    PkZenPackage z;
    int rc = -2;
    if (pk_zen_parse(&z, b, n) == 0) {
        for (uint32_t e = 0; e < z.export_count && rc < 0; e++) {
            const PkZenExport *x = &z.exports[e];
            const char *cls = pk_schema_script_name(s, x->class_index);
            int t = cls ? pk_schema_find(s, cls, 0) : -1, cnt = 0, n2 = 0, n3 = 0;
            const char *err = NULL;
            static PkPropVal v[32], v2[32], v3[32];
            const uint8_t *p = b + z.header_size + x->serial_offset;
            if (t < 0 || !pk_uprops_read(s, t, p, p + x->serial_size, v, 32, &cnt, &err)) continue;
            const PkPropVal *f = pk_uprops_find(v, cnt, "FamAnimationData");
            if (!f || f->zero || f->size < 8) continue;
            int32_t si = rd32(f->data), sz = rd32(f->data + 4);
            const char *sn = si < 0 && (uint32_t)(-si - 1) < z.import_count ? pk_schema_script_name(s, z.imports[-si - 1]) : NULL;
            if (!sn) { rc = -3; break; }
            int st = pk_schema_find(s, sn, 1);
            if (st < 0 || sz < 0 || (uint32_t)(8 + sz) > f->size ||
                !pk_uprops_read(s, st, f->data + 8, f->data + 8 + sz, v2, 32, &n2, &err)) continue;
            if (!strcmp(sn, "BCS_FamAnimationData_MediaSource")) {
                const PkPropVal *ms = pk_uprops_find(v2, n2, "MediaSource");
                if (!ms || pk_zen_import_package(&z, pk_prop_i32(ms), out, cap) != 0) continue;
                const PkPropVal *op = pk_uprops_find(v2, n2, "MediaPlayerOptions");
                if (op && !op->zero && op->p->stype >= 0 && pk_uprops_read(s, op->p->stype, op->data, op->data + op->size, v3, 32, &n3, &err)) {
                    const PkPropVal *lp = pk_uprops_find(v3, n3, "Loop");
                    if (lp && !lp->zero) *loop = lp->data[0];
                }
                rc = 0;
            } else if (!strcmp(sn, "BCS_FamAnimationData_Flipbook")) {
                soft_obj_pkg(&z, pk_uprops_find(v2, n2, "FlipbookFront"), out, cap);
                if (out2 && cap2) soft_obj_pkg(&z, pk_uprops_find(v2, n2, "FlipbookBack"), out2, cap2);
                const PkPropVal *lp = pk_uprops_find(v2, n2, "bLooping");
                *loop = (lp && pk_prop_bool(lp)) ? 1 : 2;
                rc = (out[0] || (out2 && out2[0])) ? 1 : -4;
            } else {
                CH_LOG("[UNIMPLEMENTED] ChobiScript: %s usa %s", da, sn);
                rc = -3;
                break;
            }
        }
        pk_zen_free(&z);
    }
    free(b);
    return rc;
}

int pk_media_file_path(const PkSchema *s, PkIoStore *ios, const char *game_path, char *out, size_t cap)
{
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip), rc = -2, t = pk_schema_find(s, "FileMediaSource", 0);
    uint8_t *b = NULL;
    size_t n = 0;
    out[0] = 0;
    if (t < 0 || idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) return -1;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) == 0) {
        for (uint32_t e = 0; e < z.export_count && rc < 0; e++) {
            const PkZenExport *x = &z.exports[e];
            const char *cls = pk_schema_script_name(s, x->class_index), *err = NULL;
            PkPropVal v[8];
            int cnt = 0;
            const uint8_t *p = b + z.header_size + x->serial_offset;
            if (!cls || strcmp(cls, "FileMediaSource") || !pk_uprops_read(s, t, p, p + x->serial_size, v, 8, &cnt, &err)) continue;
            const PkPropVal *f = pk_uprops_find(v, cnt, "FilePath");
            int32_t len = f && !f->zero && f->size >= 4 ? rd32(f->data) : 0;
            if (len > 1 && (uint32_t)len + 4 <= f->size && (size_t)len <= cap) {
                memcpy(out, f->data + 4, (size_t)len);
                out[len - 1] = 0;
                rc = 0;
            }
        }
        pk_zen_free(&z);
    }
    free(b);
    return rc;
}

static int movie_source(const PkSchema *s, PkIoStore *ios, const char *da, char *out, size_t cap, uint8_t *loop)
{
    return fam_anim_source(s, ios, da, out, cap, NULL, 0, loop) == 0 ? 0 : -1;
}

/* CBS_AssetSource_* (InstancedStruct): Asset {Path SoftObjectPath} -> 1 e '/Game/...'; Tag {Tag GameplayTag} -> 2 e a
 * tag; 0 = vazio/desconhecido */
static int asset_source(const PkSchema *s, const PkZenPackage *z, const PkPropVal *p, char *out, size_t cap, const char *who)
{
    out[0] = 0;
    if (!p || p->zero || p->size < 8) return 0;
    int32_t si = rd32(p->data), sz = rd32(p->data + 4);
    const char *sn = si < 0 && (uint32_t)(-si - 1) < z->import_count ? pk_schema_script_name(s, z->imports[-si - 1]) : NULL;
    if (!sn || sz < 0 || (uint32_t)(8 + sz) > p->size) return 0;
    if (!strcmp(sn, "CBS_AssetSource_Asset")) {
        soft_path(z, p, 0, out, cap, who);
        return out[0] ? 1 : 0;
    }
    if (!strcmp(sn, "CBS_AssetSource_Tag")) {
        int st = pk_schema_find(s, sn, 1), n = 0, n2 = 0;
        const char *err = NULL;
        PkPropVal v[4], v2[4];
        if (st < 0 || !pk_uprops_read(s, st, p->data + 8, p->data + 8 + sz, v, 4, &n, &err)) return 0;
        const PkPropVal *t = pk_uprops_find(v, n, "Tag");
        if (!t || t->zero || t->p->stype < 0 || !pk_uprops_read(s, t->p->stype, t->data, t->data + t->size, v2, 4, &n2, &err)) return 0;
        const PkPropVal *tn = pk_uprops_find(v2, n2, "TagName");
        char nb[128];
        const char *nm = tn ? pk_prop_name(tn, z, nb, sizeof(nb)) : NULL;
        snprintf(out, cap, "%s", nm ? nm : "");
        return out[0] ? 2 : 0;
    }
    CH_LOG("[UNIMPLEMENTED] ChobiScript: %s com fonte %s", who, sn);
    return 0;
}

static void ext_load(PkChobiCmd *c, const PkSchema *s, const PkZenPackage *z, const PkPropVal *v, int cnt);   /* pk_chobi_ext.inc */
static void cfm_destroy(PkChobi *c);
static int  skip_stops(const PkChobiCmd *k);
static int  skip_modal(PkChobi *c, float dt, int next);
static void ext_update(PkChobi *c, float dt);

static int is_cond(const char *cls)
{
    return !strncmp(cls, "CBS_Condition", 13) || !strncmp(cls, "BCS_ChobiCondition", 18);
}

void pk_chobi_script_free(PkChobiScript *sc)
{
    if (!sc) return;
    free(sc->cmd);
    free(sc->pool);
    memset(sc, 0, sizeof(*sc));
}

int pk_chobi_load(PkChobiScript *sc, const PkSchema *s, PkIoStore *ios, const char *game_path)
{
    sc->ncmd = sc->npool = 0;
    sc->root = -1;
    const char *slash = strrchr(game_path, '/');
    snprintf(sc->name, sizeof(sc->name), "%s", slash ? slash + 1 : game_path);
    char ip[512];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) {
        CH_LOG("[CHOBI] script nao encontrado: %s", ip);
        return -1;
    }
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); CH_LOG("[CHOBI] %s: pacote ilegivel", sc->name); return -2; }
    int rc = 0;
    if (z.export_count > PKC_MAX_CMDS) {
        CH_LOG("[CHOBI] %s: %u comandos (limite %d)", sc->name, z.export_count, PKC_MAX_CMDS);
        rc = -3;
    } else if ((int)z.export_count > sc->cap) {
        free(sc->cmd);
        sc->cmd = (PkChobiCmd *)malloc(z.export_count * sizeof(PkChobiCmd));
        sc->cap = sc->cmd ? (int)z.export_count : 0;
        if (!sc->cmd) { CH_LOG("[CHOBI] %s: sem memoria (%u comandos)", sc->name, z.export_count); rc = -4; }
    }
    if (rc == 0) memset(sc->cmd, 0, z.export_count * sizeof(PkChobiCmd));
    static PkPropVal v[48];
    for (uint32_t e = 0; rc == 0 && e < z.export_count; e++) {
        const PkZenExport *x = &z.exports[e];
        PkChobiCmd *c = &sc->cmd[e];
        const char *cls = pk_schema_script_name(s, x->class_index);
        snprintf(c->cls, sizeof(c->cls), "%s", cls ? cls : "?");
        for (size_t k = 0; k < sizeof(k_kinds) / sizeof(k_kinds[0]); k++)
            if (!strcmp(c->cls, k_kinds[k].cls)) c->kind = k_kinds[k].kind;
        if (c->kind == PKC_UNKNOWN && is_cond(c->cls)) c->kind = PKC_COND;
        int t = cls ? pk_schema_find(s, cls, 0) : -1;
        int cnt = 0;
        const char *err = NULL;
        const uint8_t *q = b + z.header_size + x->serial_offset;
        if (!cls) {
            /* classe de Blueprint (BP_ChobiCommand_*_C): sem schema nativo; o comando vira UNIMPL ao executar */
            snprintf(c->cls, sizeof(c->cls), "BP:%s", x->name < z.name_count ? z.names[x->name] : "?");
            c->kind = PKC_UNKNOWN;
            for (size_t k = 0; k < sizeof(k_kinds) / sizeof(k_kinds[0]); k++)
                if (!strcmp(c->cls, k_kinds[k].cls)) c->kind = k_kinds[k].kind;
            continue;
        }
        if (t < 0 || !pk_uprops_read(s, t, q, q + x->serial_size, v, 48, &cnt, &err)) {
            CH_LOG("[CHOBI] %s: export %u (%s) ilegivel: %s", sc->name, e, c->cls, err ? err : "sem schema");
            c->kind = PKC_UNKNOWN;
            continue;
        }
        if (c->kind == PKC_UNKNOWN && (!strcmp(c->cls, "BCS_ChobiCommand_SpawnActor") || !strcmp(c->cls, "BCS_ChobiCommand_DestroyActor"))) {
            /* so o BP_DrunkEffectPostProcess do prologo; os outros atores seguem como nao implementados */
            char nb[64];
            const PkPropVal *p = pk_uprops_find(v, cnt, "Name");
            const char *nm = p ? pk_prop_name(p, &z, nb, sizeof(nb)) : NULL;
            if (nm && !strcmp(nm, "EV000_DrunkEffect")) {
                c->kind = PKC_CAMERA_FX;
                c->b[0] = strstr(c->cls, "Spawn") ? PK_FX_DRUNK_SPAWN : PK_FX_DRUNK_DESTROY;
                continue;
            }
        }
        if (c->kind == PKC_UNKNOWN) ext_load(c, s, &z, v, cnt);
        switch (c->kind) {
        case PKC_SCRIPT:
            c->nkids = refs(sc, s, v, cnt, "Commands", &c->kids, c->cls);
            sc->root = (int)e;
            break;
        case PKC_WEIGHT:
            c->f[0] = fval(v, cnt, "Weight", 1.0f);
            c->nkids = refs(sc, s, v, cnt, "Commands", &c->kids, c->cls);
            break;
        case PKC_RANDOM: c->nkids = refs(sc, s, v, cnt, "Candidates", &c->kids, c->cls); break;
        case PKC_IF:
            c->nconds = refs(sc, s, v, cnt, "Conditions", &c->conds, c->cls);
            c->nkids = refs(sc, s, v, cnt, "ThenCommands", &c->kids, c->cls);
            c->nkids2 = refs(sc, s, v, cnt, "ElseCommands", &c->kids2, c->cls);
            break;
        case PKC_SWITCH: c->nkids = refs(sc, s, v, cnt, "Cases", &c->kids, c->cls); break;
        case PKC_CASE:
            c->nconds = refs(sc, s, v, cnt, "Conditions", &c->conds, c->cls);
            c->nkids = refs(sc, s, v, cnt, "Commands", &c->kids, c->cls);
            break;
        case PKC_COND: {
            c->b[0] = bval(v, cnt, "bNegate", 0);
            const PkPropVal *op = pk_uprops_find(v, cnt, "Op");
            c->col[0] = op && !op->zero ? op->data[0] : 0;
            const PkPropVal *val = pk_uprops_find(v, cnt, "Value");
            /* CBS_Condition_ResultIndex ctor 0x14448f6f0: Op 0, Value 1; BCS_ChobiCondition_CurrentPhase/GameLevel/
             * FamTableLevel (ctors 0x144d90c90/0x144d91930/0x144d916e0): Op 0, Value 1 */
            int def1 = strstr(c->cls, "ResultIndex") || !strcmp(c->cls, "BCS_ChobiCondition_CurrentPhase") ||
                       !strcmp(c->cls, "BCS_ChobiCondition_GameLevel") || !strcmp(c->cls, "BCS_ChobiCondition_FamTableLevel") ||
                       /* ctors 0x144d92740, 0x144d90ec0, 0x144d90a20: Op 0, Value 1 */
                       !strcmp(c->cls, "BCS_ChobiCondition_RemainLife") || !strcmp(c->cls, "BCS_ChobiCondition_CurrentTurn") ||
                       !strcmp(c->cls, "BCS_ChobiCondition_ChallengeBGMLevel");
            c->f[0] = val ? (float)pk_prop_i32(val) : (def1 ? 1.0f : 0.0f);
            if (!strcmp(c->cls, "BCS_ChobiCondition_FamAlcoholPercent")) {   /* ctor 0x144d912d0: Op 5 (>=), Value 50 */
                if (!op) c->col[0] = 5;
                if (!val) c->f[0] = 50.0f;
            }
            if ((val = pk_uprops_find(v, cnt, "EndingID"))) c->f[0] = (float)pk_prop_i32(val);
            const PkPropVal *kp = pk_uprops_find(v, cnt, "Key");
            if (!kp) kp = pk_uprops_find(v, cnt, "KeyItemID");
            if (!kp) kp = pk_uprops_find(v, cnt, "ID");   /* TipAcquired */
            if (kp) {
                char nb[64];
                const char *nm = pk_prop_name(kp, &z, nb, sizeof(nb));
                snprintf(c->key, sizeof(c->key), "%.47s", nm ? nm : "");
            }
            break;
        }
        case PKC_JUMP:
        case PKC_LABEL: {
            char nb[64];
            const PkPropVal *p = pk_uprops_find(v, cnt, c->kind == PKC_JUMP ? "Label" : "Name");
            const char *nm = p ? pk_prop_name(p, &z, nb, sizeof(nb)) : NULL;
            snprintf(c->key, sizeof(c->key), "%s", nm ? nm : "");
            break;
        }
        case PKC_RUN_SCRIPT: {
            soft_path(&z, pk_uprops_find(v, cnt, "Script"), 0, c->path, sizeof(c->path), c->cls);
            const PkPropVal *sub = pk_uprops_find(v, cnt, "SubCommands");
            if (sub && !sub->zero) CH_LOG("[UNIMPLEMENTED] ChobiScript: RunScript com SubCommands (ignorados)");
            break;
        }
        case PKC_WAIT: c->f[0] = fval(v, cnt, "Seconds", 0.0f); break;
        case PKC_ACHIEVE_ENDING: {
            const PkPropVal *ep = pk_uprops_find(v, cnt, "EndingID");
            c->f[0] = ep ? (float)pk_prop_i32(ep) : 0.0f;
            break;
        }
        case PKC_DIALOGUE:
            c->f[0] = fval(v, cnt, "WaitTimeAfterFinishTextAnimation", 0.0f);
            c->f[1] = fval(v, cnt, "MaxWaitSeconds", 30.0f);
            c->f[2] = fval(v, cnt, "TextSpeed", 1.0f);
            c->b[0] = bval(v, cnt, "Auto", 0);
            text_key(pk_uprops_find(v, cnt, "Text"), c->key, sizeof(c->key));
            {
                const PkPropVal *vo = pk_uprops_find(v, cnt, "Voice");
                /* Choice/AcceptDialogue: texto da alma do ponto (vtable +0x2e0: +0x300 / +0x350), voz = TextType_SOUL */
                c->col[0] = strstr(c->cls, "ChoiceDialogue") ? 2 : strstr(c->cls, "AcceptDialogue") ? 3 : 0;
                c->col[1] = strstr(c->cls, "NoVoice") != NULL;   /* ctor 0x144d7e720 */
                if (strstr(c->cls, "VoiceSync")) {   /* ctor 0x144d8c660: Auto, TextSpeed 0 (sem voz propria) */
                    c->col[1] = 1;
                    if (!pk_uprops_find(v, cnt, "Auto")) c->b[0] = 1;
                    if (!pk_uprops_find(v, cnt, "TextSpeed")) c->f[2] = 0.0f;
                }
                c->path[0] = 0;
                if (vo && !vo->zero) soft_path(&z, vo, 1, c->path, sizeof(c->path), c->cls);
            }
            break;
        case PKC_FADE_IN:
        case PKC_FADE_OUT:
            c->f[0] = fval(v, cnt, "Duration", 1.0f);
            c->b[0] = bval(v, cnt, "Wait", 1);
            if (c->kind == PKC_FADE_OUT && pk_uprops_find(v, cnt, "Color"))
                CH_LOG("[UNIMPLEMENTED] ChobiScript: FadeOut com cor (usa preto)");
            break;
        case PKC_PLAY_SE:
            c->f[0] = fval(v, cnt, "Volume", 1.0f);
            c->f[1] = fval(v, cnt, "FadeInTime", 0.0f);
            c->b[0] = bval(v, cnt, "Loop", 0);
            soft_path(&z, pk_uprops_find(v, cnt, "Sound"), 1, c->path, sizeof(c->path), c->cls);
            {
                char nb[96];
                const PkPropVal *nv = pk_uprops_find(v, cnt, "Name");
                if (nv) snprintf(c->key, sizeof(c->key), "%.47s", pk_prop_name(nv, &z, nb, sizeof(nb)));
            }
            break;
        case PKC_SET_BGM_VOLUME:
            c->f[0] = fval(v, cnt, "Volume", 1.0f);
            c->f[1] = fval(v, cnt, "Duration", 0.5f);
            c->b[0] = bval(v, cnt, "Wait", 0);
            break;
        case PKC_PLAY_BGM:
            c->f[0] = fval(v, cnt, "FadeInTime", 1.0f);
            c->f[1] = fval(v, cnt, "FadeOutTime", 1.0f);
            c->b[0] = bval(v, cnt, "bKeepAfterScriptEnd", 0);
            soft_path(&z, pk_uprops_find(v, cnt, "Sound"), 1, c->path, sizeof(c->path), c->cls);
            break;
        case PKC_STOP_BGM: c->f[0] = fval(v, cnt, "FadeOutTime", 1.0f); break;
        case PKC_COMIC_BLACKOUT: {
            c->f[0] = fval(v, cnt, "Duration", 0.5f);
            c->b[0] = bval(v, cnt, "Wait", 1);
            const PkPropVal *col = pk_uprops_find(v, cnt, "Color");   /* FColor: B, G, R, A */
            if (col && col->size >= 4) {
                const uint8_t *d = col->zero ? (const uint8_t *)"\0\0\0\0" : col->data;
                c->col[0] = d[2]; c->col[1] = d[1]; c->col[2] = d[0]; c->col[3] = d[3];
            } else {
                c->col[0] = c->col[1] = c->col[2] = 0;
                c->col[3] = 255;
            }
            break;
        }
        case PKC_HIDE_COMIC_BLACKOUT:
            c->f[0] = fval(v, cnt, "Duration", 0.5f);
            c->b[0] = bval(v, cnt, "Wait", 0);
            break;
        case PKC_CHANGE_COMIC_IMAGE: {
            soft_path(&z, pk_uprops_find(v, cnt, "Image"), 0, c->path, sizeof(c->path), c->cls);
            c->b[0] = bval(v, cnt, "FullMode", 0);
            c->f[0] = fval(v, cnt, "Duration", 0.4f);
            c->b[1] = bval(v, cnt, "Wait", 0);
            const PkPropVal *tr = pk_uprops_find(v, cnt, "Transition");
            c->col[0] = tr && !tr->zero ? tr->data[0] : 0;
            break;
        }
        case PKC_WARP_PLAYER: {
            char nb[64];
            const PkPropVal *p = pk_uprops_find(v, cnt, "Point");
            const char *nm = p ? pk_prop_name(p, &z, nb, sizeof(nb)) : NULL;
            snprintf(c->key, sizeof(c->key), "%s", nm ? nm : "");
            break;
        }
        case PKC_PLAYER_CONTROL: c->b[0] = strstr(c->cls, "Enable") != NULL; break;
        case PKC_SEARCH_FAM: c->b[0] = strstr(c->cls, "Show") != NULL; break;
        case PKC_PLAYER_PLACE: {
            const PkPropVal *x;
            c->b[0] = strstr(c->cls, "Rotation") != NULL;
            memset(c->v, 0, sizeof(c->v));
            if ((x = pk_uprops_find(v, cnt, c->b[0] ? "Rotation" : "Location"))) pk_prop_vec3(x, c->v);
            break;
        }
        case PKC_START_SEARCH_MODE:
            c->b[0] = bval(v, cnt, "EventScene", 0);
            c->b[1] = bval(v, cnt, "Win", 1);
            break;
        case PKC_SUB_LEVEL:
            c->b[0] = strstr(c->cls, "Show") != NULL;
            soft_path(&z, pk_uprops_find(v, cnt, "Level"), 0, c->path, sizeof(c->path), c->cls);
            break;
        case PKC_WAIT_EVENT: {
            /* GameplayTag { FName TagName } */
            const PkPropVal *tg = pk_uprops_find(v, cnt, "Tag");
            PkPropVal tv[4];
            int tn = 0;
            const char *terr = NULL;
            c->key[0] = 0;
            if (tg && !tg->zero && tg->p->stype >= 0 &&
                pk_uprops_read(s, tg->p->stype, tg->data, tg->data + tg->size, tv, 4, &tn, &terr)) {
                const PkPropVal *n = pk_uprops_find(tv, tn, "TagName");
                char nb[64];
                const char *nm = n ? pk_prop_name(n, &z, nb, sizeof(nb)) : NULL;
                snprintf(c->key, sizeof(c->key), "%s", nm ? nm : "");
            }
            break;
        }
        case PKC_MAIN_GAME:
            c->b[0] = strstr(c->cls, "Start") != NULL;
            c->b[1] = bval(v, cnt, "EventScene", 0);
            break;
        case PKC_CAMERA_FX: {
            /* padroes e origem no pk_post.h */
            c->key[0] = 0;
            c->f[1] = 0.0f;
            if (strstr(c->cls, "Drunk")) {   /* ctors 0x144d65e00 / 0x144d68540: falso / 0 */
                int en = strstr(c->cls, "Enable") != NULL;
                const PkPropVal *lv = en ? NULL : pk_uprops_find(v, cnt, "Level");
                c->b[0] = en ? PK_FX_DRUNK_ENABLE : PK_FX_DRUNK_LEVEL;
                c->b[1] = 0;
                c->f[0] = en ? (float)bval(v, cnt, "Enabled", 0) : lv ? (float)pk_prop_i32(lv) : 0.0f;
                break;
            }
            if (strstr(c->cls, "RadialBlur")) {
                c->b[0] = PK_FX_RADIAL;
                c->b[1] = bval(v, cnt, "Wait", 0);
                c->v[0] = fval(v, cnt, "Strength", 0.8f);
                c->v[1] = fval(v, cnt, "CenterX", 0.5f);
                c->v[2] = fval(v, cnt, "CenterY", 0.5f);
                c->v[3] = fval(v, cnt, "In", 0.05f);
                c->v[4] = fval(v, cnt, "Duration", 0.4f);
                c->f[1] = c->v[3] + c->v[4];
                if (pk_uprops_find(v, cnt, "Target")) CH_LOG("[UNIMPLEMENTED] RadialBlur.Target (nenhum script do jogo usa)");
                break;
            }
            int dof = strstr(c->cls, "DepthOfField") != NULL, set = strstr(c->cls, "_Set") != NULL;
            c->b[0] = (uint8_t)(dof ? (set ? PK_FX_DOF_SET : PK_FX_DOF_RESET) : (set ? PK_FX_VIG_SET : PK_FX_VIG_RESET));
            c->b[1] = bval(v, cnt, "Wait", 0);
            c->f[0] = !set ? 0.0f : dof ? fval(v, cnt, "Fstop", 1.4f) : fval(v, cnt, "Intensity", 0.4f);
            c->f[1] = fval(v, cnt, "Duration", 0.5f);
            c->key[0] = 0;
            const PkPropVal *x = pk_uprops_find(v, cnt, "Target");
            char nb[64];
            const char *nm = x ? pk_prop_name(x, &z, nb, sizeof(nb)) : NULL;
            if (nm) snprintf(c->key, sizeof(c->key), "%s", nm);
            if (dof && bval(v, cnt, "Foreground", 0))
                CH_LOG("[UNIMPLEMENTED] SetDepthOfField.Foreground (nenhum script do jogo usa)");
            break;
        }
        case PKC_CAMERA_OFFSET: {
            /* ctor 0x144d67f80: Override* true, Duration 0, Ease Smooth, Wait false; Reset (0x144d67a20) = zero */
            int set = strstr(c->cls, "Reset") == NULL;
            const PkPropVal *x;
            memset(c->v, 0, sizeof(c->v));
            if (set && (x = pk_uprops_find(v, cnt, "Location"))) pk_prop_vec3(x, c->v);
            if (set && (x = pk_uprops_find(v, cnt, "Rotation"))) pk_prop_vec3(x, c->v + 3);
            c->b[0] = set ? bval(v, cnt, "OverrideLocation", 1) : 1;
            c->b[1] = set ? bval(v, cnt, "OverrideRotation", 1) : 1;
            c->f[0] = fval(v, cnt, "Duration", 0.0f);
            x = pk_uprops_find(v, cnt, "Ease");
            c->col[0] = x ? (x->zero ? 0 : x->data[0]) : 1;
            c->col[1] = bval(v, cnt, "Wait", 0);
            break;
        }
        case PKC_INPUT_GUIDE:
            c->b[1] = strstr(c->cls, "Show") != NULL;
            c->b[0] = bval(v, cnt, "HideOnMove", 0);
            if (c->b[1]) text_key(pk_uprops_find(v, cnt, "Text"), c->key, sizeof(c->key));
            break;
        case PKC_MOVIE: {
            c->b[0] = strstr(c->cls, "Stop") ? 2 : strstr(c->cls, "Preload") ? 1 : 0;
            c->path[0] = 0;
            c->b[1] = 0;
            if (c->b[0] == 2) break;
            char da[160];
            soft_path(&z, pk_uprops_find(v, cnt, "Movie"), 0, da, sizeof(da), c->cls);
            if (da[0] && movie_source(s, ios, da, c->path, sizeof(c->path), &c->b[1]) != 0)
                CH_LOG("[CHOBI] %s: video de %s nao resolvido", c->cls, da);
            if (pk_uprops_find(v, cnt, "WaitForStart") || pk_uprops_find(v, cnt, "Wait"))
                CH_LOG("[UNIMPLEMENTED] ChobiScript: %s com Wait/WaitForStart (nao espera)", c->cls);
            break;
        }
        case PKC_PRELOAD_CLASS: break;
        case PKC_BLACK_BELT: text_key(pk_uprops_find(v, cnt, "Text"), c->key, sizeof(c->key)); break;
        case PKC_FULLSCREEN:
            soft_path(&z, pk_uprops_find(v, cnt, "Movie"), 0, c->path, sizeof(c->path), c->cls);
            c->b[0] = bval(v, cnt, "Wait", 1);
            c->b[1] = bval(v, cnt, "KeepOnEnd", 0);
            c->col[0] = bval(v, cnt, "ChromaKey", 0);
            c->f[0] = fval(v, cnt, "MaxWaitSeconds", 15.0f);
            /* PlaySkillMovie (ctor 0x144d81d30): video em chroma no WB_MainGame_RunSkill, sempre espera */
            if (strstr(c->cls, "PlaySkillMovie")) { c->b[0] = 1; c->b[1] = 0; c->col[0] = 1; }
            break;
        case PKC_WAIT_FULLSCREEN: c->f[0] = fval(v, cnt, "MaxWaitSeconds", 15.0f); break;
        case PKC_CALL_FUNCTION: {
            char nb[64];
            const PkPropVal *p = pk_uprops_find(v, cnt, "FunctionName");
            const char *nm = p ? pk_prop_name(p, &z, nb, sizeof(nb)) : NULL;
            snprintf(c->key, sizeof(c->key), "%.47s", nm ? nm : "");
            const PkPropVal *a = pk_uprops_find(v, cnt, "Args");
            if (a && !a->zero) CH_LOG("[UNIMPLEMENTED] ChobiScript: CallFunction %s com argumentos", c->key);
            break;
        }
        case PKC_WHITE_OUT: {
            c->b[1] = strstr(c->cls, "Hide") == NULL;
            c->f[0] = fval(v, cnt, "Duration", c->b[1] ? 1.0f : 0.5f);
            c->b[0] = bval(v, cnt, "Wait", 1);
            memset(c->col, 255, 4);
            const PkPropVal *col = pk_uprops_find(v, cnt, "Color");   /* FColor: B, G, R, A */
            if (col && col->zero) memset(c->col, 0, 4);
            else if (col && col->size >= 4) { c->col[0] = col->data[2]; c->col[1] = col->data[1]; c->col[2] = col->data[0]; }
            break;
        }
        case PKC_SCREEN_IMAGE: {
            c->b[0] = strstr(c->cls, "Show") != NULL;
            c->f[0] = fval(v, cnt, "FadeSeconds", c->b[0] ? 0.3f : 0.2f);
            if (!c->b[0]) break;
            soft_path(&z, pk_uprops_find(v, cnt, "Image"), 0, c->path, sizeof(c->path), c->cls);
            c->v[0] = c->v[1] = 50.0f;
            const PkPropVal *p = pk_uprops_find(v, cnt, "Position");   /* Vector2D: 2 doubles */
            if (p && p->zero) c->v[0] = c->v[1] = 0.0f;
            else if (p && p->size >= 16) {
                double d[2];
                memcpy(d, p->data, sizeof(d));
                c->v[0] = (float)d[0];
                c->v[1] = (float)d[1];
            }
            c->v[2] = fval(v, cnt, "Height", 50.0f);
            c->v[3] = fval(v, cnt, "Angle", 0.0f);
            break;
        }
        case PKC_ITEM_GET:
            text_key(pk_uprops_find(v, cnt, "Title"), c->key, sizeof(c->key));
            text_key(pk_uprops_find(v, cnt, "Text"), c->list[0], sizeof(c->list[0]));
            soft_path(&z, pk_uprops_find(v, cnt, "Image"), 0, c->path, sizeof(c->path), c->cls);
            c->f[0] = fval(v, cnt, "MaxWaitSeconds", 0.0f);
            break;
        case PKC_SOUL_RESULT: c->f[0] = fval(v, cnt, "MaxWaitSeconds", 0.0f); break;
        case PKC_KEY_DISPLAY: c->b[0] = bval(v, cnt, "bHidden", 1); break;
        case PKC_PICK_KEYS: {
            const PkPropVal *a = pk_uprops_find(v, cnt, "Items");
            const uint8_t *el[PKC_MAX_CHOICES];
            int ne = a && !a->zero ? pk_prop_array(s, a, el, PKC_MAX_CHOICES) : 0;
            for (int k = 0; k < ne && k < PKC_MAX_CHOICES; k++) {
                PkPropVal iv[8];
                int in = 0;
                char nb[64];
                if (!a->p->kids || !pk_uprops_read(s, a->p->kids[0].stype, el[k], a->data + a->size, iv, 8, &in, &err)) break;
                const PkPropVal *id = pk_uprops_find(iv, in, "KeyItemID");
                const char *nm = id ? pk_prop_name(id, &z, nb, sizeof(nb)) : NULL;
                if (nm) snprintf(c->list[c->nlist++], sizeof(c->list[0]), "%.31s", nm);
            }
            break;
        }
        case PKC_WAIT_CHOICE: {
            /* ctor 0x144d8c690: Widget vazio (-> ChoiceWidgetClass do DefaultGame.ini), MaxWaitSeconds 0 */
            const PkPropVal *ch = pk_uprops_find(v, cnt, "Choices");
            const uint8_t *el[PKC_MAX_CHOICES];
            int ne = ch ? pk_prop_array(s, ch, el, PKC_MAX_CHOICES) : 0;
            char wp[160] = { 0 };
            const PkPropVal *wd = pk_uprops_find(v, cnt, "Widget");
            if (wd && !wd->zero) soft_path(&z, wd, 0, wp, sizeof(wp), c->cls);
            int simple = strstr(wp, "/WB_ChoiseSimple") != NULL;
            c->key[0] = c->path[0] = 0;
            c->nlist = 0;
            if (ne > PKC_MAX_CHOICES) { CH_LOG("[UNIMPLEMENTED] ChobiScript: WaitChoice com %d escolhas", ne); ne = PKC_MAX_CHOICES; }
            for (int k = 0; simple && k < ne; k++) {
                PkPropVal tv = *ch;
                tv.zero = 0;
                tv.data = el[k];
                tv.size = (uint32_t)((k + 1 < ne ? el[k + 1] : ch->data + ch->size) - el[k]);
                text_key(&tv, c->list[c->nlist++], sizeof(c->list[0]));
            }
            /* Help: EBCS_HelpKind por escolha (enum dentro de TArray = FName) */
            const PkPropVal *hp = pk_uprops_find(v, cnt, "Help");
            const uint8_t *he[PKC_MAX_CHOICES];
            int nh = hp && !hp->zero ? pk_prop_array(s, hp, he, PKC_MAX_CHOICES) : 0;
            memset(c->help, 0, sizeof(c->help));
            for (int k = 0; k < nh && k < PKC_MAX_CHOICES; k++) {
                PkPropVal hv = *hp;
                char nb[64];
                hv.data = he[k];
                hv.size = 8;
                const char *nm = strstr(pk_prop_name(&hv, &z, nb, sizeof(nb)), "::");
                if (nm && !strcmp(nm + 2, "BarDrink")) c->help[k] = 7 + 1;
                else if (nm && strcmp(nm + 2, "None")) CH_LOG("[UNIMPLEMENTED] ChobiScript: ajuda '%s' na escolha %d", nm + 2, k + 1);
            }
            c->f[0] = fval(v, cnt, "MaxWaitSeconds", 0.0f);
            if (simple) break;
            for (int k = 0; k < ne && k < 2; k++) {
                PkPropVal tv = *ch;
                tv.zero = 0;
                tv.data = el[k];
                const uint8_t *nx = k + 1 < ne ? el[k + 1] : ch->data + ch->size;
                tv.size = (uint32_t)(nx - el[k]);
                text_key(&tv, k ? c->path : c->key, k ? sizeof(c->path) : sizeof(c->key));
            }
            if (ne > 2) CH_LOG("[UNIMPLEMENTED] ChobiScript: WaitChoice com %d escolhas (WB_Choise so tem 2)", ne);
            if (wp[0]) CH_LOG("[UNIMPLEMENTED] ChobiScript: WaitChoice com Widget %s (usa WB_Choise)", wp);
            break;
        }
        case PKC_FAM_ANIM: {
            /* ctor 0x144d6a120: Wait true, MaxWaitSeconds 30, HoldFirstFrame 0 */
            int r = asset_source(s, &z, pk_uprops_find(v, cnt, "Anim"), c->path, sizeof(c->path), c->cls);
            c->b[1] = r == 2;
            c->b[0] = bval(v, cnt, "Wait", 1);
            c->col[0] = strstr(c->cls, "PlaySearchFamAnim") != NULL;
            c->f[0] = fval(v, cnt, "MaxWaitSeconds", 30.0f);
            c->f[1] = fval(v, cnt, "HoldFirstFrame", 0.0f);
            if (!r) CH_LOG("[CHOBI] %s: animacao vazia", c->cls);
            c->col[1] = c->col[2] = 0;
            memset(c->list, 0, sizeof(c->list));
            if (strstr(c->cls, "NoVoice") || strstr(c->cls, "KeepCamera")) {
                /* 0x144d6b940, ao comecar o video: camera (0x144d6b840), Script em paralelo, PlayerAnim */
                const PkPropVal *x;
                c->col[1] = bval(v, cnt, "CameraOffsetOnPlay", 0);
                memset(c->v, 0, sizeof(c->v));
                if ((x = pk_uprops_find(v, cnt, "CameraOffset"))) pk_prop_vec3(x, c->v);
                if ((x = pk_uprops_find(v, cnt, "PlayerAnim")) && !x->zero)
                    asset_source(s, &z, x, FAM_PANIM(c), FAM_XLEN, c->cls);
                if ((x = pk_uprops_find(v, cnt, "Script")) && !x->zero) soft_path(&z, x, 0, FAM_SCRIPT(c), FAM_XLEN, c->cls);
                c->f[2] = (x = pk_uprops_find(v, cnt, "PlayerAnimMaxFrame")) ? (float)pk_prop_i32(x) : 0.0f;
                c->col[2] = bval(v, cnt, "PlayerAnimAutoRemove", 1);
            }
            break;
        }
        case PKC_PLAYER_ANIM:
            /* ctor 0x144d70c60: Loop false, MaxFrame 0, AutoRemove true */
            if (asset_source(s, &z, pk_uprops_find(v, cnt, "Anim"), c->path, sizeof(c->path), c->cls) != 1)
                CH_LOG("[CHOBI] %s: Texture2DArray nao resolvida", c->cls);
            c->b[0] = bval(v, cnt, "Loop", 0);
            c->b[1] = bval(v, cnt, "AutoRemove", 1);
            {
                const PkPropVal *mf = pk_uprops_find(v, cnt, "MaxFrame");
                c->f[0] = mf ? (float)pk_prop_i32(mf) : 0.0f;
            }
            break;
        case PKC_ADD_GLASS: {
            const PkPropVal *a = pk_uprops_find(v, cnt, "DrinkID"), *pb = pk_uprops_find(v, cnt, "PlacedBy");
            c->f[0] = a ? (float)pk_prop_i32(a) : 0.0f;
            c->b[0] = (pb && !pb->zero && pb->size >= 1) ? pb->data[0] : 0;
            break;
        }
        case PKC_WAIT_SELECT_GLASS:
            c->b[0] = bval(v, cnt, "Remove", 0);
            break;
        case PKC_ADD_COIN: {
            const PkPropVal *a = pk_uprops_find(v, cnt, "Amount");
            c->f[0] = a ? (float)pk_prop_i32(a) : 0.0f;
            break;
        }
        case PKC_COMIC_DLG_POS: {
            const PkPropVal *p = pk_uprops_find(v, cnt, "Position");   /* Vector2D: 2 doubles */
            c->b[0] = bval(v, cnt, "Reset", 0);
            c->v[0] = c->v[1] = p && p->zero ? 0.0f : 50.0f;
            if (p && !p->zero && p->size >= 16) {
                double d[2];
                memcpy(d, p->data, sizeof(d));
                c->v[0] = (float)d[0];
                c->v[1] = (float)d[1];
            }
            break;
        }
        case PKC_COMIC_CHROMA: {
            const PkPropVal *p = pk_uprops_find(v, cnt, "Backdrop");
            c->b[0] = p && !p->zero && p->size >= 1 ? p->data[0] : 0;
            soft_path(&z, pk_uprops_find(v, cnt, "Image"), 0, c->path, sizeof(c->path), c->cls);
            FAM_SCRIPT(c)[0] = 0;
            if ((p = pk_uprops_find(v, cnt, "BackdropImage")) && !p->zero) soft_path(&z, p, 0, FAM_SCRIPT(c), FAM_XLEN, c->cls);
            break;
        }
        case PKC_COMIC_FLIPBOOK: {
            soft_path(&z, pk_uprops_find(v, cnt, "Flipbook"), 0, c->path, sizeof(c->path), c->cls);
            c->f[0] = fval(v, cnt, "FadeSeconds", 0.3f);
            c->v[0] = c->v[1] = 50.0f;
            const PkPropVal *p = pk_uprops_find(v, cnt, "Center");   /* Vector2D: 2 doubles */
            if (p && p->zero) c->v[0] = c->v[1] = 0.0f;
            else if (p && p->size >= 16) {
                double d[2];
                memcpy(d, p->data, sizeof(d));
                c->v[0] = (float)d[0];
                c->v[1] = (float)d[1];
            }
            c->v[2] = fval(v, cnt, "Height", 0.0f);
            c->v[3] = fval(v, cnt, "Angle", 0.0f);
            break;
        }
        case PKC_FAM_NIGHT: c->b[0] = bval(v, cnt, "bRead", 1); break;
        case PKC_MARK: {
            char nb[64];
            c->b[0] = strstr(c->cls, "Painting") != NULL;
            const PkPropVal *p = pk_uprops_find(v, cnt, c->b[0] ? "PaintingID" : "ID");
            const char *nm = p ? pk_prop_name(p, &z, nb, sizeof(nb)) : NULL;
            snprintf(c->key, sizeof(c->key), "%.47s", nm ? nm : "");
            break;
        }
        case PKC_TUTORIAL:
            c->b[0] = strstr(c->cls, "RabbitMemo") != NULL;
            c->key[0] = c->list[0][0] = 0;
            if (c->b[0]) break;
            text_key(pk_uprops_find(v, cnt, "Title"), c->key, sizeof(c->key));
            text_key(pk_uprops_find(v, cnt, "Text"), c->list[0], sizeof(c->list[0]));
            break;
        case PKC_FAM_ROOM:
            c->b[0] = bval(v, cnt, "bInRoom", 0);
            c->b[1] = strstr(c->cls, "PlayerIn") != NULL;
            break;
        case PKC_BAR_DRINK:
            c->b[0] = strstr(c->cls, "Prepare") ? 1 : strstr(c->cls, "ShowBoard") ? 2 : strstr(c->cls, "EndBoard") ? 3 :
                      strstr(c->cls, "StartBonus") ? 4 : 0;
            break;
        case PKC_BOARD_FACE: c->b[0] = strstr(c->cls, "BoardEnd") == NULL; break;
        case PKC_CAMERA_FOV: c->f[0] = fval(v, cnt, "FOV", 0.0f); break;
        case PKC_GLASS_GUIDE: c->b[0] = strstr(c->cls, "Show") != NULL; break;
        case PKC_GLASS_LABEL: {
            const PkPropVal *a = pk_uprops_find(v, cnt, "DrinkID");
            c->f[0] = a ? (float)pk_prop_i32(a) : 0.0f;
            text_literal(pk_uprops_find(v, cnt, "Text"), c->key, sizeof(c->key));
            break;
        }
        case PKC_BOARD:
            /* ctors 0x144d72f60 (Hide) / 0x144d74760 (Show): Speed 1,0; Execute chama BP_Board.Chobi*Board(Speed) */
            c->b[0] = strstr(c->cls, "Show") != NULL;
            c->f[0] = fval(v, cnt, "Speed", 1.0f);
            break;
        default: break;
        }
    }
    sc->ncmd = (int)z.export_count;
    pk_zen_free(&z);
    free(b);
    if (rc == 0 && sc->root < 0) { CH_LOG("[CHOBI] %s: sem CBS_ScriptAsset", sc->name); rc = -4; }
    return rc;
}

/* ---------------------------------------------------------------- vistas (WB_MainGame_DialogueText) */

static void view_set_text(PkChobiView *v, PkWNode *n, const char *s, int len)
{
    if (!n) return;
    char buf[512];
    if (len < 0) len = (int)strlen(s);
    if (len > (int)sizeof(buf) - 1) len = (int)sizeof(buf) - 1;
    memcpy(buf, s, (size_t)len);
    buf[len] = 0;
    if (n->text && !strcmp(n->text, buf)) return;
    pk_widget_set_text(v->ws, n, buf);
    v->dirty = 1;
}

int pk_chobi_add_view(PkChobi *c, PkWidgetSys *ws)
{
    if (c->nviews >= PKC_MAX_VIEWS) return -1;
    PkWNode *node = pk_widget_find(ws, DIALOGUE_NODE);
    if (!node) return -2;
    PkChobiView *v = &c->views[c->nviews];
    memset(v, 0, sizeof(*v));
    v->ws = ws;
    v->node = node;
    v->t1 = pk_widget_find_in(node, "TextBlock_1Line");
    v->t2[0] = pk_widget_find_in(node, "TextBlock_2Line_0");
    v->t2[1] = pk_widget_find_in(node, "TextBlock_2Line_1");
    v->sw = pk_widget_find_in(node, "WidgetSwitcher_0");
    v->wait_img = pk_widget_find_in(node, "Image_WaitNext");
    if (!v->t1 || !v->t2[0] || !v->t2[1] || !v->sw) {
        CH_LOG("[CHOBI] WB_MainGame_DialogueText incompleto (%p %p %p %p)", (void *)v->t1, (void *)v->t2[0],
               (void *)v->t2[1], (void *)v->sw);
        return -3;
    }
    v->has_in = pk_widget_anim_load_in(ws, DIALOGUE_PKG, node, "FadeIn", &v->fade_in) == 0;
    v->has_out = pk_widget_anim_load_in(ws, DIALOGUE_PKG, node, "FadeOut", &v->fade_out) == 0;
    v->has_loop = pk_widget_anim_load_in(ws, DIALOGUE_PKG, node, "WaitLoop", &v->wait_loop) == 0;
    /* estado atual da fala */
    if (v->has_in) pk_widget_anim_apply(&v->fade_in, c->is_show ? v->fade_in.length : 0.0f);
    if (!v->has_in || !v->has_out) {
        CH_LOG("[UNIMPLEMENTED] dialogo: animacoes FadeIn/FadeOut ausentes -> opacidade direta");
        node->opacity = c->is_show ? 1.0f : 0.0f;
    }
    if (v->wait_img) v->wait_img->opacity = 0.0f;
    c->nviews++;
    v->dirty = 1;
    return 0;
}

void pk_chobi_remove_view(PkChobi *c, PkWidgetSys *ws)
{
    for (int i = 0; i < c->nviews; i++)
        if (c->views[i].ws == ws) {
            memmove(&c->views[i], &c->views[i + 1], sizeof(c->views[0]) * (size_t)(c->nviews - i - 1));
            c->nviews--;
            i--;
        }
}

static void view_play(PkChobiView *v, int anim)
{
    v->anim = anim;
    v->anim_t = 0.0f;
    if (anim == 1 && !v->has_in) v->node->opacity = 1.0f;
    if (anim == 2 && !v->has_out) v->node->opacity = 0.0f;
    v->dirty = 1;
}

static void view_wait_loop(PkChobiView *v, int on)
{
    if (on && !v->loop_on) { v->loop_on = 1; v->loop_t = WAITLOOP_START; }
    if (!on && v->loop_on) {
        v->loop_on = 0;
        if (v->wait_img) v->wait_img->opacity = 0.0f;
        v->dirty = 1;
    }
}

static void view_tick(PkChobiView *v, float dt)
{
    if (v->anim) {
        PkWAnim *a = v->anim == 1 ? &v->fade_in : &v->fade_out;
        int has = v->anim == 1 ? v->has_in : v->has_out;
        v->anim_t += dt;
        if (has) pk_widget_anim_apply(a, v->anim_t < a->length ? v->anim_t : a->length);
        if (!has || v->anim_t >= a->length) v->anim = 0;
        v->dirty = 1;
    }
    if (v->loop_on && v->has_loop && v->wait_loop.length > 0.0f) {
        v->loop_t += dt;
        while (v->loop_t >= v->wait_loop.length) v->loop_t -= v->wait_loop.length;
        pk_widget_anim_apply(&v->wait_loop, v->loop_t);
        v->dirty = 1;
    }
}

/* ---------------------------------------------------------------- fala (estado do widget) */

/* bytes dos primeiros n caracteres (UTF-8) */
static int utf8_prefix(const char *s, int n)
{
    int i = 0;
    while (s[i] && n > 0) {
        i++;
        while (((unsigned char)s[i] & 0xC0) == 0x80) i++;
        n--;
    }
    return i;
}

static int utf8_len(const char *s)
{
    int n = 0;
    for (; *s; s++) n += ((unsigned char)*s & 0xC0) != 0x80;
    return n;
}

static void dialogue_refresh(PkChobi *c)
{
    int nb = utf8_prefix(c->goal, c->shown);
    for (int i = 0; i < c->nviews; i++) {
        PkChobiView *v = &c->views[i];
        if (!c->use2) {
            view_set_text(v, v->t1, c->goal, nb);
            continue;
        }
        /* Left(Line0, n) na 1a linha; se Left(Goal, n) ja passou do "\r\n", o resto vai na 2a */
        int l0 = c->line0_len;
        view_set_text(v, v->t2[0], c->goal, nb < l0 ? nb : l0);
        const char *sep = c->goal + l0;
        int seplen = sep[0] == '\r' && sep[1] == '\n' ? 2 : 1;
        int rest = nb - l0 - seplen;
        view_set_text(v, v->t2[1], sep + seplen, rest > 0 ? rest : 0);
    }
}

/* OnChangedCurrentDialogueText_Event */
static void dialogue_set(PkChobi *c, const char *text)
{
    snprintf(c->goal, sizeof(c->goal), "%s", text ? text : "");
    c->goal_len = utf8_len(c->goal);
    c->shown = 0;
    c->reveal_acc = 0.0f;
    c->revealed = 0;
    c->anim_done = 0;
    c->since_revealed = 0.0f;
    const char *br = strstr(c->goal, "\r\n");
    if (!br) br = strchr(c->goal, '\n');
    c->use2 = br != NULL;
    c->line0_len = br ? (int)(br - c->goal) : 0;
    for (int i = 0; i < c->nviews; i++) {
        PkChobiView *v = &c->views[i];
        view_wait_loop(v, 0);
        if (v->wait_img) v->wait_img->opacity = 0.0f;
        view_set_text(v, v->t1, "", 0);
        view_set_text(v, v->t2[0], "", 0);
        view_set_text(v, v->t2[1], "", 0);
        if (c->goal[0]) {
            v->sw->active = c->use2;
            /* TextBlock_*_Size (Hidden) reservam o tamanho do texto inteiro */
            PkWNode *s1 = pk_widget_find_in(v->node, "TextBlock_1Line_Size");
            PkWNode *s20 = pk_widget_find_in(v->node, "TextBlock_2Line_Size_0");
            PkWNode *s21 = pk_widget_find_in(v->node, "TextBlock_2Line_Size_1");
            if (c->use2) {
                int seplen = c->goal[c->line0_len] == '\r' ? 2 : 1;
                view_set_text(v, s20, c->goal, c->line0_len);
                view_set_text(v, s21, c->goal + c->line0_len + seplen, -1);
            } else {
                view_set_text(v, s1, c->goal, -1);
            }
        }
        v->dirty = 1;
    }
    if (!c->goal[0]) {
        if (c->is_show) for (int i = 0; i < c->nviews; i++) view_play(&c->views[i], 2);   /* Out() */
        c->is_show = 0;
        return;
    }
    if (!c->is_show) for (int i = 0; i < c->nviews; i++) view_play(&c->views[i], 1);
    c->is_show = 1;
}

/* GetTextRevealIntervalSeconds 0x144db7e00 (tabela vazia: intervalo 0,1, 1 caractere; escala 1) */
static int g_text_speed = 1;
void pk_chobi_set_text_speed(int opt) { g_text_speed = opt < 0 ? 0 : opt > 3 ? 3 : opt; }

static float reveal_interval(void)
{
    /* escala == 1 -> max(intervalo, 0,001); outras escalas (rate = n/intervalo x escala, passo de 1/15) nao usadas */
    /* com a tabela vazia a opcao nao muda nada no original; aqui ela funciona (ESCOLHA do port: x0,5, x1, x2 e de uma vez) */
    static const float k_iv[4] = { 0.2f, 0.1f, 0.05f, 0.001f };
    return k_iv[g_text_speed];
}

static void dialogue_tick(PkChobi *c, float dt)
{
    if (!c->goal[0]) return;
    if (!c->revealed) {
        c->reveal_acc += dt;
        float iv = reveal_interval();
        int changed = 0;
        while (c->reveal_acc >= iv && c->shown < c->goal_len) {
            c->reveal_acc -= iv;
            c->shown++;   /* AdvanceTextReveal: +max(count,1), limitado ao tamanho */
            changed = 1;
        }
        if (changed) dialogue_refresh(c);
        if (c->shown >= c->goal_len) {
            c->revealed = 1;   /* NotifyDialogueTextRevealed */
            c->since_revealed = 0.0f;
            if (c->waiting_next)
                for (int i = 0; i < c->nviews; i++) view_wait_loop(&c->views[i], 1);
        }
    } else if (!c->anim_done) {
        c->since_revealed += dt;
        if (c->since_revealed >= REVEAL_FINISH_WAIT) c->anim_done = 1;   /* BroadcastFinishDialogueTextAnimation */
    }
}

/* ---------------------------------------------------------------- audio */

static int play(PkChobi *c, const char *ios_path, float vol, int loop, int bus)
{
    if (!c->audio.play || !ios_path[0]) return -1;
    if (pk_ios_find(c->ios, ios_path) < 0) { CH_LOG("[CHOBI] som nao encontrado: %s", ios_path); return -1; }
    return c->audio.play(c->audio.user, ios_path, vol, loop, bus);
}

static void voice_stop(PkChobi *c, int voice)
{
    if (voice >= 0 && c->audio.stop) c->audio.stop(c->audio.user, voice);
}

/* PlayBGM: a faixa atual sai em FadeOutTime e a nova entra em FadeInTime (mesma faixa = continua).
 * keep = bKeepPlaybackPosition (0x144d50690): a nova comeca na posicao da que esta tocando (as trilhas da partida por alcool sao
 * versoes da mesma musica). SC_<trilha>_Once = SoundCue com um SoundNodeWavePlayer sem loop sobre a mesma onda. */
static void bgm_play(PkChobi *c, const char *path, float fade_in, float fade_out, int keep)
{
    char wave[160];
    const char *sc = strstr(path, "/SC_"), *once = strstr(path, "_Once.uasset");
    int loop = 1;
    if (!path[0]) return;
    if (sc && once && once > sc) {
        snprintf(wave, sizeof(wave), "%.*s/%.*s.uasset", (int)(sc - path), path, (int)(once - sc - 4), sc + 4);
        loop = 0;
    } else snprintf(wave, sizeof(wave), "%s", path);
    if (c->bgm_cur.voice >= 0 && !strcmp(c->bgm_cur.path, path)) return;
    voice_stop(c, c->bgm_old.voice);
    keep = keep && c->bgm_cur.voice >= 0 && c->audio.play_from && pk_ios_find(c->ios, wave) >= 0;
    c->bgm_old = c->bgm_cur;
    c->bgm_old.rate = fade_out > 0.0f ? -1.0f / fade_out : -1e9f;
    c->bgm_cur.voice = keep ? c->audio.play_from(c->audio.user, wave, 0.0f, loop, PK_AUDIO_BUS_BGM, c->bgm_old.voice)
                            : play(c, wave, 0.0f, loop, PK_AUDIO_BUS_BGM);
    snprintf(c->bgm_cur.path, sizeof(c->bgm_cur.path), "%s", path);
    c->bgm_cur.lvl = fade_in > 0.0f ? 0.0f : 1.0f;
    c->bgm_cur.rate = fade_in > 0.0f ? 1.0f / fade_in : 0.0f;
    CH_LOG("[CHOBI] BGM %s (entra %.1f s, sai %.1f s)", path, (double)fade_in, (double)fade_out);
}

static void bgm_stop_cur(PkChobi *c, float fade)
{
    if (c->bgm_cur.voice < 0) return;
    voice_stop(c, c->bgm_old.voice);
    c->bgm_old = c->bgm_cur;
    c->bgm_old.rate = fade > 0.0f ? -1.0f / fade : -1e9f;
    c->bgm_cur.voice = -1;
    c->bgm_cur.path[0] = 0;
}

void pk_chobi_stop_bgm(PkChobi *c, float fade)   /* StopAllBGM: as duas camadas */
{
    c->bgm_evt = 0;
    c->base_bgm[0] = 0;
    bgm_stop_cur(c, fade);
}

/* BCS_AudioSubsystem (0x144d4f700): camada 0 = trilha da fase, camada 1 = PlayBGM dos scripts, que cobre a 0. keep: ctor do
 * BCS_AudioDirector_MainGame 0x144d4b490: BattleBGMParams {2, 2, keep 1, volume 1}, SearchModeBGMParams {1, 1, keep 0, 1}. */
void pk_chobi_set_base_bgm(PkChobi *c, const char *game_path, float fade_in, float fade_out, int keep)
{
    c->base_keep = (uint8_t)keep;
    if (game_path[0]) pk_game_path_to_ios(game_path, c->base_bgm, sizeof(c->base_bgm));
    else c->base_bgm[0] = 0;
    c->base_in = fade_in;
    if (c->bgm_evt) return;
    if (c->base_bgm[0]) bgm_play(c, c->base_bgm, fade_in, fade_out, keep);
    else bgm_stop_cur(c, fade_out);
}

static void bgm_evt_end(PkChobi *c, float fade)   /* ClearBGM(1) 0x144d4d070 */
{
    c->bgm_evt = 0;
    if (c->base_bgm[0]) bgm_play(c, c->base_bgm, c->base_in, fade, c->base_keep);
    else bgm_stop_cur(c, fade);
}

static void bgm_tick(PkChobi *c, float dt)
{
    for (int k = 0; k < 2; k++) {
        PkChobiBgm *b = k ? &c->bgm_old : &c->bgm_cur;
        if (b->voice < 0) continue;
        b->lvl += b->rate * dt;
        if (b->lvl > 1.0f) b->lvl = 1.0f;
        if (b->lvl <= 0.0f && b->rate < 0.0f) {
            voice_stop(c, b->voice);
            b->voice = -1;
            continue;
        }
        if (b->lvl < 0.0f) b->lvl = 0.0f;
        if (c->audio.set_volume) c->audio.set_volume(c->audio.user, b->voice, b->lvl * c->bgm * c->bgm_base);
    }
}

void pk_chobi_apply_bgm(PkChobi *c) { bgm_tick(c, 0.0f); }

/* ---------------------------------------------------------------- quadrinhos (WB_ComicEvent) */

static void comic_play(PkChobiComic *m, int a)
{
    if (!m->has[a]) return;
    m->on[a] = 1;
    m->t[a] = 0.0f;
    pk_widget_anim_apply(&m->anim[a], 0.0f);
}

static void comic_destroy(PkChobi *c)
{
    if (!c->comic) return;
    pk_chobi_remove_view(c, &c->comic->ws);
    pk_comickey_free(&c->comic->key);
    pk_widget_free(&c->comic->ws);
    free(c->comic);
    c->comic = NULL;
}

/* CanvasPanel raiz (WidgetTree->RootWidget): o no raiz do PkWidgetSys e o proprio UserWidget */
static PkWNode *comic_root(PkChobiComic *m)
{
    PkWNode *r = m->ws.root;
    while (r && r->kind == PKW_USER && r->nkids == 1) r = r->kids[0];
    return r;
}

static int comic_start(PkChobi *c)
{
    if (c->comic) { CH_LOG("[CHOBI] StartComic com quadrinhos abertos: recria"); comic_destroy(c); }
    PkChobiComic *m = (PkChobiComic *)calloc(1, sizeof(*m));
    if (!m) return -1;
    if (pk_widget_init(&m->ws, c->s, c->ios, c->text, &c->host) != 0 || pk_widget_load(&m->ws, COMIC_PKG) != 0) {
        CH_LOG("[CHOBI] WB_ComicEvent nao carregou");
        pk_widget_free(&m->ws);
        free(m);
        return -2;
    }
    c->comic = m;
    m->img = pk_widget_find(&m->ws, "Image");
    m->full = pk_widget_find(&m->ws, "ImageFull");
    m->shadow = pk_widget_find(&m->ws, "DialogueShadow");
    m->frame = pk_widget_find(&m->ws, "WB_Common_Frame");
    if (m->img) m->img->brush.draw_as = 0;   /* Construct: Image.Brush.DrawAs = 0 */
    PkWNode *root = comic_root(m);
    if (m->frame && root) {
        /* 0x144d96840: moldura acima de todos os irmaos */
        int mz = 0;
        for (int i = 0; i < root->nkids; i++)
            if (root->kids[i] != m->frame && root->kids[i]->zorder > mz) mz = root->kids[i]->zorder;
        m->frame->zorder = mz + 100;
    }
    m->has[PKC_CA_IN] = pk_widget_anim_load(&m->ws, "FadeIn", &m->anim[PKC_CA_IN]) == 0;
    m->has[PKC_CA_OUT] = pk_widget_anim_load(&m->ws, "FadeOut", &m->anim[PKC_CA_OUT]) == 0;
    m->has[PKC_CA_CHANGE] = pk_widget_anim_load(&m->ws, "ChangeImage", &m->anim[PKC_CA_CHANGE]) == 0;
    if (m->frame) {
        m->has[PKC_CA_FRAME_IN] = pk_widget_anim_load_in(&m->ws, FRAME_PKG, m->frame, "FadeIn",
                                                         &m->anim[PKC_CA_FRAME_IN]) == 0;
        m->has[PKC_CA_FRAME_OUT] = pk_widget_anim_load_in(&m->ws, FRAME_PKG, m->frame, "FadeOut",
                                                          &m->anim[PKC_CA_FRAME_OUT]) == 0;
    }
    for (int a = 0; a < PKC_CA_COUNT; a++)
        if (!m->has[a]) CH_LOG("[CHOBI] WB_ComicEvent: animacao %d ausente", a);
    if (pk_chobi_add_view(c, &m->ws) != 0) CH_LOG("[CHOBI] WB_ComicEvent sem WB_MainGame_DialogueText");
    /* ChobiPlayIn */
    comic_play(m, PKC_CA_IN);
    comic_play(m, PKC_CA_FRAME_IN);
    PkWNode *sk = pk_widget_find(&m->ws, "SkipButton"), *dim = pk_widget_find(&m->ws, "SkipConfirmDim");
    PkWNode *lb = sk ? pk_widget_find_in(sk, "Text") : NULL;
    if (!lb && sk) lb = pk_widget_find_in(sk, "TextBlock");
    const char *st = c->text ? pk_text_get(c->text, "SYS_05BTN_EVT_000") : NULL;   /* "Pular" */
    if (lb && st) pk_widget_set_text(&m->ws, lb, st);
    if (dim) dim->vis = 1;
    c->skipping = c->no_skip = 0;
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    CH_LOG("[CHOBI] quadrinhos abertos (%d widgets)", m->ws.nnodes);
    return 0;
}

static void comic_end(PkChobi *c)
{
    PkChobiComic *m = c->comic;
    if (!m) return;
    /* ChobiPlayOut: FadeOut + moldura FadeOut; no fim da FadeOut, RemoveFromParent */
    comic_play(m, PKC_CA_OUT);
    comic_play(m, PKC_CA_FRAME_OUT);
    m->closing = 1;
}

/* tamanho da textura (SetBrushFromTexture com bMatchSize) */
int pk_chobi_tex_size(PkIoStore *ios, const char *game_path, float *w, float *h)
{
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx < 0) return -1;
    PkZenPackage z;
    int rc = -2;
    if (ios->chunks[idx].length > 2 * 65536) {   /* o tamanho esta no comeco: nao le os MB da imagem */
        b = (uint8_t *)malloc(65536 + PK_OODLE_SAFE_SPACE);
        if (b && pk_ios_read(ios, (uint32_t)idx, 0, b, 65536) == 0 && pk_zen_parse_partial(&z, b, 65536) == 0) {
            for (uint32_t e = 0; e < z.export_count && rc != 0; e++) {
                PkTexInfo ti;
                (void)pk_zen_texture_info(&z, e, &ti);   /* falha nos mips que ficaram de fora */
                if (!strncmp(ti.pixel_format, "PF_", 3)) { *w = (float)ti.w; *h = (float)ti.h; rc = 0; }
            }
            pk_zen_free(&z);
        }
        free(b);
        b = NULL;
        if (rc == 0) return 0;
    }
    if (pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) return -1;
    if (pk_zen_parse(&z, b, n) == 0) {
        for (uint32_t e = 0; e < z.export_count && rc != 0; e++) {
            PkTexInfo ti;
            if (pk_zen_texture_info(&z, e, &ti) == 0) {
                *w = (float)ti.w;
                *h = (float)ti.h;
                rc = 0;
            }
        }
        pk_zen_free(&z);
    }
    free(b);
    return rc;
}

static void comic_change_image(PkChobi *c, const char *game_path, int full)
{
    PkChobiComic *m = c->comic;
    if (!m) { CH_LOG("[CHOBI] ChangeComicImage sem quadrinhos"); return; }
    pk_comickey_hide(&m->key, &m->ws);
    /* Update Display Image(FullMode) */
    m->full_mode = (uint8_t)full;
    if (m->img) m->img->vis = full ? 1 : 3;
    if (m->full) m->full->vis = full ? 3 : 1;
    if (m->shadow) m->shadow->vis = full ? 3 : 1;
    /* Change Image: SetBrushFromTexture(tex, true), MoveLocation = 0, DrawAs = valida ? 3 : 0, anim ChangeImage */
    PkWNode *cur = full ? m->full : m->img;
    if (!cur) return;
    float w = 0.0f, h = 0.0f;
    int media = strstr(game_path, "MT_Comic_Movie") != NULL;   /* MediaTexture do MediaPlayer do quadrinho (PlayMovie) */
    int ok = game_path[0] && (media || pk_chobi_tex_size(c->ios, game_path, &w, &h) == 0);
    if (game_path[0] && !ok) CH_LOG("[CHOBI] imagem dos quadrinhos nao encontrada: %s", game_path);
    if (media) {
        /* MatchSize da MediaTexture = tamanho do video original (o host informa; ate la 1920x1080) */
        w = c->movie_w > 0 ? c->movie_w : 1920.0f;
        h = c->movie_h > 0 ? c->movie_h : 1080.0f;
        pk_widget_set_brush_texture(&m->ws, cur, game_path, w, h);
        cur->brush.res_kind = PKW_RES_MEDIA;
    } else {
        pk_widget_set_brush_texture(&m->ws, cur, ok ? game_path : NULL, w, h);
    }
    cur->brush.draw_as = ok ? 3 : 0;
    c->mv_on = c->mv_cover = 0;
    cur->rt_t[0] = cur->rt_t[1] = 0.0f;
    cur->rt_s[0] = cur->rt_s[1] = 1.0f;   /* MoveLocation = 0 -> escala 1, sem cisalhamento */
    comic_play(m, PKC_CA_CHANGE);
    CH_LOG("[CHOBI] quadrinho %s%s (%.0fx%.0f)", game_path, full ? " (tela cheia)" : "", (double)w, (double)h);
}

/* 0x144d97f20: RenderTranslation que poe o centro da fala em Position % da tela (refeito quando o tamanho muda) */
static void comic_dialogue_place(PkChobi *c, PkChobiView *v)
{
    PkChobiComic *m = c->comic;
    if (!m || v->ws != &m->ws || !m->dlg_on || v->node->aw <= 0.0f) return;
    float dx = m->dlg_pos[0] * 0.01f * PK_W_LAYOUT_W - (v->node->ax + v->node->aw * 0.5f);
    float dy = m->dlg_pos[1] * 0.01f * PK_W_LAYOUT_H - (v->node->ay + v->node->ah * 0.5f);
    if (fabsf(dx) < 0.5f && fabsf(dy) < 0.5f) return;
    v->node->rt_t[0] += dx;
    v->node->rt_t[1] += dy;
    pk_widget_layout(v->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* 0x144d97200 (pos) / 0x144d96b70 (NULL = Reset): a DialogueShadow fica Hidden enquanto a fala esta deslocada */
static void comic_dialogue_pos(PkChobi *c, const float *pos)
{
    PkChobiComic *m = c->comic;
    if (!m) { CH_LOG("[CHOBI] SetComicDialoguePosition sem quadrinhos"); return; }
    for (int i = 0; i < c->nviews; i++) {
        PkChobiView *v = &c->views[i];
        if (v->ws != &m->ws) continue;
        if (pos) {
            if (!m->dlg_on && m->shadow) { m->shadow_vis = m->shadow->vis; m->shadow->vis = 2; }
            m->dlg_pos[0] = pos[0];
            m->dlg_pos[1] = pos[1];
        } else {
            if (m->dlg_on && m->shadow) m->shadow->vis = m->shadow_vis;
            v->node->rt_t[0] = v->node->rt_t[1] = 0.0f;
        }
        m->dlg_on = pos != NULL;
        v->dirty = 1;
    }
}

/* ShowComicChromaKey 0x144d84820 */
static void comic_chroma(PkChobi *c, const PkChobiCmd *k)
{
    PkChobiComic *m = c->comic;
    if (!m) { CH_LOG("[CHOBI] ShowComicChromaKey sem quadrinhos"); return; }
    const char *bd = FAM_SCRIPT(k);
    float w = 0.0f, h = 0.0f;
    if (bd[0] && pk_chobi_tex_size(c->ios, bd, &w, &h) != 0) CH_LOG("[CHOBI] BackdropImage nao encontrada: %s", bd);
    if (pk_comickey_chroma(&m->key, &m->ws, k->path, strstr(k->path, "MT_Comic_Movie") != NULL, k->b[0], bd, w, h) != 0) return;
    m->full_mode = 1;
    CH_LOG("[CHOBI] ShowComicChromaKey %s, fundo %d %s", k->path, k->b[0], bd);
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

static float srgb_to_linear(uint8_t v)
{
    float x = (float)v / 255.0f;
    return x <= 0.04045f ? x / 12.92f : powf((x + 0.055f) / 1.055f, 2.4f);
}

/* 0x144d94c90: alfa da BCS_InnerBlackImage de (atual) ate 'to' em 'dur' */
static void comic_black(PkChobi *c, const uint8_t *col, float to, float dur)
{
    PkChobiComic *m = c->comic;
    if (!m) { CH_LOG("[CHOBI] ComicBlackOut sem quadrinhos"); return; }
    if (!m->black) {
        PkWNode *root = comic_root(m);
        if (!root || root->kind != PKW_CANVAS || !m->frame) {
            CH_LOG("[CHOBI] ComicBlackOut: raiz nao e CanvasPanel ou sem moldura");
            return;
        }
        m->black = pk_widget_new_image(&m->ws, "BCS_InnerBlackImage");
        if (!m->black) return;
        m->black->anc[0] = m->black->anc[1] = 0.0f;
        m->black->anc[2] = m->black->anc[3] = 1.0f;
        m->black->off[0] = m->black->off[1] = m->black->off[2] = m->black->off[3] = 0.0f;
        m->black->zorder = m->frame->zorder - 5;
        m->black->vis = 1;
        pk_widget_add_child(&m->ws, root, m->black, 0, 0);
    }
    if (col) {
        m->black_col[0] = srgb_to_linear(col[0]);
        m->black_col[1] = srgb_to_linear(col[1]);
        m->black_col[2] = srgb_to_linear(col[2]);
        m->black_col[3] = (float)col[3] / 255.0f;
    }
    if (to > 1.0f) to = 1.0f;
    if (to < 0.0f) to = 0.0f;
    m->black_from = m->black_a;
    m->black_to = to;
    m->black_t = 0.0f;
    m->black_dur = dur > 0.0f ? dur : 0.0f;
    if (m->black_dur <= 0.0f) m->black_a = to;
}

/* 1 = mudou algo */
static int comic_tick(PkChobi *c, float dt)
{
    PkChobiComic *m = c->comic;
    if (!m) return 0;
    int dirty = pk_comickey_tick(&m->key, dt);
    for (int a = 0; a < PKC_CA_COUNT; a++) {
        if (!m->on[a]) continue;
        m->t[a] += dt;
        float len = m->anim[a].length;
        pk_widget_anim_apply(&m->anim[a], m->t[a] < len ? m->t[a] : len);
        if (m->t[a] >= len) m->on[a] = 0;
        dirty = 1;
    }
    if (m->black_dur > 0.0f && m->black_t < m->black_dur) {
        m->black_t += dt;
        float k = m->black_t >= m->black_dur ? 1.0f : m->black_t / m->black_dur;
        m->black_a = m->black_from + (m->black_to - m->black_from) * k;
        dirty = 1;
    }
    if (m->black) {
        PkWNode *b = m->black;
        float a = m->black_col[3] * m->black_a;
        if (b->color[3] != a || b->vis != (m->black_a > 0.0f ? 3 : 1)) dirty = 1;
        b->color[0] = m->black_col[0];
        b->color[1] = m->black_col[1];
        b->color[2] = m->black_col[2];
        b->color[3] = a;
        b->vis = m->black_a > 0.0f ? 3 : 1;
    }
    if (m->closing && !m->on[PKC_CA_OUT]) {
        CH_LOG("[CHOBI] quadrinhos fechados");
        comic_destroy(c);
        return 0;
    }
    if (dirty) pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return dirty;
}

/* ---------------------------------------------------------------- escolha (WB_Choise) */
/* BCS_ChobiCommand_WaitChoice (Execute 0x144d8cbb0): cria ChoiceWidgetClass (DefaultGame.ini: WB_Choise), ChobiSetChoices
 * (Choices), liga OnChoiceSelected -> HandleChoiceSelected (0x144d8cef0: indice 1..N vira o ResultIndex, termina) e
 * ChobiPlayIn; ao terminar (0x144d8c7b0) desliga e chama ChobiPlayOut (animacao FadeOut). Script do WB_Choise (kismet):
 * Construct: textos, WidgetSwitcher_Image_Left = n de "\n" do texto (UseMoney false), FadeIn; maos = WB_PlayerAnimation
 * (T2DArray_Choise_Wait em loop, 24 quadros a 1/24 s; Hand_L espelhada). NavButtonLeft/Right: OnNavigatedTo/From ->
 * Focus_HandLeft/Right para frente/reverso + faixas (obi) de foco + SE FocusHand. Apertar a direita: Hand_R
 * T2DArray_Choise_Yes (15 quadros, sem loop) + animacao Yes + SE ClickHand (0,3 s depois ClickRightHand2) + esquerda
 * desabilitada (opacidade 0,7); no fim do Yes, Delay 0,15 -> OnChoiceSelected(2). Esquerda: Hand_L
 * T2DArray_Choise_No (32 quadros, escala 1,1) + animacao No + SE ClickHand (0,25 s depois ClickLeftHand2) + direita
 * desabilitada; no fim -> OnChoiceSelected(1). */
#define CHOICE_PKG  "/Game/Bacchus/Art/UI/Choice/WB_Choise"
#define HAND_DIR    "/Game/Bacchus/Art/Character/Player/Media/"
#define HAND_STEP   0.041667f   /* K2_SetTimerDelegate(Update Texture Index, 0.041667, loop) */
#define OBI_DIR_N   "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_psd/Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_"
#define OBI_DIR_F   "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_psd/Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_"
#define SE_DIR      "/Game/Bacchus/Audio/SE/"

static const char *k_ch_anim[PKC_CH_COUNT] = { "FadeIn", "FadeOut", "Focus_HandLeft", "Focus_HandRight", "Yes", "No", "No_Loop" };

/* BCS_TextureArrayFrameMap (AssetUserData do T2DArray, export 0): so o comeco do pacote (a textura tem MBs) */
static int hand_map(PkChobi *c, const char *game_path, uint8_t *map, int max)
{
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(c->ios, ip);
    if (idx < 0) return -1;
    size_t n = (size_t)c->ios->chunks[idx].length;
    if (n > 65536) n = 65536;
    uint8_t *b = (uint8_t *)malloc(n + PK_OODLE_SAFE_SPACE);
    if (!b || pk_ios_read(c->ios, (uint32_t)idx, 0, b, n) != 0) { free(b); return -2; }
    PkZenPackage z;
    int rc = -3;
    if (pk_zen_parse_partial(&z, b, n) == 0) {
        for (uint32_t e = 0; e < z.export_count && rc < 0; e++) {
            const PkZenExport *x = &z.exports[e];
            const char *cls = pk_schema_script_name(c->s, x->class_index);
            if (!cls || strcmp(cls, "BCS_TextureArrayFrameMap") || z.header_size + x->serial_offset + x->serial_size > n) continue;
            int t = pk_schema_find(c->s, cls, 0), cnt = 0;
            const char *err = NULL;
            static PkPropVal v[16];
            const uint8_t *p = b + z.header_size + x->serial_offset;
            if (t < 0 || !pk_uprops_read(c->s, t, p, p + x->serial_size, v, 16, &cnt, &err)) continue;
            const PkPropVal *f = pk_uprops_find(v, cnt, "FrameToSlice");
            if (!f || f->zero || f->size < 4) continue;
            int32_t k = rd32(f->data);
            rc = 0;
            for (int32_t i = 0; i < k && i < max && (uint32_t)(4 + 4 * i + 4) <= f->size; i++, rc++)
                map[i] = (uint8_t)rd32(f->data + 4 + 4 * i);
        }
        pk_zen_free(&z);
    }
    free(b);
    return rc;
}

static void hand_set_res(PkChobiHand *h, PkWNode *img)
{
    int f = h->frame < 0 ? 0 : h->frame;
    int sl = h->nmap > 0 ? h->map[f < h->nmap ? f : h->nmap - 1] : 0;
    snprintf(h->res, sizeof(h->res), "%s#%d", h->arr, sl);
    if (!img) return;
    img->brush.res = h->res;
    img->brush.res_kind = PKW_RES_OTHER;
    img->brush.draw_as = 3;
}

/* WB_PlayerAnimation."Change Animation"(Texture2DArray, Loop, AutoRemove, MaxFrame): Index 0, CurrentFrame 0, MaxFrame,
 * "Start Timer" (CurrentFrame = -1 + timer de 1/24 s em loop). 'arr' = '/Game/...' do Texture2DArray. */
static void hand_load(PkChobi *c, PkChobiHand *h, PkWNode *img, const char *arr, int loop, int max_frame)
{
    snprintf(h->arr, sizeof(h->arr), "%s", arr);
    h->nmap = hand_map(c, h->arr, h->map, PKC_HAND_FRAMES);
    if (h->nmap <= 0) CH_LOG("[CHOBI] %s: sem FrameToSlice (%d)", arr, h->nmap);
    h->loop = (uint8_t)loop;
    h->max_frame = max_frame;
    h->frame = -1;
    h->acc = 0.0f;
    h->playing = 1;
    h->finished = 0;
    hand_set_res(h, img);
}

static void hand_play(PkChobi *c, PkChobiChoice *m, int side, const char *name, int loop, int max_frame)
{
    char arr[160];
    snprintf(arr, sizeof(arr), HAND_DIR "%s", name);
    hand_load(c, &m->h[side], m->himg[side], arr, loop, max_frame);
}

/* "Update Texture Index" (timer): CurrentFrame++, Index = GetTextureArraySliceForFrame(CurrentFrame); se
 * CurrentFrame == MaxFrame: Loop -> CurrentFrame = -1; senao limpa o timer, OnFinished (e RemoveFromParent com
 * AutoRemove). Retorna 1 se mudou o quadro. */
static int hand_step(PkChobiHand *h, PkWNode *img, float dt)
{
    if (!h->playing) return 0;
    int dirty = 0;
    h->acc += dt;
    while (h->playing && h->acc >= HAND_STEP) {
        h->acc -= HAND_STEP;
        h->frame++;
        hand_set_res(h, img);
        dirty = 1;
        if (h->frame == h->max_frame) {
            if (h->loop) h->frame = -1;
            else { h->playing = 0; h->finished = 1; }
        }
    }
    return dirty;
}

static int hand_tick(PkChobiChoice *m, int side, float dt) { return hand_step(&m->h[side], m->himg[side], dt); }

void pk_chobi_hand_load(PkChobi *c, PkChobiHand *h, PkWNode *img, const char *arr, int loop, int max_frame)
{
    hand_load(c, h, img, arr, loop, max_frame);
}

int pk_chobi_hand_step(PkChobiHand *h, PkWNode *img, float dt) { return hand_step(h, img, dt); }

static void ch_play(PkChobiChoice *m, int a, int dir)
{
    if (!m->has[a]) return;
    if (!m->on[a] && dir < 0) m->t[a] = m->anim[a].length;   /* PlayAnimationReverse do fim */
    if (!m->on[a] && dir > 0 && a != PKC_CH_FOCUS_L && a != PKC_CH_FOCUS_R) m->t[a] = 0.0f;
    m->on[a] = 1;
    m->dir[a] = (int8_t)dir;
    pk_widget_anim_apply(&m->anim[a], m->t[a]);
}

static void choice_destroy(PkChobi *c)
{
    if (!c->choice) return;
    pk_widget_free(&c->choice->ws);
    free(c->choice);
    c->choice = NULL;
}

static void obi_set(PkChobiChoice *m, int side, int focus)
{
    /* esquerda usa 1W_Dup_1 / 2W_Dup_0, direita 1W_Dup_0 / 2W_Dup_1 (SetBrushFromTexture sem MatchSize) */
    static const char *suf[2][2] = { { "1W_Dup_1", "2W_Dup_0" }, { "1W_Dup_0", "2W_Dup_1" } };
    for (int k = 0; k < 2; k++) {
        PkWNode *o = m->obi[side][k];
        if (!o) continue;
        char path[320];
        snprintf(path, sizeof(path), "%s%s", focus ? OBI_DIR_F : OBI_DIR_N, suf[side][k]);
        pk_widget_set_brush_texture(&m->ws, o, path, 0.0f, 0.0f);
    }
    /* ExecuteUbergraph_WB_Choise (offsets 461/728/1101/1368): TextBox_UseCoin_{Left|Right}_01.SetColorAndOpacity */
    if (m->coin[side]) {
        static const float col_norm[4] = { 1.0f, 0.0f, 0.102241f, 1.0f };
        static const float col_foc[4]  = { 0.009721f, 0.006995f, 0.009721f, 1.0f };
        memcpy(m->coin[side]->color, focus ? col_foc : col_norm, sizeof(col_norm));
    }
}

static void choice_focus(PkChobi *c, PkChobiChoice *m, int side)
{
    if (side == m->focus) return;
    if (side >= 0 && m->off[side]) return;   /* NavButton HitTestInvisible: a navegacao pula */
    if (m->focus >= 0) {   /* OnNavigatedFrom */
        ch_play(m, m->focus ? PKC_CH_FOCUS_R : PKC_CH_FOCUS_L, -1);
        obi_set(m, m->focus, 0);
    }
    m->focus = side;
    if (side >= 0) {       /* OnNavigatedTo */
        ch_play(m, side ? PKC_CH_FOCUS_R : PKC_CH_FOCUS_L, 1);
        obi_set(m, side, 1);
        char ip[256];
        pk_game_path_to_ios(SE_DIR "FocusHand", ip, sizeof(ip));
        play(c, ip, 1.0f, 0, PK_AUDIO_BUS_SE);
    }
}

static void choice_disable(PkChobiChoice *m, int side)
{
    /* Disable Press Left / DisablePressRight: NavButton HitTestInvisible, texto e faixa com opacidade 0,7 */
    if (m->nav[side]) m->nav[side]->vis = 3;
    if (m->sw_txt[side]) m->sw_txt[side]->opacity = 0.7f;
    if (m->sw_img[side]) m->sw_img[side]->opacity = 0.7f;
    m->off[side] = 1;
}

/* EnablePressRight (5116): NavButtonRight Visible, opacidade 1 */
static void choice_enable(PkChobiChoice *m, int side)
{
    if (m->nav[side]) m->nav[side]->vis = 0;
    if (m->sw_txt[side]) m->sw_txt[side]->opacity = 1.0f;
    if (m->sw_img[side]) m->sw_img[side]->opacity = 1.0f;
    m->off[side] = 0;
}

static void choice_press(PkChobi *c, PkChobiChoice *m, int side)
{
    if (m->pressed >= 0 || m->closing || m->off[side]) return;   /* DoOnce */
    m->pressed = side;
    char ip[256];
    pk_game_path_to_ios(SE_DIR "ClickHand", ip, sizeof(ip));
    play(c, ip, 1.0f, 0, PK_AUDIO_BUS_SE);
    m->se_side = side;
    if (side == 1) {
        hand_play(c, m, 1, "T2DArray_Choise_Yes", 0, 15);
        ch_play(m, PKC_CH_YES, 1);
        m->se_delay = 0.3f;
        m->ev |= PKC_CHEV_RIGHT_FAST;
        choice_disable(m, 0);
    } else {
        choice_disable(m, 1);
        hand_play(c, m, 0, "T2DArray_Choise_No", 0, 32);
        if (m->hand[0]) m->hand[0]->rt_s[0] = m->hand[0]->rt_s[1] = 1.0f;   /* SetRenderScale(1,1) */
        ch_play(m, m->no_loop ? PKC_CH_NO_LOOP : PKC_CH_NO, 1);
        m->se_delay = 0.25f;
        m->ev |= PKC_CHEV_LEFT_FAST;               /* 3644 OnPressedLeftFast */
        if (m->no_loop) m->ev |= PKC_CHEV_LEFT;    /* 3668: IsNoLoop -> OnPressedLeft na hora */
    }
    CH_LOG("[CHOBI] escolha: mao %s", side ? "direita" : "esquerda");
}

/* Construct do WB_Choise. txt NULL = sem texto (mao escondida). use_money: WidgetSwitcher_Image_Left 1, Text_Left 1 e
 * TextBox_UseCoin_Left_01 = money; coins < money -> Disable Press Left. */
static int choice_open_txt(PkChobi *c, const char *t0, const char *t1, int use_money, int money, int coins, int no_loop)
{
    choice_destroy(c);
    PkChobiChoice *m = (PkChobiChoice *)calloc(1, sizeof(*m));
    if (!m) return -1;
    if (pk_widget_init(&m->ws, c->s, c->ios, c->text, &c->host) != 0 || pk_widget_load(&m->ws, CHOICE_PKG) != 0) {
        CH_LOG("[CHOBI] WB_Choise nao carregou");
        pk_widget_free(&m->ws);
        free(m);
        return -2;
    }
    c->choice = m;
    m->focus = m->pressed = -1;
    m->no_loop = (uint8_t)no_loop;
    m->use_money = (uint8_t)use_money;
    static const char *hn[2] = { "Hand_L", "Hand_R" }, *nn[2] = { "NavButtonLeft", "NavButtonRight" };
    static const char *on[2][2] = { { "Obi_Left_1W", "Obi_Left_2W" }, { "Obi_Right_1W", "Obi_Right_2W" } };
    static const char *si[2] = { "WidgetSwitcher_Image_Left", "WidgetSwitcher_Image_Right" };
    static const char *st[2] = { "WidgetSwitcher_Text_Left", "WidgetSwitcher_Text_Right" };
    static const char *cn[2] = { "TextBox_UseCoin_Left_01", "TextBox_UseCoin_Right_01" };
    static const char *rh[2] = { "Root_Hand_Left", "Root_Hand_Right" };
    const char *txt[2] = { t0, t1 };
    for (int i = 0; i < 2; i++) {
        m->hand[i] = pk_widget_find(&m->ws, hn[i]);
        m->himg[i] = m->hand[i] ? pk_widget_find_in(m->hand[i], "Image") : NULL;
        PkWNode *rev = m->hand[i] ? pk_widget_find_in(m->hand[i], "Image_Reverse") : NULL;
        if (rev) rev->vis = 1;   /* Use Reverse falso: Image_Reverse.RemoveFromParent */
        m->nav[i] = pk_widget_find(&m->ws, nn[i]);
        for (int j = 0; j < 2; j++) m->obi[i][j] = pk_widget_find(&m->ws, on[i][j]);
        m->sw_img[i] = pk_widget_find(&m->ws, si[i]);
        m->sw_txt[i] = pk_widget_find(&m->ws, st[i]);
        m->coin[i] = pk_widget_find(&m->ws, cn[i]);
    }
    /* Construct: Image_Left = UseMoney ? 1 : n de "\n"; Text_Left = UseMoney; lado direito UseMoneyRight (falso) */
    int nl = 0;
    for (const char *p = txt[0]; p && *p; p++) nl += *p == '\n';
    if (m->sw_img[0]) m->sw_img[0]->active = use_money ? 1 : (nl > 2 ? 2 : nl);
    if (m->sw_txt[0]) m->sw_txt[0]->active = use_money ? 1 : 0;
    if (m->sw_img[1]) m->sw_img[1]->active = 0;
    if (m->sw_txt[1]) m->sw_txt[1]->active = 0;
    static const char *tb[2][2] = { { "TextBox_Left", "TextBox_UseCoin_Left_00" }, { "TextBox_Right", "TextBox_UseCoin_Right_00" } };
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            PkWNode *t = pk_widget_find(&m->ws, tb[i][j]);
            if (t) pk_widget_set_text(&m->ws, t, txt[i] ? txt[i] : "");
        }
        if (!txt[i] || !txt[i][0]) {   /* TextIsEmpty -> mao e raiz Collapsed */
            PkWNode *r = pk_widget_find(&m->ws, rh[i]);
            if (r) r->vis = 1;
            if (m->hand[i]) m->hand[i]->vis = 1;
        }
    }
    for (int a = 0; a < PKC_CH_COUNT; a++) {
        m->has[a] = pk_widget_anim_load(&m->ws, k_ch_anim[a], &m->anim[a]) == 0;
        if (!m->has[a] && (a != PKC_CH_NO_LOOP || no_loop)) CH_LOG("[CHOBI] WB_Choise: animacao %s ausente", k_ch_anim[a]);
    }
    PkWNode *hc = pk_widget_find(&m->ws, "HandCheckButton");
    if (hc) {
        hc->vis = 1;   /* BCS_StatusCheckButton (Phase 3): pk_chobi_choice_hand_button mostra quando ha cartas */
    }
    hand_play(c, m, 0, "T2DArray_Choise_Wait", 1, 24);
    hand_play(c, m, 1, "T2DArray_Choise_Wait", 1, 24);
    ch_play(m, PKC_CH_FADE_IN, 1);   /* Construct: PlayAnimation(FadeIn) */
    if (use_money) {
        pk_chobi_choice_money(c, money);
        if (coins < money) choice_disable(m, 0);
    }
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return 0;
}

static int choice_open(PkChobi *c, const PkChobiCmd *k)
{
    const char *txt[2];
    txt[0] = k->key[0] && c->text ? pk_text_get(c->text, k->key) : NULL;
    txt[1] = k->path[0] && c->text ? pk_text_get(c->text, k->path) : NULL;
    for (int i = 0; i < 2; i++)
        if (!txt[i]) CH_LOG("[CHOBI] WaitChoice: texto '%s' nao encontrado", i ? k->path : k->key);
    /* ChobiSetChoices: UseMoney = false */
    int rc = choice_open_txt(c, txt[0], txt[1], 0, 0, 0, 0);
    if (rc) return rc;
    if (k->f[0] > 0.0f) CH_LOG("[UNIMPLEMENTED] ChobiScript: WaitChoice MaxWaitSeconds %.1f", (double)k->f[0]);
    CH_LOG("[CHOBI] WaitChoice: '%s' / '%s'", txt[0] ? txt[0] : "?", txt[1] ? txt[1] : "?");
    return 0;
}

int pk_chobi_choice_open_soul(PkChobi *c, const char *left, const char *right, int cost)
{
    int rc = choice_open_txt(c, left, right, 0, 0, 0, 0);
    if (rc) return rc;
    PkChobiChoice *m = c->choice;
    m->ext = m->ret_left = 1;
    if (!right || !right[0]) m->off[1] = 1;
    else if (cost > 0) {   /* UseMoneyRight + UseMoneyCountRight */
        char b[16];
        snprintf(b, sizeof(b), "%d", cost);
        if (m->sw_img[1]) m->sw_img[1]->active = 1;
        if (m->sw_txt[1]) m->sw_txt[1]->active = 1;
        if (m->coin[1]) pk_widget_set_text(&m->ws, m->coin[1], b);
    }
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    CH_LOG("[CHOBI] WB_Choise da alma: '%s' / '%s' (%d moedas)", left ? left : "", right ? right : "", cost);
    return 0;
}

int pk_chobi_choice_open(PkChobi *c, const char *left, const char *right, int use_money, int money, int coins, int no_loop)
{
    int rc = choice_open_txt(c, left, right, use_money, money, coins, no_loop);
    if (rc) return rc;
    c->choice->ext = 1;
    CH_LOG("[CHOBI] WB_Choise do jogo: '%s' (%d moedas) / '%s'", left ? left : "", money, right ? right : "");
    return 0;
}

void pk_chobi_choice_money(PkChobi *c, int money)
{
    if (!c->choice) return;
    PkWNode *t = pk_widget_find(&c->choice->ws, "TextBox_UseCoin_Left_01");
    char b[16];
    snprintf(b, sizeof(b), "%d", money);   /* Conv_IntToText(UseMoneyCount, false, true, 1, 324) */
    if (t) pk_widget_set_text(&c->choice->ws, t, b);
    pk_widget_layout(&c->choice->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

void pk_chobi_choice_disable(PkChobi *c, int side)
{
    if (c->choice && side >= 0 && side < 2) choice_disable(c->choice, side);
}

int pk_chobi_choice_poll(PkChobi *c)
{
    if (!c->choice) return 0;
    int e = c->choice->ev;
    c->choice->ev = 0;
    return e;
}

void pk_chobi_choice_remove(PkChobi *c) { choice_destroy(c); }

/* 1 = mudou algo */
static int choice_tick(PkChobi *c, float dt)
{
    PkChobiChoice *m = c->choice;
    if (!m) return 0;
    int dirty = 0;
    if (!m->closing && m->pressed < 0 && !(c->sui && c->sui->modal)) {
        int dir = c->in_dir;
        if (dir == 3) choice_focus(c, m, 0);
        else if (dir == 4) choice_focus(c, m, 1);
        if (c->in_tap) {
            for (int i = 0; i < 2; i++) {
                static const char *nn[2] = { "NavButtonLeft", "NavButtonRight" };
                static const char *rh[2] = { "Root_Hand_Left", "Root_Hand_Right" };
                if (pk_widget_hit(&m->ws, nn[i], c->in_tx, c->in_ty) || pk_widget_hit(&m->ws, rh[i], c->in_tx, c->in_ty)) {
                    choice_focus(c, m, i);
                    choice_press(c, m, i);
                    break;
                }
            }
        }
        if (c->in_cancel && m->ret_left && m->pressed < 0) {
            choice_focus(c, m, 0);
            choice_press(c, m, 0);
        }
        /* o toque tambem chega como "proxima" (in_confirm): fora das maos ele nao confirma a mao com foco */
        if (c->in_confirm && !c->in_tap && m->focus >= 0 && m->pressed < 0) choice_press(c, m, m->focus);
        dirty = 1;
    }
    for (int a = 0; a < PKC_CH_COUNT; a++) {
        if (!m->on[a]) continue;
        float len = m->anim[a].length;
        m->t[a] += dt * (float)m->dir[a];
        if (m->t[a] >= len) { m->t[a] = len; m->on[a] = 0; }
        if (m->t[a] <= 0.0f) { m->t[a] = 0.0f; m->on[a] = 0; }
        pk_widget_anim_apply(&m->anim[a], m->t[a]);
        dirty = 1;
    }
    for (int i = 0; i < 2; i++) dirty |= hand_tick(m, i, dt);
    if (m->se_delay > 0.0f) {
        m->se_delay -= dt;
        if (m->se_delay <= 0.0f) {
            char ip[256];
            pk_game_path_to_ios(m->se_side ? SE_DIR "ClickRightHand2" : SE_DIR "ClickLeftHand2", ip, sizeof(ip));
            play(c, ip, 1.0f, 0, PK_AUDIO_BUS_SE);
        }
    }
    if (m->pressed == 0 && m->h[0].finished) {
        if (m->no_loop) {
            /* OnFinished_Event_Left (3153) com IsNoLoop: volta a esperar (Wait em loop, escala -1), reabre o DoOnce
             * e EnablePressRight */
            hand_play(c, m, 0, "T2DArray_Choise_Wait", 1, 24);
            if (m->hand[0]) { m->hand[0]->rt_s[0] = -1.0f; m->hand[0]->rt_s[1] = 1.0f; }
            m->pressed = -1;
            choice_enable(m, 1);
            dirty = 1;
        } else if (!m->result) {
            m->result = 1;   /* OnFinished_Event_Left -> OnPressedLeft */
            if (m->ext) m->ev |= PKC_CHEV_LEFT;
        }
    }
    if (m->pressed == 1 && m->h[1].finished && !m->result) {   /* CustomEvent: Delay 0,15 -> OnPressedRight */
        m->sel_delay += dt;
        if (m->sel_delay >= 0.15f) {
            m->result = 2;
            if (m->ext) m->ev |= PKC_CHEV_RIGHT;
        }
    }
    if (m->closing && !m->on[PKC_CH_FADE_OUT]) {
        CH_LOG("[CHOBI] escolha fechada");
        choice_destroy(c);
        return 0;
    }
    if (dirty) pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return dirty;
}

/* ---------------------------------------------------------------- lista de escolhas (WB_ChoiseSimple) */

/* BCS_ChoiceListWidget: ctor 0x144e4c0a0 (ChoiceSpacing 16, ChoiceHorizontalAlignment 2 = centro); SetChoices
 * (0x144e4dc70 / 0x144e4f520): um ChoiceButtonClass (CDO: WB_ChoiseSimpleButton) por texto no ChoicePanel, padding Top =
 * ChoiceSpacing a partir do 2o; navegacao (0x144e4e9e0): cima/baixo entre vizinhos, para nas pontas; foco inicial
 * (0x144e4e0e0) = 1o botao; clique -> OnChoiceSelected na hora. SEs do CDO do botao: FocusButton / ClickButton. */
#define LIST_PKG     "/Game/Bacchus/Art/UI/Choice/WB_ChoiseSimple"
#define LIST_BUTTON  "/Game/Bacchus/Art/UI/Choice/WB_ChoiseSimpleButton"
#define LIST_HELP    "/Game/Bacchus/Art/UI/Common/WB_Guide_Button"   /* CDO HelpButtonClass */

static PkSearchUi *sui(PkChobi *c);
static int  ctx_int(PkChobi *c, int ctx, const char *prop, int def);
static void ctx_set(PkChobi *c, const char *prop, double v);

static void ui_se(PkChobi *c, const char *game_path)
{
    char ip[256];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    play(c, ip, 1.0f, 0, PK_AUDIO_BUS_SE);
}

static void list_destroy(PkChobi *c)
{
    if (!c->list) return;
    pk_widget_free(&c->list->ws);
    free(c->list);
    c->list = NULL;
}

static void list_show_focus(PkChobiList *l)
{
    for (int i = 0; i < l->n; i++) {
        l->btn[i]->hovered = (uint8_t)(i == l->focus && !l->on_help);
        if (l->help[i]) l->help[i]->hovered = (uint8_t)(i == l->focus && l->on_help);   /* 0x144e69a60 */
    }
    pk_widget_layout(&l->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* '?' da escolha (0x144e4dc70): Overlay {botao, caixa HelpIconSize 40x40 a direita/topo com o centro em
 * HelpIconCenterOffset (-9, 10)}; dentro, o HelpButtonClass com HelpButtonDrawSize 92x92 centrado (margem -26) */
static PkWNode *list_help(PkChobiList *l, PkWNode *btn, int i)
{
    PkWNode *ov = pk_widget_new_box(&l->ws, "HelpOverlay", PKW_OVERLAY, -1.0f, -1.0f);
    PkWNode *box = pk_widget_new_box(&l->ws, "HelpBox", PKW_SIZEBOX, 40.0f, 40.0f);
    PkWNode *h = pk_widget_instantiate(&l->ws, LIST_HELP);
    if (!ov || !box || !h) { CH_LOG("[CHOBI] WB_Guide_Button nao carregou"); return btn; }
    pk_widget_add_child(&l->ws, ov, btn, 0, 0);
    pk_widget_add_child(&l->ws, ov, box, 0, 0);
    box->ha = 3;
    box->pad[1] = 10.0f - 20.0f;
    box->pad[2] = 9.0f - 20.0f;
    pk_widget_add_child(&l->ws, box, h, 0, 0);
    h->ha = h->va = 0;
    for (int k = 0; k < 4; k++) h->pad[k] = (40.0f - 92.0f) * 0.5f;
    snprintf(h->name, sizeof(h->name), "Help%d", i);
    l->help[i] = h;
    return ov;
}

static int list_open(PkChobi *c, const PkChobiCmd *k)   /* pk_chobi_list_run usa fora de script */
{
    list_destroy(c);
    PkChobiList *l = (PkChobiList *)calloc(1, sizeof(*l));
    if (!l) return -1;
    PkWNode *panel = NULL;
    if (pk_widget_init(&l->ws, c->s, c->ios, c->text, &c->host) == 0 && pk_widget_load(&l->ws, LIST_PKG) == 0)
        panel = pk_widget_find(&l->ws, "ChoicePanel");
    for (int i = 0; panel && i < k->nlist; i++) {
        PkWNode *b = pk_widget_instantiate(&l->ws, LIST_BUTTON);
        if (!b) break;
        const char *t = c->text ? pk_text_get(c->text, k->list[i]) : NULL;
        if (!t) CH_LOG("[CHOBI] WaitChoice: texto '%s' nao encontrado", k->list[i]);
        PkWNode *tx = pk_widget_find_in(b, "NavText");
        if (tx) pk_widget_set_text(&l->ws, tx, t ? t : k->list[i]);
        snprintf(b->name, sizeof(b->name), "Choice%d", i);
        PkWNode *slot = k->help[i] ? list_help(l, b, i) : b;
        l->help_kind[i] = l->help[i] ? k->help[i] : 0;
        pk_widget_add_child(&l->ws, panel, slot, 0, 0);
        slot->ha = 2;
        slot->pad[1] = i ? 16.0f : 0.0f;
        l->btn[l->n++] = b;
        CH_LOG("[CHOBI] escolha %d: '%s'", i + 1, t ? t : k->list[i]);
    }
    c->list = l;
    if (!l->n) { CH_LOG("[CHOBI] WB_ChoiseSimple nao carregou"); list_destroy(c); return -2; }
    if (k->f[0] > 0.0f) CH_LOG("[UNIMPLEMENTED] ChobiScript: WaitChoice MaxWaitSeconds %.1f", (double)k->f[0]);
    list_show_focus(l);
    return 0;
}

static void list_tick(PkChobi *c)
{
    PkChobiList *l = c->list;
    /* o 1o quadro ainda tem o X que passou a fala anterior */
    if (!l || l->result || (c->sui && c->sui->modal) || l->age++ == 0) return;
    int f = l->focus, oh = l->on_help;
    /* 0x144e4e9e0: direita vai ao '?' da escolha, esquerda volta; no '?' as outras direcoes param */
    if (oh) { if (c->in_dir == 3) oh = 0; }
    else if (c->in_dir == 4 && l->help[f]) oh = 1;
    else if (c->in_dir == 1 && f > 0) f--;
    else if (c->in_dir == 2 && f + 1 < l->n) f++;
    int hit = -1, hhit = -1;
    for (int i = 0; c->in_tap && i < l->n; i++) {
        char nm[24];
        snprintf(nm, sizeof(nm), "Help%d", i);
        if (l->help[i] && pk_widget_hit(&l->ws, nm, c->in_tx, c->in_ty)) { f = hhit = i; oh = 1; break; }
        snprintf(nm, sizeof(nm), "Choice%d", i);
        if (pk_widget_hit(&l->ws, nm, c->in_tx, c->in_ty)) { f = hit = i; oh = 0; }
    }
    if (f != l->focus || oh != l->on_help) {
        l->focus = f;
        l->on_help = oh;
        ui_se(c, SE_DIR "FocusButton");
        list_show_focus(l);
    }
    if (hhit >= 0 || (l->on_help && c->in_confirm && !c->in_tap)) {
        /* 0x144e4e180 -> 0x144e68000: BarDrink (7) = HELP_050 do DA_LocalizeTextData_Help; ao fechar volta a lista.
         * CanShowHelp (0x144e673a0) e sempre verdadeiro na busca, unico lugar que usa ajuda em lista */
        ui_se(c, SE_DIR "ClickButton");
        if (sui(c)) pk_searchui_tutorial(c->sui, "HELP_050_TITLE", "HELP_050_TEXT");
        return;
    }
    if (hit >= 0 || (c->in_confirm && !c->in_tap)) {
        ui_se(c, SE_DIR "ClickButton");
        l->result = l->focus + 1;
    }
}

int pk_chobi_list_run(PkChobi *c, const char *const *keys, int n)
{
    PkChobiCmd *k = (PkChobiCmd *)calloc(1, sizeof(*k));
    if (!k) return -1;
    for (int i = 0; i < n && i < PKC_MAX_CHOICES; i++) snprintf(k->list[k->nlist++], sizeof(k->list[0]), "%s", keys[i]);
    int rc = list_open(c, k);
    free(k);
    return rc;
}

void pk_chobi_list_close(PkChobi *c) { list_destroy(c); }

int pk_chobi_list_poll(PkChobi *c)
{
    int r = c->list ? c->list->result : -1;
    if (r) list_destroy(c);
    return r;
}

/* ---------------------------------------------------------------- lista de recados (pk_tipslist) */

static void tips_destroy(PkChobi *c)
{
    if (!c->tips) return;
    pk_tipslist_close(c->tips);
    free(c->tips);
    c->tips = NULL;
}

static int tips_open(PkChobi *c)
{
    tips_destroy(c);
    c->tips = (PkTipsList *)calloc(1, sizeof(PkTipsList));
    if (!c->tips) return -1;
    if (pk_tipslist_open(c->tips, c->s, c->ios, c->text, &c->host, (uint32_t)ctx_int(c, 3, "TipsMask", 0),
                         (uint32_t)ctx_int(c, 3, "TipsSeen", 0)) == 0) return 0;
    free(c->tips);
    c->tips = NULL;
    return -2;
}

static void tips_tick(PkChobi *c)
{
    if (!c->tips || (c->sui && c->sui->modal)) return;
    int e = -1;
    char key[32], ti[48], tx[48];
    switch (pk_tipslist_input(c->tips, c->in_dir, c->in_confirm, c->in_cancel, c->in_tap, c->in_tx, c->in_ty, &e)) {
    case PK_TL_MOVED: ui_se(c, SE_DIR "FocusButton"); break;
    case PK_TL_OPEN:
        ui_se(c, SE_DIR "Memo_Open");
        ctx_set(c, "TipSeen", e);
        pk_tip_key(e, key, sizeof(key));
        snprintf(ti, sizeof(ti), "%s_TITLE", key);
        snprintf(tx, sizeof(tx), "%s_TEXT", key);
        if (sui(c)) pk_searchui_tutorial(c->sui, ti, tx);
        break;
    case PK_TL_CLOSE:
        ui_se(c, SE_DIR "CancelSelected");
        CH_LOG("[CHOBI] lista de recados fechada");
        tips_destroy(c);
        break;
    default: break;
    }
}

/* ---------------------------------------------------------------- mensagem (ShowBlackBelt) */

#define BELT_PKG "/Game/Bacchus/Art/UI/Common/WB_MessageBlackBelt"

static void msg_destroy(PkChobi *c)
{
    if (!c->msg) return;
    pk_widget_free(&c->msg->ws);
    free(c->msg);
    c->msg = NULL;
}

/* bytecode: ChobiSetText -> In Text; Construct: TextBlock_38.SetText + PlayAnimation(Start); fim -> RemoveFromParent */
static void msg_open(PkChobi *c, const char *key)
{
    msg_destroy(c);
    const char *t = c->text ? pk_text_get(c->text, key) : NULL;
    PkChobiMsg *m = (PkChobiMsg *)calloc(1, sizeof(*m));
    if (!m) return;
    c->msg = m;
    PkWNode *tx = NULL;
    if (pk_widget_init(&m->ws, c->s, c->ios, c->text, &c->host) == 0 && pk_widget_load(&m->ws, BELT_PKG) == 0) {
        tx = pk_widget_find(&m->ws, "TextBlock_38");
        if (pk_widget_anim_load(&m->ws, "Start", &m->anim) != 0) tx = NULL;
    }
    if (!tx) { CH_LOG("[CHOBI] WB_MessageBlackBelt nao carregou"); msg_destroy(c); return; }
    pk_widget_set_text(&m->ws, tx, t ? t : key);
    pk_widget_anim_apply(&m->anim, 0.0f);
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    CH_LOG("[CHOBI] ShowBlackBelt: \"%s\" (%.2f s)", t ? t : key, (double)m->anim.length);
}

static void banner_fmt(PkChobi *c, PkWidgetSys *ws, const char *node, const char *key, int n)
{
    const char *t = c->text ? pk_text_get(c->text, key) : NULL;
    const char *p = t ? strstr(t, "{0}") : NULL;
    char b[160];
    if (p) snprintf(b, sizeof(b), "%.*s%d%s", (int)(p - t), t, n, p + 3);
    else snprintf(b, sizeof(b), "%s", t ? t : key);
    PkWNode *w = pk_widget_find(ws, node);
    if (w) pk_widget_set_text(ws, w, b);
}

/* ShowLevelRoundBanner (0x144d886f0 -> ShowBanner 0x144e755c0): WB_SearchLevelRoundBanner com nivel (no desafio o titulo dele) e
 * rodada; anima In, DisplaySeconds 10 s depois (ctor 0x144d0f074) anima Out e sai */
static void banner_open(PkChobi *c)
{
    msg_destroy(c);
    double rd = 1.0, ch = 0.0;
    int lv = ctx_int(c, 2, "CurrentGameLevel", 1);
    if (c->world.ctx_get) {
        c->world.ctx_get(c->world.user, 3, "CurrentRoundNumber", &rd);
        c->world.ctx_get(c->world.user, 3, "ChallengeMode", &ch);
    }
    PkChobiMsg *m = (PkChobiMsg *)calloc(1, sizeof(*m));
    if (!m) return;
    c->msg = m;
    if (pk_widget_init(&m->ws, c->s, c->ios, c->text, &c->host) != 0 ||
        pk_widget_load(&m->ws, "/Game/Bacchus/Art/UI/SeachMode/WB_SearchLevelRoundBanner") != 0 ||
        pk_widget_anim_load(&m->ws, "In", &m->anim) != 0 || pk_widget_anim_load(&m->ws, "Out", &m->out) != 0) {
        CH_LOG("[CHOBI] WB_SearchLevelRoundBanner nao carregou");
        msg_destroy(c);
        return;
    }
    m->hold = 10.0f;
    banner_fmt(c, &m->ws, "TextBlock_Level", ch != 0.0 ? "SYS_DIALOGUE_99inHELL_TITLE" : "SYS_05BTN_TURN_000", lv);
    banner_fmt(c, &m->ws, "TextBlock_Round", "SYS_05BTN_TURN_010", (int)rd);
    pk_widget_anim_apply(&m->anim, 0.0f);
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    CH_LOG("[CHOBI] ShowLevelRoundBanner: nivel %d, rodada %d", lv, (int)rd);
}

static void msg_tick(PkChobi *c, float dt)
{
    PkChobiMsg *m = c->msg;
    if (!m) return;
    m->t += dt;
    if (m->hold > 0.0f) {
        if (!m->leaving && m->t >= m->hold) { m->leaving = 1; m->t = 0.0f; }
        if (m->leaving && m->t >= m->out.length) { msg_destroy(c); return; }
        if (!m->leaving && m->t - dt > m->anim.length) return;   /* parado */
        pk_widget_anim_apply(m->leaving ? &m->out : &m->anim, m->t);
        pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        return;
    }
    if (m->t >= m->anim.length) { msg_destroy(c); return; }
    pk_widget_anim_apply(&m->anim, m->t);
    pk_widget_layout(&m->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

/* ---------------------------------------------------------------- maos do jogador (PlayPlayerAnim) */

#define PANIM_PKG "/Game/Bacchus/Art/UI/PlayerAnimation/WB_PlayerAnimation"   /* PlayerAnimWidgetClass (DefaultGame.ini) */

static void panim_destroy(PkChobi *c)
{
    if (!c->panim) return;
    pk_widget_free(&c->panim->ws);
    free(c->panim);
    c->panim = NULL;
}

/* PlayPlayerAnim (0x144d70cb0 -> 0x144d70d40): widget "PlayPlayerAnim" do PlayerAnimWidgetClass (criado uma vez,
 * AddToViewport) + ChobiSetTextureArray(arr, Loop, MaxFrame, AutoRemove) -> DelayUntilNextTick -> Change Animation.
 * CDO: UseChromaKey, AutoStart, sem FadeIn e sem Image_Reverse (Use Reverse falso -> RemoveFromParent). */
static int panim_play_ex(PkChobi *c, const char *arr, int loop, int max_frame, int auto_remove,
                         int use_reverse, float off_x, float off_y, float rev_x, float rev_y)
{
    if (!arr || !arr[0]) return -1;
    if (!c->panim) {
        PkChobiPAnim *a = (PkChobiPAnim *)calloc(1, sizeof(*a));
        if (!a) return -1;
        if (pk_widget_init(&a->ws, c->s, c->ios, c->text, &c->host) != 0 || pk_widget_load(&a->ws, PANIM_PKG) != 0) {
            CH_LOG("[CHOBI] WB_PlayerAnimation nao carregou");
            pk_widget_free(&a->ws);
            free(a);
            return -2;
        }
        a->img = pk_widget_find(&a->ws, "Image");
        a->rev = pk_widget_find(&a->ws, "Image_Reverse");
        c->panim = a;
    }
    PkChobiPAnim *a = c->panim;
    a->auto_remove = (uint8_t)(auto_remove != 0);
    a->use_rev = (uint8_t)(use_reverse != 0);
    if (a->img) { a->img->rt_t[0] = off_x; a->img->rt_t[1] = off_y; }
    if (a->rev) {
        a->rev->vis = a->use_rev ? 4 : 1;   /* WB_PlayerAnimation 1253: Use Reverse ? SelfHitTestInvisible : Collapsed */
        a->rev->rt_t[0] = rev_x;
        a->rev->rt_t[1] = rev_y;
    }
    hand_load(c, &a->h, a->img, arr, loop != 0, max_frame);
    if (a->use_rev && a->rev) {
        a->rev->brush.res = a->h.res;
        a->rev->brush.res_kind = PKW_RES_TEXTURE;
        a->rev->brush.draw_as = 3;
    }
    pk_widget_layout(&a->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    return 0;
}

static int panim_play(PkChobi *c, const PkChobiCmd *k)
{
    return panim_play_ex(c, k->path, k->b[0], (int)k->f[0], k->b[1], 0, 0.0f, 0.0f, 0.0f, 0.0f);
}

static void panim_tick(PkChobi *c, float dt)
{
    PkChobiPAnim *a = c->panim;
    if (!a) return;
    if (hand_step(&a->h, a->img, dt)) {
        if (a->use_rev && a->rev) a->rev->brush.res = a->h.res;
        pk_widget_layout(&a->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    }
    if (a->fade_on) {
        a->fade_t += dt;
        if (a->fade_t >= a->fade.length) { a->fade_t = a->fade.length; a->fade_on = 0; }
        pk_widget_anim_apply(&a->fade, a->fade_t);
        pk_widget_layout(&a->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    }
    if (a->h.finished && a->auto_remove) {
        CH_LOG("[CHOBI] PlayPlayerAnim: fim, RemoveFromParent");
        panim_destroy(c);
    }
}

int pk_chobi_player_anim(PkChobi *c, const char *arr, int loop, int max_frame, int auto_remove)
{
    return panim_play_ex(c, arr, loop, max_frame, auto_remove, 0, 0.0f, 0.0f, 0.0f, 0.0f);
}

int pk_chobi_player_anim_ex(PkChobi *c, const char *arr, int loop, int max_frame, int auto_remove,
                            int use_reverse, float off_x, float off_y, float rev_x, float rev_y)
{
    return panim_play_ex(c, arr, loop, max_frame, auto_remove, use_reverse, off_x, off_y, rev_x, rev_y);
}

int pk_chobi_player_anim_done(const PkChobi *c)
{
    return !c || !c->panim || c->panim->h.finished;
}

void pk_chobi_player_anim_hide(PkChobi *c) { panim_destroy(c); }

/* ---------------------------------------------------------------- Fam (PlayFamAnim) */

#define FAM_CT "/Game/Bacchus/Gameplay/Character/Fam/Anim/CT_MovieSource_Fam_V3"   /* DA_MainGameRule.FamAnimationChooserTable */

static int fam_ctx_get(void *u, int ctx, const char *prop, double *out)
{
    PkChobi *c = (PkChobi *)u;
    return c->world.ctx_get ? c->world.ctx_get(c->world.user, ctx, prop, out) : -1;
}

static void fam_ctx_set(void *u, int ctx, const char *prop, double v)
{
    PkChobi *c = (PkChobi *)u;
    if (c->world.ctx_set) c->world.ctx_set(c->world.user, ctx, prop, v);
}

/* BCS_AsyncAction_PlayFamAnimation: por tag avalia o FamAnimationChooserTable (contexto: tag, Fam, progresso, jogo);
 * o DataAsset (BCS_FamAnimationDataAsset) da o MediaSource e o Loop. 0 ou <0. */
static int fam_play(PkChobi *c, const PkChobiCmd *k)
{
    char da[160];
    if (k->b[1]) {
        if (!c->fam_ct && !c->fam_ct_failed) {
            c->fam_ct = (PkChooser *)calloc(1, sizeof(PkChooser));
            if (!c->fam_ct || pk_chooser_load(c->fam_ct, c->s, c->ios, FAM_CT) != 0) {
                if (c->fam_ct) pk_chooser_free(c->fam_ct);
                free(c->fam_ct);
                c->fam_ct = NULL;
                c->fam_ct_failed = 1;
            }
        }
        PkChooserCtx ctx = { k->path, c, fam_ctx_get, fam_ctx_set };
        const char *r = c->fam_ct ? pk_chooser_eval(c->fam_ct, &ctx) : NULL;
        if (!r) { CH_LOG("[CHOBI] PlayFamAnim %s: nada escolhido", k->path); return -1; }
        snprintf(da, sizeof(da), "%s", r);
    } else {
        snprintf(da, sizeof(da), "%s", k->path);
    }
    char src[160], src2[160];
    uint8_t loop = 0;
    int kind = fam_anim_source(c->s, c->ios, da, src, sizeof(src), src2, sizeof(src2), &loop);
    if (kind < 0) { CH_LOG("[CHOBI] PlayFamAnim: %s sem video/flipbook", da); return -2; }
    const char *sh = strrchr(da, '/');
    CH_LOG("[CHOBI] PlayFamAnim %s -> %s (%s, loop %d)%s", k->b[1] ? k->path : "", sh ? sh + 1 : da,
           kind == 1 ? "flipbook" : "video", loop, k->b[0] ? " espera" : "");
    if (k->f[1] > 0.0f && kind != 1 && c->world.ctx_set) c->world.ctx_set(c->world.user, 3, "HoldFirstFrame", (double)k->f[1]);
    if (kind == 1) {
        if (!c->world.fam_flipbook) { CH_LOG("[UNIMPLEMENTED] ChobiScript: PlayFamAnim Flipbook sem mundo"); return -3; }
        c->world.fam_flipbook(c->world.user, src[0] ? src : NULL, src2[0] ? src2 : NULL, loop);
        return 0;
    }
    if (!c->world.fam_anim) { CH_LOG("[UNIMPLEMENTED] ChobiScript: PlayFamAnim sem mundo"); return -3; }
    c->world.fam_anim(c->world.user, src, loop);
    return 0;
}

int pk_chobi_fam_anim_tag(PkChobi *c, const char *tag)
{
    PkChobiCmd k;
    memset(&k, 0, sizeof(k));
    k.kind = PKC_FAM_ANIM;
    k.b[1] = 1;
    snprintf(k.path, sizeof(k.path), "%s", tag);
    return fam_play(c, &k);
}

void pk_chobi_input(PkChobi *c, int dir, int confirm, int tap, float tx, float ty)
{
    c->in_dir = dir;
    c->in_confirm = confirm;
    c->in_tap = tap;
    c->in_tx = tx;
    c->in_ty = ty;
}

void pk_chobi_input_cancel(PkChobi *c) { c->in_cancel = 1; }

void pk_chobi_clear_dialogue(PkChobi *c)
{
    pk_chobi_stop_voice(c);
    dialogue_set(c, "");
}

/* ---------------------------------------------------------------- telas da exploracao (pk_searchui) */

static PkSearchUi *sui(PkChobi *c)
{
    if (!c->sui && (c->sui = (PkSearchUi *)calloc(1, sizeof(PkSearchUi))) != NULL)
        pk_searchui_init(c->sui, c->s, c->ios, c->text, &c->host);
    if (c->sui) c->sui->audio = &c->audio;
    return c->sui;
}

static void sui_destroy(PkChobi *c)
{
    if (!c->sui) return;
    pk_searchui_free(c->sui);
    free(c->sui);
    c->sui = NULL;
}

static const char *soul_text(PkChobi *c, int which)
{
    const char *k = c->world.soul_text ? c->world.soul_text(c->world.user, which) : NULL;
    return k ? k : "";
}

/* eventos do BP_InteractObjectReward chamados pelo script */
static void call_function(PkChobi *c, const char *name)
{
    CH_LOG("[CHOBI] CallFunction %s", name);
    if (!strcmp(name, "ShowDialogueForSearch")) {
        if (sui(c)) pk_searchui_dialogue(c->sui, soul_text(c, 0), soul_text(c, 1));
        ui_se(c, SE_DIR "OpenInfoPanel");
    } else if (!strcmp(name, "HideDialogueForSearch")) {
        if (c->sui) pk_searchui_dialogue_close(c->sui);
    } else if (c->world.call_function) c->world.call_function(c->world.user, name);
    else CH_LOG("[UNIMPLEMENTED] ChobiScript: CallFunction %s sem mundo", name);
}

/* ---------------------------------------------------------------- execucao */

void pk_chobi_init(PkChobi *c, PkSchema *s, PkIoStore *ios, const PkText *text, const PkChobiAudio *audio)
{
    memset(c, 0, sizeof(*c));
    c->s = s;
    c->ios = ios;
    c->text = text;
    if (audio) c->audio = *audio;
    c->r.cur = c->par.cur = c->tip = -1;
    c->voice = -1;
    c->bgm = c->bgm_to = 1.0f;
    c->bgm_base = 1.0f;
    c->bgm_cur.voice = c->bgm_old.voice = -1;
    for (int i = 0; i < PKC_NAMED_SE; i++) c->se[i].voice = -1;
    c->rng = 0x9E3779B9u;
}

void pk_chobi_set_ui_host(PkChobi *c, const PkWHost *host)
{
    if (host) c->host = *host;
}

void pk_chobi_set_text(PkChobi *c, const PkText *text)
{
    c->text = text;
    if (c->sui) c->sui->text = text;
    if (!c->running) c->is_show = 0;   /* fala interrompida pela troca de idioma: nao volta na tela refeita */
}

void pk_chobi_free(PkChobi *c)
{
    pk_chobi_abort(c);
    comic_destroy(c);
    choice_destroy(c);
    list_destroy(c);
    tips_destroy(c);
    msg_destroy(c);
    panim_destroy(c);
    sui_destroy(c);
    cfm_destroy(c);
    pk_overlay_free(c->ov);
    c->ov = NULL;
    if (c->fam_ct) { pk_chooser_free(c->fam_ct); free(c->fam_ct); c->fam_ct = NULL; }
    for (int i = 0; i < PKC_SCRIPTS; i++) {
        pk_chobi_script_free(c->scs[i]);
        free(c->scs[i]);
        c->scs[i] = NULL;
    }
    c->loaded = 0;
}

#define SC(c, i) ((c)->scs[(i)])

int pk_chobi_run(PkChobi *c, const char *game_path)
{
    pk_chobi_abort(c);
    c->loaded = 0;
    if (!c->scs[0]) c->scs[0] = (PkChobiScript *)calloc(1, sizeof(PkChobiScript));
    if (!c->scs[0]) return -1;
    if (pk_chobi_load(c->scs[0], c->s, c->ios, game_path) != 0) return -1;
    snprintf(c->name, sizeof(c->name), "%s", c->scs[0]->name);
    c->loaded = 1;
    c->running = 1;
    c->r.sp = 1;
    c->r.stack[0].sc = 0;
    c->r.stack[0].which = 0;
    c->r.stack[0].list = (int16_t)c->scs[0]->root;
    c->r.stack[0].pos = 0;
    c->r.cur = -1;
    CH_LOG("[CHOBI] %s: %d objetos", c->name, c->scs[0]->ncmd);
    return 0;
}

void pk_chobi_stop_voice(PkChobi *c)
{
    voice_stop(c, c->voice);
    c->voice = -1;
}

int pk_chobi_say(PkChobi *c, const char *key)
{
    if (c->running || c->is_show) return 0;
    const char *s = c->text ? pk_text_get(c->text, key) : NULL;
    char gp[160], ip[256];
    CH_LOG("[CHOBI] fala %s (fora de script): \"%s\"", key, s ? s : "");
    dialogue_set(c, s ? s : key);
    snprintf(gp, sizeof(gp), VOICE_DIR "%s", key);
    pk_game_path_to_ios(gp, ip, sizeof(ip));
    c->said_voice = play(c, ip, 1.0f, 0, PK_AUDIO_BUS_VOICE);
    c->said = 1;
    return 1;
}

void pk_chobi_say_end(PkChobi *c)
{
    if (!c->said) return;
    voice_stop(c, c->said_voice);
    c->said = 0;
    dialogue_set(c, "");
}

void pk_chobi_abort(PkChobi *c)
{
    if (c->running) CH_LOG("[CHOBI] %s interrompido", c->name);
    c->running = c->skipping = c->no_skip = c->cfm_skip = 0;
    c->script_t = c->lock_t = 0.0f;
    cfm_destroy(c);
    c->r.sp = 0;
    c->r.cur = -1;
    c->par_on = c->par.sp = 0;
    c->par.cur = -1;
    c->waiting_next = 0;
    list_destroy(c);
    tips_destroy(c);
}

static uint32_t rnd(PkChobi *c)
{
    c->rng ^= c->rng << 13;
    c->rng ^= c->rng >> 17;
    c->rng ^= c->rng << 5;
    return c->rng;
}

static void push(PkChobi *c, int sc, int list, int which)
{
    if (c->r.sp >= PKC_STACK) { CH_LOG("[CHOBI] pilha cheia"); return; }
    c->r.stack[c->r.sp].sc = (int8_t)sc;
    c->r.stack[c->r.sp].which = (uint8_t)which;
    c->r.stack[c->r.sp].list = (int16_t)list;
    c->r.stack[c->r.sp].pos = 0;
    c->r.sp++;
}

static void fade_to(PkChobi *c, float to, float dur)
{
    c->fade_from = c->fade;
    c->fade_to = to;
    c->fade_t = 0.0f;
    c->fade_dur = dur;
    if (dur <= 0.0f) c->fade = to;
}

/* RunScript: carrega num slot livre (nao usado por nenhum quadro da pilha) */
static int run_sub(PkChobi *c, const char *game_path)
{
    int used[PKC_SCRIPTS] = { 0 };
    for (int i = 0; i < c->r.sp; i++) used[c->r.stack[i].sc] = 1;
    for (int i = 0; i < c->par.sp; i++) used[c->par.stack[i].sc] = 1;
    if (c->r.cur >= 0) used[c->r.cur_sc] = 1;
    if (c->par.cur >= 0) used[c->par.cur_sc] = 1;
    used[0] = 1;
    int k = -1;
    for (int i = 1; i < PKC_SCRIPTS && k < 0; i++) if (!used[i]) k = i;
    if (k < 0) { CH_LOG("[CHOBI] RunScript: mais de %d scripts aninhados", PKC_SCRIPTS); return -1; }
    if (!c->scs[k]) c->scs[k] = (PkChobiScript *)calloc(1, sizeof(PkChobiScript));
    if (!c->scs[k] || pk_chobi_load(c->scs[k], c->s, c->ios, game_path) != 0) return -1;
    CH_LOG("[CHOBI] RunScript %s (%d objetos)", c->scs[k]->name, c->scs[k]->ncmd);
    push(c, k, c->scs[k]->root, 0);
    return 0;
}

static void run_swap(PkChobi *c)
{
    PkChobiRun x = c->r;
    c->r = c->par;
    c->par = x;
}

/* Script do PlayFamAnimNoVoice (0x144d6ba00 -> RunScript no executor): roda junto com o principal */
static void run_parallel(PkChobi *c, const char *path)
{
    c->par.sp = 0;
    c->par.cur = -1;
    run_swap(c);
    c->par_on = run_sub(c, path) == 0;
    run_swap(c);
}

/* Op (enum das condicoes, switch de 0x144d90cd0): 0 ==, 1 !=, 2 <, 3 <=, 4 >, 5 >= (valor atual OP Value) */
static int cond_cmp(int op, int cur, int val)
{
    switch (op) {
    case 0: return cur == val;
    case 1: return cur != val;
    case 2: return cur < val;
    case 3: return cur <= val;
    case 4: return cur > val;
    case 5: return cur >= val;
    default: return 0;
    }
}

static int ctx_int(PkChobi *c, int ctx, const char *prop, int def)
{
    double d;
    if (c->world.ctx_get && c->world.ctx_get(c->world.user, ctx, prop, &d) == 0) return (int)d;
    return def;
}

static void ctx_set(PkChobi *c, const char *prop, double v)
{
    if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, prop, v);
    else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", prop);
}

static int ext_start(PkChobi *c, const PkChobiCmd *k);
static int ext_tick(PkChobi *c, const PkChobiCmd *k, float dt, int next);

/* condicao (pelo nome da classe); desconhecida = falso. Avaliacoes (vtable +0x2a0):
 * CurrentPhase 0x144d90cd0 = MainGameSubsystem +0xc0 (saida CurrentPhase da ChooserTable da Fam);
 * GameLevel 0x144d91970 = PlayerProgress +0x19c (CurrentGameLevel); FamTableLevel 0x144d91720 = 0x144e0b900 (FamTableLevel
 * da rodada); ChallengeMode 0x144d90c50, FamInRoom 0x144d914e0, AfterRetry 0x144d90910 (+0x199), LevelAdvanced
 * 0x144d92410 (+0x45a); DemoBuild 0x144d90f80 = sempre falso (build completa). */
static int cond_eval(PkChobi *c, const PkChobiCmd *k)
{
    int r = 0;
    const char *n = k->cls;
    if (!strcmp(n, "CBS_Condition_ResultIndex")) {
        r = cond_cmp(k->col[0], c->result, (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_CurrentPhase")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, "CurrentPhase", 0), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_GameLevel")) {
        r = cond_cmp(k->col[0], ctx_int(c, 2, "CurrentGameLevel", 1), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_FamTableLevel")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, "FamTableLevel", 0), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_CurrentTurn")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, "CurrentTurn", 0), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_RemainLife")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, "RemainLife", 0), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_FamOverkill")) {
        r = ctx_int(c, 3, "FamOverkill", 0) != 0;
    } else if (!strcmp(n, "CBS_Condition_ArgInt")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, k->key, 0), (int)k->f[0]);
    } else if (!strcmp(n, "CBS_Condition_ArgBool")) {
        r = ctx_int(c, 3, k->key, 0) != 0;
    } else if (!strcmp(n, "BCS_ChobiCondition_FamTrickCutIn")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, "FamTrickCutIn", 0), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_TripDeath")) {
        /* 0x144d92b70: estourou com excesso (MainGameSubsystem +0x66b) e rand()/32767 < TripDeathChance 0,5 (+0x24c), ou
         * 0,05 (+0x250) se o final TripDeathEndingID 5 (+0x254) ja foi visto */
        float chance = ctx_int(c, 3, "EndingsMask", 0) & (1 << 5) ? 0.05f : 0.5f;
        r = ctx_int(c, 3, "TripDeathArmed", 0) && (float)(rnd(c) % 32768u) / 32767.0f < chance;
    } else if (!strcmp(n, "BCS_ChobiCondition_EndingAchieved")) {
        r = (ctx_int(c, 3, "EndingsMask", 0) >> (int)k->f[0]) & 1;
    } else if (!strcmp(n, "BCS_ChobiCondition_EndingReachedThisRun")) {   /* 0x144d910e0 -> 0x144e0c4e0 */
        r = (ctx_int(c, 3, "EndingsRunMask", 0) >> (int)k->f[0]) & 1;
    } else if (!strcmp(n, "BCS_ChobiCondition_SoulEnduresRecall")) {   /* 0x144d92950: nome em 0x147939960 */
        r = ctx_int(c, 3, "HasKey:KEY_GODDESS_FRAGMENT", 0) != 0;
    } else if (!strcmp(n, "BCS_ChobiCondition_ChallengeBGMLevel")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, "ChallengeBGMLevel", 0), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_FamAlcoholPercent")) {
        r = cond_cmp(k->col[0], ctx_int(c, 3, "FamAlcoholPercent", 0), (int)k->f[0]);
    } else if (!strcmp(n, "BCS_ChobiCondition_DemoBuild")) {
        r = 0;
    } else if (!strcmp(n, "BCS_ChobiCondition_ChallengeMode") || !strcmp(n, "BCS_ChobiCondition_FamInRoom") ||
               !strcmp(n, "BCS_ChobiCondition_AfterRetry") || !strcmp(n, "BCS_ChobiCondition_LevelAdvanced") ||
               !strcmp(n, "BCS_ChobiCondition_FamDefeatSealedOnCheer") || !strcmp(n, "BCS_ChobiCondition_LoseSearch") ||
               !strcmp(n, "BCS_ChobiCondition_KeyItemsReturnOnWin") || !strcmp(n, "BCS_ChobiCondition_KeyItemSpitOnWin") ||
               !strcmp(n, "BCS_ChobiCondition_AdvanceConditionMetOnWin") || !strcmp(n, "BCS_ChobiCondition_BarDrinkUsed") ||
               !strcmp(n, "BCS_ChobiCondition_FamRoomMorningTalk") || !strcmp(n, "BCS_ChobiCondition_OneNightEnding") ||
               !strcmp(n, "BCS_ChobiCondition_FamRetreatOnWin") || !strcmp(n, "BCS_ChobiCondition_HasEscapeSpecialSoul") ||
               !strcmp(n, "BCS_ChobiCondition_FamRoomDocumentsRead") || !strcmp(n, "BCS_ChobiCondition_CanResumeSearch") ||
               !strcmp(n, "BCS_ChobiCondition_SearchResumed") || !strcmp(n, "BCS_ChobiCondition_TrickOveruse") ||
               !strcmp(n, "BCS_ChobiCondition_RabbitHasMemo") || !strcmp(n, "BCS_ChobiCondition_RabbitMemoAcquired")) {
        r = ctx_int(c, 3, n + 19, 0) != 0;   /* "ChallengeMode", "FamInRoom", ... (sem save: tudo falso) */
    } else if (!strcmp(n, "BCS_ChobiCondition_HasKey") || !strcmp(n, "BCS_ChobiCondition_HasKeyItem") ||
               !strcmp(n, "BCS_ChobiCondition_EverAcquiredKey") || !strcmp(n, "BCS_ChobiCondition_EverAcquiredKeyItem")) {
        char p[64];
        snprintf(p, sizeof(p), "%s:%s", n[19] == 'H' ? "HasKey" : "EverKey", k->key);
        r = ctx_int(c, 3, p, 0) != 0;
    } else if (!strcmp(n, "BCS_ChobiCondition_TipAcquired")) {
        char p[64];
        snprintf(p, sizeof(p), "Tip:%s", k->key);
        r = ctx_int(c, 3, p, 0) != 0;
    } else {
        double d = 0.0;
        if (c->world.ctx_get && !strncmp(n, "BCS_ChobiCondition_", 19) && c->world.ctx_get(c->world.user, 3, n + 19, &d) == 0) r = d != 0.0;
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: condicao %s (falso)", n);
    }
    return k->b[0] ? !r : r;
}

/* Jump: procura o Label pelo nome no script e refaz a pilha ate ele */
typedef struct { int16_t list; uint8_t which; uint16_t pos; } JStep;

static int find_label(const PkChobiScript *sc, int list, int which, const char *name, JStep *path, int depth, int *n)
{
    if (depth >= PKC_STACK) return 0;
    const PkChobiCmd *l = &sc->cmd[list];
    const int16_t *k = sc->pool + (which ? l->kids2 : l->kids);
    int nk = which ? l->nkids2 : l->nkids;
    for (int i = 0; i < nk; i++) {
        const PkChobiCmd *x = &sc->cmd[k[i]];
        path[depth].list = (int16_t)list;
        path[depth].which = (uint8_t)which;
        if (x->kind == PKC_LABEL && !strcmp(x->key, name)) {
            path[depth].pos = (uint16_t)i;
            *n = depth + 1;
            return 1;
        }
        path[depth].pos = (uint16_t)(i + 1);
        if ((x->kind == PKC_WEIGHT || x->kind == PKC_IF || x->kind == PKC_CASE) &&
            find_label(sc, k[i], 0, name, path, depth + 1, n)) return 1;
        if (x->kind == PKC_IF && find_label(sc, k[i], 1, name, path, depth + 1, n)) return 1;
        if (x->kind == PKC_RANDOM || x->kind == PKC_SWITCH)
            for (int j = 0; j < x->nkids; j++)
                if (find_label(sc, sc->pool[x->kids + j], 0, name, path, depth + 1, n)) return 1;
    }
    return 0;
}

static void jump(PkChobi *c, int si, const char *name)
{
    const PkChobiScript *sc = SC(c, si);
    int base = -1;
    for (int i = c->r.sp - 1; i >= 0 && base < 0; i--)
        if (c->r.stack[i].sc == si && c->r.stack[i].list == sc->root) base = i;
    JStep path[PKC_STACK];
    int n = 0;
    if (base < 0 || !find_label(sc, sc->root, 0, name, path, 0, &n) || base + n > PKC_STACK) {
        CH_LOG("[CHOBI] Jump: label \"%s\" nao encontrado", name);
        return;
    }
    for (int j = 0; j < n; j++) {
        c->r.stack[base + j].sc = (int8_t)si;
        c->r.stack[base + j].which = path[j].which;
        c->r.stack[base + j].list = path[j].list;
        c->r.stack[base + j].pos = path[j].pos;
    }
    c->r.sp = base + n;
    CH_LOG("[CHOBI] Jump -> \"%s\" (profundidade %d)", name, n);
}

/* inicia o comando; 1 = terminou na hora */
static int start(PkChobi *c, int si, int i)
{
    PkChobiScript *sc = SC(c, si);
    if (i < 0 || i >= sc->ncmd) return 1;
    PkChobiCmd *k = &sc->cmd[i];
    c->r.t = 0.0f;
    switch (k->kind) {
    case PKC_COMMENT:
    case PKC_LABEL:
        return 1;
    case PKC_SCRIPT:
    case PKC_WEIGHT: push(c, si, i, 0); return 1;
    case PKC_WAIT: return k->f[0] <= 0.0f;
    case PKC_RANDOM: {
        float tot = 0.0f;
        const int16_t *kd = sc->pool + k->kids;
        for (int j = 0; j < k->nkids; j++) tot += sc->cmd[kd[j]].f[0];
        if (k->nkids == 0 || tot <= 0.0f) return 1;
        float r = (float)(rnd(c) % 1000000u) / 1000000.0f * tot;
        int pick = kd[k->nkids - 1];
        for (int j = 0; j < k->nkids; j++) {
            r -= sc->cmd[kd[j]].f[0];
            if (r < 0.0f) { pick = kd[j]; break; }
        }
        push(c, si, pick, 0);
        return 1;
    }
    case PKC_IF: {
        int ok = 1;
        for (int j = 0; j < k->nconds; j++) ok = ok && cond_eval(c, &sc->cmd[sc->pool[k->conds + j]]);
        CH_LOG("[CHOBI] If -> %s", ok ? "Then" : "Else");
        if (ok ? k->nkids : k->nkids2) push(c, si, i, ok ? 0 : 1);
        return 1;
    }
    case PKC_SWITCH:
        /* 1o Case com todas as condicoes verdadeiras (sem condicoes = padrao) */
        for (int j = 0; j < k->nkids; j++) {
            int ci = sc->pool[k->kids + j];
            const PkChobiCmd *cs = &sc->cmd[ci];
            int ok = 1;
            for (int q = 0; q < cs->nconds; q++) ok = ok && cond_eval(c, &sc->cmd[sc->pool[cs->conds + q]]);
            if (ok) {
                CH_LOG("[CHOBI] Switch -> Case %d", j);
                push(c, si, ci, 0);
                return 1;
            }
        }
        CH_LOG("[CHOBI] Switch: nenhum Case");
        return 1;
    case PKC_CASE: push(c, si, i, 0); return 1;
    case PKC_JUMP: jump(c, si, k->key); return 1;
    case PKC_RUN_SCRIPT:
        if (!k->path[0] || run_sub(c, k->path) != 0) CH_LOG("[CHOBI] RunScript falhou: %s", k->path);
        return 1;
    case PKC_WAIT_NEXT: return 0;
    case PKC_DIALOGUE: {
        if (c->said) { voice_stop(c, c->said_voice); c->said = 0; }   /* 0x144de3530: a fala nova toma o lugar */
        const char *key = k->col[0] ? soul_text(c, k->col[0]) : k->key;
        if (!key[0]) {   /* 0x144d7b470: Choice/AcceptDialogue sem texto termina sem mexer na fala */
            if (!k->col[0]) dialogue_set(c, "");
            return 1;
        }
        const char *s = c->text ? pk_text_get(c->text, key) : NULL;
        if (!s) CH_LOG("[CHOBI] texto %s nao encontrado", key);
        CH_LOG("[CHOBI] fala %s%s: \"%s\"", key, k->b[0] ? " (auto)" : "", s ? s : "");
        dialogue_set(c, s ? s : key);
        char gp[160], ip[256];
        snprintf(gp, sizeof(gp), VOICE_DIR "%s", key);
        if (k->path[0]) snprintf(ip, sizeof(ip), "%s", k->path);   /* Voice explicito */
        else pk_game_path_to_ios(gp, ip, sizeof(ip));
        c->voice = k->col[1] ? -1 : play(c, ip, 1.0f, 0, PK_AUDIO_BUS_VOICE);
        c->waiting_next = !k->b[0];
        c->after_t = 0.0f;
        /* TextSpeed nao muda nada: o WB_MainGame_DialogueText so usa GetTextRevealIntervalSeconds (opcao do jogador) */
        return 0;
    }
    case PKC_FADE_IN:
    case PKC_FADE_OUT:
        fade_to(c, k->kind == PKC_FADE_OUT ? 1.0f : 0.0f, k->f[0]);
        return !k->b[0] || k->f[0] <= 0.0f;
    case PKC_PLAY_SE:
        if (k->f[1] > 0.0f) CH_LOG("[UNIMPLEMENTED] ChobiScript: PlaySE FadeInTime %.2f", (double)k->f[1]);
        if (c->skipping && !k->b[0]) return 1;
        {
            int vc = play(c, k->path, k->f[0], k->b[0], PK_AUDIO_BUS_SE);
            for (int i = 0; vc >= 0 && k->key[0] && i < PKC_NAMED_SE; i++) {   /* StopSE procura pelo Name */
                PkChobiSe *s = &c->se[i];
                if (s->voice >= 0 && strcmp(s->name, k->key) && c->audio.is_playing && c->audio.is_playing(c->audio.user, s->voice)) continue;
                s->voice = vc;
                s->lvl = 1.0f;
                s->rate = 0.0f;
                s->vol = k->f[0];
                snprintf(s->name, sizeof(s->name), "%s", k->key);
                break;
            }
        }
        return 1;
    case PKC_SET_BGM_VOLUME:
        c->bgm_from = c->bgm;
        c->bgm_to = k->f[0];
        c->bgm_t = 0.0f;
        c->bgm_dur = k->f[1];
        if (k->f[1] <= 0.0f) c->bgm = k->f[0];
        return !k->b[0] || k->f[1] <= 0.0f;
    case PKC_PLAY_BGM:
        c->bgm_evt = k->b[0] ? 2 : 1;   /* 1 = termina com o script (sem bKeepAfterScriptEnd) */
        bgm_play(c, k->path, k->f[0], k->f[1], 0);
        return 1;
    case PKC_STOP_BGM:
        bgm_evt_end(c, k->f[0] > 0.0f ? k->f[0] : 0.0f);
        return 1;
    case PKC_START_COMIC: comic_start(c); return 1;
    case PKC_END_COMIC: comic_end(c); return 1;
    case PKC_CHANGE_COMIC_IMAGE:
        if (k->col[0]) CH_LOG("[UNIMPLEMENTED] ChobiScript: ChangeComicImage Transition %d", k->col[0]);
        comic_change_image(c, k->path, k->b[0]);
        return !k->b[1] || k->f[0] <= 0.0f;
    case PKC_COMIC_BLACKOUT:
        comic_black(c, k->col, 1.0f, k->f[0]);
        return !k->b[0] || k->f[0] <= 0.0f || !c->comic;
    case PKC_HIDE_COMIC_BLACKOUT:
        comic_black(c, NULL, 0.0f, k->f[0]);
        return !k->b[0] || k->f[0] <= 0.0f || !c->comic;
    case PKC_COND: return 1;
    case PKC_WARP_PLAYER:
        CH_LOG("[CHOBI] WarpPlayer %s", k->key);
        if (!c->world.warp) CH_LOG("[UNIMPLEMENTED] ChobiScript: WarpPlayer sem mundo");
        else if (c->world.warp(c->world.user, k->key) != 0) CH_LOG("[CHOBI] WarpPlayer: ponto %s nao existe", k->key);
        return 1;
    case PKC_PLAYER_CONTROL:
        CH_LOG("[CHOBI] %s", k->cls + 17);
        if (c->world.player_control) c->world.player_control(c->world.user, k->b[0]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    case PKC_SEARCH_FAM:
        CH_LOG("[CHOBI] %s", k->cls + 17);
        if (!c->world.search_fam) CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        else if (c->world.search_active && c->world.search_active(c->world.user)) c->world.search_fam(c->world.user, k->b[0]);
        else CH_LOG("[CHOBI] %s fora da fase de busca: sem efeito", k->cls + 17);
        return 1;
    case PKC_PLAYER_PLACE:
        CH_LOG("[CHOBI] %s (%.1f %.1f %.1f)", k->cls + 17, (double)k->v[0], (double)k->v[1], (double)k->v[2]);
        if (c->world.player_place) c->world.player_place(c->world.user, k->b[0] ? NULL : k->v, k->b[0] ? k->v : NULL);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    case PKC_START_SEARCH_MODE:
        CH_LOG("[CHOBI] StartSearchMode (Win %d, EventScene %d)", k->b[1], k->b[0]);
        if (c->world.search_mode) c->world.search_mode(c->world.user, k->b[1], k->b[0]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: StartSearchMode sem mundo");
        return 1;
    case PKC_SUB_LEVEL: {
        const char *nm = strrchr(k->path, '/') ? strrchr(k->path, '/') + 1 : k->path;
        CH_LOG("[CHOBI] %s %s", k->b[0] ? "ShowSubLevel" : "HideSubLevel", nm);
        if (c->world.sub_level) c->world.sub_level(c->world.user, nm, k->b[0]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    }
    case PKC_WAIT_EVENT:
        CH_LOG("[CHOBI] WaitEvent %s", k->key);
        c->event[0] = 0;
        return 0;
    case PKC_MAIN_GAME:
        CH_LOG("[CHOBI] %s%s", k->b[0] ? "StartMainGame" : "EndMainGame", k->b[1] ? " (EventScene)" : "");
        if (c->world.main_game) c->world.main_game(c->world.user, k->b[0], k->b[1]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    case PKC_CAMERA_FX:
        if (c->world.camera_fx) c->world.camera_fx(c->world.user, k->b[0], k->key, k->f[0], k->f[1], k->v);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return !k->b[1] || k->f[1] <= 0.0f;
    case PKC_CAMERA_OFFSET:
        if (c->world.camera_offset)
            c->world.camera_offset(c->world.user, k->b[0] ? k->v : NULL, k->b[1] ? k->v + 3 : NULL, k->f[0], k->col[0]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return !k->col[1] || k->f[0] <= 0.0f;
    case PKC_MOVIE:
        if (k->b[0] == 1) { CH_LOG("[CHOBI] PreloadMovie %s (sem efeito)", k->path); return 1; }
        CH_LOG("[CHOBI] %s %s%s", k->b[0] == 2 ? "StopMovie" : "PlayMovie", k->path, k->b[1] == 1 ? " (loop)" : "");
        if (k->b[0] != 2) c->movie_t = 0.0f;
        if (c->world.movie) c->world.movie(c->world.user, k->b[0] == 2 ? NULL : k->path, k->b[1] == 1);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        if (c->comic && c->movie_w > 0.0f) {   /* imagem ja trocada para MT_Comic_Movie: tamanho do video novo */
            PkWNode *im[2] = { c->comic->img, c->comic->full };
            for (int q = 0; q < 2; q++)
                if (im[q] && im[q]->brush.res && strstr(im[q]->brush.res, "MT_Comic_Movie")) {
                    im[q]->brush.size[0] = c->movie_w;
                    im[q]->brush.size[1] = c->movie_h;
                }
        }
        return 1;
    case PKC_PRELOAD_CLASS:
    case PKC_NOP: return 1;
    case PKC_CALL_FUNCTION: call_function(c, k->key); return 1;
    case PKC_ADD_COIN: ctx_set(c, "AddCoin", (double)k->f[0]); return 1;
    case PKC_COMIC_CHROMA: comic_chroma(c, k); return 1;
    case PKC_COMIC_FLIPBOOK:
        if (!c->comic) CH_LOG("[CHOBI] ShowComicFlipbook sem quadrinhos");
        else {
            pk_comickey_flipbook(&c->comic->key, &c->comic->ws, k->path, k->v[0], k->v[1], k->v[2], k->v[3], k->f[0]);
            pk_widget_layout(&c->comic->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
        }
        return 1;
    case PKC_FAM_NIGHT:
        CH_LOG("[CHOBI] %s", k->cls + 17);
        ctx_set(c, strstr(k->cls, "Documents") ? "FamRoomDocumentsRead" : k->cls + 17, k->b[0]);
        return 1;
    case PKC_MARK: {
        char p[64];
        CH_LOG("[CHOBI] %s %s", k->cls + 17, k->key);
        snprintf(p, sizeof(p), "%s:%s", k->b[0] ? "MarkPainting" : "MarkTip", k->key);
        ctx_set(c, p, 1.0);
        return 1;
    }
    case PKC_FAM_ROOM:
        CH_LOG("[CHOBI] %s %d", k->cls + 17, k->b[0]);
        ctx_set(c, k->b[1] ? "PlayerInFamRoom" : "FamInRoom", k->b[0]);
        return 1;
    case PKC_BAR_DRINK: {
        static const char *const op[5] = { "UseBarDrink", "BoardPreviewPrepare", "BoardPreviewShow", "BoardPreviewEnd", "BattleStartBonus" };
        CH_LOG("[CHOBI] %s", k->cls + 17);
        ctx_set(c, op[k->b[0]], 1.0);
        return 1;
    }
    case PKC_GLASS_GUIDE: ctx_set(c, "SelectGlassGuide", k->b[0]); return 1;
    case PKC_BOARD_FACE:
        CH_LOG("[CHOBI] %s", k->cls + 17);
        if (c->world.board_face) c->world.board_face(c->world.user, k->b[0]);
        return 1;
    case PKC_GLASS_LABEL:
        CH_LOG("[CHOBI] SetGlassLabel %d \"%s\"", (int)k->f[0], k->key);
        if (c->world.glass_label) c->world.glass_label(c->world.user, (int)k->f[0], k->key);
        return 1;
    case PKC_CAMERA_FOV:
        CH_LOG("[CHOBI] SetCameraFOV %.1f", (double)k->f[0]);
        if (c->world.camera_fov) c->world.camera_fov(c->world.user, k->f[0] > 0.0f ? k->f[0] : 0.0f);
        return 1;
    case PKC_COMIC_DLG_POS: comic_dialogue_pos(c, k->b[0] ? NULL : k->v); return 1;
    case PKC_TIPS_LIST: return tips_open(c) != 0;
    case PKC_TUTORIAL: {
        char ti[48], tx[48];
        snprintf(ti, sizeof(ti), "%s", k->key);
        snprintf(tx, sizeof(tx), "%s", k->list[0]);
        if (k->b[0]) {   /* 0x144d74860: a dica do coelho atual */
            char key[32];
            c->tip = ctx_int(c, 3, "RabbitMemo", -1);
            pk_tip_key(c->tip, key, sizeof(key));
            if (!key[0]) { CH_LOG("[CHOBI] ShowRabbitMemo: coelho sem recado"); return 1; }
            snprintf(ti, sizeof(ti), "%s_TITLE", key);
            snprintf(tx, sizeof(tx), "%s_TEXT", key);
        }
        return !sui(c) || pk_searchui_tutorial(c->sui, ti, tx) != 0;
    }
    case PKC_WHITE_OUT:
        if (sui(c)) pk_searchui_white(c->sui, k->b[1] ? k->col : NULL, k->b[1] ? 1.0f : 0.0f, k->f[0]);
        return !k->b[0] || k->f[0] <= 0.0f;
    case PKC_SCREEN_IMAGE:
        if (!sui(c)) return 1;
        if (k->b[0]) pk_searchui_image(c->sui, k->path, k->v[0], k->v[1], k->v[2], k->v[3], k->f[0]);
        else pk_searchui_image_hide(c->sui, k->f[0]);
        return 1;
    case PKC_WAIT_FULLSCREEN: return !c->world.fullscreen_done;
    case PKC_HIDE_FULLSCREEN:
        CH_LOG("[CHOBI] HideFullscreenMovie");
        if (c->world.fullscreen) c->world.fullscreen(c->world.user, NULL, 0, 0);
        return 1;
    case PKC_ITEM_GET:
        return !sui(c) || pk_searchui_item(c->sui, k->key, k->list[0], k->path) != 0;
    case PKC_SOUL_RESULT: {
        PkSoulResult r;
        memset(&r, 0, sizeof(r));
        CH_LOG("[CHOBI] ShowSoulResult");
        if (!c->world.soul_result || c->world.soul_result(c->world.user, &r) != 0) {
            CH_LOG("[UNIMPLEMENTED] ChobiScript: ShowSoulResult sem mundo");
            return 1;
        }
        return !sui(c) || pk_searchui_soul(c->sui, &r) != 0;
    }
    case PKC_KEY_DISPLAY:
        CH_LOG("[CHOBI] SetKeyItemDisplayHidden %d", k->b[0]);
        if (c->world.key_display) c->world.key_display(c->world.user, k->b[0]);
        return 1;
    case PKC_APPROVE_LEVEL:
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, "ApproveLevelAdvance", 1.0);
        return 1;
    case PKC_PICK_KEYS:
        CH_LOG("[UNIMPLEMENTED] WaitPickKeyItems: %d chave(s) sem objeto 3D; X pega todas", k->nlist);
        return 0;
    case PKC_BLACK_BELT: msg_open(c, k->key); return 1;
    case PKC_FULLSCREEN:
        CH_LOG("[CHOBI] %s %s%s%s", k->cls + 17, k->path, k->b[0] ? " (espera)" : "", k->b[1] ? " (segura o fim)" : "");
        if (!c->world.fullscreen) { CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls); return 1; }
        c->world.fullscreen(c->world.user, k->path, k->b[1], k->col[0]);
        return !k->b[0];
    case PKC_WAIT_CHOICE:
        c->result = 0;
        if (k->nlist) {
            if (list_open(c, k) != 0) return 1;
            return 0;
        }
        if (choice_open(c, k) != 0) { CH_LOG("[UNIMPLEMENTED] ChobiScript: WaitChoice sem widget (ResultIndex 0)"); return 1; }
        return 0;
    case PKC_BOARD:
        CH_LOG("[CHOBI] %sBoard velocidade %.2f", k->b[0] ? "Show" : "Hide", k->f[0]);
        if (c->world.board) c->world.board(c->world.user, k->b[0], k->f[0]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    case PKC_FAM_ANIM:
        /* Execute 0x144d6a3b0: com Wait espera HandleFinished (fim do video) ate HoldFirstFrame + MaxWaitSeconds */
        if (k->col[0] && !(c->world.search_active && c->world.search_active(c->world.user))) {
            CH_LOG("[CHOBI] PlaySearchFamAnim fora da fase de busca: sem efeito");
            return 1;
        }
        {
            int bad = fam_play(c, k) != 0;
            if (k->col[1] && c->world.camera_offset) c->world.camera_offset(c->world.user, k->v, NULL, 0.0f, 0);
            if (FAM_SCRIPT(k)[0]) run_parallel(c, FAM_SCRIPT(k));
            if (FAM_PANIM(k)[0]) panim_play_ex(c, FAM_PANIM(k), 0, (int)k->f[2], k->col[2], 0, 0.0f, 0.0f, 0.0f, 0.0f);
            return bad || !k->b[0];
        }
    case PKC_PLAYER_ANIM: {
        const char *sh = strrchr(k->path, '/');
        CH_LOG("[CHOBI] PlayPlayerAnim %s MaxFrame %d%s%s", sh ? sh + 1 : k->path, (int)k->f[0], k->b[0] ? " loop" : "",
               k->b[1] ? " autoremove" : "");
        panim_play(c, k);
        return 1;
    }
    case PKC_HIDE_PLAYER_ANIM:
        CH_LOG("[CHOBI] HidePlayerAnim");
        panim_destroy(c);
        return 1;
    case PKC_ADD_GLASS:
        if (c->world.glass_add) c->world.glass_add(c->world.user, (int)k->f[0], k->b[0]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    case PKC_WAIT_SELECT_GLASS:
        if (k->b[0]) CH_LOG("[UNIMPLEMENTED] WaitSelectGlass: Remove (TakeSelectedGlass)");
        if (!c->world.glass_select_begin || !c->world.glass_selected) {
            CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
            return 1;
        }
        c->world.glass_select_begin(c->world.user);
        return 0;
    case PKC_REMOVE_GLASSES:
        if (c->world.glass_remove_all) c->world.glass_remove_all(c->world.user);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    case PKC_HIDE_FRAME:
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, "HideFrame", 1.0);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: HideFrame sem mundo");
        return 1;
    case PKC_RESTART_MAIN_GAME:
        CH_LOG("[CHOBI] RestartMainGame");
        if (c->world.main_game) c->world.main_game(c->world.user, 1, 0);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: RestartMainGame sem mundo");
        return 1;
    case PKC_BATTLE_WIN_COIN:
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, "BattleWinCoin", 0.0);
        return 0;
    case PKC_HIDE_COIN_UI:
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, "HideCoinUI", 1.0);
        return 1;
    case PKC_ACHIEVE_ENDING:
        CH_LOG("[CHOBI] AchieveEnding %d", (int)k->f[0]);
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, "AchieveEnding", (double)(int)k->f[0]);
        return 1;
    case PKC_EXT: return ext_start(c, k);
    case PKC_INPUT_GUIDE:
        if (c->world.input_guide) c->world.input_guide(c->world.user, k->b[1] ? k->key : NULL, k->b[0]);
        else CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem mundo", k->cls);
        return 1;
    default:
        CH_LOG("[UNIMPLEMENTED] ChobiScript: comando %s (pulado)", k->cls);
        return 1;
    }
}

#include "pk_chobi_ext.inc"

void pk_chobi_set_world(PkChobi *c, const PkChobiWorld *w)
{
    if (w) c->world = *w;
    else memset(&c->world, 0, sizeof(c->world));
}

void pk_chobi_send_event(PkChobi *c, const char *tag)
{
    CH_LOG("[CHOBI] SendChobiEvent %s", tag);
    snprintf(c->event, sizeof(c->event), "%s", tag);
}

/* 1 = terminou */
static int tick_cmd(PkChobi *c, int si, int i, float dt, int next)
{
    PkChobiCmd *k = &SC(c, si)->cmd[i];
    c->r.t += dt;
    switch (k->kind) {
    case PKC_WAIT: return c->r.t >= k->f[0];
    case PKC_EXT: return ext_tick(c, k, dt, next);
    case PKC_BATTLE_WIN_COIN:
        if (c->r.t < 0.5f) return 0;
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, "BattleWinCoin", 1.0);
        return 1;
    case PKC_FADE_IN:
    case PKC_FADE_OUT: return c->r.t >= k->f[0];
    case PKC_SET_BGM_VOLUME: return c->r.t >= k->f[1];
    case PKC_COMIC_BLACKOUT:
    case PKC_HIDE_COMIC_BLACKOUT:
    case PKC_CHANGE_COMIC_IMAGE:
    case PKC_CAMERA_OFFSET: return c->r.t >= k->f[0];
    case PKC_CAMERA_FX: return c->r.t >= k->f[1];
    case PKC_WAIT_NEXT: return next;
    case PKC_FAM_ANIM:
        if (k->f[0] > 0.0f && c->r.t >= k->f[0] + (k->f[1] > 0.0f ? k->f[1] : 0.0f)) {
            CH_LOG("[CHOBI] PlayFamAnim: MaxWaitSeconds");
            return 1;
        }
        return c->world.fam_anim_done && c->world.fam_anim_done(c->world.user);
    case PKC_WAIT_SELECT_GLASS:
        /* HandleGlassSelected 0x144ce3cc0 -> 0x144d6ede0: termina o comando quando um copo e escolhido */
        if (c->world.glass_selected && !c->world.glass_selected(c->world.user)) return 0;
        c->result = ctx_int(c, 3, "SelectedDrinkID", c->result);
        return 1;
    case PKC_FULLSCREEN:
        return c->r.t >= k->f[0] || !c->world.fullscreen_done || c->world.fullscreen_done(c->world.user);
    case PKC_WAIT_FULLSCREEN: return c->r.t >= k->f[0] || c->world.fullscreen_done(c->world.user);
    case PKC_WHITE_OUT: return c->r.t >= k->f[0];
    case PKC_ITEM_GET:
    case PKC_SOUL_RESULT:
        if (c->sui && c->sui->modal && k->f[0] > 0.0f && c->r.t >= k->f[0]) pk_searchui_modal_close(c->sui);
        return !c->sui || !c->sui->modal;
    case PKC_TIPS_LIST: return c->tips == NULL;
    case PKC_TUTORIAL:
        if (c->sui && c->sui->modal) return 0;
        if (k->b[0]) ctx_set(c, "MarkTipIndex", c->tip);   /* 0x144d74a10: ao fechar */
        return 1;
    case PKC_PICK_KEYS:
        if (!next) return 0;
        for (int j = 0; j < k->nlist; j++) {
            char p[64];
            snprintf(p, sizeof(p), "GrantKey:%s", k->list[j]);
            if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, p, 1.0);
        }
        return 1;
    case PKC_WAIT_CHOICE:
        if (k->nlist) {
            if (!c->list) return 1;
            if (!c->list->result) return 0;
            c->result = c->list->result;
            CH_LOG("[CHOBI] WaitChoice -> ResultIndex %d", c->result);
            list_destroy(c);
            return 1;
        }
        if (!c->choice) return 1;
        if (!c->choice->result) return 0;
        /* HandleChoiceSelected: ResultIndex = indice; fim do comando -> ChobiPlayOut (FadeOut) e remove */
        c->result = c->choice->result;
        CH_LOG("[CHOBI] WaitChoice -> ResultIndex %d", c->result);
        c->choice->closing = 1;
        ch_play(c->choice, PKC_CH_FADE_OUT, 1);
        return 1;
    case PKC_WAIT_EVENT:
        if (c->event[0] && !strcmp(c->event, k->key)) {
            c->event[0] = 0;
            return 1;
        }
        return 0;
    case PKC_DIALOGUE: {
        if (c->r.t >= k->f[1]) { CH_LOG("[CHOBI] fala %s: MaxWaitSeconds", k->key); break; }
        if (!k->b[0]) {
            /* espera a entrada "proxima": antes de revelar tudo, completa o texto (OnRequestCompleteDialogueTextReveal) */
            if (!next) return 0;
            if (!c->revealed) {
                c->shown = c->goal_len;
                dialogue_refresh(c);
                return 0;
            }
            voice_stop(c, c->voice);   /* antes do SE: o slot da voz pode ser reusado por ele */
            c->voice = -1;
            char ip[256];
            pk_game_path_to_ios(NEXT_SOUND, ip, sizeof(ip));
            play(c, ip, 1.0f, 0, PK_AUDIO_BUS_SE);
            break;
        }
        /* Auto: fim da animacao do texto e da voz, depois WaitTimeAfterFinishTextAnimation */
        int voice = c->voice >= 0 && c->audio.is_playing && c->audio.is_playing(c->audio.user, c->voice);
        if (!c->anim_done || voice) return 0;
        c->after_t += dt;
        if (c->after_t < k->f[0]) return 0;
        break;
    }
    default: return 1;
    }
    if (k->kind == PKC_DIALOGUE) {
        c->waiting_next = 0;
        /* fim do comando (0x144d7c000): para o AudioComponent da voz (vtable +0x650) -> pular corta a voz */
        if (c->voice >= 0 && c->audio.is_playing && c->audio.is_playing(c->audio.user, c->voice)) voice_stop(c, c->voice);
        c->voice = -1;
        for (int v = 0; v < c->nviews; v++) view_wait_loop(&c->views[v], 0);
    }
    return 1;
}

/* avanca o contexto atual; 1 = a pilha acabou */
/* leitura adiantada (pk_prefetch.h): sons, imagens de quadrinho e scripts dos proximos comandos da lista atual. So le do cartao; quem
 * toca ou desenha continua sendo o comando, quando chegar a vez dele. */
static void look_ahead(PkChobi *c)
{
    int nd = 0, ni = 0, left = 40;
    for (int s = c->r.sp - 1; s >= 0 && left > 0; s--) {
        const PkChobiScript *sc = SC(c, c->r.stack[s].sc);
        const PkChobiCmd *l = &sc->cmd[c->r.stack[s].list];
        const int which = c->r.stack[s].which, nk = which ? l->nkids2 : l->nkids;
        for (int p = c->r.stack[s].pos; p < nk && left > 0; p++, left--) {
            const PkChobiCmd *k = &sc->cmd[sc->pool[(which ? l->kids2 : l->kids) + p]];
            char gp[160], ip[256];
            if (k->kind == PKC_DIALOGUE && k->key[0] && !k->col[0] && !k->col[1]) {
                snprintf(gp, sizeof(gp), VOICE_DIR "%s", k->key);
                if (k->path[0]) snprintf(ip, sizeof(ip), "%s", k->path);
                else pk_game_path_to_ios(gp, ip, sizeof(ip));
                pk_pf_sound(ip);
                if (++nd >= 3) return;
            } else if (k->kind == PKC_PLAY_SE) pk_pf_sound(k->path);
            else if (k->kind == PKC_RUN_SCRIPT && k->path[0]) {
                pk_game_path_to_ios(k->path, ip, sizeof(ip));
                pk_pf_chunk(ip, 1u << 20);
            } else if (k->kind == PKC_CHANGE_COMIC_IMAGE && k->path[0] && !strstr(k->path, "MT_Comic_Movie") && ni < 2) {
                pk_pf_texture(k->path);
                ni++;
            } else if (k->kind == PKC_LABEL || k->kind == PKC_JUMP) return;
        }
    }
}

static int run_step(PkChobi *c, float dt, int next)
{
    if (c->r.cur >= 0 && c->skipping && !skip_stops(&SC(c, c->r.cur_sc)->cmd[c->r.cur])) { pk_chobi_stop_voice(c); c->waiting_next = 0; c->r.cur = -1; }
    if (c->r.cur >= 0 && tick_cmd(c, c->r.cur_sc, c->r.cur, dt, next)) c->r.cur = -1;
    for (int guard = 0; c->running && c->r.cur < 0 && guard < 256; guard++) {
        if (c->r.sp == 0) return 1;
        int si = c->r.stack[c->r.sp - 1].sc;
        const PkChobiCmd *l = &SC(c, si)->cmd[c->r.stack[c->r.sp - 1].list];
        int which = c->r.stack[c->r.sp - 1].which;
        int nk = which ? l->nkids2 : l->nkids;
        if (c->r.stack[c->r.sp - 1].pos >= nk) { c->r.sp--; continue; }
        int i = SC(c, si)->pool[(which ? l->kids2 : l->kids) + c->r.stack[c->r.sp - 1].pos++];
        if (c->skipping && skip_stops(&SC(c, si)->cmd[i])) { c->skipping = 0; pk_chobi_stop_voice(c); dialogue_set(c, ""); }
        if (!start(c, si, i)) { c->r.cur = i; c->r.cur_sc = si; if (!c->skipping) look_ahead(c); }
    }
    return 0;
}

/* imagem parada: pergunta do WaitConfirm, quadrinho aberto numa fala ou a espera do jogador (hora de carregar coisas aos poucos) */
int pk_chobi_comic_idle(const PkChobi *c)
{
    if (c->cfm && !c->cfm_skip) return 1;   /* WaitConfirm: "quer pular?" do prologo */
    if (!c->comic || c->r.cur < 0 || c->skipping) return 0;
    int k = SC(c, c->r.cur_sc)->cmd[c->r.cur].kind;
    return k == PKC_DIALOGUE || k == PKC_WAIT_NEXT;
}

int pk_chobi_update(PkChobi *c, float dt, int next)
{
    if (skip_modal(c, dt, next)) return 1;
    if (c->lock_t > 0.0f) next = c->in_confirm = c->in_tap = 0;   /* LockInput */
    /* efeitos globais */
    if (c->fade_dur > 0.0f && c->fade_t < c->fade_dur) {
        c->fade_t += dt;
        float k = c->fade_t >= c->fade_dur ? 1.0f : c->fade_t / c->fade_dur;
        c->fade = c->fade_from + (c->fade_to - c->fade_from) * k;
    }
    if (c->bgm_dur > 0.0f && c->bgm_t < c->bgm_dur) {
        c->bgm_t += dt;
        float k = c->bgm_t >= c->bgm_dur ? 1.0f : c->bgm_t / c->bgm_dur;
        c->bgm = c->bgm_from + (c->bgm_to - c->bgm_from) * k;
    }
    bgm_tick(c, dt);
    dialogue_tick(c, dt);
    if (c->running) {
        if (c->par_on) {
            run_swap(c);
            if (run_step(c, dt, 0)) c->par_on = 0;
            run_swap(c);
        }
        if (run_step(c, dt, next)) {
            CH_LOG("[CHOBI] %s terminou", c->name);
            c->running = 0;
            if (c->bgm_evt == 1) bgm_evt_end(c, 1.0f);
        }
    }
    comic_tick(c, dt);
    ext_update(c, dt);
    choice_tick(c, dt);
    list_tick(c);
    tips_tick(c);
    msg_tick(c, dt);
    panim_tick(c, dt);
    if (c->sui) { c->sui->in_dir = c->in_dir; c->sui->in_cancel = c->in_cancel; }
    if (c->sui && pk_searchui_update(c->sui, dt, next || c->in_confirm, c->in_tap, c->in_tx, c->in_ty))
        ui_se(c, SE_DIR "ClickButton");
    c->in_dir = c->in_confirm = c->in_tap = c->in_cancel = 0;
    for (int i = 0; i < c->nviews; i++) {
        PkChobiView *v = &c->views[i];
        view_tick(v, dt);
        if (v->dirty) {
            pk_widget_layout(v->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
            v->dirty = 0;
            comic_dialogue_place(c, v);
        }
    }
    return c->running;
}

/* UseFadeInAnimation do WB_PlayerAnimation (914): PlayAnimation(FadeIn), no widget que acabou de abrir */
void pk_chobi_player_anim_fade_in(PkChobi *c)
{
    PkChobiPAnim *a = c->panim;
    if (!a || a->fade_on || pk_widget_anim_load(&a->ws, "FadeIn", &a->fade) != 0) return;
    a->fade_on = 1;
    a->fade_t = 0.0f;
    pk_widget_anim_apply(&a->fade, 0.0f);
    pk_widget_layout(&a->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
}

void pk_chobi_translate(PkChobi *c, const PkText *from, const PkText *to)
{
    char b[512];
    if (c->is_show && c->goal[0] && pk_text_translate(from, to, c->goal, b, sizeof(b))) dialogue_set(c, b);
}

void pk_chobi_ui_se(PkChobi *c, const char *game_path) { ui_se(c, game_path); }

void pk_chobi_choice_set_focus(PkChobi *c, int side)
{
    if (c->choice && c->choice->pressed < 0) choice_focus(c, c->choice, side);
}

int pk_chobi_choice_hand_button(PkChobi *c, int show)
{
    PkWNode *b = c->choice ? pk_widget_find(&c->choice->ws, "HandCheckButton") : NULL;
    if (!b) return 0;
    if (b->vis != (show ? 0 : 1)) {
        b->vis = show ? 0 : 1;
        pk_widget_layout(&c->choice->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    }
    return 1;
}
