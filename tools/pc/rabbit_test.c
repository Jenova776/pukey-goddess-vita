/* Teste do sorteio dos coelhos (pk_rabbit): confere elegibilidade, unicidade e frequencias em N sorteios. */
#include <stdio.h>
#include <string.h>

#include "pk_rabbit.h"

#define N 200000
static int g_bad;
#define CHECK(c, m) do { if (!(c)) { printf("ERRO: %s\n", m); g_bad++; } } while (0)

static void run(const char *name, int win, int level, int won, uint32_t tips, double out[PK_RABBIT_SPOTS])
{
    uint8_t present[PK_RABBIT_SPOTS] = { 0 };
    static const int sp[8] = { 20, 21, 22, 23, 24, 25, 28, 30 };
    for (int i = 0; i < 8; i++) present[sp[i]] = 1;
    int cnt[PK_RABBIT_SPOTS] = { 0 };
    for (uint32_t s = 0; s < N; s++) {
        PkRabbitIn in = { present, win, level, won, tips, s * 2654435761u };
        PkRabbitDraw d[PK_RABBIT_MAX];
        int n = pk_rabbit_draw(&in, d);
        for (int i = 0; i < n; i++) {
            cnt[d[i].spot]++;
            if (d[i].memo >= 0 && (tips >> d[i].memo & 1u)) CHECK(0, "recado repetido");
            for (int j = 0; j < i; j++) if (d[j].spot == d[i].spot || (d[j].memo == d[i].memo && d[i].memo >= 0)) CHECK(0, "duplicado");
        }
    }
    printf("%-34s", name);
    for (int i = 0; i < 8; i++) { out[sp[i]] = (double)cnt[sp[i]] / N; printf(" %d:%.3f", sp[i], out[sp[i]]); }
    printf("\n");
}

static int near_(double a, double b) { return a > b - 0.01 && a < b + 0.01; }

int main(void)
{
    double p[PK_RABBIT_SPOTS];
    run("1a vitoria", 1, 1, 1, 0, p);
    CHECK(p[30] == 1.0 && p[28] == 1.0 && p[20] == 0.0 && p[24] == 0.0, "1a vitoria: so 30 e 28");
    run("vitoria, Memo000 obtido", 1, 1, 1, 1, p);
    CHECK(p[30] == 0.0 && near_(p[20], 0.1) && near_(p[21], 0.1) && near_(p[25], 0.1), "50% dividido em 5 pontos");
    run("vitoria, nivel 3 (21 reservado)", 1, 3, 1, 1, p);
    CHECK(p[21] == 1.0 && near_(p[20], 0.125), "21 exclusivo do Memo120");
    run("derrota, Memo000 obtido", 0, 1, 1, 1, p);
    CHECK(p[24] == 1.0 && p[20] == 0.0, "derrota: 24");
    run("vitoria, 14 recados", 1, 5, 1, (1u << PK_TIP_MEMOS) - 1, p);
    CHECK(near_(p[20], 0.125) && p[21] == 0.0 && p[28] == 0.0, "coelho de moedas");
    run("derrota, 14 recados", 0, 5, 1, (1u << PK_TIP_MEMOS) - 1, p);
    CHECK(p[20] == 0.0 && p[24] == 0.0, "derrota sem coelho de moedas");
    CHECK(pk_tip_find("Memo000") == 0 && pk_tip_find("Memo120") == 12 && pk_tip_find("Memo140") == 13 && pk_tip_find("Memo130") == -1 &&
          pk_tip_find("PaintingMemo03") == 16 && pk_tip_find("LustSoul") == PK_TIP_LUST && pk_tip_find("Outra") == -1, "IDs das dicas");
    CHECK(pk_painting_open(0, 0) == 1 && pk_painting_open(1, 0) == 3 && pk_painting_open(3, 0) == 7 && pk_painting_open(0, 1u << 7) == 7, "quadros");
    printf(g_bad ? "%d erro(s)\n" : "OK\n", g_bad);
    return g_bad != 0;
}
