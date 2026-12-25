#include "pk_trophy.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "pk_file.h"
#include "pk_run.h"

#ifdef __vita__
#include <psp2/rtc.h>
#include "pk_log.h"
#define TR_LOG(...) pk_logf(__VA_ARGS__)
#else
#define TR_LOG(...) (printf(__VA_ARGS__), printf("\n"))
#endif

#define N (PK_TROPHIES + 1)

typedef struct {   /* trophies.dat */
    char     magic[4];     /* PKTR */
    uint32_t version;
    uint32_t date[N];      /* 0 = bloqueada */
    uint32_t sum;          /* FNV-1a do que vem antes */
} File;

static File g;
static char g_path[128];
static int g_off, g_np;
static uint32_t g_gen, g_stored;           /* mudancas feitas / gravadas */
static int g_note[N * 2];
static uint32_t g_note_w, g_note_r;
static void (*g_hook)(void);

static uint32_t fnv(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ *b++) * 16777619u;
    return h;
}

static int read_file(const char *path, File *f)
{
    PkFile *h = pk_file_open(path);
    if (!h) return -1;
    int r = pk_file_size(h) == (int64_t)sizeof(*f) && pk_file_read_at(h, 0, f, sizeof(*f)) == 0 && !memcmp(f->magic, "PKTR", 4) &&
            f->version == 1 && f->sum == fnv(f, offsetof(File, sum)) ? 0 : -2;
    pk_file_close(h);
    return r;
}

void pk_trophy_open(const char *path)
{
    char alt[140];
    snprintf(g_path, sizeof(g_path), "%s", path);
    int r = read_file(path, &g);
    if (r != 0) {   /* a troca de arquivos pode ter parado no meio */
        static const char *const k_ext[2] = { ".tmp", ".bak" };
        for (int i = 0; i < 2 && r != 0; i++) {
            snprintf(alt, sizeof(alt), "%s%s", path, k_ext[i]);
            int a = read_file(alt, &g);
            if (a == 0) TR_LOG("[TROFEU] registro lido de %s", alt);
            if (a == 0 || r == -1) r = a;
        }
    }
    if (r != 0) {
        if (r == -2) TR_LOG("[TROFEU] %s estragado: comeca vazio", path);
        memset(&g, 0, sizeof(g));
        memcpy(g.magic, "PKTR", 4);
        g.version = 1;
    }
    g_gen = g_stored = 0;
    g_note_r = g_note_w = 0;
    TR_LOG("[TROFEU] %d de %d conquistas", pk_trophy_total(), PK_TROPHIES);
}

void pk_trophy_enable(int on) { g_off = !on; }

static uint32_t today(void)
{
#ifdef __vita__
    SceDateTime d;
    if (sceRtcGetCurrentClockLocalTime(&d) >= 0) return (uint32_t)d.year << 16 | (uint32_t)d.month << 8 | d.day;
    return 1;
#else
    time_t t = time(NULL);
    struct tm *d = localtime(&t);
    return d ? (uint32_t)(d->tm_year + 1900) << 16 | (uint32_t)(d->tm_mon + 1) << 8 | (uint32_t)d->tm_mday : 1u;
#endif
}

static int put(int id, uint32_t date)
{
    if (id < 1 || id > PK_TROPHIES) { TR_LOG("[TROFEU] conquista %d nao existe", id); return 0; }
    if (g_off || !g.version || g.date[id]) return 0;
    __atomic_store_n(&g.date[id], date, __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_gen, 1, __ATOMIC_ACQ_REL);
    return 1;
}

void pk_trophy_notice_push(int id)
{
    uint32_t w = g_note_w;
    if (w - __atomic_load_n(&g_note_r, __ATOMIC_ACQUIRE) >= N * 2) return;
    g_note[w % (N * 2)] = id;
    __atomic_store_n(&g_note_w, w + 1, __ATOMIC_RELEASE);
}

int pk_trophy_notice_pop(void)
{
    uint32_t r = g_note_r;
    if (r == __atomic_load_n(&g_note_w, __ATOMIC_ACQUIRE)) return 0;
    int id = g_note[r % (N * 2)];
    __atomic_store_n(&g_note_r, r + 1, __ATOMIC_RELEASE);
    return id;
}

