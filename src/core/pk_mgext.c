/* Comandos e condicoes de script ligados ao jogo principal: ver pk_mgext.h */
#include "pk_mgext.h"

#include <stdio.h>
#include <string.h>

#include "pk_growth.h"
#include "pk_run.h"
#include "pk_trophy.h"
#include "pk_smesh.h"   /* pk_game_path_to_ios */

#ifdef __vita__
#include "pk_log.h"
#define MX_LOG pk_logf
#else
#define MX_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define LOSE_BGM "/Game/Bacchus/Audio/BGM/bgm160"

static const struct { int n, cost; } k_skip[2] = { { 5, 400 }, { 10, 800 } };   /* ChallengeSkipOptions, ctor 0x144de6870 */

static int can_advance(const PkMainGame *m, int n)
{
    for (int i = 0; i < 2; i++)
        if (k_skip[i].n == n)
            return m->game_level == 5 && m->adv_enabled && k_skip[i].cost <= m->coins && m->level_wins + 1 + n <= 99;
    return 0;
}

int pk_mgext_get(const PkMainGame *m, const char *prop, double *out)
{
    if (!strcmp(prop, "SeenFirstPlayHelp")) *out = (m->save_res[PKR_FLAGS] & PKR_F_FIRST_HELP) != 0;
    else if (!strcmp(prop, "FamAlcoholPercent")) {
        int mx = m->fam_alcohol_max > 0 ? m->fam_alcohol_max : 1;
        *out = m->fam_alcohol * 100 / mx;
    }
    else if (!strcmp(prop, "ChallengeCanAdvance5")) *out = can_advance(m, 5);
    else if (!strcmp(prop, "ChallengeCanAdvance10")) *out = can_advance(m, 10);
    else if (!strcmp(prop, "ChallengeBGMLevel")) *out = m->game_level == 5 ? (double)m->save_res[PKR_CH_BGM] : 0.0;
    else return -1;
    return 0;
}

int pk_mgext_set(PkMainGame *m, const char *prop, double v)
{
    int iv = (int)v;
    if (!strcmp(prop, "ChallengeBGMLevel")) {
        m->save_res[PKR_CH_BGM] = (uint32_t)(iv > 0 ? iv : 0);
        MX_LOG("[MAIN] trilha do desafio: nivel %d", iv);
    } else if (!strcmp(prop, "AdvanceChallengeRounds")) {   /* paga e pula n rodadas */
        for (int i = 0; i < 2; i++) {
            if (k_skip[i].n != iv || !can_advance(m, iv)) continue;
            pk_maingame_ctx_set(m, 3, "AddCoin", -k_skip[i].cost);
            m->level_wins += iv;
            MX_LOG("[MAIN] desafio: pula %d rodadas (-%d moedas), proxima %d", iv, k_skip[i].cost, m->level_wins + 1);
        }
    } else if (!strncmp(prop, "Achievement:", 12)) {   /* comando Unlock dos scripts */
        const char *d = strpbrk(prop + 12, "0123456789");
        int id = 0;
        if (d) sscanf(d, "%d", &id);
        if (id > 0) pk_trophy_unlock(id);
        /* registro da v1.0.x, mantido no save: 1..31 no proprio bit, 32 no bit 0 */
        if (id > 0 && id <= 32 && !(m->save_res[PKR_ACHIEVEMENTS] >> (id & 31) & 1u)) {
            m->save_res[PKR_ACHIEVEMENTS] |= 1u << (id & 31);
            if (m->host.on_save) m->host.on_save(m->host.user);
        }
        MX_LOG("[MAIN] conquista %s (0x%x)", prop + 12, (unsigned)m->save_res[PKR_ACHIEVEMENTS]);
    } else if (!strcmp(prop, "SetPresentationLevel")) {   /* visual do nivel (CS_EVENT_230_00) ate a proxima partida */
        m->present_lv = (int)v;
        MX_LOG("[MAIN] nivel do visual: %d", m->present_lv);
    } else {
        MX_LOG("[UNIMPLEMENTED] MainGame: %s", prop);
        return 0;
    }
    return 1;
}

/* som de contagem (SoundCue com SoundNodeSwitch "Index"), um por quadro no maximo; 'due' = passos ja vencidos */
static void count_se(PkMainGame *m, const PkChobiCmd *k, int due)
{
    char b[32];
    if (due <= m->cnt_snd || !k->path[0]) return;
    m->cnt_snd = due;
    m->cnt_idx++;
    pk_board_count_sound(!strstr(k->path, "Count_Down"), m->cnt_idx, b, sizeof(b));
    if (m->host.se) m->host.se(m->host.user, b);
}

