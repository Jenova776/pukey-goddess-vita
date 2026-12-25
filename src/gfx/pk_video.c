#include "pk_video.h"

#include <malloc.h>
#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>
#include <string.h>
#include <vitaGL.h>

#include "pk_avc.h"
#include "pk_log.h"

#define NUM_TEX 6   /* frames em voo: a GPU ainda pode estar lendo o anterior */

static SceAvPlayerHandle g_player;
static int               g_open, g_inited;
static GLuint            g_tex[NUM_TEX + 1];   /* a ultima e a do quadro guardado (pk_video_keep) */
static int               g_sync;
static SceGxmTexture    *g_gxm[NUM_TEX + 1];
static uint64_t          g_open_time;
static int               g_cur = -1;
static PkVideoFrame      g_last;
static int               g_hold;   /* no fim (sem loop) segura o ultimo quadro, como a MediaTexture da UE */
static SceUID            g_audio_thread = -1;
static volatile int      g_audio_quit;
static SceKernelLwMutexWork g_lock;   /* player aberto/fechado x thread de audio */
static int16_t           g_abuf[2][2048 * 2];

/* Frames e buffers do decodificador: o hardware (codec engine) so escreve em memoria fisicamente contigua e
 * exige o alinhamento pedido (ex. 1 MiB para o buffer de referencias). No Vita real memoria comum (pools do vitaGL)
 * ou memblock alinhado so a 256 KiB deixa o player inativo -> memblock proprio em CDRAM (cai para phycont) com
 * opt.alignment, mapeado na GPU. O Vita3K ignora tudo isso. */
#define GPU_ALIGN  0x40000u
#define MAX_BLOCKS 32
static struct { void *addr; SceUID uid; uint32_t size; } g_blk[MAX_BLOCKS];
static unsigned g_gpu_bytes, g_gpu_count;

/* Log dos callbacks: o AvPlayer os chama nas threads dele, onde o stdio do newlib (vsnprintf/fopen do pk_logf) corrompeu
 * a memoria de um printf da thread principal (queda no Vita3K em 2026-12-22, em _dtoa_r: ponteiro com o texto "[VID").
 * Aqui so sceClib + fila fixa; quem grava e a thread principal (cb_log_flush). */
#define CB_LOG_N 32
static char         g_cb_log[CB_LOG_N][192];
static volatile int g_cb_ready[CB_LOG_N];
static int          g_cb_head, g_cb_tail, g_cb_lost;

