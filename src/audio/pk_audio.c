#include "pk_audio.h"

#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_log.h"
#include "pk_ueba.h"
#include "pk_voicefx.h"

/* A thread do jogo nunca espera o mixer (que segura g_lock ate ~10 ms por grao, decodificando): tocar, parar, volume e consulta
 * mexem so em campos alinhados da voz, e so ela ocupa vozes livres. Tocar tambem nao le disco: a voz nasce "abrindo"
 * (ja conta como tocando) e a thread pk_audio_open le o .uasset e o 1o bloco (era 15 a 60 ms parados por fala no Vita real).
 *
 * Threads:
 *  - mixer (prioridade 64, a maior de usuario): decodifica/mixa um grao e chama sceAudioOutOutput (bloqueia ~21 ms).
 *  - abridora (prioridade padrao): abre as vozes pedidas, na ordem.
 *  - streamer (prioridade padrao): pre-carrega o proximo bloco de cada voz (pk_ueba_prefetch: le o .ubulk e
 *    descomprime Oodle, ~18 ms por bloco de 256 KB no Vita3K) e libera as vozes encerradas ("zumbis").
 * Regra de memoria: so o streamer fecha um PkUeba de voz (ou o shutdown, depois de parar as threads). */

/* Som mono em saida estereo: UAudioSettings.MonoChannelUpmixMethod = Linear (padrao do ctor 0x142578000, nenhum ini muda;
 * lido em 0x143c95cd6) -> mapa de canais 0,5 / 0,5 (0x143c893f3). As trilhas (estereo, pico ~0,18) tocam em 1,0. */
#define MONO_GAIN 0.5f
#define SRC_BUF 512   /* amostras por canal decodificadas por vez */

enum { OP_NONE = 0, OP_WANT, OP_CANCEL, OP_INSTALL };

typedef struct {
    volatile int active;  /* o mixer toca */
    volatile int zombie;  /* parou; o streamer ainda vai fechar */
    volatile int opening; /* OP_*: pedida, cancelada antes de abrir, entrando no mixer (instante) */
    int      loop;
    float    at;          /* posicao inicial em s */
    char     path[256];
    int      id;
    int      ended;       /* fonte acabou (sem loop): toca o que falta e para */
    float    vol;
    int      paused;
    int      bus;         /* PK_AUDIO_BUS_* (volume do usuario) */
    PkUeba   s;
    float    buf[SRC_BUF * 2];
    int      buf_len, buf_pos;
    uint32_t step;        /* rate/48000 em ponto fixo 16.16 */
    uint32_t frac;
    float    cur[2], nxt[2];
} Voice;

static PkIoStore           *g_ios;
static Voice                g_voices[PK_AUDIO_VOICES];
static SceKernelLwMutexWork g_lock;
static SceUID               g_thread = -1, g_streamer = -1, g_opener = -1, g_op_sema = -1;
static int                  g_port = -1;
static volatile int         g_quit;
static int                  g_next_id = 1;
static volatile float       g_bus_gain[PK_AUDIO_BUS_COUNT] = { 1.0f, 1.0f, 1.0f, 1.0f };
static unsigned             g_worst_us, g_grains, g_spikes;
static SceUInt64            g_sum_us;
static volatile unsigned    g_rec_us, g_rec_n;
static float                g_mix[PK_AUDIO_GRAIN * 2];
static float                g_vmix[PK_AUDIO_GRAIN * 2];   /* so as falas, quando ha efeito de voz */
static PkVoiceFx           *g_fx;
static int16_t              g_out[2][PK_AUDIO_GRAIN * 2];

static Voice *find_voice(int id)
{
    for (int i = 0; i < PK_AUDIO_VOICES; i++)
        if ((g_voices[i].active || g_voices[i].opening == OP_WANT || g_voices[i].opening == OP_INSTALL) && g_voices[i].id == id) return &g_voices[i];
    return NULL;
}

