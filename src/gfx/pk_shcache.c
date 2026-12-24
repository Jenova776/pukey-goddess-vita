#include "pk_shcache.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/io/stat.h>
#include <vitaGL.h>

#include "pk_log.h"

#define DIR PK_DATA_DIR "/shcache"
#define MAGIC 0x43534B50u      /* "PKSC" */
#define MAX_BIN (256 * 1024)

static int g_hit, g_miss;

/* binario do vglGetShaderBinary (serialize_shader do vitaGL): u32 n, u32 indice[n] das matrizes, GXP */
static int valid(const uint8_t *b, size_t n)
{
    uint32_t k;
    memcpy(&k, b, 4);
    return k < 64 && n > 4 + k * 4 + 64 && memcmp(b + 4 + k * 4, "GXP", 4) == 0;
}

static uint64_t fnv(const void *p, size_t n, uint64_t h)
{
    for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 1099511628211ull;
    return h;
}

void pk_shcache_stats(int *hits, int *misses) { *hits = g_hit; *misses = g_miss; }

void pk_shader_compile(unsigned shader, int vertex, const char *src)
{
    uint32_t tag[2] = { PK_SHCACHE_VERSION, (uint32_t)vertex }, h[4];   /* magica, tamanho, hash do conteudo */
    uint64_t key = fnv(src, strlen(src), fnv(tag, sizeof(tag), 14695981039346656037ull));
    char path[96];
    snprintf(path, sizeof(path), DIR "/%08x%08x.gxp", (unsigned)(key >> 32), (unsigned)key);
    FILE *f = fopen(path, "rb");
    if (f) {
        uint8_t *b = NULL;
        uint64_t c = 0;
        int ok = fread(h, sizeof(h), 1, f) == 1 && h[0] == MAGIC && h[1] > 64 && h[1] <= MAX_BIN && (b = malloc(h[1])) && fread(b, 1, h[1], f) == h[1];
        fclose(f);
        if (ok) {
            c = fnv(b, h[1], 14695981039346656037ull);
            ok = h[2] == (uint32_t)(c >> 32) && h[3] == (uint32_t)c && valid(b, h[1]);
        }
        GLint st = 0;
        if (ok) {
            glShaderBinary(1, &shader, 0, b, (GLsizei)h[1]);
            glGetShaderiv(shader, GL_COMPILE_STATUS, &st);
        }
        free(b);
        if (st) { g_hit++; return; }
        pk_logf("[SHCACHE] %s recusado: compila de novo", path);
    }
    g_miss++;
    glShaderSource(shader, 1, &src, NULL);
    glCompileShader(shader);
    GLint st = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &st);
    if (!st) return;
    uint8_t *b = malloc(MAX_BIN);
    GLsizei n = 0;
    if (b) vglGetShaderBinary(shader, MAX_BIN, &n, b);
    if (n > 64 && n < MAX_BIN && valid(b, (size_t)n)) {
        static int dir;
        if (!dir) { sceIoMkdir(DIR, 0777); dir = 1; }
        uint64_t c = fnv(b, (size_t)n, 14695981039346656037ull);
        h[0] = MAGIC; h[1] = (uint32_t)n; h[2] = (uint32_t)(c >> 32); h[3] = (uint32_t)c;
        f = fopen(path, "wb");
        int ok = f && fwrite(h, sizeof(h), 1, f) == 1 && fwrite(b, 1, (size_t)n, f) == (size_t)n;
        if (f) ok = fclose(f) == 0 && ok;
        if (!ok) { remove(path); pk_logf("[SHCACHE] nao gravou %s", path); }
    } else pk_logf("[SHCACHE] sem binario do shader (%d bytes)", (int)n);
    free(b);
}
