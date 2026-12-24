#include "pk_tour.h"

#include <stdio.h>
#include <string.h>

#include "pk_log.h"

#define WIN  "/Game/Bacchus/EventScript/Battle/CS_Battle_Win"
#define LOSE "/Game/Bacchus/EventScript/Battle/CS_Battle_Lose"
#define WARM 3.0f   /* s depois de o mundo abrir que nao contam (carga) */

static const PkTourSeg k_seg[] = {
    { "prologo", PK_TOUR_NEWGAME, 1, NULL, 130.0f },
    { "partida nivel 1", PK_TOUR_MATCH, 1, NULL, 120.0f },
    { "partida nivel 2", PK_TOUR_MATCH, 2, NULL, 120.0f },
    { "partida nivel 3", PK_TOUR_MATCH, 3, NULL, 120.0f },
    { "partida nivel 4", PK_TOUR_MATCH, 4, NULL, 120.0f },
    { "partida nivel 5 (desafio)", PK_TOUR_MATCH, 5, NULL, 120.0f },
    { "vitoria + busca nivel 1", PK_TOUR_SCRIPT, 1, WIN, 80.0f },
    { "vitoria + busca nivel 2", PK_TOUR_SCRIPT, 2, WIN, 80.0f },
    { "vitoria + busca nivel 3", PK_TOUR_SCRIPT, 3, WIN, 80.0f },
    { "vitoria + busca nivel 4", PK_TOUR_SCRIPT, 4, WIN, 80.0f },
    { "derrota + busca nivel 1", PK_TOUR_SCRIPT, 1, LOSE, 70.0f },
    { "derrota + busca nivel 3", PK_TOUR_SCRIPT, 3, LOSE, 70.0f },
};
#define NSEG ((int)(sizeof(k_seg) / sizeof(k_seg[0])))

static const char *const k_phase[PKT_PHASES] = {
    "quadrinhos", "garrafas", "cartas", "escolha do copo", "brinde e resultado", "compra e regras", "fim da rodada", "andando", "cenas e falas"
};

int pk_tour_count(void) { return NSEG; }
const PkTourSeg *pk_tour_seg(const PkTour *t) { return t->on && t->seg < NSEG ? &k_seg[t->seg] : NULL; }

/* no log e no relatorio */
static void out(PkTour *t, const char *s, const char *mode)
{
    pk_logf("[PASSEIO] %s", s);
    FILE *f = fopen(t->path, mode);
    if (!f) { pk_logf("[PASSEIO] nao abriu %s", t->path); return; }
    fprintf(f, "%s\n", s);
    fclose(f);
}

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

void pk_tour_begin(PkTour *t, const char *report, int percent, const char *info)
{
    char b[400];
    memset(t, 0, sizeof(*t));
    t->on = 1;
    t->percent = percent < 5 || percent > 1000 ? 100 : percent;
    snprintf(t->path, sizeof(t->path), "%s", report);
    clear(t);
    snprintf(b, sizeof(b), "PUKEY GODDESS VITA - relatorio de FPS (%s; %d trechos, duracao %d%%)", info, NSEG, t->percent);
    out(t, b, "w");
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
    return t->t >= WARM + s->secs * (float)t->percent * 0.01f;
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
        for (int i = 0; i < PKT_PHASES; i++) {
            if (t->n[i] < 10) continue;
            snprintf(b, sizeof(b), "   %-20s %5.1f FPS  maior %4u ms  %5.1f s", k_phase[i], t->n[i] * 1000.0 / t->ms[i], (unsigned)t->worst[i], t->ms[i] * 1e-3);
            out(t, b, "a");
        }
    }
    t->seg++;
    clear(t);
    if (t->seg >= NSEG) out(t, "\nfim dos trechos; a medicao detalhada ([BENCH]) segue no log.txt", "a");
}
