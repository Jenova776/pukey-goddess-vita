/* trick_test <utoc> <global.utoc> schema.bin: passa por todas as cartas (1..10, 101..104, 201..204) em todos os ranks e por
 * todas as regras da Fam dos 5 niveis. Os valores esperados vem da leitura em Python dos assets (tools/uprops.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_trophy.h"
#include "pk_maingame.h"
#include "pk_scene.h"

static int g_ok, g_fail;
#define CHECK(c, ...) do { if (c) g_ok++; else { g_fail++; printf("FALHA l.%d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static PkMainGame mg;
static PkGlassSys gs;
static PkHandCard hand0[PKM_MAX_HAND];

static int sk(int id) { int i = pk_maingame_find_skill(&mg, id); CHECK(i >= 0, "carta %d fora do catalogo", id); return i < 0 ? 0 : i; }

static void setup(int alc)
{
    pk_glass_remove_all(&gs);
    mg.tr.alc_max_add = 0;
    mg.fam_alcohol_max = 60;
    mg.fam_alcohol = 0;
    pkt_reset_round(&mg);
    mg.nhand = 0;
    mg.ch_pl_n = 0;
    mg.player_busted = mg.fam_busted = 0;
    mg.player_alcohol = alc;
    mg.hand_limit = 5;
    pk_glass_add(&gs, 10, 0);   /* alcool 1 */
    pk_glass_add(&gs, 20, 0);   /* 5 */
    pk_glass_add(&gs, 40, 0);   /* 9 */
    pk_glass_close_all(&gs);
}

/* usa a carta; copo = o escolhido quando a carta pede */
static int use(int id, int rank, int glass)
{
    int i = sk(id), t = 0;
    if (pkt_activate(&mg, i, rank, 0)) {
        CHECK(pkt_glass_begin(&mg) > 0, "carta %d sem copo", id);
        CHECK(pkt_glass_ok(&mg, glass), "carta %d recusa o copo %d", id, glass);
        gs.waiting = 0;
        mg.tr.sel_glass = glass;
    }
    pkt_activate(&mg, i, rank, 1);
    while (!pkt_glass_tick(&mg, 1.0f / 60.0f, t == 30) && t < 1200) t++;
    CHECK(t < 1200, "carta %d rank %d: efeito nao termina", id, rank);
    return t;
}

static int opened(void) { int n = 0; for (int i = 0; i < gs.n; i++) n += gs.g[i].opened != 0; return n; }

/* taxa de sucesso em N usos, contra o RandomPercent do asset */
static void rate(const char *what, int id, int rank, int hits, int n, int pct)
{
    double r = 100.0 * hits / n;
    CHECK(r > pct - 6 && r < pct + 6, "carta %d rank %d %s: %.1f%% (esperado %d%%)", id, rank, what, r, pct);
}