/* Proxima amostra (estereo) da fonte; 0 se acabou. */
static int fetch(Voice *v, float o[2])
{
    if (v->buf_pos >= v->buf_len) {
        if (v->ended) return 0;
        int n = pk_ueba_read(&v->s, v->buf, SRC_BUF);
        if (n == 0 && v->s.loop) {
            pk_ueba_rewind(&v->s);
            n = pk_ueba_read(&v->s, v->buf, SRC_BUF);
        }
        if (n < 0) pk_logf("[AUDIO] erro de decodificacao na voz %d", v->id);
        if (n <= 0) { v->ended = 1; return 0; }
        v->buf_len = n;
        v->buf_pos = 0;
    }
    const float *p = v->buf + (size_t)v->buf_pos * v->s.channels;
    o[0] = p[0];
    o[1] = v->s.channels > 1 ? p[1] : p[0];
    v->buf_pos++;
    return 1;
}

/* Mixa n amostras; retorna 0 quando a voz terminou. */
static int mix_voice(Voice *v, float *mix, int n)
{
    const float vol = v->vol * g_bus_gain[PK_AUDIO_BUS_MASTER] * g_bus_gain[v->bus] * (v->s.channels > 1 ? 1.0f : MONO_GAIN);
    for (int i = 0; i < n; i++) {
        float t = (float)v->frac * (1.0f / 65536.0f);
        mix[2 * i]     += (v->cur[0] + (v->nxt[0] - v->cur[0]) * t) * vol;
        mix[2 * i + 1] += (v->cur[1] + (v->nxt[1] - v->cur[1]) * t) * vol;
        v->frac += v->step;
        while (v->frac >= 65536u) {
            v->frac -= 65536u;
            if (v->ended && v->buf_pos >= v->buf_len) return 0;  /* ultima amostra ja saiu */
            v->cur[0] = v->nxt[0];
            v->cur[1] = v->nxt[1];
            if (!fetch(v, v->nxt)) v->nxt[0] = v->nxt[1] = 0.0f;
        }
    }
    return 1;
}

static int audio_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    int which = 0;
    while (!g_quit) {
        SceUInt64 t0 = sceKernelGetProcessTimeWide();
        memset(g_mix, 0, sizeof(g_mix));
        sceKernelLockLwMutex(&g_lock, 1, NULL);
        const int fx = g_fx && pk_voicefx_busy(g_fx);
        if (fx) memset(g_vmix, 0, sizeof(g_vmix));
        for (int i = 0; i < PK_AUDIO_VOICES; i++) {
            Voice *v = &g_voices[i];
            if (v->active && !v->paused && !mix_voice(v, fx && v->bus == PK_AUDIO_BUS_VOICE ? g_vmix : g_mix, PK_AUDIO_GRAIN)) {
                v->zombie = 1;   /* antes do active: para a thread do jogo a voz nunca parece livre (o streamer espera g_lock) */
                __sync_synchronize();
                v->active = 0;
            }
        }
        if (fx) {
            pk_voicefx_run(g_fx, g_vmix, PK_AUDIO_GRAIN);
            for (int i = 0; i < PK_AUDIO_GRAIN * 2; i++) g_mix[i] += g_vmix[i];
        }
        sceKernelUnlockLwMutex(&g_lock, 1);
        int16_t *o = g_out[which];
        for (int i = 0; i < PK_AUDIO_GRAIN * 2; i++) {
            float f = g_mix[i] * 32767.0f;
            o[i] = (int16_t)(f > 32767.0f ? 32767 : f < -32768.0f ? -32768 : (int)f);
        }
        unsigned us = (unsigned)(sceKernelGetProcessTimeWide() - t0);
        if (us > g_worst_us) g_worst_us = us;
        g_grains++;
        g_sum_us += us;
        g_rec_us += us;
        g_rec_n++;
        if (us > 8000 && g_spikes++ < 20) pk_logf("[AUDIO] grao %u lento: %u us", g_grains, us);
        sceAudioOutOutput(g_port, o);
        which ^= 1;
    }
    return sceKernelExitDeleteThread(0);
}

