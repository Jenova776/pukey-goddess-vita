/* Experimento: tenta descomprimir o 1o bloco de uma entrada do pak com varios deslocamentos de inicio.
 * pak_probe <pak> <caminho> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_oodle.h"
#include "pk_pak.h"

int main(int argc, char **argv) {
    PkPak pak;
    if (argc < 3 || pk_pak_open(&pak, argv[1]) != 0) return 1;
    int i = pk_pak_find(&pak, argv[2]);
    if (i < 0) return 1;
    const PkPakEntry *e = &pak.entries[i];
    uint32_t cs = pak.block_sizes[e->first_block];
    uint32_t bu = (uint32_t)(e->size < e->block_size ? e->size : e->block_size);
    printf("offset=%lld size=%lld csize=%lld blocks=%u bsize=%u cs0=%u\n", (long long)e->offset, (long long)e->size,
           (long long)e->csize, e->block_count, e->block_size, cs);
    uint8_t hdr[128];
    pk_file_read_at(pak.f, e->offset, hdr, sizeof(hdr));
    printf("hdr:");
    for (int k = 0; k < 96; k++) printf("%s%02x", k % 16 ? " " : "\n  ", hdr[k]);
    printf("\n");
    uint8_t *c = malloc(cs + 64), *u = malloc(bu + 64);
    for (int d = 45; d <= 85; d++) {
        pk_file_read_at(pak.f, e->offset + d, c, cs);
        memset(u, 0xCC, bu);
        int r = pk_oodle_decompress(c, cs, u, bu);
        if (r == (int)bu) printf("delta=%d ok: %02x %02x %02x %02x %02x %02x %02x %02x\n", d, u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7]);
    }
    return 0;
}
