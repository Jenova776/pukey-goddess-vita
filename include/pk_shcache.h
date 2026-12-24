#ifndef PK_SHCACHE_H
#define PK_SHCACHE_H

/* Compila um shader CG guardando o resultado em ux0:data/pukey/shcache/<hash do texto>.gxp: a 1a vez usa o libshacccg (ate
 * segundos por programa), as seguintes so leem o arquivo. Texto diferente = outro arquivo. Apagar a pasta e seguro.
 * Mudou a versao do vitaGL ou as opcoes do compilador: subir PK_SHCACHE_VERSION (entra no hash). */
#define PK_SHCACHE_VERSION 1u

void pk_shader_compile(unsigned shader, int vertex, const char *src);   /* conferir GL_COMPILE_STATUS depois */
void pk_shcache_stats(int *hits, int *misses);

#endif /* PK_SHCACHE_H */