int pk_mgext_cmd(PkMainGame *m, const PkChobiCmd *k, int phase, float t, int next)
{
    const char *n = k->cls + 17;   /* sem "BCS_ChobiCommand_" */
    (void)t;
    (void)next;
    if (!strncmp(n, "ShowGrowthScreen", 16) || !strcmp(n, "ShowLevelUp")) {
        int lv = n[4] == 'L', left = n[16] && !lv;
        if (!phase) {
            m->growth_res = 0;
            return pk_growth_open(m, lv ? PKGR_LEVEL_UP : left ? PKGR_LEFT_ONLY : PKGR_SCREEN, k->key) != 0;
        }
        if (lv && m->growth_res) {
            m->growth_res = 0;
            pk_growth_close(m);
            return 1;
        }
        /* continuar/titulo: o host troca de mapa e interrompe o script */
        if (m->growth_res) pk_maingame_growth_end(m);
        return !m->growth && !m->want_title && !m->want_retry;
    }
    if (!strcmp(n, "ShowEnding")) {
        if (phase) return !pk_ending_busy(m);
        PkEndingArgs a = { k->path, k->key, k->list[0], k->list[1], k->f[0], k->f[1], { k->v[0], k->v[1] }, k->b[0] };
        return pk_ending_show(m, &a) != 0 || !k->b[1];
    }
    if (!strcmp(n, "ShowMainGameHud")) return 1;   /* WB_MainGame ja existe (pk_hud) */
    if (!strcmp(n, "CountUpFamAlcoholMax")) {   /* 0x144d69520: o maximo da Fam no placar conta ate o do nivel atual */
        if (!phase) {
            m->cnt_from = m->fam_alcohol_max;
            m->cnt_to = pk_maingame_fam_max(m);
            m->cnt_snd = m->cnt_idx = 0;
            MX_LOG("[MAIN] placar: maximo da Fam %d -> %d", m->cnt_from, m->cnt_to);
        }
        if (m->chobi && k->b[0] && m->chobi->fade > 0.0f && t < 10.0f) { m->cnt_t0 = t; return 0; }   /* WaitForFade */
        float a = k->f[0] > 0.0f ? (t - m->cnt_t0) / k->f[0] : 1.0f;
        a = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
        m->fam_alcohol_max = m->cnt_from + (int)((float)(m->cnt_to - m->cnt_from) * a);
        int d = m->cnt_to > m->cnt_from ? m->cnt_to - m->cnt_from : 0;
        count_se(m, k, pk_board_sound_steps((int)((float)d * a), d, (int)k->f[1]));
        return a >= 1.0f;
    }
    if (!strcmp(n, "ShowBoardPlayerAlcoholMaxPreview")) {   /* 0x144d717a0, tick 0x144d71c20: o alcool do jogador sobe ate o maximo */
        if (!phase) {
            if (!m->pv_on) pk_maingame_ctx_set(m, 3, "BoardPreviewPrepare", 0.0);   /* 0x144e1b770 */
            m->cnt_from = m->player_alcohol;
            m->cnt_to = m->player_alcohol_max;
            m->cnt_step = m->cnt_snd = m->cnt_idx = 0;
            MX_LOG("[MAIN] placar: alcool do jogador %d -> %d em %.2f s", m->cnt_from, m->cnt_to, (double)k->f[0]);
            MX_LOG("[UNIMPLEMENTED] placar: respingo do liquido nos tubos (0x144e44f10)");
        }
        int d = m->cnt_to - m->cnt_from, i = d;
        if (d <= 0) return 1;
        if (k->f[0] > 0.0f && t < k->f[0]) i = (int)((float)d * t / k->f[0]);
        if (i <= m->cnt_step) return i >= d;
        m->cnt_step = i;
        m->player_alcohol = m->cnt_from + i;
        m->board_snap = 1;
        count_se(m, k, pk_board_sound_steps(i, d, (int)k->f[1]));
        return i >= d;
    }
    if (!strcmp(n, "HideEnding")) {
        if (phase) return !pk_ending_busy(m);
        pk_ending_hide(m, k->f[0], k->f[1]);
        return !k->b[1];
    }
    return -1;
}

void pk_mgext_bgm(PkMainGame *m, int search)
{
    const char *p = "";
    float fade = search ? 1.0f : 2.0f;
    int key = search < 0 ? -1 : search * 100000 + m->game_level * 1000 + (search ? 0 : m->fam_alcohol);
    if (key == m->bgm_key || !m->chobi) return;
    m->bgm_key = key;
    if (search == 1) p = m->search_bgm;
    else if (search == 2) p = LOSE_BGM;
    else if (!search) {
        int best = -1, low = -1;
        for (int i = 0; i < m->nbgm; i++) {
            if (low < 0 || m->bgm[i].min < m->bgm[low].min) low = i;
            if (m->bgm[i].min <= m->fam_alcohol && (best < 0 || m->bgm[i].min > m->bgm[best].min)) best = i;
        }
        if (best < 0) best = low;
        if (best >= 0) p = m->bgm[best].path;
    }
    pk_chobi_set_base_bgm(m->chobi, p, fade, fade, !search);
}
