#include "pk_prefetch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_oodle.h"

#ifdef __vita__
#include <malloc.h>
#include <psp2/kernel/threadmgr.h>
#include "pk_log.h"
#define PF_LOG pk_logf
static SceKernelLwMutexWork g_mx;
static SceUID g_th = -1, g_sema = -1;
static void lock(void) { sceKernelLockLwMutex(&g_mx, 1, NULL); }
static void unlock(void) { sceKernelUnlockLwMutex(&g_mx, 1); }
static int  in_worker(void) { return sceKernelGetThreadId() == g_th; }
static void nap(void) { sceKernelDelayThread(500); }
#else
#define PF_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
static void lock(void) {}
static void unlock(void) {}
static int  in_worker(void) { return 1; }
static void nap(void) {}
#endif

#define NENT  1280
#define NJOB  1024
#define SMALL_MAX 65536u
#define CHUNK_KEY(toc) (0x4350000000000000ull | (uint64_t)(toc))

typedef struct {
    uint64_t key;
    uint8_t *data;
    size_t   size;
    uint32_t used;
    uint8_t  fixed, small;
} Ent;

typedef struct {
    uint64_t key;
    PkPfFn   fn;
    int      arg;
    char     path[232];
} Job;

static Ent          g_e[NENT];
static size_t       g_bytes[2];            /* [0] adiantados, [1] pequenos */
static uint32_t     g_clock, g_hits, g_hit_kb, g_jobs, g_drop;
static Job          g_job[NJOB];
static int          g_head, g_njob;
static uint64_t     g_cur;                 /* trabalho em andamento (com o lock: 64 bits nao sao atomicos) */
static volatile int g_on, g_quit;
static PkIoStore   *g_ios;

uint64_t pk_pf_key(const char *path, int arg)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (; *path; path++) h = (h ^ (uint8_t)*path) * 0x100000001B3ull;
    h = (h ^ (uint32_t)arg) * 0x100000001B3ull;
    return h | 1u << 31 | 1;
}

/* com o lock */
static Ent *find(uint64_t key)
{
    for (int i = 0; i < NENT; i++) if (g_e[i].key == key && g_e[i].data) return &g_e[i];
    return NULL;
}

static void drop(Ent *e)
{
    if (!e->fixed) g_bytes[e->small] -= e->size;
    free(e->data);
    memset(e, 0, sizeof(*e));
}

static Ent *oldest(int small)
{
    Ent *b = NULL;
    for (int i = 0; i < NENT; i++) {
        Ent *e = &g_e[i];
        if (e->data && !e->fixed && e->small == small && (!b || (int32_t)(e->used - b->used) < 0)) b = e;
    }
    return b;
}

static void put(uint64_t key, uint8_t *data, size_t size, int fixed, int small)
{
    const size_t cap = small ? PK_PF_SMALL : PK_PF_BUDGET;
    lock();
    if (!g_on || find(key) || (!fixed && size > cap / 2)) { unlock(); free(data); return; }
    Ent *e = NULL, *o;
    while (!fixed && g_bytes[small] + size > cap && (o = oldest(small))) { if (!small) g_drop++; drop(o); }
    for (int i = 0; i < NENT && !e; i++) if (!g_e[i].data) e = &g_e[i];
    if (!e && (e = oldest(1))) drop(e);
    if (!e && (e = oldest(0))) drop(e);
    if (!e) { unlock(); free(data); return; }
    e->key = key;
    e->data = data;
    e->size = size;
    e->fixed = (uint8_t)fixed;
    e->small = (uint8_t)small;
    e->used = ++g_clock;
    if (!fixed) g_bytes[small] += size;
    unlock();
}

void pk_pf_put(uint64_t key, void *data, size_t size, int fixed) { put(key, (uint8_t *)data, size, fixed, 0); }

int pk_pf_has(uint64_t key)
{
    if (!g_on) return 0;
    lock();
    int r = find(key) != NULL;
    unlock();
    return r;
}

