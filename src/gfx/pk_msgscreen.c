#include "pk_msgscreen.h"

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <string.h>

#include "pk_log.h"

#define ACK PK_DATA_DIR "/aviso_aceito.txt"    /* assinatura do ultimo aviso aceito com X */

static SceUID g_block = -1;

/* a imagem do aviso so pode ser devolvida depois que a tela mostra outra coisa (sem isso a leitura da tela cai em memoria solta: queda no Vita3K) */
void pk_msgscreen_release(void)
{
    static int s_n;
    if (g_block < 0 || ++s_n < 10) return;
    sceKernelFreeMemBlock(g_block);
    g_block = -1;
}

static void quit_now(void)
{
    pk_log_flush();
    sceKernelExitProcess(0);
}

/* 1 = continuar */
static int run(const PkInstall *in, int auto_s)
{
    static const SceKernelMemBlockType types[2] = { SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE };
    void *fb = NULL;
    SceUID uid = -1;
    for (int i = 0; i < 2 && !fb; i++) {
        uid = sceKernelAllocMemBlock("pk_msg", types[i], 0x200000, NULL);
        if (uid >= 0) sceKernelGetMemBlockBase(uid, &fb);
    }
    if (!fb) { pk_logf("[INST] sem memoria para a tela de aviso (0x%08X)", (unsigned)uid); return !in->hard; }
    pk_install_draw(in, fb, 960);
    SceDisplayFrameBuf d;
    memset(&d, 0, sizeof(d));
    d.size = sizeof(d);
    d.base = fb;
    d.pitch = d.width = 960;
    d.height = 544;
    d.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    int r = sceDisplaySetFrameBuf(&d, SCE_DISPLAY_SETBUF_NEXTFRAME);
    if (r < 0) pk_logf("[INST] sceDisplaySetFrameBuf: 0x%08X", (unsigned)r);
    pk_log_flush();
    unsigned old = ~0u;   /* um botao ja apertado ao abrir nao conta */
    int go = -1;
    for (int f = 0; go < 0; f++) {
        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned p = pad.buttons & ~old;
        old = pad.buttons;
        if (f > 30 && (p & (SCE_CTRL_CIRCLE | SCE_CTRL_START))) go = 0;
        else if (f > 30 && (p & SCE_CTRL_CROSS)) go = !in->hard;
        else if (auto_s && f > auto_s * 60) go = !in->hard;
        sceDisplayWaitVblankStart();
    }
    g_block = uid;
    return go;
}

static void log_items(const PkInstall *in)
{
    static const char *const k[] = { "falta", "tamanho diferente", "erro de leitura", "estragado" };
    for (int i = 0; i < in->n; i++)
        pk_logf("[INST] %s: %s%s (tem %lld, esperado %lld, 0x%08X)", in->it[i].path, k[in->it[i].kind], in->it[i].hard ? ", obrigatorio" : "",
                (long long)in->it[i].have, (long long)in->it[i].want, in->it[i].err);
}

void pk_msgscreen_install(void)
{
    static PkInstall in;
    char fake[128] = "", ack[16] = "", sig[16];
    /* diagnostico: ux0:data/pukey/diag_falta com pedacos de caminho = finge que faltam; "+auto" responde X depois de 15 s */
    FILE *f = fopen(PK_DATA_DIR "/diag_falta", "rb");
    if (f) { fake[fread(fake, 1, sizeof(fake) - 1, f)] = 0; fclose(f); }
    pk_install_check(&in, PK_DATA_DIR, fake[0] ? fake : NULL);
    if (in.optional[0]) pk_logf("[INST] opcionais ausentes em conv/ (o jogo roda, mais lento ou mais simples):%s", in.optional);
    if (!in.n) return;
    log_items(&in);
    snprintf(sig, sizeof(sig), "%08x", (unsigned)in.sig);
    if (!in.hard) {
        f = fopen(ACK, "rb");
        if (f) { ack[fread(ack, 1, sizeof(ack) - 1, f)] = 0; fclose(f); }
        if (!strncmp(ack, sig, 8)) { pk_logf("[INST] aviso ja aceito antes: seguindo"); return; }
    }
    if (!run(&in, strstr(fake, "+auto") ? 15 : 0)) quit_now();
    pk_logf("[INST] seguindo mesmo assim");
    if (!fake[0] && (f = fopen(ACK, "wb"))) { fputs(sig, f); fclose(f); }
}

void pk_msgscreen_fatal(const char *path, int group)
{
    static PkInstall in;
    memset(&in, 0, sizeof(in));
    pk_install_add(&in, path, PK_INST_BAD, 1, group);
    log_items(&in);
    run(&in, 0);
    quit_now();
    for (;;) sceKernelDelayThread(1000000);
}