__attribute__((format(printf, 1, 2))) static void cb_logf(const char *fmt, ...)
{
    int i = __atomic_fetch_add(&g_cb_head, 1, __ATOMIC_RELAXED) & (CB_LOG_N - 1);
    if (__atomic_load_n(&g_cb_ready[i], __ATOMIC_ACQUIRE)) {   /* fila cheia: descarta esta mensagem (contada em g_cb_lost) */
        __atomic_fetch_add(&g_cb_lost, 1, __ATOMIC_RELAXED);
        __atomic_fetch_sub(&g_cb_head, 1, __ATOMIC_RELAXED);
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    sceClibVsnprintf(g_cb_log[i], sizeof(g_cb_log[i]), fmt, ap);
    va_end(ap);
    __atomic_store_n(&g_cb_ready[i], 1, __ATOMIC_RELEASE);
}

static void cb_log_flush(void)
{
    while (__atomic_load_n(&g_cb_ready[g_cb_tail], __ATOMIC_ACQUIRE)) {
        pk_logf("%s", g_cb_log[g_cb_tail]);
        __atomic_store_n(&g_cb_ready[g_cb_tail], 0, __ATOMIC_RELEASE);
        g_cb_tail = (g_cb_tail + 1) & (CB_LOG_N - 1);
    }
    int lost = __atomic_exchange_n(&g_cb_lost, 0, __ATOMIC_RELAXED);
    if (lost) pk_logf("[VIDEO] fila de log cheia: %d mensagem(ns) perdida(s)", lost);
}

static int blk_find(void *addr)
{
    for (int i = 0; i < MAX_BLOCKS; i++)
        if (g_blk[i].addr && g_blk[i].addr == addr) return i;
    return -1;
}

static void blk_release(int i)
{
    sceGxmUnmapMemory(g_blk[i].addr);
    sceKernelFreeMemBlock(g_blk[i].uid);
    g_gpu_bytes -= g_blk[i].size;
    g_gpu_count--;
    g_blk[i].addr = NULL;
}

static void *mem_alloc(void *p, uint32_t align, uint32_t size)
{
    (void)p;
    void *r = memalign(align, size);
    if (!r) cb_logf("[VIDEO] sem memoria de CPU (%u B, align %u)", size, align);
    return r;
}

static void mem_free(void *p, void *ptr)
{
    (void)p;
    int i = blk_find(ptr);
    if (i >= 0) { cb_logf("[VIDEO] deallocate (CPU) num bloco de GPU %p: liberando como GPU", ptr); blk_release(i); return; }
    free(ptr);
}

static void *gpu_alloc(void *p, uint32_t align, uint32_t size)
{
    (void)p;
    if (align < GPU_ALIGN) align = GPU_ALIGN;
    uint32_t sz = (size + align - 1) & ~(align - 1);
    int slot = -1;
    for (int i = 0; i < MAX_BLOCKS && slot < 0; i++) if (!g_blk[i].addr) slot = i;
    if (slot < 0) { cb_logf("[VIDEO] tabela de blocos de GPU cheia"); return NULL; }
    static const SceKernelMemBlockType types[2] = { SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                                     SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW };
    for (int t = 0; t < 2; t++) {
        SceKernelAllocMemBlockOpt opt;
        memset(&opt, 0, sizeof(opt));
        opt.size = sizeof(opt);
        opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
        opt.alignment = align;
        SceUID uid = sceKernelAllocMemBlock("pk_video_gpu", types[t], sz, &opt);
        if (uid < 0) {
            cb_logf("[VIDEO] memblock %s %u B align %u: 0x%08X", t ? "phycont" : "CDRAM", sz, align, (unsigned)uid);
            continue;
        }
        void *addr = NULL;
        sceKernelGetMemBlockBase(uid, &addr);
        int r = sceGxmMapMemory(addr, sz, (SceGxmMemoryAttribFlags)(SCE_GXM_MEMORY_ATTRIB_READ | SCE_GXM_MEMORY_ATTRIB_WRITE));
        if (r < 0) {
            cb_logf("[VIDEO] sceGxmMapMemory: 0x%08X", (unsigned)r);
            sceKernelFreeMemBlock(uid);
            continue;
        }
        if (((uintptr_t)addr & (align - 1)) != 0) cb_logf("[VIDEO] AVISO: %p nao alinhado a %u", addr, align);
        g_blk[slot].addr = addr;
        g_blk[slot].uid = uid;
        g_blk[slot].size = sz;
        g_gpu_bytes += sz;
        g_gpu_count++;
        cb_logf("[VIDEO] gpu_alloc %u B (pedido %u, align %u) em %s -> %p (total %u KB em %u blocos)", sz, size, align,
                t ? "phycont" : "CDRAM", addr, g_gpu_bytes / 1024, g_gpu_count);
        return addr;
    }
    cb_logf("[VIDEO] sem memoria de GPU para frame (%u B, align %u)", size, align);
    return NULL;
}

/* CDRAM tambem para o decodificador proprio: e onde o AvPlayer poe o dele no Vita real */
static void *avc_alloc(unsigned align, unsigned size) { return gpu_alloc(NULL, align, size); }

static void gpu_free(void *p, void *addr)
{
    (void)p;
    if (!addr) return;
    int i = blk_find(addr);
    if (i < 0) { cb_logf("[VIDEO] gpu_free: bloco %p desconhecido", addr); return; }
    blk_release(i);
}

static void avc_free(void *p) { gpu_free(NULL, p); }

/* o AvPlayer nem sempre devolve tudo (falha de inicializacao do decodificador): limpa depois do Close */
static void gpu_free_all(void)
{
    int n = 0;
    for (int i = 0; i < MAX_BLOCKS; i++) if (g_blk[i].addr) { blk_release(i); n++; }
    if (n) pk_logf("[VIDEO] %d bloco(s) de GPU nao devolvidos pelo AvPlayer: liberados", n);
}

static int audio_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    int port = -1, port_rate = 0, port_ch = 0, which = 0;
    while (!g_audio_quit) {
        SceAvPlayerFrameInfo fr;
        int got = 0;
        sceKernelLockLwMutex(&g_lock, 1, NULL);
        if (g_open && sceAvPlayerIsActive(g_player) && sceAvPlayerGetAudioData(g_player, &fr)) {
            got = 1;
            /* copia: o buffer do AvPlayer pode sumir num close enquanto a saida bloqueia */
            uint32_t n = fr.details.audio.size;
            if (n > sizeof(g_abuf[0])) n = sizeof(g_abuf[0]);
            memcpy(g_abuf[which], fr.pData, n);
            if (n < sizeof(g_abuf[0])) memset((uint8_t *)g_abuf[which] + n, 0, sizeof(g_abuf[0]) - n);
        }
        sceKernelUnlockLwMutex(&g_lock, 1);
        if (got) {
            int rate = (int)fr.details.audio.sampleRate, ch = fr.details.audio.channelCount;
            if (port < 0 || rate != port_rate || ch != port_ch) {
                if (port >= 0) sceAudioOutReleasePort(port);
                port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, 1024, rate,
                                           ch == 1 ? SCE_AUDIO_OUT_MODE_MONO : SCE_AUDIO_OUT_MODE_STEREO);
                port_rate = rate;
                port_ch = ch;
                cb_logf("[VIDEO] audio %d Hz %d ch, frame %u B, porta %d", rate, ch, fr.details.audio.size, port);
                if (port >= 0) {
                    int vol[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
                    sceAudioOutSetVolume(port, (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), vol);
                }
            }
            if (port >= 0) sceAudioOutOutput(port, g_abuf[which]);
            which ^= 1;
        } else {
            sceKernelDelayThread(1000);
        }
    }
    if (port >= 0) sceAudioOutReleasePort(port);
    return sceKernelExitDeleteThread(0);
}

