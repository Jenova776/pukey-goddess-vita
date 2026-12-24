#ifndef PK_SCENEFX_H
#define PK_SCENEFX_H

/* Efeitos de cena dos scripts (sem GL):
 *  - Set/ResetScreenDark 0x144d68940 / 0x144d67d50: soma ao ScreenDarkAdd do M_PostProcess_Drunk, linear em Duration;
 *  - CameraShake 0x144d65b00: CR_CameraShake_OnlyAxisY = Perlin no eixo Y da camera, amplitude 10 cm, frequencia 10
 *    (CameraShake_Common); _Slow = 1 e 1 (CameraShake_CommonSlow). APROXIMACAO: ruido de Perlin 1D proprio;
 *  - SpawnActor/DestroyActor/SetActorTexture/VanishActor: chaves do CS_EVENT_110 e do fragmento (BP_EVE110_Key_*,
 *    BP_EVE_GoddessFragment): plano 30,4 x 54 cm inclinado 18 graus. APROXIMACAO: plano virado para a camera; VanishActor sobe
 *    30 cm e some em 9 quadros a 24/s (LiftUnit, FrameRate). 
 *    BP_Event000_FamWave (CS_EVENT_000_00) = Plane 70 x 70 cm de frente para +X, dois lados, Unlit masked (corte 1/3), folha
 *    T_EVENT_000_060_Wave de 7 x 4 quadros: quadro = floor(frac(t x 0,857143) x 28) (shader do material, 24/s). Nenhum script o
 *    destroi; aqui sai quando o jogador ganha o controle (pedido do usuario) ou com o nivel do Event000 (pk_scenefx_wave_off);
 *  - ArrangeGlassesSymmetric / BreakAllGlasses 0x144d6ce20: copos a SpacingScale x o espaco; Flipbook sobre cada copo. */

#include "pk_chobi.h"
#include "pk_glass.h"

#define PK_SFX_ACTORS 4
#define PK_SFX_BREAK  6

#define PK_SFX_WAVE_TEX "/Game/Bacchus/EventScript/Event/EVENT_000/T_EVENT_000_060_Wave"

typedef struct {
    float dark, dark_from, dark_to, dark_t, dark_dur;
    float sh_t, sh_dur, sh_amp, sh_freq;
    struct { char name[48], tex[160]; float pos[3], van; uint8_t on; } a[PK_SFX_ACTORS];
    float      wave_t, wave_pos[3];
    int        wave_on;
    PkFlipbook brk;
    float      brk_t, brk_scale, brk_pos[PK_SFX_BREAK][3];
    int        brk_n;
} PkSceneFx;

/* phase 0 comeca, 1 a cada quadro: 1 terminou, 0 espera, -1 nao e daqui */
int  pk_scenefx_cmd(PkSceneFx *f, const PkChobiCmd *k, int phase, PkGlassSys *gs, PkSchema *s, PkIoStore *ios);
void pk_scenefx_tick(PkSceneFx *f, float dt);
/* deslocamento da camera (eixo Y dela, cm) */
float pk_scenefx_shake(const PkSceneFx *f);
int  pk_scenefx_quads(const PkSceneFx *f, const float cam[16], PkGlassQuad *out, int max);
void pk_scenefx_wave_off(PkSceneFx *f);
void pk_scenefx_reset(PkSceneFx *f);

#endif /* PK_SCENEFX_H */
