#include "pk_hitch.h"

#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <string.h>

#include "pk_iostore.h"
#include "pk_log.h"

#define HITCH_US   60000u   /* quadro mais longo que isto vai para o log */
#define HITCH_MAX  150
#define NREAD      6

static SceUID   g_main = -1;
static uint64_t g_t, g_ph[PK_HP_COUNT], g_sum[PK_HP_COUNT], g_worst;
static uint32_t g_frames, g_logged;
static uint32_t g_nread, g_bytes;
static uint64_t g_read_us;
static struct { const PkIoStore *ios; uint32_t toc, us; } g_rd[NREAD];   /* as leituras mais demoradas do quadro */

uint64_t pk_hitch_now(void) { return sceKernelGetProcessTimeWide(); }

void pk_hitch_mark(PkHitchPhase p)
{
    uint64_t t = pk_hitch_now();
    if (g_main < 0) { g_main = sceKernelGetThreadId(); g_t = t; }
    g_ph[p] += t - g_t;
    g_t = t;
}

void pk_hitch_read(const void *ios, uint32_t toc, uint32_t bytes, uint64_t t0)
{
    if (sceKernelGetThreadId() != g_main) return;
    uint32_t us = (uint32_t)(pk_hitch_now() - t0);
    g_nread++;
    g_bytes += bytes;
    g_read_us += us;
    int k = 0;
    for (int i = 0; i < NREAD; i++) {
        if (g_rd[i].ios == ios && g_rd[i].toc == toc) { g_rd[i].us += us; return; }
        if (g_rd[i].us < g_rd[k].us) k = i;
    }
    if (us > g_rd[k].us) { g_rd[k].ios = (const PkIoStore *)ios; g_rd[k].toc = toc; g_rd[k].us = us; }
}

static const char *name_of(const PkIoStore *ios, uint32_t toc)
{
    for (uint32_t i = 0; i < ios->file_count; i++)
        if (ios->files[i].toc_index == toc) {
            const char *b = strrchr(ios->files[i].path, '/');
            return b ? b + 1 : ios->files[i].path;
        }
    return "?";
}

void pk_hitch_reset(void)
{
    memset(g_ph, 0, sizeof(g_ph));
    if (g_main >= 0) g_t = pk_hitch_now();
}

void pk_hitch_frame(void)
{
    uint64_t tot = 0;
    for (int i = 0; i < PK_HP_COUNT; i++) { tot += g_ph[i]; g_sum[i] += g_ph[i]; }
    g_frames++;
    if (tot > g_worst) g_worst = tot;
    if (tot > HITCH_US && g_logged < HITCH_MAX) {
        char s[512];
        int n = snprintf(s, sizeof(s), "[ENGASGO] %u ms: logica %u, video %u, mundo %u, UI %u, troca %u", (unsigned)(tot / 1000),
                         (unsigned)(g_ph[0] / 1000), (unsigned)(g_ph[1] / 1000), (unsigned)(g_ph[2] / 1000),
                         (unsigned)(g_ph[3] / 1000), (unsigned)(g_ph[4] / 1000));
        if (g_nread) n += snprintf(s + n, sizeof(s) - (size_t)n, "; %u leituras %u KB em %u ms:", (unsigned)g_nread,
                                   (unsigned)(g_bytes / 1024), (unsigned)(g_read_us / 1000));
        for (int i = 0; i < NREAD; i++)
            if (g_rd[i].us > 2000 && n < (int)sizeof(s) - 80)
                n += snprintf(s + n, sizeof(s) - (size_t)n, " %.48s %u", name_of(g_rd[i].ios, g_rd[i].toc), (unsigned)(g_rd[i].us / 1000));
        pk_logf("%s", s);
        if (++g_logged == HITCH_MAX) pk_logf("[ENGASGO] limite de linhas atingido: os proximos nao aparecem");
        g_t = pk_hitch_now();   /* a escrita do log nao conta no quadro seguinte */
    }
    memset(g_ph, 0, sizeof(g_ph));
    memset(g_rd, 0, sizeof(g_rd));
    g_nread = g_bytes = 0;
    g_read_us = 0;
}

void pk_hitch_perf(void)
{
    if (!g_frames) return;
    uint32_t a[PK_HP_COUNT];
    for (int i = 0; i < PK_HP_COUNT; i++) { a[i] = (uint32_t)(g_sum[i] / g_frames); g_sum[i] = 0; }
    pk_logf("[PERF] media em us: logica %u, video %u, mundo %u, UI %u, troca %u; pior quadro %u ms", (unsigned)a[0],
            (unsigned)a[1], (unsigned)a[2], (unsigned)a[3], (unsigned)a[4], (unsigned)(g_worst / 1000));
    g_frames = 0;
    g_worst = 0;
}
#else
typedef int pk_hitch_so_no_vita;
#endif