/* As texturas de video apontam para um buffer proprio (preto) enquanto nao ha quadro: a ultima textura ligada no vitaGL
 * continua valendo para desenhos sem textura (retangulos), e com o buffer do AvPlayer ja liberado a GPU leria memoria
 * desmapeada (queda no Vita3K ao fechar o video em tela cheia). */
#define PARK_DIM 64
static uint8_t *g_park;
static int      g_kept;

static void park_textures(void)
{
    for (int i = 0; g_park && i < NUM_TEX + (g_kept ? 0 : 1); i++)   /* o guardado e do decodificador proprio, que segue vivo */
        sceGxmTextureInitLinear(g_gxm[i], g_park, SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC1, PARK_DIM, PARK_DIM, 0);
}

int pk_video_init(void)
{
    int r = sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER);
    if (r < 0) { pk_logf("[VIDEO] modulo AvPlayer: 0x%08X", (unsigned)r); return -1; }
    /* texturas cujo storage sera o frame do AvPlayer (o vitaGL nao e dono da memoria: nunca deletar) */
    glGenTextures(NUM_TEX + 1, g_tex);
    for (int i = 0; i < NUM_TEX + 1; i++) {
        glBindTexture(GL_TEXTURE_2D, g_tex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        g_gxm[i] = vglGetGxmTexture(GL_TEXTURE_2D);
        vglFree(vglGetTexDataPointer(GL_TEXTURE_2D));
    }
    g_park = vglMemalign(256, PARK_DIM * PARK_DIM * 3 / 2);
    if (!g_park) { pk_logf("[VIDEO] sem memoria para o buffer de espera"); return -3; }
    memset(g_park, 16, PARK_DIM * PARK_DIM);                              /* Y preto */
    memset(g_park + PARK_DIM * PARK_DIM, 128, PARK_DIM * PARK_DIM / 2);   /* UV neutro */
    park_textures();
    sceKernelCreateLwMutex(&g_lock, "pk_video", 0, 0, NULL);
    g_audio_quit = 0;
    g_audio_thread = sceKernelCreateThread("pk_video_audio", audio_thread, 64, 0x4000, 0, 0, NULL);
    if (g_audio_thread < 0) { pk_logf("[VIDEO] thread de audio: 0x%08X", (unsigned)g_audio_thread); return -2; }
    sceKernelStartThread(g_audio_thread, 0, NULL);
    g_inited = 1;
    return 0;
}

