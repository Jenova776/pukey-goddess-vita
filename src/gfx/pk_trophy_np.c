#include "pk_trophy_np.h"

#include <psp2/common_dialog.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/np/common.h>
#include <psp2/sysmodule.h>
#include <string.h>
#include <vitaGL.h>

#include "pk_log.h"
#include "pk_trophy.h"

/* o VitaSDK tem as funcoes, mas nao o cabecalho; formatos como em loader/trophies.c do yoyoloader_vita (Rinnegatamante, MIT) */
typedef struct {
    int                  sdkVersion;
    SceCommonDialogParam commonParam;
    int                  context, options;
    uint8_t              reserved[128];
} SetupParam;
typedef struct { uint32_t bits[4]; } UnlockState;
int sceNpTrophyInit(void *opt);
int sceNpTrophyCreateContext(int *ctx, const SceNpCommunicationId *id, const void *signature, uint64_t options);
int sceNpTrophyDestroyContext(int ctx);
int sceNpTrophyCreateHandle(int *handle);
int sceNpTrophyDestroyHandle(int handle);
int sceNpTrophyUnlockTrophy(int ctx, int handle, int id, int *platinum);
int sceNpTrophyGetTrophyUnlockState(int ctx, int handle, UnlockState *state, uint32_t *count);
int sceNpTrophySetupDialogInit(SetupParam *p);
int sceNpTrophySetupDialogGetStatus(void);
int sceNpTrophySetupDialogAbort(void);
int sceNpTrophySetupDialogTerm(void);

#define COMM_ID "PUKE00001"   /* + _00 = a pasta em sce_sys/trophy */
/* existe so durante a abertura do conjunto: se ela travar o aparelho, a vez seguinte abre o jogo sem o troféu do sistema */
#define GUARD PK_DATA_DIR "/trophy_open"

static int g_ctx = -1, g_on, g_need;
static uint32_t g_have[4];
static SceUID g_sem = -1, g_mtx = -1, g_th = -1;
static int g_quit;

static void wake(void) { if (g_sem >= 0) sceKernelSignalSema(g_sem, 1); }

static void unlock_missing(void)
{
    for (int id = 1; id <= PK_TROPHIES; id++) {
        if (!pk_trophy_has(id) || (g_have[id >> 5] >> (id & 31) & 1u)) continue;
        int h = -1, plat = -1, r = sceNpTrophyCreateHandle(&h);
        if (r >= 0) {
            r = sceNpTrophyUnlockTrophy(g_ctx, h, id, &plat);
            sceNpTrophyDestroyHandle(h);
        }
        g_have[id >> 5] |= 1u << (id & 31);   /* recusado: so tenta de novo na proxima vez que o jogo abrir */
        if (r >= 0) pk_logf("[TROFEU] sistema: %d liberado%s", id, plat >= 0 ? " e platina" : "");
        else {
            pk_logf("[TROFEU] sistema recusou o %d: 0x%08X (aviso do port)", id, (unsigned)r);
            if (pk_trophy_date(id) > 1) pk_trophy_notice_push(id);
        }
    }
}

static void work(void)
{
    sceKernelLockMutex(g_mtx, 1, NULL);
    pk_trophy_store();
    if (g_on) unlock_missing();
    sceKernelUnlockMutex(g_mtx, 1);
}

static int worker(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    while (!__atomic_load_n(&g_quit, __ATOMIC_ACQUIRE)) {
        sceKernelWaitSema(g_sem, 1, NULL);
        work();
    }
    return 0;
}

static int new_context(void)
{
    static const uint8_t sig[160] = { 0xb9, 0xdd, 0xe1, 0x3b, 0x01, 0x00 };
    static SceNpCommunicationId id;
    memset(&id, 0, sizeof(id));
    memcpy(&id, COMM_ID, sizeof(COMM_ID) - 1);
    return sceNpTrophyCreateContext(&g_ctx, &id, sig, 0);
}

static int dialog_open(void)
{
    static SetupParam p;
    SceKernelFreeMemorySizeInfo m;
    memset(&m, 0, sizeof(m));
    m.size = sizeof(m);
    sceKernelGetFreeMemorySize(&m);
    memset(&p, 0, sizeof(p));
    _sceCommonDialogSetMagicNumber(&p.commonParam);
    p.sdkVersion = PSP2_SDK_VERSION;
    p.context = g_ctx;
    int r = sceNpTrophySetupDialogInit(&p);
    pk_logf("[TROFEU] janela de registro: 0x%08X; livre: RAM %d KB, CDRAM %d KB, phycont %d KB", (unsigned)r,
            (int)m.size_user >> 10, (int)m.size_cdram >> 10, (int)m.size_phycont >> 10);
    return r;
}