static int streamer_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    while (!g_quit) {
        for (int i = 0; i < PK_AUDIO_VOICES; i++) {
            Voice *v = &g_voices[i];
            if (v->zombie) {
                sceKernelLockLwMutex(&g_lock, 1, NULL);
                if (v->s.sync_loads) pk_logf("[AUDIO] voz %d: %u blocos carregados sem prefetch", v->id, v->s.sync_loads);
                pk_ueba_close(&v->s);
                v->zombie = 0;
                sceKernelUnlockLwMutex(&g_lock, 1);
            } else if (v->active) {
                /* sem lock: o PkUeba so e liberado por esta thread */
                if (pk_ueba_prefetch(&v->s) < 0) pk_logf("[AUDIO] prefetch falhou na voz %d", v->id);
            }
        }
        sceKernelDelayThread(4000);
    }
    return sceKernelExitDeleteThread(0);
}

static void open_voice(Voice *v)
{
    PkUeba s;
    int r = pk_ueba_open(&s, g_ios, v->path);
    if (r < 0) {
        pk_logf("[AUDIO] nao abriu %s (%d)", v->path, r);
        v->opening = OP_NONE;
        return;
    }
    s.loop = v->loop;
    float at = v->at;
    const float len = (float)s.total_samples / (float)s.rate;
    while (len > 0.0f && at >= len) at -= len;
    if (at > 0.0f && pk_ueba_seek(&s, (uint32_t)(at * (float)s.rate)) != 0) { pk_logf("[AUDIO] posicao %.1f s nao achada", (double)at); at = 0.0f; }
    pk_ueba_prefetch(&s);   /* 1o bloco nesta thread, para o mixer nao travar */
    v->s = s;
    v->step = (uint32_t)(((uint64_t)s.rate << 16) / PK_AUDIO_RATE);
    if (!fetch(v, v->cur) || !fetch(v, v->nxt)) v->nxt[0] = v->nxt[1] = 0.0f;
    __sync_synchronize();
    const int id = v->id, ch = s.channels, rate = s.rate;
    if (!__sync_bool_compare_and_swap(&v->opening, OP_WANT, OP_INSTALL)) {   /* parada antes de comecar */
        pk_ueba_close(&v->s);
        __sync_synchronize();
        v->opening = OP_NONE;
        return;
    }
    v->active = 1;
    __sync_synchronize();
    pk_logf("[AUDIO] voz %d: %s (%d ch, %d Hz, %.1f s%s, de %.1f s)", id, v->path, ch, rate, (double)len, v->loop ? ", loop" : "", (double)at);
    v->opening = OP_NONE;
}

static int opener_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    while (!g_quit) {
        sceKernelWaitSema(g_op_sema, 1, NULL);
        for (;;) {
            Voice *b = NULL;
            for (int i = 0; i < PK_AUDIO_VOICES; i++) {
                Voice *v = &g_voices[i];
                if (v->opening == OP_CANCEL) v->opening = OP_NONE;
                else if (v->opening == OP_WANT && (!b || v->id < b->id)) b = v;
            }
            if (!b || g_quit) break;
            open_voice(b);
        }
    }
    return sceKernelExitDeleteThread(0);
}

