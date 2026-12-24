/* Comandos de script descritos por tabela (incluido por pk_chobi.c). Padroes = construtores das classes
 * BCS_ChobiCommand_* no executavel (enderecos ctor/Execute nos comentarios de cada um).
 * Campos: f float, i int em f[], v float em v[], V vetor em v[], b bool/enum em b[], e enum em col[], c FColor em col[],
 * p SoftObjectPath em path, k chave de texto em key, n FName em key, s FString em key, t chave de texto em list[]. */

enum {
    PKX_NONE = 0, PKX_HOST, PKX_CTX, PKX_CTX_NAME, PKX_CONFIRM, PKX_WAIT, PKX_LOCAL, PKX_NOP
};

static const struct { const char *cls; uint8_t id; const char *spec; } k_ext[] = {
    { "ShowGrowthScreen", PKX_HOST, "k=RetryText" },
    { "ShowGrowthScreenLeftOnly", PKX_HOST, "k=RetryText" },
    { "ShowLevelUp", PKX_HOST, "f0=FadeSeconds:0.5 f1=MaxWaitSeconds" },
    { "ShowEnding", PKX_HOST, "p=Image k=Heading t0=Voice t1=Name f0=FadeSeconds:0.5 f1=Zoom:1 v0=FocusX:0.5 v1=FocusY:0.5 "
                              "b0=Layout b1=Wait:1" },
    { "HideEnding", PKX_HOST, "f0=FadeSeconds f1=KeepBackSeconds b1=Wait:1" },
    { "RetryFromSearchOnRetry", PKX_CTX, "" },
    { "RetryFromPreviousSearchOnRetry", PKX_CTX, "" },
    { "RetryFromLastBattleOnRetry", PKX_CTX, "" },
    { "SetChallengeBGMLevel", PKX_CTX, "i0=Level" },
    { "AdvanceChallengeRounds", PKX_CTX, "i0=Count:5" },
    { "SetPresentationLevel", PKX_CTX, "i0=Level:1" },
    { "Achievement", PKX_CTX_NAME, "n=AchievementId" },
    { "ReleaseWinCamera", PKX_CTX, "" },
    { "WaitConfirm", PKX_CONFIRM, "k=Message" },
    { "WaitCameraFade", PKX_WAIT, "f0=MaxWaitSeconds:10" },
    /* camada avulsa (pk_overlay.h) e estado do proprio script */
    { "ShowOverkillBonus", PKX_LOCAL, "k=Text" },
    { "HideOverkillBonus", PKX_LOCAL, "" },
    { "ShowComicImageOverlay", PKX_LOCAL, "p=Image f0=FadeSeconds:0.3 V0=Center:50 f1=Height:100 f2=Angle" },
    { "ShowGlowImage", PKX_LOCAL, "p=Image V0=Position:50 f0=FadeSeconds:0.5 f1=Height:50 f2=Angle v5=PulseSeconds:1.2" },
    { "HideGlowImages", PKX_LOCAL, "f0=FadeSeconds:0.3" },
    { "ShowDeathCall", PKX_LOCAL, "k=Text p=Sound f0=FadeSeconds:2.5 f1=Size:7 f2=Scale:1.1 v0=ScaleSeconds:6 v1=BandHeight:18 "
                                  "v2=Volume:1 b0=Wait b1=Band:1 c=Color" },
    { "HideDeathCall", PKX_LOCAL, "f0=FadeSeconds:1 b0=Wait:1" },
    { "PlayFullscreenFlipbook", PKX_LOCAL, "p=Flipbook b0=Wait:1 b1=Loop f0=Opacity:1 f1=FadeIn f2=FadeOut v0=Height:100 "
                                           "v1=MaxWaitSeconds:10" },
    { "StopFullscreenFlipbook", PKX_LOCAL, "f0=FadeOut:-1 b0=Wait" },
    { "PlayFamTrickCutIn", PKX_LOCAL, "p=Table" },
    { "PreloadFamTrickCutIn", PKX_LOCAL, "p=Table" },
    { "ShowNoise", PKX_LOCAL, "f0=FadeSeconds:0.1 f1=Opacity:1 f2=Fps:24" },
    { "HideNoise", PKX_LOCAL, "f0=FadeSeconds:0.1" },
    { "PlayStaffRoll", PKX_LOCAL, "p=Data b0=Wait:1 b1=KeepOnEnd f0=FadeSeconds:0.5 f1=MaxWaitSeconds" },
    { "MoveComicImage", PKX_LOCAL, "V0=Offset f0=Scale:1 f1=Duration e0=Ease:1 b0=Wait" },
    { "StopSE", PKX_LOCAL, "n=Name f0=FadeOutTime:0.5" },
    { "SetVoiceEffect", PKX_LOCAL, "s=Profile f0=Fade:-1" },
    { "ClearVoiceEffect", PKX_LOCAL, "f0=Fade:-1" },
    { "LockInput", PKX_LOCAL, "f0=Seconds" },
    { "ShowLevelRoundBanner", PKX_LOCAL, "" },
    { "PreloadFamAnim", PKX_NOP, "" },   /* so adianta a abertura do video: o decodificador ja abre em ms */
    { "WaitScriptTime", PKX_LOCAL, "f0=Seconds" },
    { "WaitMovieTime", PKX_LOCAL, "f0=Seconds f1=MaxWaitSeconds:10" },
    { "StartComicNoSkip", PKX_LOCAL, "" },
    /* cena (main.c) */
    { "PauseMovie", PKX_HOST, "" },
    { "PlaySequence", PKX_HOST, "p=Sequence b0=HideHud b1=HidePlayer" },
    { "SetScreenDark", PKX_HOST, "f0=DarkAdd:0.35 f1=Duration:0.5 b0=Wait" },
    { "ResetScreenDark", PKX_HOST, "f1=Duration:0.5 b0=Wait" },
    { "CameraShake", PKX_HOST, "g=Rig f0=Duration:0.5 b0=Wait" },
    { "SpawnActor", PKX_HOST, "p=ActorClass V0=Location n=Name" },
    { "SpawnEffect", PKX_HOST, "p=Effect V0=Location n=Name" },
    { "StopEffect", PKX_HOST, "n=Name" },
    { "StopEffectImmediate", PKX_HOST, "n=Name" },
    { "DestroyActor", PKX_HOST, "n=Name" },
    { "SetActorTexture", PKX_HOST, "n=Name p=Texture" },
    { "VanishActor", PKX_HOST, "n=Name p=SE b1=Wait:1" },
    { "ArrangeGlassesSymmetric", PKX_HOST, "f0=SpacingScale:2" },
    { "BreakAllGlasses", PKX_HOST, "p=Effect V0=Offset f0=Scale:0.06" },
    { "CountUpFamAlcoholMax", PKX_HOST, "p=StepSound f0=Duration:1 b0=WaitForFade:1 f1=MaxStepSounds:9" },
    { "ShowMainGameHud", PKX_HOST, "" },
    { "ShowBoardPlayerAlcoholMaxPreview", PKX_HOST, "p=StepSound f0=Duration:1 f1=MaxStepSounds:9" },
    { "TiltBoard", PKX_HOST, "b0=Reset" },
    { "SetGoddessFragmentDisplayHidden", PKX_HOST, "b0=bHidden:1" },
};
#define N_EXT ((int)(sizeof(k_ext) / sizeof(k_ext[0])))

