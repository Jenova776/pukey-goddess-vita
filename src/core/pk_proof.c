#include "pk_proof.h"

#include <string.h>

/* need: trechos que tem de aparecer juntos na mesma linha (need2 opcional); bad: trecho que significa falha do recurso.
 * once: a linha so sai uma vez por sessao do jogo (carga do mundo, dados fixos). */
typedef struct { const char *name; int is_new, once; const char *need, *need2, *bad; } Item;

static const Item k_item[] = {
    { "carga do mundo", 0, 1, "[PK] mundo carregado em", NULL, NULL },
    { "luzes calculadas (light.bin)", 0, 0, "[LIGHT] conjunto", "KB", "[LIGHT] sem " },
    { "shaders da cena", 0, 1, "[WORLD] shaders da cena em", NULL, "shader nao compilou" },
    { "resolucao desta passada em uso", 0, 0, "[TESTE] cena na resolucao pedida", NULL, "[TESTE] cena em OUTRA resolucao" },
    { "imagem na tela (foto nao lisa)", 0, 0, "[TESTE] foto com imagem", NULL, NULL },
    { "video da Fam", 0, 0, "[AVC] 1o quadro em", NULL, "[VIDEO] sem quadro em" },
    { "troca de videos sem erro do decodificador", 0, 0, "[VIDEO] tocando", "/Fam/", "[VIDEO] decodificador proprio falhou" },
    { "Fam em imagens (Flipbook)", 0, 0, "[SEARCH] PlayFamAnim Flipbook", NULL, NULL },
    { "falas na tela", 0, 0, "[CHOBI] fala ", NULL, NULL },
    { "vozes", 0, 0, "[AUDIO] voz", "/Audio/Voice/", NULL },
    { "efeitos sonoros", 0, 0, "[AUDIO] voz", "/Audio/SE/", "[AUDIO] erro de decodificacao" },
    { "musica", 0, 0, "[AUDIO] voz", "/Audio/BGM/", NULL },
    { "quadrinhos", 0, 0, "[CHOBI] quadrinho ", NULL, "[CHOBI] imagem dos quadrinhos nao encontrada" },
    { "pular quadrinhos", 0, 0, "[CHOBI] quadrinhos pulados", NULL, NULL },
    { "exploracao do prologo (volume de evento)", 0, 0, "[SEARCH] jogador entrou no volume", NULL, NULL },
    { "garrafas na mesa", 0, 0, "[MAIN] SetupDrinkDeck", NULL, NULL },
    { "garrafa em destaque e placar virado", 1, 0, "[MAIN] placar: verso com a garrafa", NULL, NULL },
    { "troca das garrafas", 0, 0, "[MAIN] troca de bebidas", NULL, NULL },
    { "copos embaralhados", 0, 0, "[MAIN] Shuffle: copos", NULL, "[MAIN] LS_GlassShuffle ausente" },
    { "escolha do copo", 0, 0, "[MAIN] jogador escolheu o copo", NULL, NULL },
    { "Fam escolhe o copo", 0, 0, "[MAIN] Fam escolheu o copo", NULL, NULL },
    { "brinde e bebida", 0, 0, "[MAIN] Jogador bebeu", NULL, NULL },
    { "contagem do placar", 0, 0, "[MAIN] placar:", "conta ", "[MAIN] placar: animacao Change nao carregou" },
    { "embriaguez na tela", 0, 0, "[POST] embriaguez nivel", NULL, "[POST] embriaguez sem textura" },
    { "compra de carta", 0, 0, "[MAIN] DrawCard:", "sorteada", NULL },
    { "tela de cartas", 0, 0, "WB_MainGame_BeforeStart_V2 aberto", NULL, NULL },
    { "uso de carta de truque", 0, 0, "[MAIN] NotifyTrickUsed", NULL, "[TRICK] efeito sem copo escolhido" },
    { "regra da Fam", 0, 0, "[TRICK] ApplyFamSkill", NULL, "[MAIN] WB_MainGame_SuggestFamRule nao carregou" },
    { "visual do nivel 2", 0, 0, "[LOOK] nivel 2 pronto", NULL, "[LOOK] nivel 2: texturas ou shader faltando" },
    { "visual do nivel 3", 0, 0, "[LOOK] nivel 3 pronto", NULL, "[LOOK] nivel 3: texturas ou shader faltando" },
    { "visual do nivel 4", 0, 0, "[LOOK] nivel 4 pronto", NULL, "[LOOK] nivel 4: texturas ou shader faltando" },
    { "vitoria", 0, 0, "CS_Battle_Win terminou", NULL, NULL },
    { "derrota (camera e velas)", 0, 0, "[PUKE] LS_PukePlayer", NULL, "[PUKE] chama das velas nao carregou" },
    { "subida de nivel / fim de partida", 0, 0, "[GROWTH] WB_GameOver aberto", NULL, "[GROWTH] WB_GameOver nao carregou" },
    { "objetos da exploracao", 0, 0, "[INTERACT] ponto", "->", "[SEARCH] script do ponto nao carregou" },
    { "almas", 0, 0, "[SOUL] ponto", "moedas", "[SOUL] AcquireSoul falhou" },
    { "coelhos", 0, 0, "[RABBIT] coelho do ponto", "encontrado", "[RABBIT] fumaca nao carregou" },
    { "quarto da Fam", 0, 0, "[TESTE] dentro do quarto da Fam", NULL, NULL },
    { "cena com chuvisco (final 9)", 0, 0, "[CHOBI] ShowNoise", NULL, "[OVERLAY] ShowNoise: sem memoria" },
    { "chaves e fragmento (evento 110)", 0, 0, "[CHOBI] CS_EVENT_110_00", NULL, NULL },
    { "copos quebrando (evento 230)", 0, 0, "[CHOBI] CS_EVENT_230_00", NULL, NULL },
    { "configuracoes no titulo", 0, 0, "[TESTE] configuracoes abertas no titulo", NULL, "[PK] menu de configuracoes nao carregou" },
    { "creditos", 0, 0, "[CREDITS] area", NULL, "[PK] creditos nao carregaram" },
    { "confirmacao de novo jogo", 0, 0, "[PK] confirmacao 'NewGame'", NULL, "[PK] dialogo de confirmacao nao carregou" },
    { "menu de pausa", 0, 0, "[MENU] aberto", NULL, "[MENU] configuracoes nao carregaram" },
    { "lista de truques", 0, 0, "[TRUQUES]", "descobertas", "[MENU] WB_TrickList nao carregou" },
    { "Ver status", 0, 0, "[CHECK]", "aberto", NULL },
    { "troca de idioma com o jogo aberto", 0, 0, "[PK] idioma trocado no jogo", NULL, "[FONT] sem " },
    { "volta ao titulo pelo menu", 0, 0, "[PK] menu de pausa fechado (titulo)", NULL, NULL },
    { "gravar e reler um save de teste", 0, 0, "[TESTE] save de teste gravado e relido igual", NULL, "[TESTE] save de teste DIFERENTE" },

    { "boca da Fam nas falas", 1, 0, "[BOCA]", "quadro", "sem envelope" },
    { "mensagem na porta do banheiro", 1, 0, "[SEARCH] mensagem de aproximacao SYS_BAR_TOILET_DOOR", NULL, NULL },
    { "mensagem na porta de entrada", 1, 0, "[SEARCH] mensagem de aproximacao SYS_BAR_DOOR", NULL, NULL },
    { "Fam fala na porta com a chave de ouro", 1, 0, "[CHOBI] fala BAR_F_NEXTBATTLE_PHASE000_100", NULL, NULL },
    { "aviso de salvamento automatico", 1, 0, "[TESTE] aviso de salvamento na tela", NULL, "[AVISO] WB_AutoSaveToast nao carregou" },
    { "titulos nas molduras", 1, 0, "[TESTE] titulo da moldura", NULL, NULL },
    { "legenda inclinada com contorno", 1, 0, "[TESTE] legenda inclinada", NULL, NULL },
    { "efeito de voz do nivel 4", 1, 0, "[AUDIO] efeito de voz Abyss: ligado", NULL, "[AUDIO] efeito de voz: sem memoria" },
    { "nomes do placar traduzidos", 1, 0, "[TESTE] placar com os nomes certos", NULL, "[TESTE] placar com nome errado" },
    { "lista de conquistas (icones e textos)", 1, 0, "[TESTE] lista de conquistas aberta", NULL, "[TROFEU] icones da lista nao carregaram" },
    { "memoria sob controle (heap ate 100 MB)", 1, 0, "[TESTE] memoria no fim do trecho", NULL, "[TESTE] memoria ALTA" },
    { "toque no vazio nao troca as bebidas", 1, 0, "[TESTE] toque no vazio: nada mudou", NULL, "[TESTE] toque no vazio DIFERENTE" },
    { "video da carta de truque", 1, 0, "[VIDEO] carta:", "quadros", NULL },
    { "descarte de cartas", 0, 0, "[MAIN] descarte de", NULL, "[MAIN] descarte sem tela" },
    { "Ver mao", 0, 0, "[CHECK] Ver mao aberto", NULL, "[CHECK] Ver mao nao carregou" },
    { "lista de recados", 0, 0, "[DICAS] WB_TipsList:", NULL, "[DICAS] WB_TipsList nao carregou" },
    { "alma comprada", 0, 0, "[SOUL] adquirida", NULL, "[SOUL] AcquireSoul falhou" },
    { "premio da alma: truque novo", 0, 0, "[TRUQUES] WB_SoulTrickResult:", NULL, "[BUSCA] WB_SoulTrickResult nao abriu" },
    { "premio da alma: resultado", 0, 0, "[BUSCA] WB_SoulResult:", NULL, NULL },
    { "tela de item (chave de prata)", 0, 0, "[BUSCA] WB_ItemGet:", NULL, "[BUSCA] WB_ItemGet sem imagem" },
    { "botoes de ajuda (?)", 0, 0, "[AJUDA] '?' tipo", NULL, "[AJUDA] WB_MainGame_FamTrickHelpDialog nao carregou" },
    { "bonus da bebida do bar", 0, 0, "[MAIN] bonus da bebida do bar", NULL, NULL },
    { "creditos do final", 0, 0, "[OVERLAY] creditos:", "linhas", "[OVERLAY] creditos vazios" },
    { "tela de final (WB_Ending)", 0, 0, "[ENDING]", "fade", "[ENDING] WB_Ending nao carregou" },
    { "trofeus do sistema (precisa do NoTrpDrm)", 1, 1, "[TROFEU] avisos pelo sistema", NULL, "[TROFEU] avisos pelo proprio jogo" },
};
#define NITEM ((int)(sizeof(k_item) / sizeof(k_item[0])))

