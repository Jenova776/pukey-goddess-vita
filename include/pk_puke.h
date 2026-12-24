#ifndef PK_PUKE_H
#define PK_PUKE_H
/* Entrada na busca depois da derrota (sem GL):
 *  - LevelSequence LS_PukePlayer (PlaySequence do CS_Search_StartFromLose; ctor 0x144d66ba0, Execute 0x144d673b0: espera o fim).
 *    10 s, TickResolution 24000. Camera propria no mundo (canais Double do MovieScene3DTransformSection: Translation, Rotation =
 *    roll, pitch, yaw), fade de camera (MovieSceneFadeSection.FloatCurve), lidos do asset. Do dump, fixos aqui: lente 8 mm em
 *    sensor de 23,76 mm (FOV 112,1), som PlayerVomit_Toilet de 49600 a 147596 ticks, evento em 152400 (diretor: BP_LPCandle com
 *    LPLine > LP -> Disable; SE ExtinguishLife), tremor BP_CameraShake_CameraHand em 0..2 s e 5,5667..10 s.
 *    APROXIMACAO: o tremor (senoides de 0,5 Hz, 1 cm x 0,2) comeca sempre na fase 0 (no original e sorteada).
 *  - BP_LPCandle: 3 velas do banheiro, uma por vida (LPLine 1..3); chama = PaperFlipbook em (0,0093, 0, 6,1245), escala 0,02, virada
 *    para a camera; aparece se LPLine <= LP; Disable = PF_FIRE_A_TYPEB_OUT uma vez. A luz de cada vela esta no light.bin (fixa). */
#include "pk_glass.h"

#define PK_PUKE_LS "/Game/Bacchus/Art/LevelSequence/LS_PukePlayer"
#define PK_CANDLES 3
enum { PK_PUKE_SE = 1, PK_PUKE_SE_OUT = 2, PK_PUKE_END = 4 };

typedef struct {
    int     on;
    float   t, len, fov;
    PkCurve loc[3], rot[3], fade;       /* rot: roll, pitch, yaw */
    struct { float pos[3]; int line, st; float t; } c[PK_CANDLES];   /* st: 0 apagada, 1 acesa, 2 apagando */
    int     nc;
    PkFlipbook fb[2];                   /* LOOP1, OUT */
    int     fb_ok;
} PkPuke;

int   pk_puke_start(PkPuke *p, PkSchema *s, PkIoStore *ios, const char *path);  /* 0 ok; so conhece LS_PukePlayer */
int   pk_puke_tick(PkPuke *p, float t);                 /* t desde o inicio; bits PK_PUKE_* que aconteceram neste passo */
void  pk_puke_camera(const PkPuke *p, float pos[3], float rot[3]);   /* rot = pitch, yaw, roll */
void  pk_candles_add(PkPuke *p, const float pos[3], int line);
void  pk_candles_set(PkPuke *p, int lp);                /* lp < 0 = todas apagadas */
void  pk_candles_out(PkPuke *p, int lp);                /* Disable das que passam de lp */
void  pk_candles_tick(PkPuke *p, float dt);
int   pk_candles_quads(PkPuke *p, PkSchema *s, PkIoStore *ios, const float cam[16], PkGlassQuad *out, int max);
void  pk_puke_free(PkPuke *p);
#endif /* PK_PUKE_H */