static void cards(void)
{
    const int N = 600;
    static const int req[11][4] = { { 0 }, { 1, 13, 25, 37 }, { 2, 14, 26, 38 }, { 0 }, { 10, 22, 34, 46 }, { 10, 22, 34, 46 },
                                    { 2, 14, 26, 38 }, { 1, 13, 25, 37 }, { 0 }, { 0 }, { 2, 14, 26, 38 } };
    for (int id = 1; id <= 10; id++) {
        int i = sk(id);
        CHECK(mg.skills[i].can_select && mg.skills[i].has_usable, "carta %d nao usavel", id);
        for (int r = 0; r < 4; r++) CHECK(mg.skills[i].neff[r] > 0, "carta %d rank %d sem efeitos", id, r);
        if (!req[id][3]) continue;
        for (int r = 0; r < 4; r++) {   /* rank efetivo pelo alcool */
            setup(req[id][r]);
            mg.skill_ranks[i] = 3;
            CHECK(pk_maingame_eff_rank(&mg, i) == r, "carta %d com alcool %d: rank %d", id, req[id][r], pk_maingame_eff_rank(&mg, i));
            mg.skill_ranks[i] = 0;
        }
    }
    for (int r = 0; r < 4; r++) {
        int n = 0, h = 0;
        /* 1 Check */
        static const int c1[4] = { 0, 30, 60, 90 };
        for (int k = 0; k < N; k++) {
            setup(50);
            use(1, r, 1);
            n = opened();
            CHECK(gs.g[1].opened && n >= 1 && n <= 2, "Check abriu %d", n);
            h += n == 2;
        }
        rate("2o copo", 1, r, h, N, c1[r]);
        gs.g[0].opened = 1;
        mg.tr.sel_kind = PKT_CHECK;
        CHECK(!pkt_glass_ok(&mg, 0), "Check aceita copo aberto");
        mg.tr.sel_kind = 0;
        /* 2 Twohand */
        static const int c2[4] = { 0, 10, 25, 50 };
        h = 0;
        for (int k = 0; k < N; k++) {
            setup(5);
            use(2, r, 0);
            CHECK(mg.tr.twice_player, "Twohand sem Drink.Twice.Player");
            int a[2] = { 5, 2 }, s = pkt_drink_player(&mg, a, 2, 1);
            CHECK(s == 7 || s == 3, "Twohand soma %d", s);
            CHECK(mg.player_alcohol == 5 + s && !mg.tr.nres, "Twohand alcool %d", mg.player_alcohol);
            h += s == 3;
        }
        rate("reducao", 2, r, h, N, c2[r]);
        /* 3 Cooldown */
        static const int c3a[4] = { -8, -8, -8, -10 }, c3m[4] = { -3, -2, -1, -1 };
        setup(12);
        int mx = mg.player_alcohol_max;
        use(3, r, 0);
        CHECK(mg.player_alcohol == 12 + c3a[r] && mg.player_alcohol_max == mx + c3m[r], "Cooldown rank %d: %d/%d", r, mg.player_alcohol, mg.player_alcohol_max);
        mg.player_alcohol = 3;
        use(3, r, 0);
        CHECK(mg.player_alcohol == 0 && mg.player_alcohol_max == mx + 2 * c3m[r], "Cooldown 2x: %d/%d", mg.player_alcohol, mg.player_alcohol_max);
        for (int k = 0; k < 40; k++) use(3, r, 0);
        CHECK(pkt_overuse(&mg) && mg.player_alcohol_max == 0, "TrickOveruse com maximo %d", mg.player_alcohol_max);
        /* 4 DemonBlessing */
        setup(50);
        use(4, r, 1);
        CHECK(pk_glass_value(&gs.g[1]) == 5 * (2 + r) && gs.g[1].opened && opened() == 1, "DemonBlessing rank %d: %d", r, pk_glass_value(&gs.g[1]));
        use(4, r, 1);
        CHECK(pk_glass_value(&gs.g[1]) == (5 * (2 + r) * (2 + r) > 99 ? 99 : 5 * (2 + r) * (2 + r)), "DemonBlessing 2x: %d", pk_glass_value(&gs.g[1]));
        /* 5 MadnessBell */
        static const int c5[4] = { 50, 70, 90, 100 };
        h = 0;
        for (int k = 0; k < N; k++) { setup(50); use(5, r, 0); h += mg.tr.twice_fam; }
        rate("Fam 2x", 5, r, h, N, c5[r]);
        /* 6 Breakthrough */
        static const int c6[4] = { 0, 50, 100, 100 }, c6n[4] = { 0, 1, 1, 2 };
        h = 0;
        for (int k = 0; k < N; k++) {
            setup(50);
            use(6, r, 1);
            CHECK(gs.n == 2 && gs.g[0].drink_id == 10 && gs.g[1].drink_id == 40 && mg.tr.skip_player, "Breakthrough: %d copos", gs.n);
            int s[PKM_MAX_DRAW], d[PKM_MAX_DRAW], rep;
            n = pkt_draw_list(&mg, s, d, PKM_MAX_DRAW, &rep);
            CHECK(n == 0 || (n == c6n[r] && mg.skills[s[0]].id == 1), "Breakthrough compra %d", n);
            h += n > 0;
        }
        rate("carta extra", 6, r, h, N, c6[r]);
        /* 7 Doping: 1 carta 101 + rank por copo do proximo gole, com a compra normal */
        setup(5);
        use(7, r, 0);
        int a7[2] = { 1, 1 }, s7[PKM_MAX_DRAW], d7[PKM_MAX_DRAW], rep;
        CHECK(mg.tr.ndraw == 0, "Doping antes de beber");
        pkt_drink_player(&mg, a7, 2, 1);
        mg.ch_pl_n = 2;
        mg.ch_pl_drinks[0] = mg.ch_pl_drinks[1] = 10;
        n = pkt_draw_list(&mg, s7, d7, PKM_MAX_DRAW, &rep);
        CHECK(n == 4 && mg.skills[s7[2]].id == 101 + r && mg.skills[s7[3]].id == 101 + r && !rep, "Doping rank %d: %d cartas", r, n);
        /* 8 HeavenHell */
        static const float fps[4] = { 60, 40, 24, 12 };
        h = 0;
        (void)fps;
        for (int k = 0; k < 4; k++) {
            setup(5);
            gs.g[2].mult = 3.0f;
            use(8, r, 2);
            CHECK(gs.g[2].drink_id == (mg.tr.coin_front ? 30 : 40) && gs.g[2].opened && gs.g[2].mult == 1.0f, "HeavenHell: bebida %d", gs.g[2].drink_id);
        }
        /* 9 PukeyKiss */
        setup(5);
        mg.nhand = 0;
        pkt_add_card(&mg, 4, 0);
        pkt_add_card(&mg, 5, 0);
        use(9, r, 0);
        int rk = -1;
        const char *sc = pkt_after_cheer_script(&mg, &rk);
        CHECK(sc && strstr(sc, "PukeyKiss_AfterCheer") && rk == r && !pkt_after_cheer_script(&mg, &rk), "PukeyKiss: AfterCheer %s rank %d", sc ? sc : "-", rk);
        int a9[1] = { 9 };
        CHECK(!pkt_would_bust_player(&mg, a9, 1), "PukeyKiss: estouro previsto");
        pkt_drink_player(&mg, a9, 1, 1);
        CHECK(mg.player_alcohol == 5 && mg.fam_alcohol == 9, "PukeyKiss: jogador %d Fam %d", mg.player_alcohol, mg.fam_alcohol);
        mg.ch_pl_n = 1;
        mg.ch_pl_drinks[0] = 20;
        n = pkt_draw_list(&mg, s7, d7, PKM_MAX_DRAW, &rep);
        CHECK(rep && mg.nhand == 0 && n == r, "PukeyKiss: troca a mao por %d", n);
        for (int k = 0; k < n; k++) CHECK(mg.skills[s7[k]].id == 1, "PukeyKiss: carta %d", mg.skills[s7[k]].id);
        /* 10 ResetShot */
        static const int c10[4] = { 0, 25, 50, 100 };
        h = 0;
        for (int k = 0; k < N; k++) {
            setup(5);
            pkt_add_card(&mg, 4, 0);
            pkt_add_card(&mg, 201, 0);
            pkt_add_card(&mg, 5, 0);
            use(10, r, 0);
            CHECK(mg.skills[mg.hand[1].skill_idx].id == 201, "ResetShot trocou a 201");
            for (int q = 0; q < mg.nhand; q++)
                CHECK(q == 1 || mg.skills[mg.hand[q].skill_idx].id <= 10, "ResetShot sorteou %d", mg.skills[mg.hand[q].skill_idx].id);
            CHECK(mg.nhand == 3 || (mg.nhand == 4 && mg.skills[mg.hand[3].skill_idx].id == 1), "ResetShot: mao %d", mg.nhand);
            h += mg.nhand == 4;
        }
        rate("carta extra", 10, r, h, N, c10[r]);
        /* 101..104 / 201..204: por copo, 2 goles */
        for (int b = 0; b < 2; b++) {
            int id = (b ? 201 : 101) + r, v = b ? r + 1 : -(r + 1);
            setup(5);
            CHECK(!mg.skills[sk(id)].can_select && mg.skills[sk(id)].nbuff == 1, "carta %d: usavel ou sem efeito", id);
            pkt_add_card(&mg, id, 0);
            int a[2] = { 9, 1 }, e = 9 + v + (1 + v < 0 ? 0 : 1 + v), s = pkt_drink_player(&mg, a, 2, 1);
            CHECK(s == e && mg.nhand == 1, "carta %d: soma %d (esperado %d)", id, s, e);
            int neg[1] = { -3 };
            CHECK(pkt_drink_player(&mg, neg, 1, 0) == (b ? -3 + v : -3), "carta %d com agua: %d", id, pkt_drink_player(&mg, neg, 1, 0));
            pkt_drink_player(&mg, a, 2, 1);
            CHECK(mg.nhand == 0, "carta %d nao saiu depois de 2 goles", id);
        }
    }
    /* sorteio da bebida: 70/20/10, com 0,7 por carta 2/3 igual na mao */
    int c[4] = { 0 }, di = -1;
    for (int i = 0; i < gs.ndrinks; i++) if (gs.drinks[i].id == 10) di = i;
    setup(5);
    for (int k = 0; k < 6000; k++) { int id = mg.skills[pkt_drink_skill(&mg, di)].id; if (id <= 3) c[id]++; }
    CHECK(abs(c[1] - 4200) < 200 && abs(c[2] - 1200) < 150 && abs(c[3] - 600) < 120, "sorteio %d/%d/%d", c[1], c[2], c[3]);
    pkt_add_card(&mg, 2, 0);
    pkt_add_card(&mg, 2, 0);
    memset(c, 0, sizeof(c));
    for (int k = 0; k < 6000; k++) { int id = mg.skills[pkt_drink_skill(&mg, di)].id; if (id <= 3) c[id]++; }
    CHECK(abs(c[2] - (int)(6000 * 9.8 / 89.8)) < 100, "sorteio com 2 Twohand na mao: %d", c[2]);
}