int pk_audio_init(PkIoStore *ios)
{
    g_ios = ios;
    memset(g_voices, 0, sizeof(g_voices));
    if (sceKernelCreateLwMutex(&g_lock, "pk_audio", 0, 0, NULL) < 0) return -1;
    g_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, PK_AUDIO_GRAIN, PK_AUDIO_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (g_port < 0) { pk_logf("[AUDIO] sceAudioOutOpenPort: 0x%08X", (unsigned)g_port); return -2; }
    int vol[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
    sceAudioOutSetVolume(g_port, (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), vol);
    g_quit = 0;
    g_thread = sceKernelCreateThread("pk_audio", audio_thread, 64, 0x10000, 0, 0, NULL);
    g_streamer = sceKernelCreateThread("pk_audio_stream", streamer_thread, 0x10000100, 0x10000, 0, 0, NULL);
    g_op_sema = sceKernelCreateSema("pk_audio_open", 0, 0, 256, NULL);
    g_opener = sceKernelCreateThread("pk_audio_open", opener_thread, 0x10000100, 0x10000, 0, 0, NULL);
    if (g_thread < 0 || g_streamer < 0 || g_op_sema < 0 || g_opener < 0) {
        pk_logf("[AUDIO] threads: 0x%08X 0x%08X 0x%08X", (unsigned)g_thread, (unsigned)g_streamer, (unsigned)g_opener);
        return -3;
    }
    sceKernelStartThread(g_opener, 0, NULL);
    sceKernelStartThread(g_thread, 0, NULL);
    sceKernelStartThread(g_streamer, 0, NULL);
    pk_logf("[AUDIO] porta %d, %d Hz, grao %d, %d vozes", g_port, PK_AUDIO_RATE, PK_AUDIO_GRAIN, PK_AUDIO_VOICES);
    return 0;
}

void pk_audio_shutdown(void)
{
    g_quit = 1;
    if (g_opener >= 0) { sceKernelSignalSema(g_op_sema, 1); sceKernelWaitThreadEnd(g_opener, NULL, NULL); g_opener = -1; sceKernelDeleteSema(g_op_sema); }
    if (g_thread >= 0) { sceKernelWaitThreadEnd(g_thread, NULL, NULL); g_thread = -1; }
    if (g_streamer >= 0) { sceKernelWaitThreadEnd(g_streamer, NULL, NULL); g_streamer = -1; }
    for (int i = 0; i < PK_AUDIO_VOICES; i++) {
        Voice *v = &g_voices[i];
        if (v->active || v->zombie) pk_ueba_close(&v->s);
        v->active = v->zombie = 0;
    }
    if (g_port >= 0) { sceAudioOutReleasePort(g_port); g_port = -1; }
    sceKernelDeleteLwMutex(&g_lock);
    pk_voicefx_free(g_fx);
    g_fx = NULL;
}

int pk_audio_play(const char *uasset_path, float volume, int loop)
{
    return pk_audio_play_bus(uasset_path, volume, loop, PK_AUDIO_BUS_SE);
}

int pk_audio_play_bus(const char *uasset_path, float volume, int loop, int bus)
{
    return pk_audio_play_from(uasset_path, volume, loop, bus, -1);
}

void pk_audio_voice_effect(int on, float fade)
{
    if (!g_fx && !on) return;
    PkVoiceFx *n = g_fx ? NULL : pk_voicefx_new();   /* ~260 KB, so quando um script pede */
    if (!g_fx && !n) { pk_logf("[AUDIO] efeito de voz: sem memoria"); return; }
    sceKernelLockLwMutex(&g_lock, 1, NULL);
    if (n) g_fx = n;
    pk_voicefx_set(g_fx, on, fade);
    sceKernelUnlockLwMutex(&g_lock, 1);
    pk_logf("[AUDIO] efeito de voz Abyss: %s", on ? "ligado" : "desligado");
}

int pk_audio_play_from(const char *uasset_path, float volume, int loop, int bus, int from)
{
    /* barramento = SoundClassObject do asset: SC_Voice em Audio/Voice e nestes 4 de Audio/SE */
    if (bus == PK_AUDIO_BUS_SE && (strstr(uasset_path, "/Audio/Voice/") || strstr(uasset_path, "/BATTLE_TRICK_PUKEYKISS_"))) bus = PK_AUDIO_BUS_VOICE;
    if (pk_ios_find(g_ios, uasset_path) < 0) { pk_logf("[AUDIO] nao abriu %s (-1)", uasset_path); return -1; }
    float at = 0.0f;
    if (from >= 0) {
        const Voice *o = find_voice(from);
        const int r = o ? o->s.rate : 0;   /* a voz pode acabar agora: rate vira 0 */
        if (o) at = o->active ? (r > 0 ? (float)o->s.produced / (float)r : 0.0f) : o->at;
    }
    /* a contagem rapida do placar enchia o mixer e a fala que comecava junto nao tocava: efeito sonoro nao usa as ultimas vagas */
    int skip = bus == PK_AUDIO_BUS_SE ? PK_AUDIO_KEEP : 0;
    for (int i = 0; i < PK_AUDIO_VOICES; i++) {
        Voice *v = &g_voices[i];
        if (v->active || v->zombie || v->opening) continue;
        if (skip-- > 0) continue;
        __sync_synchronize();
        memset(v, 0, sizeof(*v));
        v->s.ubulk_idx = -1;
        v->vol = volume;
        v->bus = bus > 0 && bus < PK_AUDIO_BUS_COUNT ? bus : PK_AUDIO_BUS_SE;
        v->loop = loop;
        v->at = at;
        snprintf(v->path, sizeof(v->path), "%s", uasset_path);
        const int id = v->id = g_next_id++;
        __sync_synchronize();
        v->opening = OP_WANT;
        sceKernelSignalSema(g_op_sema, 1);
        return id;
    }
    pk_logf("[AUDIO] sem voz livre para %s", uasset_path);
    return -10;
}

void pk_audio_stop(int voice)
{
    for (int i = 0; i < PK_AUDIO_VOICES; i++) {
        Voice *v = &g_voices[i];
        if (v->id != voice) continue;
        if (__sync_bool_compare_and_swap(&v->opening, OP_WANT, OP_CANCEL)) { sceKernelSignalSema(g_op_sema, 1); return; }
        while (v->opening == OP_INSTALL) sceKernelDelayThread(50);   /* esta entrando no mixer agora */
        if (!v->active) return;
        v->active = 0;   /* antes do zombie: o streamer so fecha uma voz que o mixer nao pega mais */
        __sync_synchronize();
        v->zombie = 1;
        return;
    }
}

void pk_audio_set_volume(int voice, float volume)
{
    Voice *v = find_voice(voice);
    if (v) v->vol = volume;
}

void pk_audio_pause(int on)
{
    for (int i = 0; i < PK_AUDIO_VOICES; i++)
        g_voices[i].paused = on && (g_voices[i].active || g_voices[i].opening) && g_voices[i].bus != PK_AUDIO_BUS_BGM;
}

int pk_audio_is_playing(int voice) { return find_voice(voice) != NULL; }

unsigned pk_audio_worst_mix_us(void) { return g_worst_us; }
unsigned pk_audio_avg_mix_us(void) { return g_grains ? (unsigned)(g_sum_us / g_grains) : 0; }

unsigned pk_audio_recent_mix_us(void)
{
    const unsigned us = g_rec_us, n = g_rec_n;
    g_rec_us = g_rec_n = 0;
    return n ? us / n : 0;
}

void pk_audio_set_bus_gain(int bus, float gain)
{
    if (bus >= 0 && bus < PK_AUDIO_BUS_COUNT) g_bus_gain[bus] = gain < 0 ? 0 : gain;
}

float pk_audio_time(int voice)
{
    const Voice *v = find_voice(voice);
    if (!v || !v->active || v->s.rate <= 0) return -1.0f;
    /* lido sem trava: no pior caso erra um bloco de SRC_BUF (~11 ms). O grao que acabou de ser mixado ainda vai tocar */
    float t = (float)((int)v->s.produced - (v->buf_len - v->buf_pos)) / (float)v->s.rate - (float)PK_AUDIO_GRAIN / (float)PK_AUDIO_RATE;
    return t > 0.0f ? t : 0.0f;
}
