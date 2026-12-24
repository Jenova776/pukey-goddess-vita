#ifndef PK_MG_INT_H
#define PK_MG_INT_H

/* Ajudas de pk_maingame.c usadas por pk_trick.c / pk_trickui.c (nao e API). */

#include "pk_maingame.h"

#ifdef __vita__
#include "pk_log.h"
#define MG_LOG pk_logf
#else
#include <stdio.h>
#define MG_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

int  pkmg_rand(PkMainGame *m);                       /* rand() 0..32767 */
int  pkmg_rand_range(PkMainGame *m, int a, int b);   /* FMath::RandRange */
const char *pkmg_soft(const PkZenPackage *z, const uint8_t *d, char *out, size_t cap);
int  pkmg_int(const PkPropVal *v, int n, const char *name, int def);
int  pkmg_bool(const PkPropVal *v, int n, const char *name, int def);
const char *pkmg_loc(const PkMainGame *m, const char *key);
void pkmg_se(PkMainGame *m, const char *name);
int  pkmg_can_use(const PkMainGame *m, const PkHandCard *hc, int *reason);
int  pkmg_eff_rank(const PkMainGame *m, int skill_idx);
void pkmg_refresh_limits(PkMainGame *m);
int  pkmg_drink_unlocked(const PkMainGame *m, int drink_id);

#endif /* PK_MG_INT_H */
