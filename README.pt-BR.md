# PUKEY GODDESS SHOT TRICK para PS Vita (port não oficial)

![Capa](docs/img/cover.png)

[English](README.md) · [Me pague um café](https://buymeacoffee.com/jenova776)

Motor nativo em C (VitaSDK + vitaGL) que roda o jogo de PC **PUKEY GODDESS SHOT TRICK** no PS Vita lendo os arquivos da **sua própria cópia**.
A lógica foi reescrita; não há emulação.

- **Não é oficial** e não tem ligação com os desenvolvedores nem com a editora Alliance Arts.
- **Não contém os dados do jogo.** As únicas imagens dele aqui são a capa, o ícone, as telas da LiveArea e algumas capturas de tela. Sem uma cópia do jogo de PC (Steam) ele não funciona. Não peça nem compartilhe os arquivos do jogo ou os convertidos.
- Testado só com a versão **1.0.2** do jogo.

| | |
| --- | --- |
| ![Brinde do prólogo](docs/screenshots/1_cheers.png) | ![Escolha das bebidas](docs/screenshots/2_drinks.png) |
| ![Cartas de truque](docs/screenshots/3_tricks.png) | ![Hora de beber](docs/screenshots/4_shot.png) |

## Estado

Funcionam a abertura, o título, o prólogo, as partidas dos 5 níveis, a exploração, as almas, os finais, o save e o Modo Desafio, em 15 idiomas (o padrão é inglês; troque em Settings)
(os do jogo). Ver [Limitações](#limitações).

## Do que você precisa

- PS Vita (PS TV não testado) com HENkaku/Ensō e VitaShell, e **homebrews inseguros habilitados** (HENkaku Settings).
- `libshacccg.suprx` em `ur0:data/` (compilador de shaders da Sony, extraído do seu aparelho; por exemplo com o homebrew ShaRKBR33D). Não é distribuído aqui.
- Cerca de **1,2 GB** livres no cartão de memória: 0,95 GB do jogo e 0,25 GB de arquivos convertidos.
- Um PC com Windows 10 (1903 ou mais novo) ou 11 de 64 bits, 2 GB livres e o jogo instalado. Não precisa instalar mais nada.

## Instalação

1. Baixe os dois arquivos em [Releases](../../releases): `PukeyGoddessVita-Converter-vX.X.X-Windows.zip` (converte os arquivos do seu jogo) e
   `pukey_vita.vpk` (o jogo para o Vita). Extraia o ZIP inteiro numa pasta.
2. Dê dois cliques em **`Convert.bat`**. Ele acha o jogo na Steam; se não achar, arraste a pasta do jogo para a janela quando ele pedir.
   Leva uns 5 minutos num PC mediano e, se for interrompido, **continua de onde parou** quando você rodar de novo.
3. A pasta **`copy_to_vita`** se abre. Conecte o Vita por USB com o VitaShell e cole **`data`** e o **`pukey_vita.vpk`** que você baixou na raiz do cartão de
   memória    (`ux0:`). Se o Windows perguntar, mescle as pastas; o save é mantido.
4. No VitaShell, instale o `pukey_vita.vpk`.

### Atualizando de uma versão anterior

**Já converteu o jogo para a v1.0.1 ou v1.1.0? Não converta de novo.** Baixe só o `pukey_vita.vpk` e instale por cima do antigo pelo VitaShell.
Os arquivos convertidos que estão no cartão continuam valendo e o save é mantido.

Se o Windows mostrar "O Windows protegeu o computador", clique em *Mais informações* e *Executar assim mesmo*: o programa não é assinado. No fim, a
pasta pode ser apagada.

A `copy_to_vita` quase não ocupa espaço a mais quando está no mesmo disco do jogo (usa hard links: não edite os arquivos dela).

<details>
<summary>Como fica a pasta pronta</summary>

```text
copy_to_vita/
|-- HOW_TO_COPY.txt
`-- data/pukey/
    |-- Paks/                 os 5 arquivos da pasta Content\Paks do jogo
    `-- conv/
        |-- Font/  Movie/
        `-- schema.bin  light.bin  collide.bin  vis.bin  uimask.bin  worldtex.bin  texlz.bin
```

</details>

<details>
<summary>Rodar o conversor pelo código-fonte</summary>

Precisa do [MSYS2](https://www.msys2.org/) e do Python 3.9 ou mais novo. No terminal **UCRT64** do MSYS2:

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-ffmpeg mingw-w64-ucrt-x86_64-harfbuzz
```

No PowerShell, na pasta deste repositório (o caminho não pode ter acentos):

```
python -m pip install fonttools
python tools/convert_all.py --out data_out
```

Use `--game "<pasta do jogo>"` se ele não for achado e `--list` para ver o estado das 13 etapas. Se o MSYS2 não estiver em `C:\msys64`, copie
`local.env.example` para `local.env` e edite.
O `tools/make_package.py` monta o ZIP pronto.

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
| SELECT | conquistas (título e menu de pausa) |
| START + SELECT | fecha o jogo |
| Tela de toque | toca em botões, copos e cartas |

## Conquistas e troféus

As 35 conquistas da versão da Steam estão no port, com lista (SELECT) e aviso.
Elas também podem ser troféus do próprio Vita, com o aviso do sistema: instale o plugin opcional
[NoTrpDrm](https://github.com/Rinnegatamante/NoTrpDrm). Sem ele, valem só a lista e o aviso do port.
A platina e os graus bronze/prata/ouro são escolha deste port; a Steam não tem. **Não sincronize esses troféus com a PSN.**

## Desempenho

Medido num PS Vita com a cena 3D em 720×408 (padrão; a interface é sempre 960×544) e o processador a 444 MHz, que o port pede
por conta própria (não precisa de plugin de overclock).

| Trecho | FPS médio | Quadros a 60 | Quadros a 30 ou mais |
| --- | --- | --- | --- |
| Prólogo | 57,2 | 91% | 99% |
| Partida, nível 1 | 58,5 | 90% | 99% |
| Partida, nível 2 | 54,7 | 77% | 99% |
| Partida, nível 3 | 52,3 | 70% | 99% |
| Partida, nível 4 | 54,2 | 76% | 99% |
| Partida, Modo Desafio (nível 5) | 58,5 | 89% | 99% |
| Exploração após vitória, níveis 1 a 4 | 55,2 a 59,8 | 74% a 97% | 99% |
| Exploração após derrota, níveis 1 e 3 | 51,9 a 59,2 | 61% a 92% | 99% |

Há travadas curtas ao carregar algumas cenas; a maior medida foi de 0,7 s. Na primeira vez que o jogo roda, os shaders ainda são compilados e a espera
no começo é maior (já foi medida em 6,3 s). Configurações → Resolução
permite 960×544 (mais nítido e mais lento) e a taxa pode ser limitada a 30.

## Limitações

- Alguns efeitos visuais do original são aproximados ou não existem: grão de filme, contorno por profundidade, fumaça e cone de luz, labaredas
  das cartas, veios do líquido no placar. A luz do cenário é calculada no PC, por vértice.
- As opções de qualidade, modo de tela e teclado do PC não aparecem. Os botões de site do título pedem confirmação antes de abrir o navegador.
- Saves do PC não são lidos.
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

O jogo, seus personagens, arte, sons e textos pertencem aos seus donos e não são cobertos por esta licença. A capa, o ícone e as imagens da LiveArea e as capturas (`docs/img/`, `docs/screenshots/`, `sce_sys/`) usam
arte e logo do jogo, © Alliance Arts Inc.; "Vita Edition" é um acréscimo deste port, não um produto oficial. Se você gosta do jogo, compre-o.
