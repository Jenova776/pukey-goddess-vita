/* Log em arquivo sem travar o jogo (ver pk_log.h). */
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <string.h>

#include "pk_log.h"
#include "pk_proof.h"

#define RING (128u * 1024u)
static char     g_ring[RING];
static unsigned g_head, g_tail;      /* bytes escritos / gravados (contadores livres) */
static SceUID   g_mtx = -1;          /* g_ring, g_head, g_tail */
static SceUID   g_io = -1;           /* um gravador por vez, para as linhas sairem em ordem */
static SceUID   g_sem = -1, g_th = -1;
/* Limite: o log.txt cheio (MAX_FILE) vira log_anterior.txt e um novo comeca; o 1o de uma sessao longa vira log_inicio.txt (abertura, versoes, avisos
 * que so saem uma vez). No maximo 3 arquivos de 1 MB. Ao abrir o jogo o log da sessao anterior tambem fica em log_anterior.txt. */
#define MAX_FILE (1024u * 1024u)
#define LOG_PREV  PK_DATA_DIR "/log_anterior.txt"
#define LOG_FIRST PK_DATA_DIR "/log_inicio.txt"
static unsigned g_size, g_turns;     /* protegidos por g_io */

static void rotate(const char *to)
{
    sceIoRemove(to);
    if (sceIoRename(PK_LOG_PATH, to) < 0) sceIoRemove(PK_LOG_PATH);
}

/* grava o que houver na fila; qualquer thread pode chamar */
static void drain(void)
{
    static char out[8192];           /* protegido por g_io */
    sceKernelLockMutex(g_io, 1, NULL);
    SceUID f = -1;
    for (;;) {
        sceKernelLockMutex(g_mtx, 1, NULL);
        unsigned n = g_head - g_tail, at = g_tail % RING;
        if (n > sizeof(out)) n = sizeof(out);
        if (n > RING - at) n = RING - at;
        memcpy(out, g_ring + at, n);
        g_tail += n;
        sceKernelUnlockMutex(g_mtx, 1);
        if (!n) break;
        if (f < 0) f = sceIoOpen(PK_LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
        if (f >= 0) sceIoWrite(f, out, n);
        if ((g_size += n) > MAX_FILE) {
            if (f >= 0) sceIoClose(f);
            f = -1;
            g_size = 0;
            rotate(g_turns++ ? LOG_PREV : LOG_FIRST);
        }
    }
    if (f >= 0) sceIoClose(f);       /* fecha a cada lote: numa queda o arquivo fica completo ate aqui */
    sceKernelUnlockMutex(g_io, 1);
}

static int log_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    for (;;) {
        sceKernelWaitSema(g_sem, 1, NULL);
        drain();
        sceKernelDelayThread(30000);   /* junta as linhas seguintes num lote */
    }
    return 0;
}

void pk_log_init(void)
{
    sceIoMkdir(PK_DATA_DIR, 0777);
    SceIoStat st;
    if (sceIoGetstat(PK_LOG_PATH, &st) >= 0) rotate(LOG_PREV);
    sceIoRemove(LOG_FIRST);
    g_mtx = sceKernelCreateMutex("pk_log", 0, 0, NULL);
    g_io = sceKernelCreateMutex("pk_log_io", 0, 0, NULL);
    g_sem = sceKernelCreateSema("pk_log", 0, 0, 1, NULL);
    g_th = sceKernelCreateThread("pk_log", log_thread, 0x10000100, 0x4000, 0, 0, NULL);
    if (g_th >= 0) sceKernelStartThread(g_th, 0, NULL);
}

void pk_log_flush(void) { drain(); }

void pk_logf(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 2) n = (int)sizeof(buf) - 2;
    sceClibPrintf("%s\n", buf);
    sceKernelLockMutex(g_mtx, 1, NULL);
    pk_proof_line(buf);              /* so faz algo no teste automatico */
    sceKernelUnlockMutex(g_mtx, 1);
    buf[n++] = '\n';
    for (;;) {
        sceKernelLockMutex(g_mtx, 1, NULL);
        int room = RING - (g_head - g_tail) >= (unsigned)n;
        if (room) {
            for (int i = 0; i < n; i++) g_ring[(g_head + (unsigned)i) % RING] = buf[i];
            g_head += (unsigned)n;
        }
        sceKernelUnlockMutex(g_mtx, 1);
        if (room) break;
        drain();                     /* fila cheia: grava aqui mesmo, nenhuma linha se perde */
    }
    if (g_th >= 0) sceKernelSignalSema(g_sem, 1);   /* ja sinalizado = erro ignorado */
    else drain();
}
