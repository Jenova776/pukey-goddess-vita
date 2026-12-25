#include "pk_avc.h"

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>
#include <psp2/videodec.h>
#include <stdlib.h>
#include <string.h>

#include "pk_file.h"
#include "pk_mp4.h"

#define REFS      4          /* os clipes convertidos usam 2 */
#define MAX_FILE  (5 << 20)  /* arquivo inteiro na RAM */
#define HOLD_CALLS 4         /* quadros de jogo ate a GPU soltar um buffer que saiu da tela */

enum { B_FREE, B_READY, B_SHOWN, B_RETIRED, B_KEPT };
typedef struct { uint8_t *mem; int st, gen, last, age, idx; unsigned seq; } Buf;   /* idx = quadro dentro do clipe */

static struct {
    int run, lib, dec;               /* o que ja foi criado (para desfazer) */
    volatile int quit;
    SceUID th;
    SceKernelLwMutexWork mx;
    SceAvcdecCtrl ctl;
    void *frames;
    Buf b[PK_AVC_NBUF];
    PkAvcFree ffree;
    PkAvcLog log;
    /* pedido (thread principal) */
    char path[256];
    int loop, gen, err_gen, err_file, end_gen;   /* err_gen/end_gen = geracao que falhou / que ja saiu inteira do decodificador */
    float frame_s;                     /* do clipe da geracao rdy_gen */
    float len_s;                       /* idem, clipe inteiro */
    int rdy_gen;
    /* exibicao */
    int cur, shown_gen;
    int keep;                          /* quadro preso por pk_avc_keep; -1 = nenhum */
    uint64_t next_us;
    unsigned seq;
    uint64_t t_play;
} g;

static void lock(void)   { sceKernelLockLwMutex(&g.mx, 1, NULL); }
static void unlock(void) { sceKernelUnlockLwMutex(&g.mx, 1); }

static int load_clip(const char *path, PkMp4 *m)
{
    PkFile *f = pk_file_open(path);
    if (!f) return -1;
    int64_t n = pk_file_size(f);
    uint8_t *d = n > 0 && n <= MAX_FILE ? malloc((size_t)n) : NULL;
    int r = !d ? -2 : pk_file_read_at(f, 0, d, (size_t)n) != 0 ? -3 : 0;
    pk_file_close(f);
    if (r == 0 && (r = pk_mp4_parse(m, d, (size_t)n)) != 0) r -= 100;
    free(d);
    if (r == 0 && (m->w != PK_AVC_W || m->h != PK_AVC_H || m->refs > REFS || m->reorder)) {
        g.log("[AVC] %s: %dx%d refs %d%s nao serve (convertido por versao antiga?)", path, m->w, m->h, m->refs,
              m->reorder ? " com quadros B" : "");
        pk_mp4_free(m);
        r = -4;
    }
    return r;
}

/* um quadro (ou o esvaziamento, es = NULL) para dentro de mem; 1 = saiu imagem, 0 = nao, < 0 erro */
static int decode(uint8_t *mem, uint8_t *es, uint32_t size)
{
    SceAvcdecAu au;
    SceAvcdecPicture pic, *pp = &pic;
    SceAvcdecArrayPicture arr;
    memset(&au, 0, sizeof(au));
    memset(&pic, 0, sizeof(pic));
    memset(&arr, 0, sizeof(arr));
    arr.numOfElm = 1;
    arr.pPicture = &pp;
    pic.size = sizeof(pic);
    pic.frame.pixelType = SCE_AVCDEC_PIXELFORMAT_YUV420_PACKED_RASTER;
    pic.frame.framePitch = pic.frame.frameWidth = pic.frame.horizontalSize = PK_AVC_W;
    pic.frame.frameHeight = pic.frame.verticalSize = PK_AVC_H;
    pic.frame.pPicture[0] = mem;
    pic.frame.pPicture[1] = mem + PK_AVC_W * PK_AVC_H;
    int r;
    if (es) {
        au.es.pBuf = es;
        au.es.size = size;
        au.pts.upper = au.pts.lower = au.dts.upper = au.dts.lower = 0xFFFFFFFFu;
        r = sceAvcdecDecode(&g.ctl, &au, &arr);
    } else {
        r = sceAvcdecDecodeStop(&g.ctl, &arr);
    }
    return r < 0 ? r : arr.numOfOutput > 0;
}