void pk_pf_wait(uint64_t key)
{
    if (!g_on || in_worker()) return;
    lock();
    for (int i = 0; i < g_njob; i++) {
        Job *j = &g_job[(g_head + i) % NJOB];
        if (j->key == key) { j->fn = NULL; j->key = 0; }
    }
    int busy = g_cur == key;
    unlock();
    while (busy) {
        nap();
        lock();
        busy = g_cur == key;
        unlock();
    }
}

void *pk_pf_take(uint64_t key, size_t *size)
{
    if (!g_on) return NULL;
    pk_pf_wait(key);
    lock();
    Ent *e = find(key);
    void *d = NULL;
    if (e && !e->fixed) {
        d = e->data;
        *size = e->size;
        g_bytes[e->small] -= e->size;
        memset(e, 0, sizeof(*e));
        g_hits++;
        g_hit_kb += (uint32_t)(*size >> 10);
    }
    unlock();
    return d;
}

const void *pk_pf_peek(uint64_t key, size_t *size)
{
    if (!g_on) return NULL;
    pk_pf_wait(key);
    lock();
    Ent *e = find(key);
    const void *d = e && e->fixed ? e->data : NULL;
    if (d) { *size = e->size; g_hits++; g_hit_kb += (uint32_t)(e->size >> 10); }
    unlock();
    return d;
}

int pk_pf_ios_get(const PkIoStore *ios, uint32_t toc, uint64_t off, void *dst, size_t len)
{
    if (!g_on || ios != g_ios) return 0;
    const uint64_t key = CHUNK_KEY(toc);
    pk_pf_wait(key);
    lock();
    Ent *e = find(key);
    const int ok = e && off + len <= e->size;
    if (ok) {
        memcpy(dst, e->data + off, len);
        e->used = ++g_clock;
        g_hits++;
        g_hit_kb += (uint32_t)(len >> 10);
    }
    unlock();
    return ok;
}

void pk_pf_ios_done(const PkIoStore *ios, uint32_t toc, uint64_t off, const void *src, size_t len)
{
    if (!g_on || ios != g_ios || off || !len || len > SMALL_MAX || len != ios->chunks[toc].length || g_cur == CHUNK_KEY(toc)) return;
    uint8_t *d = (uint8_t *)malloc(len);
    if (!d) return;
    memcpy(d, src, len);
    put(CHUNK_KEY(toc), d, len, 0, 1);
}

int pk_pf_read_file(PkFile *f, int64_t off, void *dst, size_t len)
{
    uint8_t *p = (uint8_t *)dst;
    while (len) {
        const size_t n = len > 131072 ? 131072 : len;
        if (pk_file_read_at(f, off, p, n) != 0) return -1;
        p += n;
        off += (int64_t)n;
        len -= n;
    }
    return 0;
}

static void chunk_job(const char *path, int toc)
{
    (void)path;
    uint8_t *d;
    size_t n;
    if (pk_ios_read_all(g_ios, (uint32_t)toc, &d, &n) == 0) put(CHUNK_KEY(toc), d, n, 0, 0);
}

void pk_pf_head(uint32_t toc, uint32_t bytes)
{
    size_t n = (size_t)g_ios->chunks[toc].length;
    if (n > bytes) n = bytes;
    uint8_t *d = (uint8_t *)malloc(n + PK_OODLE_SAFE_SPACE);
    if (!d) return;
    if (pk_ios_read(g_ios, toc, 0, d, n) == 0) put(CHUNK_KEY(toc), d, n, 0, 0);
    else free(d);
}

static void keep_job(const char *path, int toc)
{
    (void)path;
    uint8_t *d;
    size_t n;
    if (pk_ios_read_all(g_ios, (uint32_t)toc, &d, &n) == 0) put(CHUNK_KEY(toc), d, n, 1, 0);
}

/* a tela so precisa do comeco de cada textura grande (classe e tamanho: PKW_HEAD_BYTES do pk_widget.c) */
static void keep_head_job(const char *path, int toc)
{
    (void)path;
    uint8_t *d = (uint8_t *)malloc(4096 + PK_OODLE_SAFE_SPACE);
    if (d && pk_ios_read(g_ios, (uint32_t)toc, 0, d, 4096) == 0) put(CHUNK_KEY(toc), d, 4096, 1, 0);
    else free(d);
}

