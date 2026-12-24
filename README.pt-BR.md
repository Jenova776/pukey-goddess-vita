# PUKEY GODDESS SHOT TRICK para PS Vita (port não oficial)

![Capa](docs/img/cover.png)

[English](README.md) · [Me pague um café](https://buymeacoffee.com/jenova776)

Motor nativo em C (VitaSDK + vitaGL) que roda o jogo de PC **PUKEY GODDESS SHOT TRICK** no PS Vita lendo os arquivos da **sua própria cópia**.
A lógica foi reescrita; não há emulação.

- **Não é oficial** e não tem ligação com os desenvolvedores nem com a editora Alliance Arts.
- **Não contém os dados do jogo.** As únicas imagens dele aqui são a capa, o ícone e as telas da LiveArea. Sem uma cópia do jogo de PC (Steam) ele não funciona. Não peça nem compartilhe os arquivos do jogo ou os convertidos.
- Testado só com a versão **1.0.2** do jogo.

## Estado

Funcionam a abertura, o título, o prólogo, as partidas dos 5 níveis, a exploração, as almas, os finais, o save e o Modo Desafio, em 15 idiomas
(os do jogo). Ver [Limitações](#limitações).

## Do que você precisa

- PS Vita (PS TV não testado) com HENkaku/Ensō e VitaShell, e **homebrews inseguros habilitados** (HENkaku Settings).
- `libshacccg.suprx` em `ur0:data/` (compilador de shaders da Sony, extraído do seu aparelho; por exemplo com o homebrew ShaRKBR33D). Não é distribuído aqui.
- Cerca de **1,2 GB** livres no cartão: 0,95 GB dos arquivos do jogo e 0,25 GB convertidos.
- Um PC com Windows, 2 GB livres, o jogo instalado, [MSYS2](https://www.msys2.org/) e Python 3.9 ou mais novo.

## Instalação

### 1. Preparar o PC (uma vez)

No terminal **UCRT64** do MSYS2:

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-ffmpeg mingw-w64-ucrt-x86_64-harfbuzz
```

No PowerShell, na pasta deste repositório:

```
python -m pip install fonttools
```

Use uma pasta **sem acentos** no caminho. Se o MSYS2 não estiver em `C:\msys64`, copie `local.env.example` para `local.env` e ajuste.

### 2. Converter a sua cópia

```
python tools/convert_all.py --game "C:\Program Files (x86)\Steam\steamapps\common\PUKEY_GODDESS_SHOT_TRICK" --out data_out
```

Sem `--game`, o script procura nas bibliotecas da Steam. Ele compila os conversores, faz as 13 etapas, confere cada uma e, se for interrompido,
**continua de onde parou** com o mesmo comando. `--list` mostra o que falta.

Quase tudo leva poucos minutos; uma das etapas (`vis`, visibilidade do cenário) levou ~45 min com 4 threads. Dá para deixá-la para depois com
`--skip vis`: o jogo roda igual, só desenha mais do que precisa ao andar.

### 3. Copiar para o Vita

No fim, o script deixa uma pasta **`copy_to_vita`** com tudo já no lugar certo, inclusive os 5 arquivos do jogo.

1. Baixe o `pukey_vita.vpk` em [Releases](../../releases). Se você o puser na pasta deste repositório antes de converter, ele também vai para `copy_to_vita`.
2. Conecte o Vita por USB com o VitaShell e cole a pasta **`data`** e o VPK na raiz do cartão (`ux0:`). Se o Windows perguntar, mescle as
   pastas; o seu save é mantido.
3. Instale o `pukey_vita.vpk` pelo VitaShell.

Se o jogo e esta pasta estiverem no mesmo disco, `copy_to_vita` quase não ocupa espaço extra (usa hard links: não edite os arquivos dela).

<details>
<summary>O que vai em cada lugar, para copiar à mão</summary>

| No PC | No Vita |
| --- | --- |
| de `data_out`: `schema.bin`, `light.bin`, `collide.bin`, `vis.bin`, `uimask.bin`, `worldtex.bin`, `texlz.bin` e as pastas `Font` e `Movie` | `ux0:data/pukey/conv/` |
| conteúdo de `PUKEY_GODDESS_SHOT_TRICK\Content\Paks` do jogo (5 arquivos) | `ux0:data/pukey/Paks/` |

`Tex`, `smalltex.bin` e `look.bin` ficam no PC: o conteúdo deles está comprimido no `texlz.bin`.

</details>

Na primeira vez que cada cena aparece o jogo compila shaders e pode parar alguns segundos; depois eles ficam guardados em `ux0:data/pukey/shcache/`.

## Controles

| Botão | Ação |
| --- | --- |
| Direcional | menus, escolhas, foco nos copos e cartas |
| X | confirmar, interagir |
| O | voltar, cancelar |
| Triângulo | "Ver status" (escolha do copo) e "Ver mão" (escolha das bebidas) |
| Analógico esquerdo / direito | andar / olhar (exploração) |
| L / R | trocar de aba nos menus |
| START | pausa; em cena de quadrinhos, segurar pergunta se quer pular |
| START + SELECT | fecha o jogo |
| Tela de toque | toca em botões, copos e cartas |

## Desempenho

Medido num PS Vita com a cena 3D em 720×408 (padrão; a interface é sempre 960×544) e o **processador a 500 MHz**. O port pede 444 MHz
por conta própria e mantém o clock maior se um plugin o tiver ajustado; a 444 MHz não foi medido.

| Trecho | FPS médio | Quadros a 60 | Quadros a 30 ou mais |
| --- | --- | --- | --- |
| Prólogo | 58,7 | 92% | 99% |
| Partida, nível 1 | 58,5 | 90% | 99% |
| Partida, nível 2 | 54,8 | 79% | 99% |
| Partida, nível 3 | 51,7 | 68% | 99% |
| Partida, nível 4 | 54,6 | 79% | 99% |
| Partida, Modo Desafio (nível 5) | 59,0 | 92% | 99% |
| Exploração após vitória, níveis 1 a 4 | 55,9 a 59,8 | 81% a 97% | 99% |
| Exploração após derrota, níveis 1 e 3 | 51,4 a 59,1 | 63% a 92% | 99% |

Há travadas curtas ao carregar algumas cenas; a maior medida foi de 0,5 s. Na primeira vez que o jogo roda, os shaders ainda são compilados e a espera
no começo é maior (já foi medida em 6,3 s). Configurações → Resolução
permite 960×544 (mais nítido e mais lento) e a taxa pode ser limitada a 30.

## Limitações

- Alguns efeitos visuais do original são aproximados ou não existem: grão de filme, contorno por profundidade, fumaça e cone de luz, labaredas
  das cartas, veios do líquido no placar. A luz do cenário é calculada no PC, por vértice.
- As opções de qualidade, modo de tela e teclado do PC não aparecem. Os botões de site do título pedem confirmação antes de abrir o navegador.
- Conquistas são só registradas no save, sem tela. Saves do PC não são lidos.
- Outra versão do jogo pode não converter ou não funcionar.

Ao relatar um problema, anexe `ux0:data/pukey/log.txt`. **Não anexe arquivos do jogo.**

## Compilar

[VitaSDK](https://vitasdk.org/) (com vitaGL, vitaShaRK, SceShaccCgExt, taiHEN e math-neon), MSYS2 UCRT64 com `cmake` e `ninja`:

```
$env:VITASDK = "C:\vitasdk"
.\tools\build.ps1
```

O resultado é `build\pukey_vita.vpk`. No bash: `VITASDK=... bash tools/build.sh`. Os testes e conversores de PC saem com
`bash tools/pc/build_pc.sh` (terminal UCRT64) em `build_pc/`.

**Ícone e LiveArea**: `python tools/make_sce_sys.py minha_imagem.png` (precisa do Pillow) gera `sce_sys/` nos tamanhos e no formato do Vita; o
CMake inclui os arquivos se existirem.

Os formatos de arquivo estão em [docs/FORMATS.md](docs/FORMATS.md) (em inglês). Comentários e logs do código estão em português.

## Apoie

O port é gratuito. Se quiser apoiar o meu trabalho nele, você pode [me pagar um café](https://buymeacoffee.com/jenova776). As doações vão para quem fez o port,
não para os desenvolvedores nem para a editora; para apoiá-los, compre o jogo.

## Licença e créditos

Port feito por **jenova**. Copyright (C) 2026 jenova. Código sob a **GPL 3 ou posterior** ([LICENSE](LICENSE)); componentes e autores em [THIRD_PARTY.md](THIRD_PARTY.md). Usa o ooz de powzix, o decodificador
Bink Audio do FFmpeg (Peter Ross, Daniel Verkamp), stb_truetype de Sean Barrett, bcdec de Sergii Kudlai, vitaGL e vitaShaRK de Rinnegatamante,
SceShaccCgExt de bythos14, math-neon de Lachlan Tychsen-Smith, taiHEN e o VitaSDK.

O jogo, seus personagens, arte, sons e textos pertencem aos seus donos e não são cobertos por esta licença. A capa, o ícone e as imagens da LiveArea (`docs/img/`, `sce_sys/`) usam
arte e logo do jogo, © Alliance Arts Inc.; "Vita Edition" é um acréscimo deste port, não um produto oficial. Se você gosta do jogo, compre-o.
