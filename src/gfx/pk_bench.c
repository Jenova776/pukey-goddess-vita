#include "pk_bench.h"

#include <string.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <vitaGL.h>

#include "pk_log.h"

PkBench g_bench;
const char *g_bench_report;

static void blog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void blog(const char *fmt, ...)
{
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    pk_logf("%s", b);
    FILE *f = g_bench_report ? fopen(g_bench_report, "a") : NULL;
    if (f) { fprintf(f, "%s\n", b); fclose(f); }
}

#define BUDGET_US 1200000u   /* por configuracao */
#define SKIP 3               /* quadros descartados na troca */

static const struct { const char *name; unsigned flags; int stages, clocks; } k_cfg[] = {
    { "960x544: tudo", 0, 0, 0 },
    { "960x544: por passe", 0, 1, 0 },
    { "960x544: sem desfoque", BF_NODOF, 0, 0 },
    { "960x544: visual do nivel 2", BF_LOOK2, 0, 0 },
    { "960x544: visual do nivel 3", BF_LOOK3, 0, 0 },
    { "960x544: visual do nivel 4", BF_LOOK4, 0, 0 },
    { "cena direto na tela", BF_NOPOST, 0, 0 },
    { "cena em 480x272", BF_NOPOST | BF_SMALL, 0, 0 },
    { "cena minima (sem malhas)", BF_NOPOST | BF_NOMESH, 0, 0 },
    { "720x408: tudo", BF_LOW, 0, 0 },
    { "720x408: por passe", BF_LOW, 1, 0 },
    { "720x408: visual do nivel 2", BF_LOW | BF_LOOK2, 0, 0 },
    { "720x408: visual do nivel 3", BF_LOW | BF_LOOK3, 0, 0 },
    { "720x408: visual do nivel 4", BF_LOW | BF_LOOK4, 0, 0 },
    { "720x408: com a cena fixa guardada", BF_LOW | BF_CACHE, 0, 0 },
    { "720x408: idem + quadro repetido", BF_LOW | BF_CACHE | BF_SAME, 0, 0 },
    { "720x408: idem + so o que mudou", BF_LOW | BF_CACHE | BF_SAME | BF_PART, 0, 0 },
    { "720x408: nivel 3 com tudo, como no jogo", BF_LOW | BF_CACHE | BF_SAME | BF_PART | BF_LOOK3, 0, 0 },
    { "720x408: sem visibilidade por celula", BF_LOW | BF_NOVIS, 0, 0 },
    { "720x408: interface sem recorte", BF_LOW | BF_UIFULL, 0, 0 },
};
#define NCFG ((int)(sizeof(k_cfg) / sizeof(k_cfg[0])))

static void clocks_log(const char *s)
{
    blog("[BENCH] clocks %s: arm %d, bus %d, gpu %d, xbar %d MHz", s, scePowerGetArmClockFrequency(),
            scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
}

static void setup(void)
{
    int c = g_bench.idx % NCFG;
    g_bench.flags = k_cfg[c].flags;
    g_bench.stages = k_cfg[c].stages;
    if (k_cfg[c].clocks && !g_bench.clocks) {
        int a = scePowerSetBusClockFrequency(222), b = scePowerSetGpuXbarClockFrequency(166);
        g_bench.clocks = 1;
        blog("[BENCH] set bus 0x%x, xbar 0x%x", (unsigned)a, (unsigned)b);
        clocks_log("depois");
    }
    g_bench.frames = -SKIP;
    g_bench.cpu = g_bench.gpu = g_bench.ui = 0;
    memset(g_bench.us, 0, sizeof(g_bench.us));
}

void pk_bench_start(void)
{
    memset(&g_bench, 0, sizeof(g_bench));
    g_bench.on = 1;
    clocks_log("atuais");
    blog("[BENCH] livre: vram %u KB, ram %u KB, phycont %u KB", (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10),
            (unsigned)(vglMemFree(VGL_MEM_RAM) >> 10), (unsigned)(vglMemFree(VGL_MEM_PHYCONT) >> 10));
    blog("[BENCH] colunas: desenho ate a GPU terminar (parte da CPU) | interface | desenhos, triangulos | quadros");
    setup();
}

int pk_bench_view(void) { return g_bench.on ? g_bench.idx / NCFG : 0; }

void pk_bench_mark(int stage)
{
    if (!g_bench.on || !g_bench.stages) return;
    glFinish();
    uint64_t t = sceKernelGetProcessTimeWide();
    if (g_bench.frames >= 0 && stage >= 0 && stage < PK_BENCH_STAGES) g_bench.us[stage] += (uint32_t)(t - g_bench.t);
    g_bench.t = t;
}

int pk_bench_frame(uint32_t cpu, uint32_t gpu, uint32_t ui, int draws, int tris)
{
    if (g_bench.frames++ < 0) { g_bench.start = sceKernelGetProcessTimeWide(); return 0; }
    g_bench.cpu += cpu;
    g_bench.gpu += gpu;
    g_bench.ui += ui;
    if (sceKernelGetProcessTimeWide() - g_bench.start < BUDGET_US) return 0;
    int n = g_bench.frames;
    float k = 1.0f / (1000.0f * (float)n);
    blog("[BENCH] vista %d %-36s %6.1f ms (%5.1f) | %5.1f | %d, %d | %d", pk_bench_view(), k_cfg[g_bench.idx % NCFG].name,
            (double)((float)g_bench.gpu * k), (double)((float)g_bench.cpu * k), (double)((float)g_bench.ui * k), draws, tris, n);
    if (g_bench.stages) {
        static const char *const nm[PK_BENCH_STAGES] = { "cena", "metade", "desfoque", "mascara", "brilho fino", "reducao",
            "gaussianas", "composicao", "embriaguez", "radial", "pulso", "comp event", "ampliacao", "nivel" };
        for (int i = 0; i < PK_BENCH_STAGES; i++)
            if (g_bench.us[i]) blog("[BENCH]     passe %-12s %6.2f ms", nm[i], (double)((float)g_bench.us[i] * k));
    }
    if (++g_bench.idx >= NCFG * 2) { g_bench.on = 0; blog("[BENCH] fim"); return 1; }
    setup();
    return 0;
}