/* ---- clipes mudos pelo decodificador proprio (pk_avc.c); os dois nunca ficam abertos juntos ---- */
static int  g_avc_on;        /* o clipe atual vem do pk_avc */
static int  g_avc_bad;       /* o decodificador proprio nao serviu nesta execucao: so AvPlayer */
static int  g_loop;
static char g_path[256];
static const void *g_avc_buf;

/* fora da pasta Logo todos os videos do jogo sao mudos (volume maximo -91 dB, conferido nos 85) */
static int avc_wants(const char *path) { return !g_avc_bad && strstr(path, "/Movie/") && !strstr(path, "/Movie/Logo/"); }

static void avc_shutdown(void)
{
    if (!pk_avc_running()) return;
    glFinish();
    g_kept = 0;
    park_textures();
    memset(&g_last, 0, sizeof(g_last));
    g_avc_buf = NULL;
    g_avc_on = 0;
    pk_avc_stop();
    cb_log_flush();
}

static void show_frame(const void *data, int w, int h)
{
    g_cur = (g_cur + 1) % NUM_TEX;
    sceGxmTextureInitLinear(g_gxm[g_cur], data, SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC1, (unsigned)w, (unsigned)h, 0);
    sceGxmTextureSetMinFilter(g_gxm[g_cur], SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(g_gxm[g_cur], SCE_GXM_TEXTURE_FILTER_LINEAR);
    /* H.264 codifica em macroblocos de 16: 960x540 sai como 960x544 (4 linhas de padding embaixo).
     * Os videos convertidos sao 16:9 -> usa so a altura util. */
    int useful = w * 9 / 16;
    float v1 = (h > useful && h - useful < 16) ? (float)useful / (float)h : 1.0f;
    int show_h = v1 < 1.0f ? useful : h;
    if (g_last.w != w || g_last.h != show_h) pk_logf("[VIDEO] frame %dx%d (util %dx%d)", w, h, w, show_h);
    g_last.tex = g_tex[g_cur];
    g_last.w = w;
    g_last.h = show_h;
    g_last.u1 = 1.0f;
    g_last.v1 = v1;
}

int pk_video_keep(PkVideoFrame *f)
{
    if (!f) {
        if (g_kept) pk_avc_keep(0);
        g_kept = 0;
        return 0;
    }
    const void *p = g_avc_on && g_last.tex ? pk_avc_keep(1) : NULL;
    if (!p || p != g_avc_buf) {
        if (p) pk_avc_keep(0);
        return -1;
    }
    sceGxmTextureInitLinear(g_gxm[NUM_TEX], p, SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC1, PK_AVC_W, PK_AVC_H, 0);
    sceGxmTextureSetMinFilter(g_gxm[NUM_TEX], SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(g_gxm[NUM_TEX], SCE_GXM_TEXTURE_FILTER_LINEAR);
    g_kept = 1;
    *f = g_last;
    f->tex = g_tex[NUM_TEX];
    f->stale = 0;
    return 0;
}

static int avc_open(const char *path, int loop)
{
    pk_video_close();
    if (!pk_avc_running()) {
        int r = pk_avc_start(avc_alloc, avc_free, cb_logf);
        cb_log_flush();
        if (r != 0) {
            pk_logf("[VIDEO] decodificador proprio falhou (%d): AvPlayer", r);
            g_avc_bad = 1;
            return -1;
        }
    }
    pk_avc_play(path, loop);
    g_avc_on = 1;
    return 0;
}

int pk_video_open(const char *path, int loop)
{
    if (!g_inited) return -1;
    snprintf(g_path, sizeof(g_path), "%s", path);
    path = g_path;
    g_loop = loop;
    g_open_time = sceKernelGetProcessTimeWide();
    if (avc_wants(path) && avc_open(path, loop) == 0) {
        pk_logf("[VIDEO] tocando %s%s", path, loop ? " (loop)" : "");
        return 0;
    }
    pk_video_close();
    avc_shutdown();
    SceAvPlayerInitData init;
    memset(&init, 0, sizeof(init));
    init.memoryReplacement.allocate = mem_alloc;
    init.memoryReplacement.deallocate = mem_free;
    init.memoryReplacement.allocateTexture = gpu_alloc;
    init.memoryReplacement.deallocateTexture = gpu_free;
    init.basePriority = 0xA0;
    /* debugLevel != 0 derruba o Vita3K (access violation no host) */
    init.numOutputVideoFrameBuffers = 2;
    init.autoStart = 1;
    g_player = sceAvPlayerInit(&init);
    /* o handle pode ser um endereco com o bit 31 ligado: erro = 0 ou codigo 0x806Axxxx */
    if (g_player == 0 || ((unsigned)g_player & 0xFFFF0000u) == 0x806A0000u) {
        pk_logf("[VIDEO] sceAvPlayerInit: 0x%08X", (unsigned)g_player);
        return -2;
    }
    int r = sceAvPlayerAddSource(g_player, path);
    if (r < 0) {
        pk_logf("[VIDEO] AddSource %s: 0x%08X", path, (unsigned)r);
        sceAvPlayerClose(g_player);
        gpu_free_all();
        return -3;
    }
    sceAvPlayerSetLooping(g_player, loop ? 1 : 0);
    sceKernelLockLwMutex(&g_lock, 1, NULL);
    g_open = 1;
    sceKernelUnlockLwMutex(&g_lock, 1);
    g_cur = -1;
    memset(&g_last, 0, sizeof(g_last));
    g_open_time = sceKernelGetProcessTimeWide();
    pk_logf("[VIDEO] tocando %s%s", path, loop ? " (loop)" : "");
    return 0;
}

float pk_video_length(void) { return g_avc_on ? pk_avc_length() : 0.0f; }

static int avc_update(PkVideoFrame *out)
{
    const void *buf;
    int fresh, r = pk_avc_frame(&buf, &fresh);
    if (r < 0 || (!fresh && sceKernelGetProcessTimeWide() - g_open_time > 3000000)) {
        static int s_fail;
        static uint64_t s_redo;
        /* o decodificador parou no meio (ex.: volta da suspensao): refaz so ele e recomeca o clipe, uma vez a cada 10 s */
        if (r < 0 && !pk_avc_error_is_file() && sceKernelGetProcessTimeWide() - s_redo > 10000000) {
            s_redo = sceKernelGetProcessTimeWide();
            pk_logf("[VIDEO] decodificador proprio parou em %s: recriando", g_path);
            avc_shutdown();
            char again[256];
            memcpy(again, g_path, sizeof(again));
            pk_video_open(again, g_loop);
            *out = g_last;
            return 1;
        }
        pk_logf("[VIDEO] decodificador proprio: %s em %s: AvPlayer", r < 0 ? "erro" : "sem quadro em 3 s", g_path);
        if (r >= 0 || (!pk_avc_error_is_file() && ++s_fail >= 3)) g_avc_bad = 1;
        int bad = g_avc_bad;
        g_avc_bad = 1;   /* este clipe vai pelo AvPlayer */
        char path[256];
        memcpy(path, g_path, sizeof(path));
        pk_video_open(path, g_loop);
        g_avc_bad = bad;
        *out = g_last;
        return 1;
    }
    if (buf && buf != g_avc_buf) { show_frame(buf, PK_AVC_W, PK_AVC_H); g_avc_buf = buf; }
    *out = g_last;
    out->stale = !fresh;
    out->frame = pk_avc_index();
    if (r == 0 && !g_hold) { pk_video_close(); memset(out, 0, sizeof(*out)); }
    return r;
}

static int player_update(PkVideoFrame *out);

int pk_video_update(PkVideoFrame *out)
{
    cb_log_flush();
    if (g_avc_on) return avc_update(out);
    int r = player_update(out);
    out->frame = -1;
    return r;
}

static int player_update(PkVideoFrame *out)
{
    if (!g_open) { memset(out, 0, sizeof(*out)); return 0; }
    static int s_was_active = -1;
    int active = sceAvPlayerIsActive(g_player) ? 1 : 0;
    if (active != s_was_active) {
        pk_logf("[VIDEO] ativo=%d em %u ms (gpu %u KB em %u blocos)", active,
                (unsigned)((sceKernelGetProcessTimeWide() - g_open_time) / 1000), g_gpu_bytes / 1024, g_gpu_count);
        s_was_active = active;
    }
    if (!active) {
        /* No Vita real o player fica "inativo" logo depois de abrir, enquanto le o arquivo: antes do 1o quadro
         * isso so conta como fim depois de 5 s (fechar na hora fazia a Fam nunca aparecer). */
        uint64_t dt = sceKernelGetProcessTimeWide() - g_open_time;
        if (!g_last.tex && dt < 5000000) { *out = g_last; return 1; }
        if (g_hold && g_last.tex) {
            /* os buffers do AvPlayer so sao liberados no Close: o ultimo quadro continua valido */
            static uint64_t s_logged;
            if (s_logged != g_open_time) {
                pk_logf("[VIDEO] fim em %u ms: segurando o ultimo quadro", (unsigned)(dt / 1000));
                s_logged = g_open_time;
            }
            *out = g_last;
            return 0;
        }
        pk_logf("[VIDEO] player inativo (%s, %u ms depois de abrir): fechando", g_last.tex ? "fim" : "sem nenhum quadro",
                (unsigned)(dt / 1000));
        pk_video_close();
        memset(out, 0, sizeof(*out));
        return 0;
    }
    SceAvPlayerFrameInfo fr;
    /* O AvPlayer tem so 2 buffers de saida: pedir o proximo quadro devolve o anterior ao decodificador, que
     * pode reescreve-lo enquanto a GPU ainda desenha com ele (linha de "tearing" no video). Com sync, espera
     * a GPU terminar o quadro anterior antes. */
    if (g_sync) glFinish();
    if (sceAvPlayerGetVideoData(g_player, &fr)) {
        show_frame(fr.pData, (int)fr.details.video.width, (int)fr.details.video.height);
    }
    *out = g_last;
    return 1;
}

void pk_video_close(void)
{
    g_avc_on = 0;   /* o decodificador e o ultimo quadro ficam: o proximo clipe entra por cima deles */
    if (!g_open) return;
    /* os frames vao ser liberados: a GPU nao pode mais le-los */
    glFinish();
    park_textures();
    memset(&g_last, 0, sizeof(g_last));
    sceKernelLockLwMutex(&g_lock, 1, NULL);
    g_open = 0;
    sceAvPlayerStop(g_player);
    sceAvPlayerClose(g_player);
    gpu_free_all();
    sceKernelUnlockLwMutex(&g_lock, 1);
    cb_log_flush();
    pk_logf("[VIDEO] fechado");
}

void pk_video_pause(int on)
{
    if (!g_open) return;
    if (on) sceAvPlayerPause(g_player);
    else sceAvPlayerResume(g_player);
}

void pk_video_set_sync(int on) { g_sync = on; }

void pk_video_set_hold_last(int on) { g_hold = on; }
