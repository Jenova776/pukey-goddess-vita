#ifndef PK_PILOT_H
#define PK_PILOT_H

/* Diagnostico (debug_diff no Vita3K e umap_test pilot): direcao do piloto automatico ate um ponto da busca no bar.
 * Os pontos do fundo (x > 200, y < -230) ficam atras do balcao, cujas pontas sao fechadas pelos pilares: a passagem e o
 * arco da direita (caminho da busca em largura do umap_test interact). */
static inline int pk_pilot_way(const float pos[3], float tx, float ty, float *dx, float *dy)
{
    static const float w[6][2] = { { 320, 25 }, { 400, 25 }, { 478, 20 }, { 480, -60 }, { 450, -140 }, { 450, -322 } };
    /* trecho atual: 0 salao, 1 vao do arco, 2 depois do arco, 3 ao lado do pilar, 4 fundo */
    int z = pos[0] < 330.0f && pos[1] > -110.0f ? 0 : pos[1] > 10.0f ? (pos[0] < 465.0f ? 1 : 2) : pos[1] > -120.0f ? 3 : 4;
    int left_pt = tx < -150.0f && ty < -230.0f;   /* porta do quarto (2): pelo arco e por tras do balcao */
    int far_pt = (tx > 200.0f && ty < -230.0f) || left_pt, k = -1;
    *dx = tx - pos[0];
    *dy = ty - pos[1];
    if (pos[2] < -200.0f) return 0;   /* banheiro (andar de baixo): em linha reta */
    if (far_pt) {
        if (z == 0) k = pos[0] > 300.0f && pos[1] > 10.0f ? 1 : 0;
        else if (z < 3) k = z == 1 ? 2 : 3;
        else if (z == 3) k = pos[1] < -50.0f ? 4 : 3;
        else if (left_pt) k = pos[1] > -300.0f && pos[0] > 400.0f ? 5 : -1;
        else if (*dx * *dx + *dy * *dy > 200.0f * 200.0f) k = 5;   /* a armadura (9) fica a 192 cm do ponto 5 */
    } else if (z) {
        k = z == 4 ? 4 : z == 3 ? (pos[1] < -65.0f ? 3 : 2) : z == 2 ? 1 : 0;
        if (z == 4 && pos[1] > -150.0f) k = 3;
    }
    if (k < 0) return 0;
    *dx = w[k][0] - pos[0];
    *dy = w[k][1] - pos[1];
    return 1;
}

#endif /* PK_PILOT_H */
