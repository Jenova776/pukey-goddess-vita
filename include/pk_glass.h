#ifndef PK_GLASS_H
#define PK_GLASS_H

/* Copos do jogo principal (BCS_Glass / BP_Glass + BCS_GlassPlacementHandler / BP_GrassPlacementHandler), sem GL.
 * Formatos e enderecos no cabecalho de pk_glass.c. Desenho: lista de quads no mundo (pk_world_sprites). */

#include <stdint.h>

#include "pk_iostore.h"
#include "pk_uprops.h"

/* PaperSprite: textura + 6 vertices "baked" (x, y no espaco do sprite, u, v) */
typedef struct {
    char  tex[160];
    float v[6][4];
} PkSprite;

typedef struct {
    char      path[160];
    float     fps;
    int       nframes;    /* quadros (soma de FrameRun) */
    short    *frame;      /* quadro -> sprite */
    int       nspr;
    PkSprite *spr;
} PkFlipbook;
int  pk_flipbook_load(PkSchema *s, PkIoStore *ios, const char *path, PkFlipbook *fb);
void pk_flipbook_free(PkFlipbook *fb);

/* FRichCurve (so o que o jogo usa: interp 0 linear / 1 constante / 2 cubica; extrapolacao constante) */
#define PK_CURVE_MAX 16
typedef struct {
    int     n;
    uint8_t interp[PK_CURVE_MAX];
    float   t[PK_CURVE_MAX], v[PK_CURVE_MAX], at[PK_CURVE_MAX], lt[PK_CURVE_MAX];
} PkCurve;
float pk_curve_eval(const PkCurve *c, float t);
/* camera de um LevelSequence: 1o MovieScene3DTransformSection (Translation; Rotation = roll, pitch, yaw) e MovieSceneFadeSection */
int   pk_ls_camera_load(PkSchema *s, PkIoStore *ios, const char *path, PkCurve loc[3], PkCurve rot[3], PkCurve *fade);

enum { PKG_FB_START = 0, PKG_FB_LOOP, PKG_FB_SELECTED, PKG_FB_PICK, PKG_FB_COUNT };

typedef struct {
    int   alive;
    int   drink_id, alcohol;
    int   placed_by;            /* 0 ninguem, 1 jogador, 2 Fam (bartender) */
    float pos[3];               /* ator no mundo */
    int   fb, fb_loop, fb_done;
    float fb_t;
    float slide_t;              /* Timeline_0 (Play Put Glass From Fam); < 0 parado */
    float wob_t, wob_rate;      /* Timeline (balanco dos numeros, loop) */
    int   focused, selected, opened;
    int   known_p, known_b;     /* bIsKnownToPlayer / bIsKnownToBartender (seguem a bebida no Shuffle) */
    int   selected_by;          /* SelectedBy: 0 ninguem, 1 jogador, 2 Fam */
    int   hide_pick;            /* bHideWhenPickFinished (HideAfterPick) */
    int   hidden;               /* SetActorHiddenInGame (HideNow) */
    float hide_off[3];          /* Pending Hide Offset (local; copo sem rotacao = mundo) */
    float color[4];             /* Default Color (linear) */
    int   locked;               /* carta de truque: copo que nao pode ser escolhido */
    float mult;                 /* EffectToDrink.Multiplier (carta 4) */
    float ring;                 /* NS_Glass: posicao no Timeline_1 (0 = apagado) */
    int   ring_dir;             /* 1 Active Effect, -1 Deactive Effect (Timeline_2 ao contrario) */
    int   label;                /* SetGlassLabel: digito + 1 (0 = sem etiqueta; com ela os numeros somem) */
} PkGlass;

#define PKG_MAX 8

/* BCS_DrinkDataAsset (Gameplay/MainGame/Drink/DA_Drink_*) */
#define PKG_MAX_ADD_SKILLS 8
typedef struct {
    int  id, alcohol, special, tp;
    int  follows_fam;                           /* bAlcoholFollowsBartender (DA_Drink_0120) */
    char path[96];                              /* '/Game/.../DA_Drink_0010' */
    char icon[160];                             /* Icon (textura da garrafa) */
    char name_key[48];                          /* DrinkName (DA_LocalizeTextData_Drink) */
    char add_skill[PKG_MAX_ADD_SKILLS][128];    /* AdditionalSkills[].Skill ('/Game/.../DA_SkillItemV2_*') */
    int  add_weight[PKG_MAX_ADD_SKILLS];        /* AdditionalSkills[].Weight */
    int  n_add_skill;
    char add_special[128];                      /* AdditionalSpecialSkill ('/Game/...' ou "") */
} PkDrinkInfo;
#define PKG_MAX_DRINKS 24

/* garrafa do BP_DrinkBoard (BP_Drink nos Point00..02) */
typedef struct {
    int   alive;
    int   drink;                /* indice no catalogo */
    float rel[3];               /* Point relativo ao Board */
    float wob_t, wob_rate;
    int   focus, pop_on;        /* IsFocused; Timeline_Popup tocando */
    float pop_t;
} PkBottle;

