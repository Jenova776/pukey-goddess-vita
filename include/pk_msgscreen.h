#ifndef PK_MSGSCREEN_H
#define PK_MSGSCREEN_H

#include "pk_install.h"

/* Confere a instalacao (antes do vglInit) e, se faltar algo, mostra a tela de aviso direto no framebuffer. Volta se da para seguir; senao
 * termina o programa quando a pessoa aperta um botao. */
void pk_msgscreen_install(void);
void pk_msgscreen_release(void);   /* a cada quadro: devolve a memoria do aviso depois que o jogo ja esta na tela */
/* Falha descoberta depois (arquivo que abre mas nao presta): mostra 'path' como estragado e termina. Pode ser chamada com o vitaGL ligado,
 * so da thread principal. Nao volta. */
void pk_msgscreen_fatal(const char *path, int group) __attribute__((noreturn));

#endif
