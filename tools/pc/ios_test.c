/* Teste no PC do leitor IoStore + Oodle (ooz portado).
 *   ios_test <utoc> all                 -> descomprime todos os chunks, conta falhas
 *   ios_test <utoc> dump <caminho> <out> -> extrai um arquivo (para assets_test/)
 *   ios_test <utoc> dumptype <tipo> <out> -> extrai o 1o chunk de um tipo (5 = ScriptObjects)
 *   ios_test <utoc> list <substring>     -> lista caminhos
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "pk_iostore.h"
#include "pk_zen.h"

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "uso: ios_test <utoc> all|dump|list ...\n");
        return 2;
    }
    PkIoStore ios;
    if (pk_ios_open(&ios, argv[1]) != 0) return 1;

    if (strcmp(argv[2], "all") == 0) {
        clock_t t0 = clock();
        uint32_t fails = 0;
        uint64_t total = 0;
        for (uint32_t i = 0; i < ios.chunk_count; i++) {
            uint8_t *buf;
            size_t n;
            if (pk_ios_read_all(&ios, i, &buf, &n) != 0) {
                if (fails < 10) fprintf(stderr, "falha chunk %u (len=%llu)\n", i, (unsigned long long)ios.chunks[i].length);
                fails++;
                continue;
            }
            total += n;
            free(buf);
        }
        double s = (double)(clock() - t0) / CLOCKS_PER_SEC;
        printf("chunks=%u falhas=%u total=%.1f MB em %.1fs (%.0f MB/s)\n", ios.chunk_count, fails,
               total / 1048576.0, s, total / 1048576.0 / (s > 0 ? s : 1));
        pk_ios_close(&ios);
        return fails ? 1 : 0;
    }
    if (strcmp(argv[2], "pfscan") == 0) {
        /* censo de formatos: procura FString "PF_xxx" (precedida de SizeX, SizeY, PackedData) em cada .uasset */
        for (uint32_t i = 0; i < ios.file_count; i++) {
            const char *p = ios.files[i].path;
            size_t pl = strlen(p);
            if (pl < 7 || strcmp(p + pl - 7, ".uasset") != 0) continue;
            uint8_t *buf; size_t n;
            if (pk_ios_read_all(&ios, ios.files[i].toc_index, &buf, &n) != 0) continue;
            for (size_t k = 16; k + 3 < n; k++) {
                if (buf[k] != 'P' || buf[k + 1] != 'F' || buf[k + 2] != '_') continue;
                int32_t ln; memcpy(&ln, buf + k - 4, 4);
                if (ln < 5 || ln > 32 || k + (size_t)ln > n || buf[k + ln - 1] != 0) continue;
                int32_t w, h; memcpy(&w, buf + k - 16, 4); memcpy(&h, buf + k - 12, 4);
                printf("%s\t%d\t%d\t%s\n", (const char *)buf + k, w, h, p);
                break;
            }
            free(buf);
        }
        pk_ios_close(&ios);
        return 0;
    }
    if (strcmp(argv[2], "texscan") == 0) {
        /* roda pk_zen_parse + pk_zen_texture_info em todo .uasset; confere tamanhos dos mips e o .ubulk */
        uint32_t ok = 0, notex = 0, bad = 0, zbad = 0, inl = 0, sep = 0;
        for (uint32_t i = 0; i < ios.file_count; i++) {
            const char *p = ios.files[i].path;
            size_t pl = strlen(p);
            if (pl < 7 || strcmp(p + pl - 7, ".uasset") != 0) continue;
            uint8_t *buf; size_t n;
            if (pk_ios_read_all(&ios, ios.files[i].toc_index, &buf, &n) != 0) continue;
            PkZenPackage z;
            int zr = pk_zen_parse(&z, buf, n);
            if (zr != 0) {
                if (zbad++ < 5) printf("zen falhou (%d): %s\n", zr, p);
                pk_zen_free(&z); free(buf); continue;
            }
            PkTexInfo t;
            int tr = z.export_count ? pk_zen_texture_info(&z, 0, &t) : -2;
            if (tr == -2) notex++;
            else if (tr != 0) { if (bad++ < 10) printf("tex falhou (%d): %s\n", tr, p); }
            else {
                int good = 1;
                for (int m = 0; m < t.mip_count; m++) {
                    if (t.mips[m].inline_offset >= 0) inl++;
                    else {
                        sep++;
                        char ub[600];
                        snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(pl - 7), p);
                        int bi = pk_ios_find(&ios, ub);
                        if (bi < 0 || (uint64_t)(t.mips[m].bulk_offset + t.mips[m].size) > ios.chunks[bi].length) {
                            if (bad < 10) printf("ubulk ruim mip%d: %s\n", m, p);
                            good = 0;
                        }
                    }
                }
                if (good) ok++; else bad++;
            }
            pk_zen_free(&z);
            free(buf);
        }
        printf("texturas ok=%u falhas=%u nao_textura=%u zen_falhou=%u mips_inline=%u mips_ubulk=%u\n",
               ok, bad, notex, zbad, inl, sep);
        pk_ios_close(&ios);
        return bad || zbad;
    }
    if (strcmp(argv[2], "list") == 0 && argc >= 4) {
        for (uint32_t i = 0; i < ios.file_count; i++)
            if (strstr(ios.files[i].path, argv[3]))
                printf("%u\t%s\t%llu\n", ios.files[i].toc_index, ios.files[i].path,
                       (unsigned long long)ios.chunks[ios.files[i].toc_index].length);
        pk_ios_close(&ios);
        return 0;
    }
    if (strcmp(argv[2], "dump") == 0 && argc >= 5) {
        int idx = pk_ios_find(&ios, argv[3]);
        if (idx < 0) { fprintf(stderr, "nao achei %s\n", argv[3]); return 1; }
        uint8_t *buf; size_t n;
        if (pk_ios_read_all(&ios, (uint32_t)idx, &buf, &n) != 0) { fprintf(stderr, "falha lendo\n"); return 1; }
        FILE *f = fopen(argv[4], "wb");
        fwrite(buf, 1, n, f);
        fclose(f);
        printf("%s -> %s (%zu bytes)\n", argv[3], argv[4], n);
        free(buf);
        pk_ios_close(&ios);
        return 0;
    }
    if (strcmp(argv[2], "dumptype") == 0 && argc >= 5) {
        /* extrai o 1o chunk de um EIoChunkType (ex.: 5 = ScriptObjects no global.utoc) */
        int type = atoi(argv[3]);
        for (uint32_t i = 0; i < ios.chunk_count; i++) {
            if (ios.chunks[i].type != type) continue;
            uint8_t *buf; size_t n;
            if (pk_ios_read_all(&ios, i, &buf, &n) != 0) { fprintf(stderr, "falha lendo\n"); return 1; }
            FILE *f = fopen(argv[4], "wb");
            fwrite(buf, 1, n, f);
            fclose(f);
            printf("chunk %u tipo %d -> %s (%zu bytes)\n", i, type, argv[4], n);
            free(buf);
            pk_ios_close(&ios);
            return 0;
        }
        fprintf(stderr, "sem chunk do tipo %d\n", type);
        return 1;
    }
    fprintf(stderr, "comando invalido\n");
    return 2;
}
