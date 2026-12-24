#ifndef PK_CONVPATH_H
#define PK_CONVPATH_H

/* Nome das texturas convertidas dentro de conv/Tex (usado por pk_texture.c e tools/pc/tex_convert.c; o
 * tools/flatten_conv.py aplica a mesma regra em saidas antigas).
 * O sceIo do Vita3K recusa (0x80010016, EINVAL) caminhos com mais de 10 niveis depois de "ux0:" (medido em 2026-12-22: 10
 * abre, 11 nao, qualquer que seja o comprimento). "data/pukey/conv/Tex" ja gasta 4 -> o relativo pode ter 6 niveis (5
 * barras); acima disso as ultimas pastas se juntam ao nome do arquivo com '+'. */
#include <stdio.h>
#include <string.h>

#define PK_CONV_MAX_SLASHES 5

/* rel = caminho do .uasset sem "<Projeto>/Content/"; out = relativo a conv/Tex, com .pktx */
static inline void pk_conv_tex_rel(const char *rel, char *out, size_t cap)
{
    size_t n = strlen(rel);
    if (n > 7 && !strcmp(rel + n - 7, ".uasset")) n -= 7;
    snprintf(out, cap, "%.*s.pktx", (int)n, rel);
    int k = 0;
    for (char *p = out; *p; p++)
        if (*p == '/' && ++k > PK_CONV_MAX_SLASHES) *p = '+';
}

#endif /* PK_CONVPATH_H */
