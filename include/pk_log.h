#ifndef PK_LOG_H
#define PK_LOG_H

#include <psp2/kernel/clib.h>
#include <stdarg.h>
#include <stdio.h>

#define PK_DATA_DIR "ux0:data/pukey"
#define PK_LOG_PATH "ux0:data/pukey/log.txt"

/* pk_log.c: as linhas vao para uma fila e uma thread propria grava (abrir e fechar o log.txt custava ~20 ms por linha no Vita
 * real, na thread do jogo: 30 a 40 linhas ao montar uma tela = 0,8 s parado). pk_log_flush espera a gravacao terminar; chamar antes
 * de sair. Numa queda podem faltar as linhas que ainda estavam na fila. */
#ifdef __cplusplus
extern "C" {
#endif
void pk_log_init(void);
void pk_log_flush(void);
void pk_logf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#ifdef __cplusplus
}
#endif

#define PK_LOG_UNIMPL(feat) pk_logf("[UNIMPLEMENTED] %s (%s:%d)", (feat), __FILE__, __LINE__)

#endif /* PK_LOG_H */
