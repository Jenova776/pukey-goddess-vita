#ifndef PK_PLAYER_H
#define PK_PLAYER_H

/* Jogador do modo de exploracao (BP_Player_Search : BCS_SearchModeCharacter), primeira pessoa.
 * Valores dos assets: CapsuleHalfHeight 90, raio 34 (NavAgent AgentRadius), MaxWalkSpeed 105, WalkableFloorZ 0,71;
 * camera = componente GameplayCamera do BP_Player_Search em (0,0,65) na capsula (template GameplayCamera_GEN_VARIABLE;
 * pose inicial = transform do componente, 0x144b334b0) + rig CR_FirstPerson_Search (BoomArm 0x144b5bb30: BoomOffset
 * (0,0,25) da CSV_PlayerCamera_Search girado pela rotacao da camera), rotacao =
 * ControlRotation, FOV = SearchFieldOfView (80). Olhar (IA_Look): yaw += x * CameraRotationSpeedRate (1,0),
 * pitch += -y * rate, AddController*Input com escala legada da UE (2,5 por quadro = 150 graus/s a 60 FPS);
 * LookSettings (0x144dc2b30): tabela de sensibilidade do DeveloperSettings vazia -> 1,0. Mover (IA_Move):
 * AddMovementInput(frente do ator, y) + (direita, x); zona morta radial 0,2 (InputModifierDeadZone padrao). */

#include "pk_collide.h"

#define PK_PLAYER_HALF_HEIGHT 90.0f
#define PK_PLAYER_RADIUS      34.0f
#define PK_PLAYER_STEP        45.0f    /* MaxStepHeight padrao da CharacterMovement */
#define PK_PLAYER_WALK        105.0f
#define PK_PLAYER_CAM_Z       65.0f    /* GameplayCamera.RelativeLocation z */
#define PK_PLAYER_BOOM        25.0f    /* BoomOffset z (espaco da camera) */
#define PK_PLAYER_LOOK_RATE   150.0f   /* graus/s com o analogico no maximo */
#define PK_PLAYER_WALKABLE    0.71f

typedef struct {
    float pos[3];        /* centro da capsula (cm, espaco UE) */
    float yaw, pitch;    /* ControlRotation (graus) */
    float vz;            /* queda */
    int   on_floor;
    int   control;       /* Enable/DisablePlayerControl */
    float speed_pct;     /* SearchMoveSpeedPercent (100) */
    float moved;         /* distancia andada (passos) */
} PkPlayer;

void pk_player_init(PkPlayer *p);
/* WarpPlayer: TeleportTo(local, rot) + SetControlRotation(rot); a capsula sobe para fora do chao */
void pk_player_warp(PkPlayer *p, const PkCollide *c, const float loc[3], const float rot[3]);
/* sticks em -1..1 (y para cima positivo); dt em s */
void pk_player_update(PkPlayer *p, const PkCollide *c, float dt, float move_x, float move_y, float look_x, float look_y);
/* matriz de camera (colunas frente/direita/cima/posicao) */
void pk_player_camera(const PkPlayer *p, float m[16]);
/* zona morta radial da UE (0,2..1,0 remapeado) */
void pk_deadzone_radial(float *x, float *y, float lower, float upper);

#endif /* PK_PLAYER_H */