static int rule(int id) { for (int i = 0; i < mg.nfam_skills; i++) if (mg.fam_skills[i].id == id) return i; return -1; }
static void apply(int a, int b) { mg.tr.sug[0] = rule(a); mg.tr.sug[1] = b ? rule(b) : -1; pkt_fam_apply(&mg); }
static int alc(int id) { return pk_glass_drink(&gs, id)->alcohol; }
static void reset_hand(const int *ids, int n) { mg.nhand = 0; for (int i = 0; i < n; i++) pkt_add_card(&mg, ids[i], 1); memcpy(hand0, mg.hand, sizeof(hand0)); }
static int sealed(void) { int n = 0; for (int i = 0; i < mg.nhand; i++) n += mg.hand[i].sealed; return n; }

static void one_rule(int id)
{
    static const int k_hand[4] = { 1, 2, 3, 4 };
    setup(20);
    reset_hand(k_hand, 4);
    mg.fam_alcohol = 30;
    apply(id, 0);
    int a1[1] = { 5 }, deck[64] = { 0 }, un0 = mg.nunlocked;
    switch (id) {
    case 1: case 2:
        CHECK(alc(20) == 5 * (id + 1) && alc(30) == -3 * (id + 1), "regra %d: %d", id, alc(20));
        apply(id, 0);
        CHECK(alc(20) == 5 * (id + 1), "regra %d acumulou: %d", id, alc(20));
        mg.fam_rule_gauge = 0; mg.tr.gauge_excess = 0; mg.fam_rule_gauge_max = 3;
        pkt_gauge_add(&mg, 2);
        CHECK(mg.fam_rule_gauge == 3 && mg.tr.gauge_excess == 2 * (id + 1) - 3, "regra %d medidor %d+%d", id, mg.fam_rule_gauge, mg.tr.gauge_excess);
        pkt_gauge_reset(&mg);
        CHECK(mg.fam_rule_gauge == 2 * (id + 1) - 3, "regra %d medidor depois %d", id, mg.fam_rule_gauge);
        break;
    case 3: case 4: case 8: case 11:
        for (int k = 0; k < 500; k++) {
            int d = pk_maingame_test_pick(&mg, k & 1);
            if (d >= 0) deck[d]++;
        }
        for (int d = 0; d < gs.ndrinks; d++) {
            int raw = pkt_raw_alcohol(&mg, d), did = gs.drinks[d].id;
            if (id == 8) CHECK(!deck[d] || raw == 5 || raw == 9, "regra 8 sorteou %d (alcool %d)", did, raw);
            if (id == 11) CHECK(!deck[d] || did == 30 || did == 40, "regra 11 sorteou %d", did);
            if (id == 3 && did == 30) CHECK(deck[d] > 100 && deck[d] < 420, "regra 3: Agua %d/500", deck[d]);
            if (id == 4 && did == 40) CHECK(deck[d] > 150, "regra 4: Spirytus %d/500", deck[d]);
            if (id == 4 && did == 10) CHECK(!deck[d], "regra 4: ainda ha a 0010");
        }
        break;
    case 6:
        CHECK(mg.fam_alcohol == 15 && alc(120) == 15, "regra 6: Fam %d, bebida 120 %d", mg.fam_alcohol, alc(120));
        break;
    case 7: CHECK(mg.nhand == 4, "regra 7: mao %d", mg.nhand); break;
    case 9: case 19:
        if (id == 19) {
            int rs = 0;
            mg.coins = 99;
            CHECK(!pk_maingame_can_use(&mg, 0, &rs) && rs == 6, "regra 19 com 99 moedas: motivo %d", rs);
            mg.coins = 100;
            CHECK(pk_maingame_can_use(&mg, 0, &rs), "regra 19 com 100 moedas: motivo %d", rs);
        } else {
            int rs = 0;
            CHECK(!pk_maingame_can_use(&mg, 0, &rs) && rs == 3, "regra 9: motivo %d", rs);
            mg.player_alcohol = 21;
            CHECK(pk_maingame_can_use(&mg, 0, &rs), "regra 9 com 21: motivo %d", rs);
        }
        break;
    case 12: {
        int id2 = mg.tr.lock_type;
        CHECK(id2 >= 1 && id2 <= 4 && sealed() == 3, "regra 12: tipo %d, %d lacradas", id2, sealed());
        pkt_add_card(&mg, id2 == 5 ? 6 : 5, 1);
        CHECK(sealed() == 4, "regra 12: carta nova livre");
        break;
    }
    case 13:
        CHECK(pkt_drink_fam(&mg, a1, 1, 0) == -5, "regra 13: %d", pkt_drink_fam(&mg, a1, 1, 0));
        a1[0] = -3;
        CHECK(pkt_drink_fam(&mg, a1, 1, 0) == 3, "regra 13 com agua");
        break;
    case 14:
        mg.fam_alcohol = 58;
        pkt_drink_fam(&mg, a1, 1, 1);
        CHECK(mg.fam_alcohol == 54 && !mg.fam_busted, "regra 14: %d", mg.fam_alcohol);
        a1[0] = 16;
        pkt_drink_fam(&mg, a1, 1, 1);
        CHECK(mg.fam_alcohol == 70 && mg.fam_busted, "regra 14 estouro: %d", mg.fam_alcohol);
        break;
    case 15: {
        int n = 0;
        for (int i = 0; i < mg.nhand; i++) n += mg.skills[mg.hand[i].skill_idx].id == 201;
        CHECK(n == 1 && mg.nhand == 4, "regra 15: %d cartas 201", n);
        break;
    }
    case 17: {
        int mx = mg.player_alcohol_max;
        pkt_after_both_drank(&mg, 5, 1);
        CHECK(mg.player_alcohol_max == mx, "regra 17 com o jogador mais forte");
        pkt_end_turn(&mg);
        pkt_after_both_drank(&mg, 1, 1);
        CHECK(mg.player_alcohol_max == (mx - 10 < 0 ? 0 : mx - 10), "regra 17: %d -> %d", mx, mg.player_alcohol_max);
        break;
    }
    case 18: CHECK(sealed() >= 1, "regra 18: nenhuma lacrada"); break;
    default: CHECK(0, "regra %d sem teste", id);
    }
    (void)un0;
    /* outra regra cancela esta */
    int o = id == 13 ? 14 : 13;
    if (rule(o) >= 0) {
        apply(o, 0);
        CHECK(alc(20) == 5 && mg.cost_coin_mult == 1.0f && !mg.tr.req_add && mg.tr.lock_type < 0, "regra %d nao foi cancelada", id);
    }
}