static int worker(SceSize args, void *argp)
{
    (void)args; (void)argp;
    PkMp4 m;
    memset(&m, 0, sizeof(m));
    char path[256];
    int gen = 0, loop = 0, next = 0, in = 0, out = 0, flushed = 1;
    while (!g.quit) {
        int slot = -1, changed = 0;
        lock();
        if (g.gen != gen) {
            changed = 1;
            gen = g.gen;
            loop = g.loop;
            memcpy(path, g.path, sizeof(path));
            for (int i = 0; i < PK_AVC_NBUF; i++) if (g.b[i].st == B_READY) g.b[i].st = B_FREE;
        }
        for (int i = 0; i < PK_AVC_NBUF && slot < 0; i++) if (g.b[i].st == B_FREE) slot = i;
        unlock();
        if (changed) {
            if (slot >= 0 && out < in) decode(g.b[slot].mem, NULL, 0);   /* o que sobrou do clipe anterior */
            in = out = next = flushed = 0;
            pk_mp4_free(&m);
            uint64_t t0 = sceKernelGetProcessTimeWide();
            int r = load_clip(path, &m);
            unsigned ms = (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000);
            if (r != 0) g.log("[AVC] %s: erro %d", path, r);
            else if (ms > 30) g.log("[AVC] leitura do clipe em %u ms", ms);
            lock();
            if (r != 0) { g.err_gen = gen; g.err_file = 1; }
            else { g.len_s = (float)m.n * (m.frame_s > 0.0f ? m.frame_s : 1.0f / 24.0f); g.frame_s = m.frame_s > 0.0f ? m.frame_s : 1.0f / 24.0f; g.rdy_gen = gen; }
            unlock();
            continue;
        }
        if (!m.n || slot < 0 || (next >= m.n && flushed)) { sceKernelDelayThread(2000); continue; }
        int r, flush = next >= m.n;
        if (flush) {
            r = out < in ? decode(g.b[slot].mem, NULL, 0) : 0;
            flushed = 1;
        } else {
            r = decode(g.b[slot].mem, m.es + m.off[next], m.off[next + 1] - m.off[next]);
            in++;
            if (++next >= m.n && loop) next = 0;   /* o quadro 0 e IDR: o decodificador recomeca sozinho */
        }
        if (r < 0) {
            g.log("[AVC] sceAvcdecDecode%s quadro %d: 0x%08X", flush ? "Stop" : "", next, (unsigned)r);
            lock();
            if (g.gen == gen) { g.err_gen = gen; g.err_file = 0; }
            unlock();
            pk_mp4_free(&m);
            continue;
        }
        lock();
        if (r > 0 && g.gen == gen) {
            g.b[slot].idx = (int)(out % (unsigned)m.n);
            out++;
            g.b[slot].gen = gen;
            g.b[slot].seq = ++g.seq;
            g.b[slot].st = B_READY;
        }
        if (g.gen == gen && next >= m.n && (flushed || out >= in)) { flushed = 1; g.end_gen = gen; }
        unlock();
    }
    pk_mp4_free(&m);
    return sceKernelExitThread(0);
}

int pk_avc_start(PkAvcAlloc a, PkAvcFree f, PkAvcLog log)
{
    if (g.run) return 0;
    memset(&g, 0, sizeof(g));
    g.ffree = f;
    g.log = log;
    g.cur = g.keep = -1;
    g.th = -1;
    int r = sceSysmoduleLoadModule(SCE_SYSMODULE_AVCDEC);
    if (r < 0) log("[AVC] modulo AVCDEC: 0x%08X (segue)", (unsigned)r);
    SceVideodecQueryInitInfoHwAvcdec ii = { sizeof(ii), PK_AVC_W, PK_AVC_H, REFS, 1 };
    if ((r = sceVideodecInitLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC, &ii)) < 0) {
        log("[AVC] sceVideodecInitLibrary: 0x%08X", (unsigned)r);
        return -1;
    }
    g.lib = 1;
    SceAvcdecQueryDecoderInfo qi = { PK_AVC_W, PK_AVC_H, REFS };
    SceAvcdecDecoderInfo di = { 0 };
    if ((r = sceAvcdecQueryDecoderMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC, &qi, &di)) < 0) {
        log("[AVC] sceAvcdecQueryDecoderMemSize: 0x%08X", (unsigned)r);
        pk_avc_stop();
        return -2;
    }
    g.ctl.frameBuf.size = (di.frameMemSize + 0xFFFFF) & ~0xFFFFFu;
    g.ctl.frameBuf.pBuf = a(0x100000, g.ctl.frameBuf.size);
    const unsigned fsz = PK_AVC_W * PK_AVC_H * 3 / 2;
    g.frames = a(0x40000, fsz * PK_AVC_NBUF);
    if (!g.ctl.frameBuf.pBuf || !g.frames) { log("[AVC] sem memoria"); pk_avc_stop(); return -3; }
    for (int i = 0; i < PK_AVC_NBUF; i++) g.b[i].mem = (uint8_t *)g.frames + fsz * (unsigned)i;
    if ((r = sceAvcdecCreateDecoder(SCE_VIDEODEC_TYPE_HW_AVCDEC, &g.ctl, &qi)) < 0) {
        log("[AVC] sceAvcdecCreateDecoder: 0x%08X", (unsigned)r);
        pk_avc_stop();
        return -4;
    }
    g.dec = 1;
    sceKernelCreateLwMutex(&g.mx, "pk_avc", 0, 0, NULL);
    g.th = sceKernelCreateThread("pk_avc", worker, 0x10000100, 0x10000, 0, 0, NULL);
    if (g.th < 0) { log("[AVC] thread: 0x%08X", (unsigned)g.th); pk_avc_stop(); return -5; }
    g.run = 1;
    sceKernelStartThread(g.th, 0, NULL);
    log("[AVC] decodificador pronto (%u KB + %u KB de quadros)", (unsigned)g.ctl.frameBuf.size / 1024, fsz * PK_AVC_NBUF / 1024);
    return 0;
}