/* linhas que indicam problema em qualquer parte */
static const char *const k_bad[] = { "nao carreg", "falhou", "ERRO", "sem memoria", "efeito desligado", "nao compilou", "nao encontrad", "ilegivel",
    "nao resolvid", "cheio", "reabrindo", "UNIMPLEMENTED", "DIFERENTE", "0x80", "recusad", "sem fim em", "sem voz livre", "TRAVOU" };
#define NLINE 60
#define LLEN 150
typedef struct { char s[LLEN]; unsigned hash, n[PK_PROOF_PASSES]; } Bad;

static struct {
    int      on, pass, nbad;
    unsigned lost;
    unsigned ok[PK_PROOF_PASSES][NITEM], bad[PK_PROOF_PASSES][NITEM];
    Bad      line[NLINE];
} g;

void pk_proof_start(void) { memset(&g, 0, sizeof(g)); g.on = 1; }
void pk_proof_stop(void) { g.on = 0; }
void pk_proof_pass(int pass) { if (pass >= 0 && pass < PK_PROOF_PASSES) g.pass = pass; }
int  pk_proof_count(void) { return NITEM; }
const char *pk_proof_name(int i, int *is_new) { if (is_new) *is_new = k_item[i].is_new; return k_item[i].name; }

void pk_proof_line(const char *s)
{
    if (!g.on || !strncmp(s, "[PASSEIO]", 9)) return;
    for (int i = 0; i < NITEM; i++) {
        const Item *t = &k_item[i];
        if (strstr(s, t->need) && (!t->need2 || strstr(s, t->need2))) g.ok[g.pass][i]++;
        if (t->bad && strstr(s, t->bad)) g.bad[g.pass][i]++;
    }
    int hit = 0;
    for (unsigned i = 0; i < sizeof(k_bad) / sizeof(k_bad[0]) && !hit; i++) hit = strstr(s, k_bad[i]) != NULL;
    if (!hit || strstr(s, "[MAIN] dica ")) return;
    unsigned h = 2166136261u;   /* numeros nao contam: a mesma falha com outro tempo e a mesma linha */
    for (const char *p = s; *p; p++) if (*p < '0' || *p > '9') h = (h ^ (unsigned char)*p) * 16777619u;
    int k = 0;
    while (k < g.nbad && g.line[k].hash != h) k++;
    if (k == NLINE) { g.lost++; return; }
    if (k == g.nbad) {
        g.nbad++;
        g.line[k].hash = h;
        strncpy(g.line[k].s, s, LLEN - 1);
    }
    g.line[k].n[g.pass]++;
}

