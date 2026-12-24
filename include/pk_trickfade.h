#ifndef PK_TRICKFADE_INC
#define PK_TRICKFADE_INC

/* Fade preto em volta do video da carta de truque (sem GL). BCS_AbilityTask_TrickMovieFadeOut + BCS_TrickMovieFadeSubsystem
 * (camada SImage preta, ZOrder 10000, 0x144dfe0b0; interpolacao linear). Padroes das cvars bcs.TrickMovieFade.* (registro no exe):
 *  Out 0,25 (MovieStart e MovieFinish), CardUseOut 0,15 (depois da animacao de uso, 0x144d42a00), In 0,30,
 *  MaxHold 0,30 / CardUseMaxHold 0,15 (preto depois que o widget do filme existe), MaxBlack 3,0 (seguranca, 0x144dfe700).
 * Entrada: no 1o quadro do video ou no MaxHold; no fim a saida comeca quando faltam 0,25 s da animacao Finish.
 * Se a carta pede um copo, a tela abre antes ("GlassSelect") e o video tem o seu proprio MovieStart (0x144d471c0). */
#define PK_TF_OUT       0.25f
#define PK_TF_CARD_OUT  0.15f
#define PK_TF_IN        0.30f
#define PK_TF_HOLD      0.30f
#define PK_TF_CARD_HOLD 0.15f
#define PK_TF_MAX_BLACK 3.0f

typedef struct {
    float a;            /* 0 = nada, 1 = preto */
    float rate;         /* por segundo; > 0 escurece, < 0 clareia, 0 parado */
    float black;        /* tempo todo preto */
    int   card;         /* o preto veio do CardUse */
    int   first;        /* o video ja entregou o 1o quadro (main.c) */
    int   ending;       /* saida do fim do filme pedida */
    float video_s;      /* duracao do video, 0 = desconhecida (main.c) */
} PkTrickFade;

void  pktf_out(PkTrickFade *f, float dur);
void  pktf_in(PkTrickFade *f);
int   pktf_black(const PkTrickFade *f);
void  pktf_tick(PkTrickFade *f, float dt);

/* PP_RunSkill (BP_RunSkillPostProcessVolume): o WB_MainGame_RunSkill liga StrengthRate = BlurStrength / 3 a cada tick; a
 * BlurStrength do BackgroundBlur e animada em Fade (3,5 -> 0), Start (0 -> 3,5 -> 0) e Finish (0 -> 3,5): chaves cubicas com
 * tangente zero, 60000 ticks/s. Retorna k de uv' = 0,5 + 0,5 p (1 + k |p|2) com p = 2 uv - 1 (PP_RunSkill_Inst: Strength -0,3).
 * on/t = animacoes 0 Fade, 1 Start, 2 Finish. APROXIMACAO: com duas ao mesmo tempo vale a maior. */
float pktf_lens(const unsigned char on[3], const float t[3]);

#endif /* PK_TRICKFADE_INC */
