#ifndef PK_BOARD_H
#define PK_BOARD_H
/* Placar de alcool (BP_Board / BCS_Board): balanco, inclinacao e contagem dos numeros. Sem GL.
 *
 * ShakeBoard (bytecode 15 -> Timeline Shake.PlayFromStart; update 6282..7572), no componente BoardMesh:
 *   RelativeLocation = curva CurveVector (so Z, linear): 0 -> 0,185093 (0,082333 s) -> -0,088955 (0,119055 s) -> 0 (0,2 s);
 *   pitch = t em [0; 0,4] ? -3 * max(0, sin(47,1239 * t)) : 0 (AddLocalRotation, desfazendo o do quadro anterior).
 * PlayTilt 0x144e428b0 / ResetTilt 0x144e42f40 / Tick 0x144e44a60, no componente TiltPivot (pai do BoardMesh, na origem do
 *   ator): a = clamp(t / 0,18); k = 1 - (1-a)^3 + 0,25 * a * sin(pi * a); pitch = -15 * k (ctor 0x144e3eef0: +0x310, +0x328,
 *   +0x32c; o CDO do BP nao muda). TiltSound = SE Bodyfall. Reset volta na hora.
 * Pitch = giro em torno do eixo Y do ator, que aponta para quem olha: o placar gira no proprio plano.
 *
 * WB_MainGame_Board_Score (bytecode 1616..2760): a cada OnUpdatedAlcohol conta de AlcoholPrevious ate AlcoholCurrent de 1
 *   em 1; cada passo mostra o numero, toca SC_MainGame_Board_Count_Up/Down (indice do passo) + ShakeBoard e a animacao
 *   "Change", que dura GetAlcoholUpdateEffectDuration(n) / n. Sem animacao (0x144dab010 com 3o argumento 0): numero direto. */

typedef struct {
    int   shaking, tilted;
    float shake_t, tilt_t;
    float z, shake, tilt;       /* BoardMesh: Z e pitch; TiltPivot: pitch (graus) */
    int   turning;              /* BCS_Board::Rotate (ToBack/ToFront): Timeline Rotate de 0,25 s, 0 -> 1 cubica, yaw + 180 */
    float turn_t, yaw0, yaw;    /* yaw do BoardMesh (graus); entre 90 e 270 aparece o verso (BoardWidgetBack) */
} PkBoardPose;

void pk_board_shake(PkBoardPose *p);
void pk_board_tilt(PkBoardPose *p, int reset);
void pk_board_rotate(PkBoardPose *p);
int  pk_board_back(const PkBoardPose *p);               /* 1 = o verso esta para a frente do ator */
int  pk_board_pose_tick(PkBoardPose *p, float dt);      /* 1 = a pose mudou */
/* desloca um vetor (relativo a origem do ator) pela pose; ax/az = eixos X e Z do ator. point = 1 soma tambem o Z */
void pk_board_pose_apply(const PkBoardPose *p, const float ax[3], const float az[3], float v[3], int point);

typedef struct {
    int   cur, goal, count;     /* CountUp Current, Alcohol Current, CountUp Count */
    int   on;
    float t, step;              /* tempo no passo e duracao dele */
} PkBoardCount;

void pk_board_count_set(PkBoardCount *c, int v);                  /* sem animacao */
/* conta de c->goal ate v; dur = duracao total. Devolve 1 se ha um passo a mostrar ja */
int  pk_board_count_to(PkBoardCount *c, int v, float dur);
int  pk_board_count_tick(PkBoardCount *c, float dt);              /* 1 = novo passo */
/* som do passo: SoundNodeSwitch "Index" (1..9; fora disso o 9o) */
void pk_board_count_sound(int up, int index, char *out, int cap);
/* 0x144d69770: passos com som ja vencidos (no maximo max em n) */
int  pk_board_sound_steps(int i, int n, int max);

/* Olhos do placar: SetEyeVisibleAnimated 0x144e43260 (EyeHideDuration 0,12 s, EyeHaloDuration 0,5 s, EyeFlareDuration 0,2 s, ctor 0x144e3eef0).
 * Acender: o halo aparece por 0,5 s; com o 3o olho os tres acendem de novo juntos. Apagar: some depois de 0,12 s.
 * Cor e curvas = MI_BoardEye_P1_R1 e MI_BoardEyeHalo. APROXIMACAO: a esfera sai com uma cor so (media de CenterColor e EdgeColor pelo Fresnel:
 * no Vita o olho tem poucos pixels, sem reflexo nem fluxo interno), curvas lineares entre os pontos, halo = particula aditiva; sem o risco de luz do 3o olho. */
typedef struct { int lit[3]; float on_t[3], off_t[3]; int streak; } PkBoardEyes;
int   pk_board_eyes_set(PkBoardEyes *e, int gauge, int snap);              /* 1 = mudou */
void  pk_board_eyes_tick(PkBoardEyes *e, float dt);
int   pk_board_eye(const PkBoardEyes *e, int i, float rgb[3], float *scale);   /* 0 = escondido */
float pk_board_eye_halo(const PkBoardEyes *e, int i, float rgb[3]);        /* forca 0..1 */
#define PK_EYE_HALO_DIAM 5.0f   /* HaloDiameterEyes: diametros do olho */

#endif