int pk_proof_state(int i, int p)
{
    if (g.bad[p][i]) return PK_PF_BAD;
    if (g.ok[p][i]) return PK_PF_OK;
    return k_item[i].once && (g.ok[0][i] || g.ok[1][i]) ? PK_PF_BEFORE : PK_PF_NOTSEEN;
}

int pk_proof_report(FILE *f, int passes)
{
    static const char *const nm[] = { "NAO VISTO", "OK", "FALHOU", "OK (1x)" };
    int n = 0;
    for (int part = 0; part < 2; part++) {
        fprintf(f, "\n%s\n%-46s %-10s %s\n", part ? "RECURSOS NOVOS" : "RECURSOS QUE JA EXISTIAM", "", "720x408", passes > 1 ? "960x544" : "");
        for (int i = 0; i < NITEM; i++) {
            if (k_item[i].is_new != part) continue;
            int a = pk_proof_state(i, 0), b = passes > 1 ? pk_proof_state(i, 1) : PK_PF_OK;
            int bad = a == PK_PF_BAD || a == PK_PF_NOTSEEN || b == PK_PF_BAD || b == PK_PF_NOTSEEN;
            n += bad;
            fprintf(f, "%-46s %-10s %-10s%s\n", k_item[i].name, nm[a], passes > 1 ? nm[b] : "", bad ? " <--" : "");
        }
    }
    fprintf(f, "\n%d de %d recursos OK\n", NITEM - n, NITEM);
    for (int part = 0; part < 2; part++) {   /* falhas; depois o que o port nao faz de proposito (conhecido) */
        int k = 0;
        fprintf(f, "\n%s (vezes em 720x408 / 960x544)\n", part ? "DIFERENCAS CONHECIDAS DO ORIGINAL (nao sao falhas)" : "LINHAS DE FALHA OU AVISO");
        for (int i = 0; i < g.nbad; i++)
            if ((strstr(g.line[i].s, "UNIMPLEMENTED") != NULL) == part) { k++; fprintf(f, "%4u / %4u  %s\n", g.line[i].n[0], g.line[i].n[1], g.line[i].s); }
        if (!k) fprintf(f, "nenhuma\n");
    }
    if (g.lost) fprintf(f, "(mais %u linhas sem espaco aqui: ver o log.txt)\n", g.lost);
    return n;
}