static float spec_def(const char *d) { return d ? (float)atof(d) : 0.0f; }

static void ext_load(PkChobiCmd *c, const PkSchema *s, const PkZenPackage *z, const PkPropVal *v, int cnt)
{
    if (strncmp(c->cls, "BCS_ChobiCommand_", 17)) return;
    int e = -1;
    for (int i = 0; i < N_EXT; i++) if (!strcmp(c->cls + 17, k_ext[i].cls)) e = i;
    if (e < 0) return;
    c->kind = PKC_EXT;
    c->ext = (uint8_t)e;
    char spec[256], *save = NULL;
    snprintf(spec, sizeof(spec), "%s", k_ext[e].spec);
    for (char *t = strtok_r(spec, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
        char *eq = strchr(t, '=');
        if (!eq) continue;
        char *dp = strchr(eq, ':');
        *eq = 0;
        if (dp) *dp++ = 0;
        const PkPropVal *p = pk_uprops_find(v, cnt, eq + 1);
        int k = t[1] ? t[1] - '0' : 0;
        char nb[96];
        const char *nm;
        switch (t[0]) {
        case 'f': c->f[k] = p ? pk_prop_f32(p) : spec_def(dp); break;
        case 'i': c->f[k] = p ? (float)pk_prop_i32(p) : spec_def(dp); break;
        case 'v': c->v[k] = p ? pk_prop_f32(p) : spec_def(dp); break;
        case 'V':   /* Vector / Vector2D / Rotator: doubles */
            for (int j = 0; j < 3 && k + j < 6; j++) {
                double d = p && !p->zero && p->size >= 8u * (uint32_t)(j + 1) ? 0.0 : (double)(p ? 0.0f : spec_def(dp));
                if (p && !p->zero && p->size >= 8u * (uint32_t)(j + 1)) memcpy(&d, p->data + 8 * j, 8);
                if (j == 2 && (!p || p->zero || p->size < 24)) break;
                c->v[k + j] = (float)d;
            }
            break;
        case 'b':
        case 'e': {
            uint8_t x = p ? (uint8_t)pk_prop_i32(p) : (uint8_t)spec_def(dp);
            if (t[0] == 'b') c->b[k] = x;
            else c->col[k] = x;
            break;
        }
        case 'c':   /* FColor: B G R A no arquivo */
            if (p && !p->zero && p->size >= 4) {
                c->col[0] = p->data[2];
                c->col[1] = p->data[1];
                c->col[2] = p->data[0];
                c->col[3] = p->data[3];
            }
            break;
        case 'g': if (p) asset_source(s, z, p, c->path, sizeof(c->path), c->cls); break;   /* CBS_AssetSource_Asset ou _Tag */
        case 'p': if (p) soft_path(z, p, 0, c->path, sizeof(c->path), c->cls); break;
        case 'k': text_key(p, c->key, sizeof(c->key)); break;
        case 't': text_key(p, c->list[k], sizeof(c->list[0])); break;
        case 's':   /* FString (UTF-8) */
            if (p && !p->zero && p->size > 4) snprintf(c->key, sizeof(c->key), "%.*s", (int)(p->size - 4 < 47 ? p->size - 4 : 47), (const char *)p->data + 4);
            break;
        case 'n':
            nm = p ? pk_prop_name(p, z, nb, sizeof(nb)) : NULL;
            snprintf(c->key, sizeof(c->key), "%.47s", nm ? nm : "");
            break;
        default: CH_LOG("[CHOBI] tabela de comandos: campo %s", t); break;
        }
    }
}

int pk_chobi_modal_open(const PkChobi *c) { return c->cfm != NULL || (c->sui && c->sui->modal); }

int pk_chobi_tutorial(PkChobi *c, const char *title_key, const char *text_key_)
{
    return sui(c) ? pk_searchui_tutorial(c->sui, title_key, text_key_) : -1;
}

void pk_chobi_choice_fade_out(PkChobi *c)
{
    if (!c->choice) return;
    ch_play(c->choice, PKC_CH_FADE_OUT, 1);
    c->choice->closing = 1;
}

static void cfm_destroy(PkChobi *c)
{
    if (!c->cfm) return;
    pk_confirm_close(c->cfm);
    free(c->cfm);
    c->cfm = NULL;
}

static PkOverlay *ov(PkChobi *c)
{
    if (!c->ov) c->ov = pk_overlay_new(c->s, c->ios, c->text, &c->host);
    return c->ov;
}

static PkWNode *comic_cur(const PkChobi *c) { return c->comic ? c->comic->full_mode ? c->comic->full : c->comic->img : NULL; }

static const char *tr(const PkChobi *c, const char *key)
{
    const char *t = c->text && key[0] ? pk_text_get(c->text, key) : NULL;
    return t ? t : key;
}

/* PlayFamTrickCutIn 0x144d6c2b0: categoria da regra da Fam (0x144dce340; propriedade FamTrickCutIn do jogo principal) -> Flipbook
 * do DA_FamTrickCutIn (EBCS_FamTrickCutIn 1..9), Height do DA = 100, sem fade, nao espera */
static void fam_cutin(PkChobi *c, PkOverlay *o, int play)
{
    static const char *const k_pf[10] = { NULL, "TYPE-BOTTLE", "TYPE-RULE", "TYPE-CARD", "DOUBLE/PF_FAM_TRICK_TYPE-BOTTLE-BOTTLE",
        "DOUBLE/PF_FAM_TRICK_TYPE-BOTTLE-RULE", "DOUBLE/PF_FAM_TRICK_TYPE-BOTTLE-CARD", "DOUBLE/PF_FAM_TRICK_TYPE-RULE-RULE",
        "DOUBLE/PF_FAM_TRICK_TYPE-RULE-CARD", "DOUBLE/PF_FAM_TRICK_TYPE-CARD-CARD" };
    int cat = ctx_int(c, 3, "FamTrickCutIn", 0);
    if (!play) return;   /* PreloadFamTrickCutIn: a categoria ainda pode mudar; cada imagem e lida quando aparece (11 em 1,75 s) */
    if (cat < 1 || cat > 9) { CH_LOG("[CHOBI] PlayFamTrickCutIn: categoria %d sem imagem", cat); return; }
    char p[192];
    snprintf(p, sizeof(p), "/Game/Bacchus/Art/Character/Fam/Animation/T_FAM_TRICK/%s%s", cat < 4 ? "PF_FAM_TRICK_" : "", k_pf[cat]);
    CH_LOG("[CHOBI] PlayFamTrickCutIn: %s", p);
    if (pk_overlay_flipbook(o, p, 0, 1.0f, 0.0f, 0.0f, 100.0f) == 0) o->autoclose = 1;
}

/* 1 = terminou na hora */
static int local_start(PkChobi *c, const PkChobiCmd *k, const char *n)
{
    PkOverlay *o = ov(c);
    if (!o) return 1;
    o->txt = c->text;
    if (!strcmp(n, "ShowOverkillBonus")) pk_overlay_overkill(o, tr(c, k->key));
    else if (!strcmp(n, "HideOverkillBonus")) pk_overlay_hide(o, PK_OV_KILL, -1.0f);
    else if (!strcmp(n, "ShowComicImageOverlay"))
        pk_overlay_image(o, PK_OV_IMAGE, k->path, k->v[0], k->v[1], k->f[1], k->f[2], k->f[0], 0.0f);
    else if (!strcmp(n, "ShowGlowImage"))
        pk_overlay_image(o, PK_OV_GLOW, k->path, k->v[0], k->v[1], k->f[1], k->f[2], k->f[0], k->v[5]);
    else if (!strcmp(n, "HideGlowImages")) pk_overlay_hide_glow(o, k->f[0]);
    else if (!strcmp(n, "ShowDeathCall")) {
        static const uint8_t band[4] = { 0x04, 0x04, 0x28, 0xd9 };   /* BandColor 0xd9280404 */
        uint8_t col[4] = { 255, 0, 0, 255 };
        if (k->col[3]) memcpy(col, k->col, 4);
        pk_overlay_death(o, tr(c, k->key), col, k->f[1], k->f[0], k->f[2], k->v[0], k->b[1], band, k->v[1]);
        if (k->path[0]) {
            char ip[256];
            pk_game_path_to_ios(k->path, ip, sizeof(ip));
            play(c, ip, k->v[2], 0, PK_AUDIO_BUS_SE);
        }
        return !k->b[0];
    } else if (!strcmp(n, "HideDeathCall")) { pk_overlay_hide(o, PK_OV_DEATH, k->f[0]); return !k->b[0]; }
    else if (!strcmp(n, "PlayFullscreenFlipbook"))
        return pk_overlay_flipbook(o, k->path, k->b[1], k->f[0], k->f[1], k->f[2], k->v[0]) != 0 || !k->b[0];
    else if (!strcmp(n, "StopFullscreenFlipbook")) { pk_overlay_hide(o, PK_OV_FLIP, k->f[0]); return !k->b[0]; }
    else if (!strcmp(n, "PlayFamTrickCutIn") || !strcmp(n, "PreloadFamTrickCutIn")) fam_cutin(c, o, n[1] == 'l');
    else if (!strcmp(n, "ShowNoise")) pk_overlay_noise(o, k->f[1], k->f[2], k->f[0]);
    else if (!strcmp(n, "HideNoise")) pk_overlay_noise(o, 0.0f, 0.0f, k->f[0]);
    else if (!strcmp(n, "PlayStaffRoll")) return pk_overlay_roll(o, k->path, k->f[0]) != 0 || !k->b[0];
    else if (!strcmp(n, "MoveComicImage")) {   /* 0x144d93710: RenderTranslation em % da tela, escala no centro */
        PkWNode *w = comic_cur(c);
        if (!w) return 1;
        c->mv_from[0] = c->mv_on ? c->mv_at[0] : 0.0f;
        c->mv_from[1] = c->mv_on ? c->mv_at[1] : 0.0f;
        c->mv_from[2] = c->mv_on ? c->mv_at[2] : 1.0f;
        c->mv_to[0] = k->v[0] * 0.01f * PK_W_LAYOUT_W;
        c->mv_to[1] = k->v[1] * 0.01f * PK_W_LAYOUT_H;
        c->mv_to[2] = k->f[0] > 0.01f ? k->f[0] : 0.01f;
        c->mv_dur = k->f[1];
        c->mv_t = 0.0f;
        c->mv_ease = k->col[0];
        c->mv_on = 1;
        c->mv_cover = c->mv_dur > 0.0f && c->comic->full_mode;
        /* sem duracao vale na hora: o CS_EVENT_000_01 manda outro movimento no mesmo quadro, que parte daqui (partia da escala 0) */
        for (int i = 0; i < 3; i++) c->mv_at[i] = c->mv_dur > 0.0f ? c->mv_from[i] : c->mv_to[i];
        return !k->b[0] || k->f[1] <= 0.0f;
    } else if (!strcmp(n, "StopSE")) {
        for (int i = 0; i < PKC_NAMED_SE; i++)
            if (c->se[i].voice >= 0 && c->se[i].name[0] && !strcmp(c->se[i].name, k->key)) c->se[i].rate = k->f[0] > 0.0f ? 1.0f / k->f[0] : 1e9f;
    } else if (strstr(n, "VoiceEffect")) {   /* perfil fora do DefaultGame.ini nao muda nada (0x144d52170) */
        int on = n[0] == 'S';
        if (c->audio.voice_effect && (!on || !strcmp(k->key, "Abyss"))) c->audio.voice_effect(c->audio.user, on, k->f[0]);
    } else if (!strcmp(n, "ShowLevelRoundBanner")) banner_open(c);
    else if (!strcmp(n, "LockInput")) c->lock_t = k->f[0];
    else if (!strcmp(n, "StartComicNoSkip")) {
        comic_start(c);
        c->no_skip = 1;
        PkWNode *b = c->comic ? pk_widget_find(&c->comic->ws, "SkipButton") : NULL;
        if (b) b->vis = 1;
    } else return 0;   /* WaitScriptTime, WaitMovieTime */
    return 1;
}

static int local_tick(PkChobi *c, const PkChobiCmd *k, const char *n, int next)
{
    PkOverlay *o = c->ov;
    if (!o) return 1;
    if (!strcmp(n, "ShowDeathCall")) return pk_overlay_shown(o, PK_OV_DEATH);
    if (!strcmp(n, "HideDeathCall")) return !o->it[PK_OV_DEATH].on;
    if (!strcmp(n, "PlayFullscreenFlipbook")) {
        if (!pk_overlay_ended(o, PK_OV_FLIP) && (k->v[1] <= 0.0f || c->r.t < k->v[1])) return 0;
        pk_overlay_hide(o, PK_OV_FLIP, -1.0f);
        return 1;
    }
    if (!strcmp(n, "StopFullscreenFlipbook")) return !o->it[PK_OV_FLIP].on;
    if (!strcmp(n, "PlayStaffRoll")) {   /* bAllowSkip: o X segurado pula (aqui: X depois de 2 s) */
        if (!pk_overlay_ended(o, PK_OV_ROLL) && !(next && c->r.t > 2.0f) && (k->f[1] <= 0.0f || c->r.t < k->f[1])) return 0;
        if (!k->b[1]) pk_overlay_hide(o, PK_OV_ROLL, -1.0f);
        return 1;
    }
    if (!strcmp(n, "MoveComicImage")) return !c->mv_on || c->mv_t >= c->mv_dur;
    if (!strcmp(n, "WaitScriptTime")) return c->script_t >= k->f[0];
    if (!strcmp(n, "WaitMovieTime")) return c->movie_t >= k->f[0] || c->r.t >= k->f[1];   /* APROXIMACAO: relogio do pedido */
    return 1;
}

/* pular quadrinhos (0x144d95490 -> 0x144d56180). APROXIMACAO: executa sem esperar ate o EndComic; para antes de escolhas,
 * finais e telas (no original o corredor do script entra em modo de pular) */
static int skip_stops(const PkChobiCmd *k)
{
    switch (k->kind) {
    case PKC_WAIT_CHOICE: case PKC_WAIT_EVENT: case PKC_TIPS_LIST: case PKC_ACHIEVE_ENDING: case PKC_END_COMIC: return 1;
    case PKC_EXT: return k_ext[k->ext].id == PKX_HOST || k_ext[k->ext].id == PKX_CONFIRM || !strcmp(k->cls + 17, "PlayStaffRoll");
    default: return 0;
    }
}

int pk_chobi_can_skip(const PkChobi *c)
{
    return c->running && c->comic && !c->comic->closing && !c->no_skip && !c->skipping && !c->choice && !c->list && !pk_chobi_modal_open(c);
}

void pk_chobi_ask_skip(PkChobi *c)
{
    if (!pk_chobi_can_skip(c)) return;
    c->cfm = (PkConfirmDlg *)calloc(1, sizeof(PkConfirmDlg));
    if (!c->cfm) return;
    if (pk_confirm_open(c->cfm, c->s, c->ios, c->text, &c->host, "SYS_CONTINUE_EVE_SKIP_NORMAL", "ComicSkipConfirm") != 0) {
        free(c->cfm);
        c->cfm = NULL;
        return;
    }
    c->cfm_skip = 1;
    ui_se(c, SE_DIR "Opendialog");
}

/* confirmacao de pular aberta: o script para. 1 = segura o quadro */
static int skip_modal(PkChobi *c, float dt, int next)
{
    if (!c->cfm || !c->cfm_skip) return 0;
    int rc = pk_confirm_input(c->cfm, dt, c->in_dir, next || c->in_confirm, c->in_cancel, c->in_tap, c->in_tx, c->in_ty);
    if (rc != PK_DLG_NONE) {
        ui_se(c, SE_DIR "ClickButton");
        cfm_destroy(c);
        c->cfm_skip = 0;
        if (rc == PK_DLG_CONFIRM) {
            CH_LOG("[CHOBI] quadrinhos pulados");
            c->skipping = 1;
            pk_chobi_stop_voice(c);
        }
    }
    c->in_dir = c->in_confirm = c->in_tap = c->in_cancel = 0;
    return 1;
}

static void ext_update(PkChobi *c, float dt)
{
    c->script_t += dt;
    c->movie_t += dt;
    if (c->lock_t > 0.0f) c->lock_t -= dt;
    if (!c->comic || c->comic->closing) c->skipping = c->no_skip = 0;
    for (int i = 0; i < PKC_NAMED_SE; i++) {
        PkChobiSe *s = &c->se[i];
        if (s->voice < 0 || s->rate <= 0.0f) continue;
        s->lvl -= s->rate * dt;
        if (s->lvl <= 0.0f) { voice_stop(c, s->voice); s->voice = -1; }
        else if (c->audio.set_volume) c->audio.set_volume(c->audio.user, s->voice, s->vol * s->lvl);
    }
    PkWNode *w = comic_cur(c);
    if (c->mv_on && w) {
        if (c->mv_cover) {
            /* imagem inteira em movimento (so o CS_EVENT_000_01): no original sobram faixas pretas nos lados e nas pontas do
             * movimento; a pedido do usuario ela e ampliada o minimo para cobrir sempre a abertura do WB_Common_Frame, que vai de
             * (138, 146) a (1782, 936) */
            c->mv_cover = 0;
            w->rt_t[0] = w->rt_t[1] = 0.0f;
            w->rt_s[0] = w->rt_s[1] = 1.0f;
            pk_widget_layout(&c->comic->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
            float half[2] = { 824.0f, 398.0f }, sz[2] = { w->aw, w->ah }, k = 1.0f;
            for (int i = 0; i < 2; i++) {
                float a = fabsf(c->mv_from[i]), b = fabsf(c->mv_to[i]), need = half[i] + (a > b ? a : b);
                if (sz[i] > 1.0f && need / (sz[i] * 0.5f) > k) k = need / (sz[i] * 0.5f);
            }
            if (c->mv_from[2] < k) c->mv_from[2] = k;
            if (c->mv_to[2] < k) c->mv_to[2] = k;
            CH_LOG("[CHOBI] MoveComicImage: %.0fx%.0f ampliada %.3fx para cobrir a moldura", (double)sz[0], (double)sz[1], (double)k);
        }
        c->mv_t += dt;
        float t = c->mv_t >= c->mv_dur ? 1.0f : c->mv_t / c->mv_dur;
        if (c->mv_ease == 1) t = t * t * (3.0f - 2.0f * t);
        for (int i = 0; i < 3; i++) c->mv_at[i] = c->mv_from[i] + (c->mv_to[i] - c->mv_from[i]) * t;
        w->rt_t[0] = c->mv_at[0];
        w->rt_t[1] = c->mv_at[1];
        w->rt_s[0] = w->rt_s[1] = c->mv_at[2];
        pk_widget_layout(&c->comic->ws, PK_W_LAYOUT_W, PK_W_LAYOUT_H);
    } else if (!w) c->mv_on = 0;
    if (c->ov) {
        if (!c->comic) pk_overlay_hide(c->ov, PK_OV_IMAGE, 0.0f);
        pk_overlay_update(c->ov, dt);
    }
}

/* 1 = terminou na hora */
static int ext_start(PkChobi *c, const PkChobiCmd *k)
{
    const char *n = k->cls + 17;
    CH_LOG("[CHOBI] %s %s%s", n, k->key, k->path);
    switch (k_ext[k->ext].id) {
    case PKX_HOST: {
        int rc = c->world.ext ? c->world.ext(c->world.user, k, 0, 0.0f, 0) : -1;
        if (rc < 0) CH_LOG("[UNIMPLEMENTED] ChobiScript: %s sem tratamento no host (pulado)", n);
        return rc != 0;
    }
    case PKX_CTX:
        if (!strcmp(n, "SetChallengeBGMLevel")) n = "ChallengeBGMLevel";
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, n, (double)k->f[0]);
        return 1;
    case PKX_CTX_NAME: {
        char p[80];
        snprintf(p, sizeof(p), "%s:%s", n, k->key);
        if (c->world.ctx_set) c->world.ctx_set(c->world.user, 3, p, 1.0);
        return 1;
    }
    case PKX_CONFIRM:   /* 0x144d8d600: WB_Setting_Confirm; ResultIndex 1 = Sim, 2 = Nao */
        cfm_destroy(c);
        c->cfm = (PkConfirmDlg *)calloc(1, sizeof(PkConfirmDlg));
        c->result = 0;
        if (!c->cfm || pk_confirm_open(c->cfm, c->s, c->ios, c->text, &c->host, k->key, "Script") != 0) {
            CH_LOG("[CHOBI] WaitConfirm: dialogo nao abriu (Nao)");
            free(c->cfm);
            c->cfm = NULL;
            c->result = 2;
            return 1;
        }
        ui_se(c, SE_DIR "Opendialog");
        return 0;
    case PKX_WAIT: return c->fade_dur <= 0.0f || c->fade_t >= c->fade_dur;
    case PKX_LOCAL: return local_start(c, k, n);
    default: return 1;
    }
}

static int ext_tick(PkChobi *c, const PkChobiCmd *k, float dt, int next)
{
    switch (k_ext[k->ext].id) {
    case PKX_HOST: return !c->world.ext || c->world.ext(c->world.user, k, 1, c->r.t, next) != 0;
    case PKX_CONFIRM: {
        if (!c->cfm) return 1;
        int rc = pk_confirm_input(c->cfm, dt, c->in_dir, next || c->in_confirm, c->in_cancel, c->in_tap, c->in_tx, c->in_ty);
        if (rc == PK_DLG_NONE) return 0;
        c->result = rc == PK_DLG_CONFIRM ? 1 : 2;
        CH_LOG("[CHOBI] WaitConfirm -> ResultIndex %d", c->result);
        ui_se(c, SE_DIR "ClickButton");
        cfm_destroy(c);
        return 1;
    }
    case PKX_LOCAL: return local_tick(c, k, k->cls + 17, next);
    case PKX_WAIT: return c->r.t >= k->f[0] || c->fade_dur <= 0.0f || c->fade_t >= c->fade_dur;
    default: return 1;
    }
}
