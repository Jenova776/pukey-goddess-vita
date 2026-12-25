#include "pk_tour.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_proof.h"
#if defined(__vita__)
#include "pk_log.h"
#define T_LOG(...) pk_logf(__VA_ARGS__)
#else
#define T_LOG(...) ((void)0)
#endif

#define WIN  "/Game/Bacchus/EventScript/Battle/CS_Battle_Win"
#define LOSE "/Game/Bacchus/EventScript/Battle/CS_Battle_Lose"
#define EV   "/Game/Bacchus/EventScript/Event/"
#define WARM 3.0f   /* s depois de o mundo abrir que nao contam (carga) */

static const PkTourSeg k_seg[] = {
    { "prologo", PK_TOUR_NEWGAME, 1, NULL, 130.0f, 0 },
    { "partida nivel 1", PK_TOUR_MATCH, 1, NULL, 120.0f, 0 },
    { "partida nivel 2", PK_TOUR_MATCH, 2, NULL, 120.0f, 0 },
    { "partida nivel 3", PK_TOUR_MATCH, 3, NULL, 120.0f, 0 },
    { "partida nivel 4", PK_TOUR_MATCH, 4, NULL, 120.0f, 0 },
    { "partida nivel 5 (desafio)", PK_TOUR_MATCH, 5, NULL, 120.0f, 0 },
    { "vitoria + busca nivel 1", PK_TOUR_SCRIPT, 1, WIN, 80.0f, 0 },
    { "vitoria + busca nivel 2", PK_TOUR_SCRIPT, 2, WIN, 80.0f, 0 },
    { "vitoria + busca nivel 3", PK_TOUR_SCRIPT, 3, WIN, 80.0f, 0 },
    { "vitoria + busca nivel 4", PK_TOUR_SCRIPT, 4, WIN, 80.0f, 0 },
    { "derrota + busca nivel 1", PK_TOUR_SCRIPT, 1, LOSE, 70.0f, 0 },
    { "derrota + busca nivel 3", PK_TOUR_SCRIPT, 3, LOSE, 70.0f, 0 },
    /* conferencia de recursos: nao entram na comparacao com relatorios antigos */
    { "titulo, menu de pausa e idioma", PK_TOUR_MATCH, 1, NULL, 170.0f, PK_TF_MENU },
    { "cartas de truque e regra da Fam", PK_TOUR_MATCH, 3, NULL, 130.0f, PK_TF_CARDS },
    { "portas, save e aviso", PK_TOUR_MATCH, 1, NULL, 25.0f, PK_TF_DOOR | PK_TF_SEARCH },
    { "porta com a chave de ouro", PK_TOUR_MATCH, 1, NULL, 25.0f, PK_TF_DOOR | PK_TF_KEY | PK_TF_SEARCH },
    { "quarto da Fam", PK_TOUR_MATCH, 1, NULL, 70.0f, PK_TF_ROOM | PK_TF_SEARCH },
    { "evento 110 (chaves)", PK_TOUR_SCRIPT, 4, EV "EVENT_110/CS_EVENT_110_00", 60.0f, 0 },
    { "evento 230 (copos)", PK_TOUR_SCRIPT, 4, EV "EVENT_230/CS_EVENT_230_00", 60.0f, 0 },
    { "final 9 (chuvisco)", PK_TOUR_SCRIPT, 1, EV "EVENT_END09/CS_EVENT_END09_00", 90.0f, 0 },
    { "almas: truque, comum e chave de prata", PK_TOUR_MATCH, 1, NULL, 170.0f, PK_TF_SEARCH | PK_TF_SOUL },
    { "botoes de ajuda (?) e bonus da bebida", PK_TOUR_MATCH, 3, NULL, 60.0f, PK_TF_HELP | PK_TF_CARDS },
    { "final 10 (creditos)", PK_TOUR_SCRIPT, 1, EV "EVENT_END10/CS_EVENT_END10_00", 130.0f, 0 },
};
#define NSEG ((int)(sizeof(k_seg) / sizeof(k_seg[0])))