static void rules(void)
{
    uint32_t seen = 0;
    for (int lv = 1; lv <= 5; lv++) {
        pk_maingame_test_level(&mg, lv);
        printf("nivel %d: %d regras, %d duplas, chance %.1f:", lv, mg.nfam_skills, mg.ncombos, (double)mg.combo_chance);
        for (int i = 0; i < mg.nfam_skills; i++) {
            const PkFamSkillItem *it = &mg.fam_skills[i];
            printf(" %d(%.0f,$%d%s)", it->id, (double)it->weight, it->change_cost, it->enabled ? "" : ",off");
            if (!it->enabled) continue;
            CHECK(it->neff > 0, "regra %d sem efeito", it->id);
            for (int k = 0; k < it->neff; k++) CHECK(it->eff[k].kind && it->eff[k].kind != PKFR_UNKNOWN, "regra %d: efeito desconhecido", it->id);
        }
        printf("\n");
        for (int i = 0; i < mg.nfam_skills; i++)
            if (mg.fam_skills[i].enabled) { seen |= 1u << mg.fam_skills[i].id; one_rule(mg.fam_skills[i].id); }
        int pairs = 0;
        for (int k = 0; k < 2000; k++) {
            setup(20);
            mg.fam_alcohol = 30;
            CHECK(pkt_fam_pick(&mg) == 0, "nivel %d: sem sugestao", lv);
            for (int s = 0; s < 2; s++)
                if (mg.tr.sug[s] >= 0) CHECK(pkt_fam_available(&mg, mg.tr.sug[s]), "nivel %d sugeriu regra indisponivel", lv);
            pairs += mg.tr.sug[1] >= 0;
        }
        double e = 2000 * mg.combo_chance * 0.5;
        CHECK(pairs <= e + 130 && pairs >= (mg.ncombos ? e * 0.5 : 0), "nivel %d: %d duplas em 2000 (esperado ate %.0f)", lv, pairs, e);
        printf("  duplas sorteadas com a Fam em 50%%: %d de 2000\n", pairs);
    }
    printf("regras testadas: 0x%x\n", (unsigned)seen);
    pk_maingame_test_level(&mg, 1);
}

