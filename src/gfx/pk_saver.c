#include "pk_saver.h"

#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <string.h>

#include "pk_log.h"

#define SLOTS 2     /* save normal e do Modo Desafio */
static struct { PkSave sv; char path[128]; int pending; } g_slot[SLOTS];
static SceUID g_mtx = -1, g_io = -1, g_sem = -1, g_th = -1;
static int g_err, g_done;

/* grava o que estiver pendente; qualquer thread. g_io fica preso durante a gravacao: e o que pk_saver_wait espera */
static void drain(void)
{
    static PkSave sv;       /* protegidos por g_io */
    static char path[128];
    sceKernelLockMutex(g_io, 1, NULL);
    for (int i = 0; i < SLOTS; i++) {
        sceKernelLockMutex(g_mtx, 1, NULL);
        int go = g_slot[i].pending;
        if (go) {
            sv = g_slot[i].sv;
            memcpy(path, g_slot[i].path, sizeof(path));
            g_slot[i].pending = 0;
        }
        sceKernelUnlockMutex(g_mtx, 1);
        if (!go) continue;
        int r = pk_save_write(&sv, path);
        if (r == 0) { pk_logf("[SAVE] %s no cartao", path); __atomic_add_fetch(&g_done, 1, __ATOMIC_RELEASE); }
        else {
            pk_logf("[SAVE] ERRO %d ao gravar %s (cartao cheio ou com defeito?): o save anterior continua", r, path);
            __atomic_store_n(&g_err, r, __ATOMIC_RELEASE);
        }
    }
    sceKernelUnlockMutex(g_io, 1);
}

static int worker(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    for (;;) {
        sceKernelWaitSema(g_sem, 1, NULL);
        drain();
    }
    return 0;
}

static void start(void)
{
    if (g_mtx >= 0) return;
    g_mtx = sceKernelCreateMutex("pk_saver", 0, 0, NULL);
    g_io = sceKernelCreateMutex("pk_saver_io", 0, 0, NULL);
    g_sem = sceKernelCreateSema("pk_saver", 0, 0, 1, NULL);
    g_th = sceKernelCreateThread("pk_saver", worker, 0x10000100, 0x8000, 0, 0, NULL);
    if (g_th >= 0) sceKernelStartThread(g_th, 0, NULL);
}

void pk_saver_write(const PkSave *sv, const char *path)
{
    start();
    sceKernelLockMutex(g_mtx, 1, NULL);
    int s = -1;
    for (int i = 0; i < SLOTS; i++) if (g_slot[i].pending && !strcmp(g_slot[i].path, path)) s = i;
    for (int i = 0; i < SLOTS && s < 0; i++) if (!g_slot[i].pending) s = i;
    if (s >= 0) {
        g_slot[s].sv = *sv;
        snprintf(g_slot[s].path, sizeof(g_slot[s].path), "%s", path);
        g_slot[s].pending = 1;
    }
    sceKernelUnlockMutex(g_mtx, 1);
    if (s < 0) pk_logf("[SAVE] ERRO: fila cheia (%s)", path);   /* so ha 2 arquivos de save: nao acontece */
    if (g_th < 0 || sceKernelSignalSema(g_sem, 1) < 0) { if (g_th < 0) drain(); }   /* semaforo ja sinalizado = a thread ainda vai passar */
}

void pk_saver_wait(void) { if (g_mtx >= 0) drain(); }

int pk_saver_error(void) { return __atomic_exchange_n(&g_err, 0, __ATOMIC_ACQ_REL); }

int pk_saver_done(void) { return __atomic_load_n(&g_done, __ATOMIC_ACQUIRE); }
