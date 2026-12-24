#ifndef PK_GLOW_H
#define PK_GLOW_H

/* Contorno do objeto em foco e das almas na busca (sem GL). Desenho: pk_world_set_glow.
 *
 * Origem:
 *  - BP_InteractObjectReward (bytecode): StartFocus -> ApplyFocusOverlay(Outline Material, OutlineActor.StaticMesh): material
 *    MI_OverlayOutline_Focus_Glow com FocusStartTime = agora, FocusEndTime = -10000; EndFocus -> BeginFocusExit (FocusEndTime =
 *    agora) e, ExitDuration depois, sem overlay + RefreshHintOutline. HasAnyWardData (ponto com alma) -> ApplyHintOutline =
 *    MI_OverlayOutline_Hint_SoulGlow_M2 o tempo todo, menos em foco.
 *  - Shader compilado (tools/shader_lib.py, permutacao 435) + parametros das duas instancias:
 *    pulso: f = frac(t / PulsePeriod); v = f < PulseRise ? smoothstep(f / PulseRise) : exp(-(f - PulseRise) * PulseDecay);
 *           p = lerp(PulseLow, PulsePeak, v)  (PulseAmount 1)
 *    estouro da entrada: b = exp(-4 * idade / BurstDuration); linha x (1 + BurstBright * b)
 *    saida: e = saturate(idade / ExitDuration); cor = lerp(Color, ExitColor, e), opacidade x lerp(1, ExitDim, e),
 *           largura x (1 - ExitShrink * e)
 *    cor da linha: C = Color * Intensity; lerp(C, max(C), CoreWhite) * LineBright; opacidade = saturate(p * ...), cor dividida
 *           por ela (acima de 1 o pulso clareia a cor)
 *    largura: distancia a silhueta < EdgeWidthPx * 1,5 (peso 1) / * 2,5 (peso 0,8) / * 3,5 (peso 0,5), em pixels de 1080p
 * APROXIMACAO: o original procura a silhueta na profundidade da cena (dezenas de leituras por pixel, ~400 instrucoes) e
 * soma halo, ruido (Pool/Flicker), Fresnel e linhas internas; aqui e um casco com largura constante na tela (peso >= 0,8)
 * numa cor so. O desfasamento do pulso por objeto (hash da posicao) nao e feito. */

typedef struct {
    int   owner;        /* PkSceneMesh.owner do OutlineActor */
    float color[4];     /* cor de tela (depois da curva de tom) + opacidade */
    float px;           /* largura em pixels de 1080p */
} PkGlow;

typedef enum { PK_GLOW_FOCUS = 0, PK_GLOW_SOUL } PkGlowKind;

/* t = relogio do jogo; since_start / since_end = idade do foco e da saida (since_end < 0 = ainda em foco). 0 = apagado */
int pk_glow_eval(PkGlowKind kind, float t, float since_start, float since_end, float exposure, PkGlow *out);

/* foco atual + saida do anterior */
typedef struct { int focus, out; float t, t_in, t_out; } PkGlowState;
void pk_glow_tick(PkGlowState *s, int owner_focus, float dt);

#define PK_GLOW_EXIT 0.3f   /* ExitDuration */

#endif /* PK_GLOW_H */
