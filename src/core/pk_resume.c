/* Busca em andamento no save: ver pk_resume.h. */
#include "pk_resume.h"

#include <string.h>

void pk_resume_export(PkSave *sv, const PkSoulSys *ss, const PkResume *r)
{
    sv->srch_on = 1;
    sv->srch_win = r->win;
    sv->srch_left = r->left;
    sv->srch_fam_alc = r->fam_alcohol;
    for (int i = 0; i < PK_SAVE_MAX_SPOTS; i++)
        sv->srch_soul[i] = ss->assign[i] > 0 && ss->assign[i] <= ss->ndef ? ss->def[ss->assign[i] - 1].hash : 0;
    sv->srch_nrab = r->nrab > PK_SAVE_MAX_RAB ? PK_SAVE_MAX_RAB : r->nrab;
    for (int i = 0; i < sv->srch_nrab; i++) {
        sv->srch_rab_spot[i] = (int8_t)r->rab[i].spot;
        sv->srch_rab_memo[i] = (int8_t)r->rab[i].memo;
        sv->srch_rab_found[i] = r->found[i];
    }
}

int pk_resume_apply(const PkSave *sv, PkSoulSys *ss, PkResume *r)
{
    memset(r, 0, sizeof(*r));
    if (!sv->srch_on) return -1;
    r->win = sv->srch_win != 0;
    r->left = sv->srch_left > 0 ? sv->srch_left : 0;
    r->fam_alcohol = sv->srch_fam_alc > 0 ? sv->srch_fam_alc : 0;
    memset(ss->assign, 0, sizeof(ss->assign));
    for (int i = 0; i < PK_SAVE_MAX_SPOTS; i++)
        if (sv->srch_soul[i]) ss->assign[i] = pk_soul_find_hash(ss, sv->srch_soul[i]) + 1;   /* desconhecida: -1 + 1 = 0 */
    for (int i = 0; i < sv->srch_nrab; i++) {
        int s = sv->srch_rab_spot[i], m = sv->srch_rab_memo[i];
        if (s < 0 || s >= PK_RABBIT_SPOTS) continue;
        r->rab[r->nrab].spot = s;
        r->rab[r->nrab].memo = m >= 0 && m < PK_TIP_COUNT ? m : -1;
        r->found[r->nrab++] = sv->srch_rab_found[i];
    }
    return 0;
}