int main(int argc, char **argv)
{
    static PkIoStore ios, g;
    static PkSchema s;
    static PkScene sc;
    static PkChobi ch;
    static PkText txt;
    if (argc < 4 || pk_ios_open(&ios, argv[1]) != 0 || pk_ios_open(&g, argv[2]) != 0 || pk_schema_load(&s, argv[3], &g) != 0) return 1;
    pk_chobi_init(&ch, &s, &ios, &txt, NULL);
    pk_scene_add_level(&sc, &ios, &s, "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame", PK_SCENE_ALWAYS_LOADED);
    int h = pk_scene_find_class(&sc, "BP_GrassPlacementHandler");
    if (h < 0) return 1;
    pk_trophy_open("");
    float hp[3] = { sc.actors[h].m[12], sc.actors[h].m[13], sc.actors[h].m[14] };
    if (pk_glass_init(&gs, &ios, &s, hp, sc.actors[h].vec) != 0) return 1;
    mg.rng = 12345;
    if (pk_maingame_init(&mg, &s, &ios, &txt, &ch, &gs, NULL) != 0) return 1;
    setvbuf(stdout, NULL, _IONBF, 0);
    cards();
    rules();
    printf("conquistas:");
    for (int i = 1; i <= PK_TROPHIES; i++) if (pk_trophy_has(i)) printf(" %d", i);
    printf("\n");
    printf("trick_test: %d conferencias, %d falhas\n", g_ok, g_fail);
    return g_fail != 0;
}