/* Criar a partida le ~250 pacotes pequenos (cartas, bebidas, almas, telas), 0,3 a 1,1 s no Vita real. Ficam na RAM desde o titulo:
 * tudo o que pertence a estas pastas e tem ate 96 KB, e o comeco das texturas maiores da interface (lista tirada das leituras do pk_ios_read no PC). */
int pk_pf_main_game(void)
{
    static const char *const k_dir[] = {
        "Gameplay/MainGame/Drink/", "Gameplay/MainGame/KeyItem/", "Gameplay/MainGame/Level/", "Gameplay/MainGame/SkillItem/", "Gameplay/MainGame/Soul/",
        "Gameplay/MainGame/ScoreBoard/", "Gameplay/MainGame/DA_MainGameRule", "Gameplay/MainGame/State/CurveFloat", "Gameplay/Prop/Glass/",
        "Gameplay/Prop/DrinkBoard/BP_", "Art/LevelSequence/LS_GlassShuffle",
        "Art/Prop/Glass/Animation/", "Art/Prop/Glass/Texture/T_GLASS_A_TYPE", "Art/UI/Choice/WB_Choise", 
        "Art/UI/Common/", "Art/UI/MainGame/", "Art/UI/PlayerAnimation/", "Art/UI/OperateGuide/WB_", "Art/UI/GameMenu/", "Art/UI/Daialogue/",
        "Art/UI/UINav/", "Art/Character/Fam/Animation/", "Art/Character/Fam/Texture/", "Gameplay/Character/Fam/Anim/", "EventScript/Battle/CS_Battle_Start", "EventScript/Battle/CS_Battle_Bottle", "EventScript/Battle/CS_Battle_Glass",
    };
    int n = 0;
    if (!g_on) return 0;
    for (uint32_t i = 0; i < g_ios->file_count; i++) {
        const char *p = strstr(g_ios->files[i].path, "/Bacchus/");
        const uint32_t toc = g_ios->files[i].toc_index;
        if (!p || !strstr(p, ".uasset")) continue;
        const int big = g_ios->chunks[toc].length > 98304;
        if (big && strncmp(p + 9, "Art/UI/", 7)) continue;
        /* Flipbooks da Fam: ~200 pacotes de 1 KB que o PlayFamAnim le de uma vez (60 a 90 ms); as texturas ficam de fora */
        if (!strncmp(p + 9, "Art/Character/Fam/Texture/", 26) && !strstr(p, "_Sprite.")) continue;
        for (size_t k = 0; k < sizeof(k_dir) / sizeof(k_dir[0]); k++)
            if (!strncmp(p + 9, k_dir[k], strlen(k_dir[k]))) { pk_pf_job(CHUNK_KEY(toc), big ? keep_head_job : keep_job, "", (int)toc); n++; break; }
    }
    return n;
}

void (*pk_pf_texture_fn)(const char *game_path);
void pk_pf_texture(const char *game_path)
{
    if (g_on && pk_pf_texture_fn) pk_pf_texture_fn(game_path);
}

void pk_pf_job(uint64_t key, PkPfFn fn, const char *path, int arg)
{
    if (!g_on || strlen(path) >= sizeof(g_job[0].path)) return;
#ifdef __vita__
    lock();
    int dup = g_njob >= NJOB || (key && (find(key) || g_cur == key));
    for (int i = 0; i < g_njob && !dup; i++) dup = key && g_job[(g_head + i) % NJOB].key == key;
    if (!dup) {
        Job *j = &g_job[(g_head + g_njob++) % NJOB];
        j->key = key;
        j->fn = fn;
        j->arg = arg;
        snprintf(j->path, sizeof(j->path), "%s", path);
    }
    unlock();
    if (!dup) sceKernelSignalSema(g_sema, 1);
#else
    if (key && find(key)) return;
    g_cur = key;
    g_jobs++;
    fn(path, arg);
    g_cur = 0;
#endif
}