/* eventos para o host (sons) */
enum { PKG_EV_PUT = 1, PKG_EV_FOCUS = 2, PKG_EV_SELECT = 4, PKG_EV_RACK_DOWN = 8 };

enum { PKG_FX_FIRE = 0, PKG_FX_THUNDER, PKG_FX_HAMMER, PKG_FX_SMOKE };

typedef struct {
    PkIoStore  *ios;
    PkSchema   *s;
    int         ok;
    PkFlipbook  fb[PKG_FB_COUNT];
    PkCurve     pitch, loc, slide;      /* Timeline (Pitch, Location) e Timeline_0 */
    float       wob_len, slide_len;
    PkCurve     ring_c[2];              /* Timeline_1 (acende) e Timeline_2 (apaga) do NS_Glass */
    float       ring_len[2], ring_rot;
    float       handler[3], offset[3];  /* BP_GrassPlacementHandler: posicao, SpawnLocationOffset */
    float       col_default[4], col_minus[4], col_minus_focus[4];
    PkGlass     g[PKG_MAX];
    int         n;
    int         waiting;                /* WaitSelectGlass ativo */
    int         picked;                 /* indice do copo escolhido ou -1 */
    int         skill_sel;              /* escolha para uma carta: sem Pick e sem SelectedBy no fim */
    struct { int id; float t, pos[3]; } fx[4];   /* PF_TRICKEFFECT_* tocando (id = PKG_FX_* + 1) */
    PkFlipbook  fx_fb[4];
    int         events;                 /* PKG_EV_* desde o ultimo pk_glass_update */
    PkDrinkInfo drinks[PKG_MAX_DRINKS];
    int         ndrinks;
    uint32_t ld_file;   /* carga em partes (pk_glass_init_step) */
    /* BP_DrinkBoard: prateleira (Board) desce de +150 cm em 0,25 s (Timeline, VEase linear); garrafas presas aos Points */
    int         board_ok;
    float       board_root[3];
    float       board_a, board_len;     /* 0 = em cima (escondida), 1 = na mesa */
    int         board_dir;              /* 1 Show (PlayFromStart), -1 Hide (Reverse), 0 parada */
    int         board_hidden;           /* SetActorHiddenInGame */
    int         board_rays;             /* SM_GodRays visiveis */
    PkBottle    b[3];
    PkCurve     b_pitch, b_loc;         /* Timeline do BP_Drink (balanco dos numeros) */
    float       b_wob_len;
    PkCurve     b_pop;                  /* Timeline_Popup (z do Plane) */
    float       b_pop_len;
    int         b_last;                 /* ultima garrafa vista (BCS_HandChoiceWidget +0x638) ou -1 */
    /* LS_GlassShuffle (Art/LevelSequence): papeis 0 Left, 1 Center, 2 Right presos ao Root (handler) */
    int         sh_ok, sh_active, sh_done, sh_ev;
    float       sh_t, sh_len, sh_bright;
    PkCurve     sh_tr[3][3];            /* papel x eixo (relativo ao Root) */
    PkCurve     sh_curve_b;             /* ShuffleBrightness */
    float       sh_root[3];
    int         sh_glass[3];            /* copo de cada papel ou -1 */
    float       sh_home[3][3];
    /* CurveFloat_GlassMoveToCenter (GA_MainGameState_SelectedGlassBoth): retorno do copo restante ao centro (0,3 s) */
    PkCurve     center_curve;
    float       center_len;
} PkGlassSys;

/* handler/offset vem da cena (PkSceneActor do BP_GrassPlacementHandler) */
int  pk_glass_init_begin(PkGlassSys *gs, PkIoStore *ios, PkSchema *s, const float handler[3], const float offset[3]);
int  pk_glass_init_step(PkGlassSys *gs);   /* 1 = falta, 0 = pronto, < 0 = erro */
int  pk_glass_init(PkGlassSys *gs, PkIoStore *ios, PkSchema *s, const float handler[3], const float offset[3]);
void pk_glass_free(PkGlassSys *gs);
/* AddGlass (0x144d6cc20 -> AddGlassToBoard 0x144dc54a0): retorna o indice ou <0 */
int  pk_glass_add(PkGlassSys *gs, int drink_id, int placed_by);
/* BCS_ChobiCommand_SetGlassLabel 0x144d6d800: etiqueta de 1 digito nos copos com esse DrinkID */
void pk_glass_label(PkGlassSys *gs, int drink_id, const char *text);
void pk_glass_remove_all(PkGlassSys *gs);
/* BCS_GlassPlacementHandler::Reset (0x144dc6b10): destroi todos os copos restantes em GlassesOnBoard */
void pk_glass_reset(PkGlassSys *gs);
/* BCS_GlassPlacementHandler::TakeSelectedGlass (0x144dc7250): pega o 1o copo escolhido por 'by' (1 jogador, 2 Fam),
 * remove da mesa e devolve drink_id/alcohol. Retorna 1 se pegou, 0 se nao ha mais. */
