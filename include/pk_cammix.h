#ifndef PK_CAMMIX_INC
#define PK_CAMMIX_INC

/* Troca de camera da partida (sem GL): transicoes do rig CR_FirstPerson_MainGame, lidas dos assets CR_*:
 *  - Near: entra com SmoothBlendCameraNode, BlendTime 0,5 (sem condicao);
 *  - BeforeStart: idem;
 *  - Far: idem, so com PreviousCameraRig = Near; vindo de outra camera nao ha transicao = corte;
 *  - WatchBoard: entrada e saida com PopBlend = corte.
 * BlendType nao esta nos assets e o ctor (0x144b560a0) nao o muda: 0 = SmoothStep, t2(3-2t).
 * As misturas em curso continuam por baixo da nova (o CameraSystem empilha os rigs). */
#define PK_CAMMIX_N 4
#define PK_CAMMIX_TIME 0.5f

typedef struct {
    int   n;                    /* 0 = sem historia: a proxima camera entra com corte */
    int   mode[PK_CAMMIX_N];
    float t[PK_CAMMIX_N];       /* tempo da mistura (>= PK_CAMMIX_TIME: completa) */
} PkCamMix;

void pk_cammix_reset(PkCamMix *c);
/* rigs = 4 x 6 valores (posicao, rotacao) por modo (0 Far, 1 Near, 2 WatchBoard, 3 BeforeStart); out = 6 valores */
void pk_cammix_tick(PkCamMix *c, int mode, float dt, const float rigs[4][6], float out[6]);

#endif /* PK_CAMMIX_INC */
