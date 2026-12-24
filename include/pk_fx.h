#ifndef PK_FX_H
#define PK_FX_H
/* Particulas simples (sem GL): SpawnEffect/StopEffect/StopEffectImmediate dos scripts. O unico sistema usado e o
 * NS_Firefly_Fam. Lido do asset (User.*): Color (10,10,55), alfa 0,3; Count 10 por segundo, vida 2..5 s, Size 2..5 cm, Scattering
 * 5..20; rastro TrailCount 7 por segundo, vida 1..3 s, Size 1..3; nascem numa esfera de raio 10 cm (shader 999: cbrt x 10);
 * alfa cheio ate 0,3 da vida e depois 1 - smoothstep (ShaderLUT); tamanho x 0,6..1 na 1a metade; material aditivo sem luz
 * (DefaultSpriteMaterial). APROXIMACAO: o movimento (vortice + ruido em campo de vetores na GPU) virou velocidade inicial
 * de 5..20 cm/s que gira devagar e freia. */

typedef struct { float pos[3], size, color[4]; } PkFxPoint;   /* cor de tela x alfa, aditivo; size = diametro em cm */

#define PK_FX_EMIT 2
#define PK_FX_PART 64

typedef struct {
    struct { char name[24]; float pos[3], acc, tacc; int on; } e[PK_FX_EMIT];
    struct { float p[3], v[3], t, life, size, turn; int kind; } p[PK_FX_PART];   /* kind 0 livre, 1 vaga-lume, 2 rastro */
} PkFx;

int  pk_fx_spawn(PkFx *f, const char *path, const char *name, const float pos[3]);   /* 0 = sistema desconhecido */
void pk_fx_stop(PkFx *f, const char *name, int now);
void pk_fx_tick(PkFx *f, float dt);
int  pk_fx_points(const PkFx *f, PkFxPoint *out, int max);
#endif
