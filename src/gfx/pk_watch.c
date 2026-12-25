#include "pk_watch.h"

#include <psp2/kernel/threadmgr.h>

#include "pk_log.h"

const char *volatile g_pk_at = "inicio";
static volatile unsigned g_beat;
static volatile int g_quit;
static SceUID g_th = -1;

static int watch(SceSize args, void *argp)
{
    (void)args; (void)argp;
    unsigned last = g_beat;
    int still = 0;
    while (!g_quit) {
        sceKernelDelayThread(1000000);
        if (g_beat != last) { last = g_beat; still = 0; continue; }
        still++;
        if (still == 15 || still == 20 || still == 60) {
            pk_logf("[TRAVOU] quadro %u parado ha %d s em: %s", last, still, g_pk_at);
            pk_log_flush();
        }
    }
    return 0;
}

void pk_watch_beat(void)
{
    g_beat++;
    if (g_th >= 0) return;
    g_th = sceKernelCreateThread("pk_watch", watch, 0x40, 0x4000, 0, 0, NULL);   /* prioridade maior que a principal: roda mesmo num laco infinito */
    if (g_th >= 0) sceKernelStartThread(g_th, 0, NULL);
    else g_th = 0x7FFFFFFF;
}

void pk_watch_stop(void) { g_quit = 1; }
