#include "pk_shot.h"

#include <string.h>

static uint8_t *be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; return p + 4; }

int pk_qoi_encode(const uint8_t *px, int w, int h, uint8_t *out)
{
    uint8_t *p = out, idx[64][3], q[3] = { 0, 0, 0 };
    uint8_t used[64];
    int run = 0;
    memset(idx, 0, sizeof(idx));
    memset(used, 0, sizeof(used));   /* o indice comeca com alfa 0: so vale o que ja foi escrito */
    memcpy(p, "qoif", 4);
    p = be32(be32(p + 4, (uint32_t)w), (uint32_t)h);
    *p++ = 3;
    *p++ = 0;
    for (int i = 0, n = w * h; i < n; i++, px += 4) {
        if (px[0] == q[0] && px[1] == q[1] && px[2] == q[2]) {
            if (++run == 62 || i == n - 1) { *p++ = (uint8_t)(0xC0 | (run - 1)); run = 0; }
            continue;
        }
        if (run) { *p++ = (uint8_t)(0xC0 | (run - 1)); run = 0; }
        int k = (px[0] * 3 + px[1] * 5 + px[2] * 7 + 255 * 11) & 63;
        if (used[k] && !memcmp(idx[k], px, 3)) *p++ = (uint8_t)k;
        else {
            used[k] = 1;
            memcpy(idx[k], px, 3);
            int r = (int8_t)(px[0] - q[0]), g = (int8_t)(px[1] - q[1]), b = (int8_t)(px[2] - q[2]), rg = r - g, bg = b - g;
            if (r >= -2 && r < 2 && g >= -2 && g < 2 && b >= -2 && b < 2) *p++ = (uint8_t)(0x40 | (r + 2) << 4 | (g + 2) << 2 | (b + 2));
            else if (g >= -32 && g < 32 && rg >= -8 && rg < 8 && bg >= -8 && bg < 8) {
                *p++ = (uint8_t)(0x80 | (g + 32));
                *p++ = (uint8_t)((rg + 8) << 4 | (bg + 8));
            } else { *p++ = 0xFE; memcpy(p, px, 3); p += 3; }
        }
        memcpy(q, px, 3);
    }
    memset(p, 0, 7);
    p[7] = 1;
    return (int)(p + 8 - out);
}