static const char *const k_phase[PKT_PHASES] = {
    "quadrinhos", "garrafas", "cartas", "escolha do copo", "brinde e resultado", "compra e regras", "fim da rodada", "andando", "cenas e falas"
};

int pk_tour_count(void) { return NSEG; }
const PkTourSeg *pk_tour_seg(const PkTour *t) { return t->on && t->pass < t->npass && t->seg < NSEG ? &k_seg[t->seg] : NULL; }
const char *pk_tour_res(int pass) { return pass ? "960x544" : "720x408"; }

/* no log e no relatorio */
static void out(PkTour *t, const char *s, const char *mode)
{
    T_LOG("[PASSEIO] %s", s);
    FILE *f = fopen(t->path, mode);
    if (!f) { T_LOG("[PASSEIO] nao abriu %s", t->path); return; }
    fprintf(f, "%s\n", s);
    fclose(f);
}
void pk_tour_out(PkTour *t, const char *s) { out(t, s, "a"); }

static void clear(PkTour *t)
{
    memset(t->n, 0, sizeof(t->n));
    memset(t->ms, 0, sizeof(t->ms));
    memset(t->worst, 0, sizeof(t->worst));
    memset(t->hist, 0, sizeof(t->hist));
    t->hitches = 0;
    t->t = 0.0f;
    t->prev = 0;
    t->entered = 0;
    t->gen++;
}

static void pass_begin(PkTour *t)
{
    char b[96];
    t->seg = t->first;
    pk_proof_pass(t->pass);
    snprintf(b, sizeof(b), "\n===== PASSADA %d de %d: cena em %s =====", t->pass + 1, t->npass, pk_tour_res(t->pass));
    out(t, b, "a");
}

void pk_tour_begin(PkTour *t, const char *report, const char *opt)
{
    char b[400];
    int percent = atoi(opt), a = 0, z = 0;
    const char *so = strstr(opt, "so=");
    memset(t, 0, sizeof(*t));
    t->on = 1;
    t->npass = strstr(opt, "uma") ? 1 : PK_TOUR_PASSES;
    t->last = NSEG - 1;
    if (so) {
        int n = sscanf(so + 3, "%d-%d", &a, &z);
        if (n == 1) z = a;
        if (n >= 1 && a >= 1 && a <= z && z <= NSEG) { t->first = a - 1; t->last = z - 1; }
    }
    t->percent = percent < 5 || percent > 1000 ? 100 : percent;
    snprintf(t->path, sizeof(t->path), "%s", report);
    clear(t);
    pk_proof_start();
    snprintf(b, sizeof(b), "PUKEY GODDESS VITA - teste automatico (trechos %d a %d de %d, duracao %d%%, %s)", t->first + 1, t->last + 1, NSEG, t->percent,
             t->npass > 1 ? "nas duas resolucoes" : "so em 720x408");
    out(t, b, "w");
    pass_begin(t);
}

void pk_tour_tables(PkTour *t, const char *why)
{
    char b[160];
    int passes = t->npass > 1 && t->pass > 0 ? 2 : 1;
    snprintf(b, sizeof(b), "\n===== RESULTADO (%s) =====\n%-34s %9s %9s", why, "FPS medio", "720x408", passes > 1 ? "960x544" : "");
    out(t, b, "a");
    for (int i = t->first; i <= t->last; i++) {
        char c[2][12] = { "-", "" };
        if (passes > 1) strcpy(c[1], "-");
        for (int p = 0; p < 2; p++) if (t->fps[p][i] > 0.0f) snprintf(c[p], sizeof(c[p]), "%.1f", (double)t->fps[p][i]);
        snprintf(b, sizeof(b), "%-34s %9s %9s", k_seg[i].name, c[0], c[1]);
        out(t, b, "a");
    }
    FILE *f = fopen(t->path, "a");
    if (!f) { T_LOG("[PASSEIO] nao abriu %s", t->path); return; }
    int bad = pk_proof_report(f, passes);
    (void)bad;
    fclose(f);
    T_LOG("[PASSEIO] recursos: %d de %d OK (tabela no relatorio_fps.txt)", pk_proof_count() - bad, pk_proof_count());
    for (int i = 0; i < pk_proof_count(); i++)
        for (int p = 0; p < passes; p++) {
            int st = pk_proof_state(i, p);
            if (st == PK_PF_BAD || st == PK_PF_NOTSEEN) T_LOG("[PASSEIO] %s em %s: %s", st == PK_PF_BAD ? "FALHOU" : "nao visto", pk_tour_res(p), pk_proof_name(i, NULL));
        }
}

