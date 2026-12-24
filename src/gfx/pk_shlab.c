#include "pk_shlab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>
#include <vitashark.h>

#include "pk_log.h"

#define DIR "ux0:data/pukey/shlab"

/* cabecalho SceGxmProgram (o mesmo de tools/gxp_info.py) */
static void report(GLuint sh, const char *name, const char *extra)
{
    GLsizei n = 0;
    uint8_t *b = malloc(256 * 1024);
    if (!b) return;
    vglGetShaderBinary(sh, 256 * 1024, &n, b);
    int o = -1;
    for (int i = 0; i + 0x48 <= n && i < 4096; i++) if (!memcmp(b + i, "GXP", 4)) { o = i; break; }
    if (o < 0) pk_logf("[SHLAB] %s %s sem binario (%d bytes)", name, extra, (int)n);
    else {
        uint32_t ins, sec;
        uint16_t pa, sa;
        memcpy(&ins, b + o + 0x3C, 4);
        memcpy(&sec, b + o + 0x44, 4);
        memcpy(&pa, b + o + 0x30, 2);
        memcpy(&sa, b + o + 0x32, 2);
        pk_logf("[SHLAB] %-28s %s instr=%u sec=%u pa=%u sa=%u", name, extra, (unsigned)ins, (unsigned)sec, pa, sa);
    }
    free(b);
}

void pk_shlab_note(unsigned shader, const char *name)
{
    static int on = -1;
    if (on < 0) {
        FILE *f = fopen("ux0:data/pukey/shlab_note", "rb");
        on = f != NULL;
        if (f) fclose(f);
    }
    if (on) report(shader, name, "");
}

int pk_shlab_run(void)
{
    FILE *l = fopen(DIR "/list.txt", "r");
    if (!l) return 0;
    char line[256], fn[128], ty[4];
    int o, m, p, i;
    while (fgets(line, sizeof(line), l)) {
        if (sscanf(line, "%127s %3s %d %d %d %d", fn, ty, &o, &m, &p, &i) != 6) continue;
        char path[200], ex[48];
        snprintf(path, sizeof(path), DIR "/%s", fn);
        FILE *f = fopen(path, "rb");
        if (!f) { pk_logf("[SHLAB] sem %s", fn); continue; }
        char *src = calloc(1, 65536);
        size_t n = src ? fread(src, 1, 65535, f) : 0;
        fclose(f);
        if (!n) { free(src); continue; }
        vglSetupRuntimeShaderCompiler((shark_opt)o, m, p, i);
        GLuint s = glCreateShader(ty[0] == 'v' ? GL_CG_VERTEX_SHADER_EXT : GL_CG_FRAGMENT_SHADER_EXT);
        const char *c = src;
        glShaderSource(s, 1, &c, NULL);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        snprintf(ex, sizeof(ex), "O%d m%d p%d i%d", o, m, p, i);
        if (ok) report(s, fn, ex);
        else {
            char e[512] = "";
            glGetShaderInfoLog(s, sizeof(e), NULL, e);
            pk_logf("[SHLAB] %s %s NAO COMPILOU: %s", fn, ex, e);
        }
        glDeleteShader(s);
        free(src);
    }
    fclose(l);
    pk_logf("[SHLAB] fim");
    return 1;
}