void pk_pf_chunk(const char *ios_path, uint32_t max_bytes)
{
    if (!g_on) return;
    int toc = pk_ios_find(g_ios, ios_path);
    if (toc < 0 || (max_bytes && g_ios->chunks[toc].length > max_bytes)) return;
    pk_pf_job(CHUNK_KEY(toc), chunk_job, "", toc);
}

void pk_pf_sound(const char *ios_path)
{
    const size_t n = strlen(ios_path);
    char ub[256];
    if (!g_on || n < 7 || n >= sizeof(ub)) return;
    pk_pf_chunk(ios_path, 1u << 20);
    snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(n - 7), ios_path);
    pk_pf_chunk(ub, 1u << 20);
}

#ifdef __vita__
static int worker(SceSize args, void *argp)
{
    (void)args; (void)argp;
    while (!g_quit) {
        sceKernelWaitSema(g_sema, 1, NULL);
        lock();
        Job j;
        j.fn = NULL;
        if (g_njob > 0 && !g_quit) {
            j = g_job[g_head];
            g_head = (g_head + 1) % NJOB;
            g_njob--;
            if (j.fn) g_cur = j.key;
        }
        unlock();
        if (!j.fn) continue;
        g_jobs++;
        j.fn(j.path, j.arg);
        lock();
        g_cur = 0;
        unlock();
    }
    return sceKernelExitDeleteThread(0);
}
#endif

int pk_pf_start(PkIoStore *ios)
{
    if (g_on) return 0;
    g_ios = ios;
#ifdef __vita__
    if (sceKernelCreateLwMutex(&g_mx, "pk_prefetch", 0, 0, NULL) < 0) return -1;
    g_sema = sceKernelCreateSema("pk_prefetch", 0, 0, 0x7FFF, NULL);
    /* abaixo da thread do jogo, do som e do video (160): so usa nucleo que sobra */
    g_th = sceKernelCreateThread("pk_prefetch", worker, 170, 0x20000, 0, 0, NULL);
    if (g_sema < 0 || g_th < 0) { PF_LOG("[PF] thread: 0x%08X", (unsigned)g_th); return -1; }
    g_on = 1;
    sceKernelStartThread(g_th, 0, NULL);
#else
    const char *e = getenv("PK_PF");
    g_on = e && *e == '1';
    if (g_on) {
        atexit(pk_pf_stats);
        int n = pk_pf_main_game();
        size_t b = 0;
        for (int i = 0; i < NENT; i++) b += g_e[i].fixed ? g_e[i].size : 0;
        PF_LOG("[PF] partida: %d pacotes, %u KB", n, (unsigned)(b >> 10));
    }
#endif
    return 0;
}

void pk_pf_stop(void)
{
    if (!g_on) return;
#ifdef __vita__
    g_quit = 1;
    sceKernelSignalSema(g_sema, 1);
    sceKernelWaitThreadEnd(g_th, NULL, NULL);
#endif
    pk_pf_stats();
    lock();   /* a thread de som ainda pode estar copiando daqui */
    g_on = 0;
    for (int i = 0; i < NENT; i++) if (g_e[i].data) drop(&g_e[i]);
    unlock();
}

void pk_pf_stats(void)
{
    static uint32_t s_h, s_j;
    if (!g_on || (g_hits == s_h && g_jobs == s_j)) return;
    s_h = g_hits;
    s_j = g_jobs;
    PF_LOG("[PF] %u leituras adiantadas, %u pedidos atendidos da memoria (%u KB), %u sairam sem uso, guardados %u + %u KB", (unsigned)g_jobs,
           (unsigned)g_hits, (unsigned)g_hit_kb, (unsigned)g_drop, (unsigned)(g_bytes[0] >> 10), (unsigned)(g_bytes[1] >> 10));
#ifdef __vita__
    extern int _newlib_heap_size_user;
    const struct mallinfo mi = mallinfo();
    PF_LOG("[PF] heap: %u de %u KB em uso, %u KB ja pedidos", (unsigned)mi.uordblks >> 10, (unsigned)_newlib_heap_size_user >> 10, (unsigned)mi.arena >> 10);
#endif
}