static int read_state(void)
{
    int h = -1;
    UnlockState us = { { 0 } };
    uint32_t n = 0;
    int r = sceNpTrophyCreateHandle(&h);
    if (r >= 0) {
        r = sceNpTrophyGetTrophyUnlockState(g_ctx, h, &us, &n);
        sceNpTrophyDestroyHandle(h);
    }
    if (r < 0) { pk_logf("[TROFEU] estado do conjunto: 0x%08X", (unsigned)r); return r; }
    memcpy(g_have, us.bits, sizeof(g_have));
    pk_logf("[TROFEU] conjunto do sistema aberto: %u trofeus no total, 0x%08X%08X liberados", (unsigned)n, (unsigned)g_have[1], (unsigned)g_have[0]);
    return 0;
}

/* espera a janela aberta terminar e le o que ja esta liberado */
static int dialog_finish(void)
{
    uint64_t t0 = sceKernelGetProcessTimeWide();
    int abort = 0;
    while (sceNpTrophySetupDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) {
        glClear(GL_COLOR_BUFFER_BIT);
        vglSwapBuffers(GL_TRUE);
        uint64_t dt = sceKernelGetProcessTimeWide() - t0;
        if (dt > 60000000 && !abort) { abort = 1; sceNpTrophySetupDialogAbort(); }
        if (dt > 70000000) break;
    }
    int r = sceNpTrophySetupDialogTerm();
    if (r < 0) pk_logf("[TROFEU] fechar a janela de registro: 0x%08X", (unsigned)r);
    if (abort) { pk_logf("[TROFEU] a janela de registro nao terminou em 60 s"); return -1; }
    return read_state();
}

static int module_open(void)
{
    SceIoStat st;
    if (sceIoGetstat("app0:sce_sys/trophy/" COMM_ID "_00/TROPHY.TRP", &st) < 0) pk_logf("[TROFEU] TROPHY.TRP nao esta visivel no pacote");
    int r = sceSysmoduleLoadModule(SCE_SYSMODULE_NP_TROPHY);
    if (r < 0) { pk_logf("[TROFEU] modulo do sistema: 0x%08X", (unsigned)r); return r; }
    r = sceNpTrophyInit(NULL);
    if (r < 0) { pk_logf("[TROFEU] sceNpTrophyInit: 0x%08X", (unsigned)r); return r; }
    r = new_context();
    if (r < 0) pk_logf("[TROFEU] sem o conjunto do sistema: 0x%08X (normal sem o plugin NoTrpDrm)", (unsigned)r);
    return r;
}

static void guard_set(void)
{
    SceUID fd = sceIoOpen(GUARD, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0) sceIoClose(fd);
}

int pk_trophy_np_check(void)
{
    SceIoStat st;
    if (sceIoGetstat(GUARD, &st) >= 0) {
        sceIoRemove(GUARD);
        pk_logf("[TROFEU] a abertura anterior parou no conjunto do sistema: desta vez sem ele");
        return 0;
    }
    guard_set();
    g_need = 0;
    if (module_open() >= 0) {
        g_on = read_state() == 0;
        g_need = !g_on;
    }
    if (!g_need) sceIoRemove(GUARD);
    return g_need;
}

void pk_trophy_np_open(void)
{
    if (!g_need) return;
    g_on = dialog_open() >= 0 && dialog_finish() == 0;
    sceIoRemove(GUARD);
}

void pk_trophy_np_start(void)
{
    if (g_on) for (int i = 1; i <= PK_TROPHIES; i++) if (g_have[i >> 5] >> (i & 31) & 1u) pk_trophy_import(i);
    g_mtx = sceKernelCreateMutex("pk_trophy", 0, 0, NULL);
    g_sem = sceKernelCreateSema("pk_trophy", 0, 0, 64, NULL);
    g_th = sceKernelCreateThread("pk_trophy", worker, 0x10000100, 0x8000, 0, 0, NULL);
    if (g_th < 0 || sceKernelStartThread(g_th, 0, NULL) < 0) { pk_logf("[TROFEU] sem thread: so grava ao sair"); g_on = 0; }
    pk_logf(g_on ? "[TROFEU] avisos pelo sistema" : "[TROFEU] avisos pelo proprio jogo");   /* lido pelo pk_proof: a abertura do conjunto e anterior ao teste */
    pk_trophy_set_hook(wake, g_on);
    wake();   /* registro novo e o que o sistema ainda nao tem (trofeus tirados do save) */
}

int pk_trophy_np_on(void) { return g_on; }

void pk_trophy_np_finish(void)
{
    if (g_mtx < 0) return;
    __atomic_store_n(&g_quit, 1, __ATOMIC_RELEASE);
    wake();
    work();   /* espera o que a thread estiver fazendo */
}