int pk_trophy_unlock(int id)
{
    if (!put(id, today())) return 0;
    TR_LOG("[TROFEU] conquista %d liberada (%d de %d)", id, pk_trophy_total(), PK_TROPHIES);
    if (!g_np) pk_trophy_notice_push(id);
    if (g_hook) g_hook();
    return 1;
}

int pk_trophy_has(int id) { return id >= 1 && id <= PK_TROPHIES && __atomic_load_n(&g.date[id], __ATOMIC_ACQUIRE) != 0; }
uint32_t pk_trophy_date(int id) { return pk_trophy_has(id) ? g.date[id] : 0; }

int pk_trophy_total(void)
{
    int n = 0;
    for (int i = 1; i <= PK_TROPHIES; i++) n += g.date[i] != 0;
    return n;
}

void pk_trophy_import(int id) { put(id, 1); }

int pk_trophy_from_save(const PkSave *sv)
{
    int n = 0;
    uint32_t old = sv->reserved[PKR_ACHIEVEMENTS];   /* v1.0.x: so as que os scripts liberam */
    for (int i = 1; i <= 32; i++) if (old >> (i & 31) & 1u) n += put(i, 1);
    for (int i = 1; i <= 10; i++) if (sv->endings_mask >> i & 1u) n += put(4 + i, 1);
    if (sv->fam_won_once) n += put(2, 1);
    if (sv->game_level >= 4) n += put(34, 1);
    if (sv->game_level >= 5) n += put(24, 1);
    if (sv->one_night) n += put(27, 1);
    for (int i = 0; i < 3; i++) if (sv->keys_ever >> i & 1u) n += put(29 + i, 1);   /* save_key_bit: prata, ouro, fragmento */
    if (n) {
        TR_LOG("[TROFEU] %d conquistas de antes, tiradas do save", n);
        if (g_hook) g_hook();
    }
    return n;
}

void pk_trophy_drink(int d)
{
    static const uint8_t k[][2] = { { 30, 4 }, { 50, 15 }, { 90, 16 }, { 70, 17 }, { 100, 18 }, { 110, 19 }, { 80, 20 }, { 60, 21 },
                                    { 40, 22 }, { 120, 23 } };
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++) if (k[i][0] == d) pk_trophy_unlock(k[i][1]);
}

void pk_trophy_trick(int id)
{
    if (id < 1 || id > 10) return;
    pk_trophy_unlock(3);
    if (id == 9) pk_trophy_unlock(26);
}

void pk_trophy_ending(int id) { if (id >= 1 && id <= 10) pk_trophy_unlock(4 + id); }

void pk_trophy_level(int lv)
{
    if (lv >= 4) pk_trophy_unlock(34);
    if (lv >= 5) pk_trophy_unlock(24);
}

void pk_trophy_key(const char *id)
{
    static const char *const k[3] = { "KEY_SILVER", "KEY_GOLD", "KEY_GODDESS_FRAGMENT" };
    for (int i = 0; i < 3; i++) if (!strcmp(id, k[i])) pk_trophy_unlock(29 + i);
}

void pk_trophy_coins(int before, int after) { if (before > 0 && after == 0) pk_trophy_unlock(35); }
void pk_trophy_hand_card(int id) { if (id >= 201 && id <= 204) pk_trophy_unlock(25); }

void pk_trophy_set_hook(void (*hook)(void), int np)
{
    g_np = np;
    g_hook = hook;
}

int pk_trophy_store(void)
{
    uint32_t gen = __atomic_load_n(&g_gen, __ATOMIC_ACQUIRE);
    if (gen == g_stored || !g_path[0]) return 0;
    File f = g;
    f.sum = fnv(&f, offsetof(File, sum));
    int r = pk_file_replace(g_path, &f, sizeof(f), ".bak");
    if (r == 0) g_stored = gen;
    else TR_LOG("[TROFEU] ERRO %d ao gravar %s", r, g_path);
    return r;
}
