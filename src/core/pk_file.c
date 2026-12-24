#include "pk_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __vita__
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>

struct PkFile {
    volatile SceUID fd;
    int64_t size;
    int reopened;
    char path[];
};

static unsigned g_io_errors;
unsigned pk_file_errors(void) { return __atomic_load_n(&g_io_errors, __ATOMIC_RELAXED); }

PkFile *pk_file_open(const char *path) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return NULL;
    size_t n = strlen(path) + 1;
    PkFile *f = (PkFile *)malloc(sizeof(PkFile) + n);
    if (!f) {
        sceIoClose(fd);
        return NULL;
    }
    memcpy(f->path, path, n);
    f->fd = fd;
    f->reopened = 0;
    f->size = sceIoLseek(fd, 0, SCE_SEEK_END);
    if (f->size < 0) {
        sceIoClose(fd);
        free(f);
        return NULL;
    }
    return f;
}

/* O arquivo pode ter ficado invalido (volta da suspensao, cartao que falhou): abre de novo. O descritor velho NAO e fechado: outra thread
 * pode estar lendo por ele, e o numero reaproveitado por outro arquivo daria dados trocados. No maximo 8 por arquivo. */
static void reopen(PkFile *f, SceUID bad) {
    SceUID fd = sceIoOpen(f->path, SCE_O_RDONLY, 0);
    if (fd < 0) return;
    if (__atomic_add_fetch(&f->reopened, 1, __ATOMIC_RELAXED) > 8 || !__atomic_compare_exchange_n(&f->fd, &bad, fd, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        sceIoClose(fd);   /* outra thread ja trocou */
}

int pk_file_read_at(PkFile *f, int64_t off, void *dst, size_t len) {
    uint8_t *p = (uint8_t *)dst;
    int tries = 0;
    while (len) {
        SceSize chunk = len > (16u << 20) ? (16u << 20) : (SceSize)len;
        SceUID fd = f->fd;
        int r = sceIoPread(fd, p, chunk, off);
        if (r < 0) {   /* tenta mais 3 vezes: 20, 80 e 320 ms */
            __atomic_add_fetch(&g_io_errors, 1, __ATOMIC_RELAXED);
            sceClibPrintf("[IO] %s: 0x%08X em %lld\n", f->path, (unsigned)r, (long long)off);
            static int s_dead;   /* cartao morto: para de esperar a cada leitura */
            if (tries == 3 || s_dead > 20) { s_dead++; return -1; }
            sceKernelDelayThread(20000u << (2 * tries++));
            reopen(f, fd);
            continue;
        }
        if (r == 0) return -1;
        p += r;
        off += r;
        len -= (size_t)r;
    }
    return 0;
}

void pk_file_close(PkFile *f) {
    if (!f) return;
    sceIoClose(f->fd);
    free(f);
}

#else /* PC (gcc do MSYS2) */
#include <stdio.h>

struct PkFile {
    FILE *fp;
    int64_t size;
};

PkFile *pk_file_open(const char *path) {
    static const char k[] = "ux0:data/pukey/conv/";   /* testes no PC: a pasta conv do Vita e PK_CONV ou data_out */
    char map[700];
    if (!strncmp(path, k, sizeof(k) - 1)) { const char *c = getenv("PK_CONV"); snprintf(map, sizeof(map), "%s/%s", c && *c ? c : "data_out", path + sizeof(k) - 1); path = map; }
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    PkFile *f = (PkFile *)malloc(sizeof(PkFile));
    if (!f) {
        fclose(fp);
        return NULL;
    }
    f->fp = fp;
    _fseeki64(fp, 0, SEEK_END);
    f->size = _ftelli64(fp);
    return f;
}

int pk_file_read_at(PkFile *f, int64_t off, void *dst, size_t len) {
    if (_fseeki64(f->fp, off, SEEK_SET) != 0) return -1;
    return fread(dst, 1, len, f->fp) == len ? 0 : -1;
}

void pk_file_close(PkFile *f) {
    if (!f) return;
    fclose(f->fp);
    free(f);
}
#endif

/* ---- gravacao que nunca deixa o arquivo pela metade ---- */
#ifdef __vita__
static int put(const char *path, const void *d, size_t n) {
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return -1;
    int w = sceIoWrite(fd, d, (SceSize)n);
    sceIoSyncByFd(fd, 0);   /* sem suporte nao e erro: quem decide e a releitura (same) */
    int c = sceIoClose(fd);
    return w == (int)n && c >= 0 ? 0 : -2;   /* cartao cheio = escrita curta ou erro */
}
static int there(const char *path) { SceIoStat st; return sceIoGetstat(path, &st) >= 0; }
static void del(const char *path) { sceIoRemove(path); }
static int move(const char *a, const char *b) { return sceIoRename(a, b) >= 0 ? 0 : -1; }
#else
static int put(const char *path, const void *d, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = fwrite(d, 1, n, f);
    return fclose(f) == 0 && w == n ? 0 : -2;
}
static int there(const char *path) { FILE *f = fopen(path, "rb"); if (f) fclose(f); return f != NULL; }
static void del(const char *path) { remove(path); }
static int move(const char *a, const char *b) { return rename(a, b); }
#endif

static int same(const char *path, const void *d, size_t n) {
    PkFile *f = pk_file_open(path);
    if (!f) return 0;
    uint8_t b[512];
    int ok = pk_file_size(f) == (int64_t)n;
    for (size_t o = 0; ok && o < n; o += sizeof(b)) {
        size_t k = n - o < sizeof(b) ? n - o : sizeof(b);
        ok = pk_file_read_at(f, (int64_t)o, b, k) == 0 && memcmp(b, (const uint8_t *)d + o, k) == 0;
    }
    pk_file_close(f);
    return ok;
}

int pk_file_replace(const char *path, const void *data, size_t len, const char *keep_ext) {
    char tmp[256], old[256];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) return -1;
    snprintf(old, sizeof(old), "%s%s", path, keep_ext ? keep_ext : "");
    int r = put(tmp, data, len);
    if (r == 0 && !same(tmp, data, len)) r = -3;
    if (r != 0) { del(tmp); return r; }   /* o arquivo de antes continua la */
    if (there(path)) {
        if (keep_ext) { del(old); if (move(path, old) != 0) del(path); }
        else del(path);
    }
    return move(tmp, path) == 0 ? 0 : -4;   /* -4: os dados estao no .tmp, que a leitura tambem procura */
}

int64_t pk_file_size(PkFile *f) { return f->size; }