int  pk_glass_take_selected(PkGlassSys *gs, int by, int *drink_id, int *alcohol);
/* BCS_GlassPlacementHandler::GetGlassLocationOffset (0x144dc62a0): pos[idx] - handler */
int  pk_glass_location_offset(const PkGlassSys *gs, int idx, float out[3]);
void pk_glass_set_pos(PkGlassSys *gs, int idx, const float pos[3]);
float pk_glass_eval_center_curve(const PkGlassSys *gs, float t);
/* BCS_Glass.OpenToPlayer: o numero do copo aparece */
void pk_glass_open(PkGlassSys *gs, int idx);
/* WaitSelectGlass: comeca a espera (foca o 1o copo); pk_glass_input: dir -1/+1 troca o foco, confirm escolhe */
void pk_glass_wait_select(PkGlassSys *gs);
/* WaitSelectGlass de script: so espera o HandleGlassSelected. in_battle = estado SelectGlassPlayer/Bartender, que ja abriu a escolha; reabrir
 * aqui perdia a escolha feita antes de o script chegar ao comando (o jogo ficava preso esperando outro copo) */
void pk_glass_wait_script(PkGlassSys *gs, int in_battle);
void pk_glass_input(PkGlassSys *gs, int dir, int confirm);
void pk_glass_tap(PkGlassSys *gs, int i);
/* cartas de truque (GA_SkillEffect_SelectGlass_*): escolha sem Pick entre os copos sem 'locked'; efeito visual;
 * RemoveGlassFromBoard; numero mostrado = clamp(trunc(alcool x mult), +-99) */
void pk_glass_wait_skill(PkGlassSys *gs);
void pk_glass_fx(PkGlassSys *gs, int idx, int fx);
void pk_glass_remove(PkGlassSys *gs, int idx);
int  pk_glass_value(const PkGlass *g);
/* BP_Glass.HideAfterPick: no fim do Pick soma Pending Hide Offset e esconde; GetPickDuration = duracao do Flipbook Pick
 * (0 com WaitSelectForSkill) */
/* BP_Glass.Select(Selector) 1561: BCS_Glass.Select, SE SelectGlass, Flipbook Pick, IsSelected/IsFocused. by 1/2 */
void  pk_glass_select(PkGlassSys *gs, int idx, int by);
void  pk_glass_hide_after_pick(PkGlassSys *gs, int idx, const float off[3]);
float pk_glass_pick_duration(const PkGlassSys *gs);
void pk_glass_update(PkGlassSys *gs, float dt);

/* catalogo de bebidas (carregado no pk_glass_init) */
const PkDrinkInfo *pk_glass_drink(const PkGlassSys *gs, int drink_id);
int  pk_glass_drink_index(const PkGlassSys *gs, const char *da_path);   /* '/Game/.../DA_Drink_X' -> indice ou -1 */
/* BP_DrinkBoard: root = ator na cena. Show(DrinkOptions) / Hide. Offset da prateleira = pk_glass_board_offset (z, cm). */
int   pk_glass_board_init(PkGlassSys *gs, const float root[3]);
void  pk_glass_board_show(PkGlassSys *gs, const int *drink_ids, int n);
void  pk_glass_board_hide(PkGlassSys *gs);
float pk_glass_board_offset(const PkGlassSys *gs);
/* garrafas na mesa prontas para o foco (0 = nenhuma); garrafa com foco ou -1; muda o foco (-1 = nenhuma) */
int   pk_glass_board_count(const PkGlassSys *gs);
int   pk_glass_board_focused(const PkGlassSys *gs);
void  pk_glass_board_focus(PkGlassSys *gs, int i);

/* GA_MainGameState_ShuffleDrinksOnBoard: toca o LS_GlassShuffle (0 = tocando; <0 = sem LS, segue na hora);
 * sh_done = fim (OnFinished). pk_glass_permute = BCS_GlassPlacementHandler::Shuffle (0x144dc6c00): copo i recebe
 * DrinkData/PlacedBy/bIsKnownTo* do copo perm[i]; bIsOpenedToPlayer fica no lugar. */
int  pk_glass_shuffle_play(PkGlassSys *gs);
void pk_glass_permute(PkGlassSys *gs, const int *perm);
void pk_glass_close_all(PkGlassSys *gs);

/* lista de desenho: quads (2 triangulos) no mundo da UE */
typedef struct {
    const char *tex;        /* textura '/Game/...' (sprite) ou NULL */
    int         slice;      /* >= 0: fatia do T2DA_Number (tex NULL) */
    float       xyz[6][3];
    float       uv[6][2];
    float       color[4];   /* sRGB */
    int         translucent;
} PkGlassQuad;
int  pk_glass_draw_list(const PkGlassSys *gs, PkGlassQuad *out, int max);

#define PK_GLASS_RING_TEX "/Game/Bacchus/Art/Effect/Glass/T_MAT_CIRCLE"
#define PK_GLASS_RING_SLICE 24   /* o host a guarda depois das 24 fatias de T2DA_Number */
#define PK_BOTTLE_AURA_TEX "/Game/Bacchus/Art/Prop/Drink/Texture/T_BOTTLE_Aura"
#define PK_GLASS_NUMBER_ARRAY "/Game/Bacchus/Art/UI/Common/Number/T2DA_Number"

#endif /* PK_GLASS_H */