void pk_avc_stop(void)
{
    if (g.th >= 0 && g.run) {
        g.quit = 1;
        sceKernelWaitThreadEnd(g.th, NULL, NULL);
        sceKernelDeleteThread(g.th);
    }
    if (g.dec) {
        sceKernelDeleteLwMutex(&g.mx);
        sceAvcdecDeleteDecoder(&g.ctl);
    }
    if (g.lib) sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
    if (g.ctl.frameBuf.pBuf) g.ffree(g.ctl.frameBuf.pBuf);
    if (g.frames) g.ffree(g.frames);
    memset(&g, 0, sizeof(g));
    g.th = -1;
}

int pk_avc_running(void) { return g.run; }
int pk_avc_error_is_file(void) { return g.err_file; }

void pk_avc_play(const char *path, int loop)
{
    lock();
    size_t n = strlen(path);
    if (n >= sizeof(g.path)) n = sizeof(g.path) - 1;
    memcpy(g.path, path, n);
    g.path[n] = 0;
    g.loop = loop;
    g.gen++;
    g.t_play = sceKernelGetProcessTimeWide();
    unlock();
}

float pk_avc_length(void)
{
    lock();
    float s = g.rdy_gen == g.gen ? g.len_s : 0.0f;
    unlock();
    return s;
}

int pk_avc_index(void)
{
    lock();
    int i = g.cur >= 0 && g.shown_gen == g.gen ? g.b[g.cur].idx : -1;
    unlock();
    return i;
}

const void *pk_avc_keep(int on)
{
    const void *p = NULL;
    if (!g.run) return NULL;
    lock();
    if (g.keep >= 0 && g.b[g.keep].st == B_KEPT) { g.b[g.keep].st = B_RETIRED; g.b[g.keep].age = 0; }
    g.keep = on ? g.cur : -1;
    if (g.keep >= 0) p = g.b[g.keep].mem;
    unlock();
    return p;
}

int pk_avc_frame(const void **buf, int *fresh)
{
    uint64_t now = sceKernelGetProcessTimeWide();
    lock();
    int best = -1;
    for (int i = 0; i < PK_AVC_NBUF; i++) {
        if (g.b[i].st == B_RETIRED && ++g.b[i].age > HOLD_CALLS) g.b[i].st = B_FREE;
        if (g.b[i].st == B_READY && g.b[i].gen == g.gen && (best < 0 || g.b[i].seq < g.b[best].seq)) best = i;
    }
    int ret = 1, first = g.shown_gen != g.gen;
    unsigned ms = 0;
    if (best >= 0 && (first || now >= g.next_us)) {
        if (g.cur >= 0) { g.b[g.cur].st = g.cur == g.keep ? B_KEPT : B_RETIRED; g.b[g.cur].age = 0; }
        g.cur = best;
        g.b[best].st = B_SHOWN;
        uint64_t dur = (uint64_t)(g.frame_s * 1e6f);
        /* atraso maior que 2 quadros (carga, travada): segue dali, sem pular quadros */
        g.next_us = first || now > g.next_us + 2 * dur ? now + dur : g.next_us + dur;
        if (first) ms = (unsigned)((now - g.t_play) / 1000);
        g.shown_gen = g.gen;
    } else if (g.err_gen == g.gen) {
        ret = -1;
    } else if (best < 0 && !first && g.end_gen == g.gen && now >= g.next_us) {
        ret = 0;
    }
    *buf = g.cur >= 0 ? g.b[g.cur].mem : NULL;
    *fresh = g.shown_gen == g.gen;
    unlock();
    if (ms) g.log("[AVC] 1o quadro em %u ms", ms);
    return ret;
}