void pk_tour_enter(PkTour *t) { t->entered = 1; t->t = 0.0f; t->prev = 0; }

int pk_tour_frame(PkTour *t, uint64_t now, int phase)
{
    const PkTourSeg *s = pk_tour_seg(t);
    if (!s || !t->entered) return 0;
    uint64_t us = t->prev ? now - t->prev : 0;
    t->prev = now;
    if (!us) return 0;
    t->t += (float)us * 1e-6f;
    if (t->t > WARM && phase >= 0 && phase < PKT_PHASES) {
        uint32_t ms = (uint32_t)((us + 500) / 1000);
        t->n[phase]++;
        t->ms[phase] += (double)us * 1e-3;
        if (ms > t->worst[phase]) t->worst[phase] = ms;
        t->hist[ms < 199 ? ms : 199]++;
        if (ms > 100) t->hitches++;
    }
    return t->t >= WARM + s->secs * (float)(s->flags && t->percent < 100 ? 100 : t->percent) * 0.01f   /* roteiro fixo: nao encurta */;
}

void pk_tour_next(PkTour *t, const char *why)
{
    const PkTourSeg *s = pk_tour_seg(t);
    if (!s) return;
    char b[400];
    uint32_t n = 0, w = 0, f60 = 0, f30 = 0, acc = 0;
    double ms = 0.0;
    for (int i = 0; i < PKT_PHASES; i++) {
        n += t->n[i];
        ms += t->ms[i];
        if (t->worst[i] > w) w = t->worst[i];
    }
    if (!n) {
        snprintf(b, sizeof(b), "\n%s: sem quadros medidos (%s)", s->name, why);
        out(t, b, "a");
    } else {
        int p1 = 199;   /* 1% dos quadros demora isto ou mais */
        for (int i = 0; i < 200; i++) {
            if (i <= 18) f60 += t->hist[i];   /* um vblank */
            if (i <= 35) f30 += t->hist[i];   /* ate dois */
        }
        for (; p1 > 0 && (acc += t->hist[p1]) * 100u < n; p1--) { }
        snprintf(b, sizeof(b), "\n%s: %.1f FPS | a 60: %u%% dos quadros, a 30 ou mais: %u%% | 1%% pior %d ms | maior %u ms | travadas > 100 ms: %u | %.0f s (%s)",
                 s->name, n * 1000.0 / ms, (unsigned)(f60 * 100u / n), (unsigned)(f30 * 100u / n), p1, (unsigned)w, (unsigned)t->hitches, ms * 1e-3, why);
        out(t, b, "a");
        t->fps[t->pass][t->seg] = (float)(n * 1000.0 / ms);
        for (int i = 0; i < PKT_PHASES; i++) {
            if (t->n[i] < 10) continue;
            snprintf(b, sizeof(b), "   %-20s %5.1f FPS  maior %4u ms  %5.1f s", k_phase[i], t->n[i] * 1000.0 / t->ms[i], (unsigned)t->worst[i], t->ms[i] * 1e-3);
            out(t, b, "a");
        }
    }
    if (t->note[0]) out(t, t->note, "a");
    t->note[0] = 0;
    t->seg++;
    clear(t);
    if (t->seg <= t->last) return;
    if (++t->pass < t->npass) { pass_begin(t); return; }
    t->pass = t->npass;
    pk_tour_tables(t, "teste completo");
    pk_proof_stop();
    if (t->npass > 1) out(t, "\nfim dos trechos; a medicao detalhada por efeito segue abaixo e no log.txt ([BENCH])", "a");
}
