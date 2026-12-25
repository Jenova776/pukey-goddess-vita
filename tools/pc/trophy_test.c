/* Regras das conquistas e o arquivo do registro. Uso: trophy_test <arquivo temporario> [save.dat] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_run.h"
#include "pk_trophy.h"

static int g_bad;
static uint64_t mask(void)
{
    uint64_t m = 0;
    for (int i = 1; i <= PK_TROPHIES; i++) if (pk_trophy_has(i)) m |= 1ull << i;
    return m;
}
#define B(i) (1ull << (i))
static void is(const char *what, uint64_t want)
{
    uint64_t m = mask();
    if (m == want) return;
    printf("ERRO %s: %llx, esperado %llx\n", what, (unsigned long long)m, (unsigned long long)want);
    g_bad++;
}
static void clear(const char *p)
{
    char b[300];
    remove(p);
    snprintf(b, sizeof(b), "%s.bak", p);
    remove(b);
    pk_trophy_open(p);
}

int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    const char *p = argv[1];
    clear(p);
    is("vazio", 0);
    pk_trophy_drink(10); pk_trophy_drink(20); is("bebidas sem conquista", 0);
    static const int k_d[10][2] = { { 30, 4 }, { 50, 15 }, { 90, 16 }, { 70, 17 }, { 100, 18 }, { 110, 19 }, { 80, 20 }, { 60, 21 }, { 40, 22 }, { 120, 23 } };
    uint64_t w = 0;
    for (int i = 0; i < 10; i++) { pk_trophy_drink(k_d[i][0]); w |= B(k_d[i][1]); is("bebida", w); }
    pk_trophy_trick(101); pk_trophy_trick(0); is("carta especial nao conta", w);
    pk_trophy_trick(1); w |= B(3); is("truque", w);
    pk_trophy_trick(9); w |= B(26); is("truque 9", w);
    pk_trophy_level(3); is("nivel 3", w);
    pk_trophy_level(4); w |= B(34); is("nivel 4", w);
    pk_trophy_level(5); w |= B(24); is("nivel 5", w);
    pk_trophy_coins(0, 0); pk_trophy_coins(50, 10); pk_trophy_coins(0, 5); is("moedas", w);
    pk_trophy_coins(10, 0); w |= B(35); is("moedas zeradas", w);
    pk_trophy_hand_card(104); pk_trophy_hand_card(205); is("carta trocada", w);
    pk_trophy_hand_card(203); w |= B(25); is("ressaca", w);
    pk_trophy_key("KEY_GOLD"); w |= B(30); is("chave", w);
    pk_trophy_ending(0); pk_trophy_ending(11); is("finais fora", w);
    for (int i = 1; i <= 10; i++) { pk_trophy_ending(i); w |= B(4 + i); }
    is("finais", w);
    if (pk_trophy_unlock(0) || pk_trophy_unlock(36) || pk_trophy_unlock(3)) { printf("ERRO id\n"); g_bad++; }
    int n = 0, first = pk_trophy_notice_pop();
    for (int id = first; id; id = pk_trophy_notice_pop()) n++;
    if (first != 4 || n != pk_trophy_total()) { printf("ERRO avisos %d %d\n", first, n); g_bad++; }
    /* arquivo: grava, le, estraga (volta para a copia) */
    uint32_t d3 = pk_trophy_date(3);
    if (d3 < (2024u << 16) || pk_trophy_store() != 0) { printf("ERRO data/gravar\n"); g_bad++; }
    pk_trophy_open(p); is("relido", w);
    if (pk_trophy_date(3) != d3 || pk_trophy_notice_pop()) { printf("ERRO relido\n"); g_bad++; }
    uint64_t before = w;
    pk_trophy_unlock(28); pk_trophy_store();
    FILE *f = fopen(p, "r+b");
    fseek(f, 20, SEEK_SET); fputc(77, f); fclose(f);
    pk_trophy_open(p); is("copia .bak", before);
    pk_trophy_enable(0); pk_trophy_unlock(29); is("medicao nao registra", before); pk_trophy_enable(1);
    /* saves antigos */
    clear(p);
    PkSave s;
    pk_save_default(&s);
    if (pk_trophy_from_save(&s)) { printf("ERRO save novo libera algo\n"); g_bad++; }
    s.reserved[PKR_ACHIEVEMENTS] = 1u << 1 | 1u;          /* 1 e 32 */
    s.endings_mask = 1u << 1 | 1u << 10;
    s.fam_won_once = 1; s.game_level = 4; s.one_night = 1; s.keys_ever = 5;
    pk_trophy_from_save(&s);
    is("save", B(1) | B(32) | B(5) | B(14) | B(2) | B(34) | B(27) | B(29) | B(31));
    if (pk_trophy_notice_pop()) { printf("ERRO aviso de conquista antiga\n"); g_bad++; }
    if (argc > 2 && pk_save_load(&s, argv[2]) == 0) { clear(p); pk_trophy_from_save(&s); printf("%s: %llx\n", argv[2], (unsigned long long)mask()); }
    printf(g_bad ? "%d erro(s)\n" : "conquistas ok\n", g_bad);
    return g_bad != 0;
}
