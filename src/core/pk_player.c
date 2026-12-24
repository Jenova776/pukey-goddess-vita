#include "pk_player.h"

#include <math.h>
#include <string.h>

#include "pk_scene.h"

#define GRAVITY 980.0f

void pk_player_init(PkPlayer *p)
{
    memset(p, 0, sizeof(*p));
    p->pos[2] = PK_PLAYER_HALF_HEIGHT;
    p->speed_pct = 100.0f;
}

void pk_deadzone_radial(float *x, float *y, float lower, float upper)
{
    float m = sqrtf(*x * *x + *y * *y);
    if (m <= lower) { *x = *y = 0; return; }
    float n = (m - lower) / (upper - lower);
    if (n > 1) n = 1;
    *x = *x / m * n;
    *y = *y / m * n;
}

/* chao sob a capsula: superficie mais alta entre (base - desce) e (base + sobe) */
static int find_floor(const PkCollide *c, const float pos[3], float up, float down, float *z)
{
    float bottom = pos[2] - PK_PLAYER_HALF_HEIGHT;
    float best = -1e30f, fz, nz;
    int found = 0;
    /* centro + 4 pontos a meio raio: degraus e bordas nao derrubam o jogador */
    static const float off[5][2] = { { 0, 0 }, { 0.5f, 0 }, { -0.5f, 0 }, { 0, 0.5f }, { 0, -0.5f } };
    for (int i = 0; i < 5; i++) {
        float x = pos[0] + off[i][0] * PK_PLAYER_RADIUS, y = pos[1] + off[i][1] * PK_PLAYER_RADIUS;
        if (pk_collide_floor(c, x, y, bottom - down, bottom + up, PK_PLAYER_WALKABLE, &fz, &nz) && fz > best) {
            best = fz;
            found = 1;
        }
    }
    if (found) *z = best;
    return found;
}

static void push_walls(const PkCollide *c, float pos[3])
{
    /* duas esferas: uma acima do degrau maximo (degraus nao bloqueiam) e uma no topo da capsula */
    float lo[3] = { pos[0], pos[1], pos[2] - PK_PLAYER_HALF_HEIGHT + PK_PLAYER_STEP + PK_PLAYER_RADIUS };
    pk_collide_push_xy(c, lo, PK_PLAYER_RADIUS, PK_PLAYER_WALKABLE);
    float hi[3] = { lo[0], lo[1], pos[2] + PK_PLAYER_HALF_HEIGHT - PK_PLAYER_RADIUS };
    pk_collide_push_xy(c, hi, PK_PLAYER_RADIUS, PK_PLAYER_WALKABLE);
    pos[0] = hi[0];
    pos[1] = hi[1];
}

void pk_player_warp(PkPlayer *p, const PkCollide *c, const float loc[3], const float rot[3])
{
    memcpy(p->pos, loc, sizeof(p->pos));
    p->pitch = rot[0];
    p->yaw = rot[1];
    p->vz = 0;
    if (!c) return;
    push_walls(c, p->pos);
    /* TeleportTo sem bNoCheck: sai de dentro do chao (procura ate meia capsula acima do ponto) */
    float fz;
    if (find_floor(c, p->pos, PK_PLAYER_HALF_HEIGHT * 1.5f, 400.0f, &fz)) {
        p->pos[2] = fz + PK_PLAYER_HALF_HEIGHT;
        p->on_floor = 1;
    } else {
        p->on_floor = 0;
    }
}

void pk_player_update(PkPlayer *p, const PkCollide *c, float dt, float mx, float my, float lx, float ly)
{
    if (dt > 0.1f) dt = 0.1f;
    if (p->control) {
        p->yaw += lx * PK_PLAYER_LOOK_RATE * dt;
        p->pitch += ly * PK_PLAYER_LOOK_RATE * dt;
        if (p->pitch > 89.0f) p->pitch = 89.0f;
        if (p->pitch < -89.0f) p->pitch = -89.0f;
        if (p->yaw > 360.0f) p->yaw -= 360.0f;
        if (p->yaw < 0.0f) p->yaw += 360.0f;
    } else {
        mx = my = 0;
    }
    float m = sqrtf(mx * mx + my * my);
    if (m > 1) { mx /= m; my /= m; }
    const float d = 3.14159265358979f / 180.0f;
    float cy = cosf(p->yaw * d), sy = sinf(p->yaw * d);
    /* frente (X) e direita (Y) do ator, so yaw */
    float vx = (cy * my - sy * mx) * PK_PLAYER_WALK * p->speed_pct / 100.0f;
    float vy = (sy * my + cy * mx) * PK_PLAYER_WALK * p->speed_pct / 100.0f;
    float old[3];
    memcpy(old, p->pos, sizeof(old));
    p->pos[0] += vx * dt;
    p->pos[1] += vy * dt;
    if (c) {
        push_walls(c, p->pos);
        float fz;
        if (p->on_floor && find_floor(c, p->pos, PK_PLAYER_STEP, PK_PLAYER_STEP, &fz)) {
            p->pos[2] = fz + PK_PLAYER_HALF_HEIGHT;   /* anda no chao (sobe/desce degraus) */
            p->vz = 0;
        } else {
            /* sem chao perto: cai */
            p->vz -= GRAVITY * dt;
            float nz = p->pos[2] + p->vz * dt;
            float fall = p->pos[2] - nz;
            if (find_floor(c, p->pos, 0.0f, fall + 1.0f, &fz)) {
                p->pos[2] = fz + PK_PLAYER_HALF_HEIGHT;
                p->vz = 0;
                p->on_floor = 1;
            } else {
                p->pos[2] = nz;
                p->on_floor = 0;
                if (p->pos[2] < old[2] - 2000.0f) {   /* caiu no vazio: volta */
                    memcpy(p->pos, old, sizeof(old));
                    p->vz = 0;
                }
            }
        }
    }
    float dx = p->pos[0] - old[0], dy = p->pos[1] - old[1];
    p->moved += sqrtf(dx * dx + dy * dy);
}

void pk_player_camera(const PkPlayer *p, float m[16])
{
    float eye[3] = { p->pos[0], p->pos[1], p->pos[2] + PK_PLAYER_CAM_Z };
    float rot[3] = { p->pitch, p->yaw, 0.0f }, one[3] = { 1, 1, 1 };
    pk_ue_transform(eye, rot, one, m);
    for (int k = 0; k < 3; k++) m[12 + k] += m[8 + k] * PK_PLAYER_BOOM;
}
