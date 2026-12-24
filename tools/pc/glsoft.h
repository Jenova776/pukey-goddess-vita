#ifndef GLSOFT_H
#define GLSOFT_H
#include <stdint.h>
#include "pk_cardburn.h"
enum { GLS_TEXT = 0, GLS_IMAGE, GLS_VIDEO, GLS_BURN, GLS_OPAQUE, GLS_MODES };
typedef struct { int draws, quads, verts; long px, zero, opaque; } GlsStat;   /* px sombreados; zero = alfa 0 ou descartado */
extern uint8_t *glsoft_fb;   /* 960x544 RGB */
extern GlsStat glsoft_stat[GLS_MODES];
void glsoft_verbose(int v);
void glsoft_report(const char *what);
const uint8_t *glsoft_level(unsigned tex, int level, int *w, int *h);   /* RGBA8 */
int  glsoft_nearest(unsigned tex);
#endif
