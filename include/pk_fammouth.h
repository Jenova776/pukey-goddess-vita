#ifndef PK_FAMMOUTH_H
#define PK_FAMMOUTH_H

/* Boca da Fam acompanhando a voz (sem GL). BCS_FamLipSyncComponent do BP_BT0000: ctor 0x144da5910, tick 0x144da6e40.
 *  - Tabela Art/Character/Fam/Mouth/DA_FamMouthTable: por clipe (caminho do MediaSource, 0x144d4af90), duas bocas (SmallOpen e
 *    LargeOpen) com textura, retangulo na imagem de 3840x2160 e deslocamento vertical por quadro.
 *  - Volume (0x144da5cf0): envelope gravado no SoundWave da fala (CookedEnvelopeTimeData, interpolado) / maior valor dele.
 *  - Estado: 0 fechada -> 1 com volume >= SmallOpen, -> 2 com >= LargeOpen; 1 -> 0 abaixo de SmallClose; 2 -> 1 abaixo de
 *    LargeClose, -> 0 abaixo de SmallClose; cada estado dura no minimo MinHold. Valores do ctor do BCS_FamMouthDataAsset 0x144cf0390
 *    (o asset nao os muda): 0,15 / 0,10 / 0,50 / 0,40, 0,0833 s, AudioTimeOffset 0.
 *  - Retangulo no quadro f (0x144d4aff0): x = TexturePosition.x, y = FrameOffsetY[f] - ImagePosition.y + TexturePosition.y, tamanho =
 *    TextureSize; textura = Texture ou ExtraTextures[FrameVariants[f] - 1] (0x144d4afa0). */

#include "pk_iostore.h"
#include "pk_uprops.h"

#define PK_MOUTH_CLIPS  16
#define PK_MOUTH_FRAMES 64
#define PK_MOUTH_TEX    4

typedef struct {
    char    tex[PK_MOUTH_TEX][128];
    int     ntex;
    int     img_y, x, y, w, h;
    int     n;
    short   off[PK_MOUTH_FRAMES];
    uint8_t var[PK_MOUTH_FRAMES];
} PkMouthShape;

typedef struct {
    char         movie[128];       /* nome do MediaSource (ultima parte do caminho) */
    int          w, h, frames;
    PkMouthShape s[2];
} PkMouthClip;

typedef struct {
    PkMouthClip *clip;
    int          nclip;
    /* fala atual */
    float       *env;              /* pares (tempo, amplitude) */
    int          nenv;
    float        peak;
    int          state;
    float        held;             /* segundos no estado atual */
} PkMouth;

int   pk_mouth_init(PkMouth *m, const PkSchema *s, PkIoStore *ios);   /* clipes lidos ou < 0 */
void  pk_mouth_free(PkMouth *m);
/* envelope da fala (caminho do .uasset no IoStore); NULL = nenhuma. Pontos lidos ou < 0 */
int   pk_mouth_voice(PkMouth *m, const PkSchema *s, PkIoStore *ios, const char *uasset);
/* volume 0..1 no instante t da fala */
float pk_mouth_level(const PkMouth *m, float t);
/* t < 0 = sem fala. Retorna o estado */
int   pk_mouth_tick(PkMouth *m, float dt, float t);
/* clipe do video (caminho "/Game/..." ou de arquivo) ou NULL */
const PkMouthClip *pk_mouth_clip(const PkMouth *m, const char *movie);
/* textura e retangulo (u0, v0, u1, v1 do quadro inteiro) no quadro; 0 = nada a desenhar */
int   pk_mouth_rect(const PkMouthClip *c, int state, int frame, const char **tex, float uv[4]);

#endif /* PK_FAMMOUTH_H */
