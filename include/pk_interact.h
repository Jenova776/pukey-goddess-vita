#ifndef PK_INTERACT_H
#define PK_INTERACT_H

/* Pontos de interacao da exploracao (BP_InteractObjectReward + DA_InteractPoint_*), sem GL.
 *
 * Origem (executavel / assets):
 *  - GA_SearchMode_Player_SearchInteractObject (assets_test/ga/GA_SearchInteract.txt): a cada resultado do targeting,
 *    alvo novo -> EndFocus/End do antigo, StartFocus + WB_InteractInputButton.Start(GetInteractActionText 0x144dc91d0);
 *    IA_Interact (Gamepad_FaceButton_Bottom = X) -> Interacted() + End.
 *  - DT_TargetPreset_Interact: varredura de esfera raio 5, comprimento 100, origem = centro da capsula + (0,0,80),
 *    direcao = ControlRotation (0x144c7b7b0); filtros InteractSide 0x144dcd460/0x144dc94a0 e Occluded 0x144dcd600;
 *    ordem por distancia.
 *  - ActivateInteractPoints 0x144e16720 (ByWin 0x144d1af90, ByLose 0x144d1af70): desliga todos e liga os DAs com
 *    bIsEnabled (0x144e17e00), AppearOn 0 so vitoria / 1 so derrota / 2 ambos (padrao, ctor 0x144d0ec6f) e, na derrota,
 *    so atores com bCanInteractWhenLose.
 *  - CanInteract = IsCanSearch (0x144d23670: buscas +0x78 > 0) && !bIsEventScene. Buscas iniciais 0x144e20da0; so a alma
 *    aceita gasta 1 (ReduceSearchCount 0x144d264f0).
 *  - Almas: atores sem DA (IDs 3 a 12), ativos quando o sorteio (pk_soul) poe uma alma no ponto; rodam
 *    CS_Search_InteractSoul. Chaves expostas (16 prata, 17 ouro, 18 fragmento): RefreshKeyItemDisplays 0x144d26570 =
 *    visiveis so com a chave correspondente (DisplaySpotID do DA_KeyItem_*).
 *  - StartFocus toca SearchFocus; Interacted toca CheckButton e roda o Script do DA (RewardEffect 0x144e13940).
 *  - Quadros especiais (19 banheiro, 31 bar, 32 quarto): so os liberados (pk_painting_open, 0x144e1c1b0).
 *  - Coelhos (BP_InteractObject_Rabbit): sorteados por pk_rabbit; rodam CS_Search_Rabbit e nao gastam buscas.
 *  - bInsideFamRoom (+0x2e8) tem de ser igual ao "jogador no quarto" (modo de busca +0x210, SetPlayerInFamRoom
 *    0x144e200d0); o texto alternativo do ponto usa "Fam no quarto" (progresso +0x25c, SetFamInRoom).
 * Contorno do objeto em foco: pk_glow.h. UNIMPL: FocusingText. */

#include "pk_collide.h"
#include "pk_iostore.h"
#include "pk_rabbit.h"
#include "pk_scene.h"
#include "pk_text.h"
#include "pk_uprops.h"
#include "pk_widget.h"

#define PK_INTERACT_MAX    40
#define PK_INTERACT_REACH  100.0f
#define PK_INTERACT_RADIUS 5.0f
#define PK_INTERACT_UP     80.0f

typedef struct {
    int  spot;            /* SpotID = InteractPointID do ator */
    int  enabled;         /* bIsEnabled (padrao 1) */
    int  appear;          /* AppearOn */
    char script[160];     /* '/Game/...' */
    int  actor;           /* indice em PkScene.actors ou -1 */
    int  active;          /* SetCanInteract */
    int  soul_pt;         /* ponto sem DA (alma) */
    int  rabbit;          /* ponto de coelho */
    int  soul;            /* alma sorteada + 1 (indice no PkSoulSys) ou 0 */
} PkInteractPoint;

typedef struct {
    void *user;
    void (*se)(void *user, const char *name);
} PkInteractHost;

typedef struct {
    const PkScene  *scene;
    const PkText   *text;
    PkInteractHost  host;
    PkInteractPoint pt[PK_INTERACT_MAX];
    int             npt;
    int             focus;       /* ponto em foco ou -1 */
    int             used;        /* ultimo ponto acionado (pk_interact_use) ou -1 */
    int             searches;    /* AvailableSearchCount */
    /* WB_InteractInputButton */
    PkWidgetSys     ws;
    int             ui_ok, guide, visible, anim;   /* anim: 0 nada, 1 FadeIn, 2 FadeOut */
    PkWNode        *box, *label, *glyph;
    PkWAnim         in, out;
    float           anim_t;
} PkInteract;

/* le os DA_InteractPoint_* e liga aos atores da cena; widget opcional (host NULL = sem botao). 0 ou <0 */
int  pk_interact_init(PkInteract *it, PkSchema *s, PkIoStore *ios, const PkText *text, const PkScene *sc,
                      const PkWHost *whost, const PkInteractHost *host);
void pk_interact_free(PkInteract *it);
/* assign: alma + 1 por ponto (PK_SOUL_SPOTS) ou NULL; key_spots: bit = SpotID com a chave obtida; searches: buscas;
 * paintings: quadros liberados (pk_painting_open) */
void pk_interact_activate(PkInteract *it, int win, const int *assign, uint32_t key_spots, int searches,
                          uint32_t paintings);
/* depois do activate: liga os coelhos sorteados (o 28 exige a chave do ponto 18) */
void pk_interact_set_rabbits(PkInteract *it, int win, const PkRabbitDraw *r, int n, uint32_t key_spots);
void pk_interact_deactivate(PkInteract *it);
/* ponto sob a mira ou -1 (pos = centro da capsula; graus) */
int  pk_interact_target(const PkInteract *it, const PkCollide *col, const float pos[3], float yaw, float pitch,
                        int player_in_room);
/* troca o foco (SE, botao) */
void pk_interact_set_focus(PkInteract *it, int point, int fam_in_room);
/* Interacted(): devolve o script do ponto em foco (ou NULL) e fecha o botao */
const char *pk_interact_use(PkInteract *it);
/* ShowInputGuide/HideInputGuide (InputGuideWidgetClass = o mesmo WB_InteractInputButton): key NULL = esconde */
void pk_interact_guide(PkInteract *it, const char *key);
void pk_interact_update(PkInteract *it, float dt);
int  pk_interact_find(const PkInteract *it, int spot);

#endif /* PK_INTERACT_H */
