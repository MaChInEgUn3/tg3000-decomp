<p align="center"><img src="docs/img/banner.svg" alt="tg3000-decomp" width="100%"></p>

<p align="center">
  <a href="https://github.com/MaChInEgUn3/tg3000-decomp/actions/workflows/build.yml"><img src="https://github.com/MaChInEgUn3/tg3000-decomp/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licen%C3%A7a-GPL--3.0--or--later-blue.svg" alt="Licença: GPL-3.0-or-later"></a>
  <img src="https://img.shields.io/badge/plataforma-SNES%20(65816%20%2B%20DSP--4)-8b5cf6.svg" alt="Plataforma: SNES">
  <a href="CONTRIBUTING.md"><img src="https://img.shields.io/badge/PRs-bem--vindos-brightgreen.svg" alt="PRs bem-vindos"></a>
</p>

[English](README.md) · **Português (BR)**

# Top Gear 3000 — disassembly e C legível

Projeto de engenharia reversa do jogo de SNES **Top Gear 3000** (EUA, 1995):
um disassembly do código 65816, todo anotado, que remonta a ROM byte a byte, e a lógica do jogo
reescrita em **C legível e portável**, com cada rotina comprovada contra o original.

O port nativo fica num repositório próprio,
[TopGear3000-Recompiled](https://github.com/MaChInEgUn3/TopGear3000-Recompiled) (GPL-3.0-or-later),
feito sobre o C daqui. **Ele não tem nada de emulador**: roda o jogo inteiro a partir de
`game_main` neste C, sem 65816 e sem o chip DSP-4; o vídeo e o driver de som são código do
próprio port.

**O DSP-4** (o chip de matemática do cartucho) também é C nativo: todo comando que o jogo
manda está modelado em `src/dsp4.c`, medido contra o firmware real do chip só pelas saídas, e
por isso um port não precisa do `dsp4.rom`. Os limites conhecidos estão em `src/dsp4.h` e em
`docs/DECISIONS.md`:
- algumas respostas que dependem do histórico do chip (umas linhas de sprite, o primeiro
  arredondamento da estrada antes de qualquer `$0A`);
- o valor da faixa da segunda estrada em 3 de cerca de 10.000 passagens (um valor de faixa em
  poucas linhas). As bordas das janelas longe da pista, antes em aberto, agora batem com o chip em
  toda linha medida.

> [!IMPORTANT]
> Este repositório **não contém nenhum dado do jogo**. Você precisa da sua própria ROM,
> obtida legalmente: `Top Gear 3000 (USA)`, 1.048.576 bytes, sem header de copiadora,
> SHA-1 `058aadf1ee719cb9e0c7333e665797f990a6381d`.

## Progresso

<!-- BEGIN GENERATED PROGRESS -->

| Métrica | Atual |
|---|---:|
| Bytes da ROM classificados (código + dados) | **944,919 / 1,048,576 (90.11%)** |
| Bytes de código | 118,896 (`0x1D070`) |
| Bytes de dados | 826,023 (`0xC9AA7`) |
| Pontos de entrada de rotinas em C, aprovados no teste diferencial | **927** |
| Última reverificação completa de todas as rotinas | 2026-12-04T17:43:56Z |
| Destes, aprovados num commit anterior, com o código só acrescido desde então | 0 (todos contra este código) |
| Bytes de código dentro de rotinas em C aprovadas | **114,736 / 118,896 (96.50%)** |

_Gerado por `tools/progress.py` a partir de `map/` e `src/`._

<!-- END GENERATED PROGRESS -->

| Fase | Estado |
|---|---|
| 1. Bancada: rodar a ROM original sem tela, como referência | ✅ liga, desenha, DSP-4 encaixado, determinística |
| 2. Mapa: classificar cada byte da ROM como código ou dado, a partir de traces | ⏳ em andamento: os filmes cobrem os menus e as opções, o campeonato no piloto automático, a loja e as compras, senhas e códigos, as corridas de dois jogadores, VS e tela dividida, as demonstrações da abertura, os finais em todos os níveis, o campeonato perdido, o reset do console e um console de 50 Hz |
| 3. Listagem: disassembly gerado, com nomes, que remonta byte a byte | ✅ remonta a ROM exata; cresce junto com o mapa |
| 4. C: portar as rotinas, cada uma aprovada no teste diferencial | ✅ o jogo inteiro, rotina por rotina (números acima); o C roda o jogo sozinho no port nativo. O que falta são caminhos raros, cada um anotado em `docs/DECISIONS.md` |
| 5. As versões japonesa e europeia, como variantes do mesmo C | ⏳ em andamento: `tools/variant_map.py` mapeia cada lugar da versão americana nelas; o C lê os lugares da ROM por `tg3000_rom()`; todas as rotinas alcançadas pela primeira corrida, pelos filmes de senha e de loja e pela corrida VS batem com o jogo japonês em todas as amostras ao vivo (356, 398, 409 e 330 rotinas), e todas as da primeira corrida com o europeu (334, contando a tela de abertura só dele); o fuzz e os outros filmes vêm a seguir |

## Como a fidelidade é comprovada

O original é assembly 65816 escrito à mão, então o C nunca vai ser idêntico byte a
byte. Em vez disso, cada rotina portada passa por um **teste diferencial** na bancada:

1. A bancada roda a ROM original. Quando chega na entrada de uma rotina já portada,
   tira uma foto do estado da máquina inteira.
2. A versão em C roda numa cópia desse estado.
3. O original segue até o retorno da rotina.
4. A RAM, os registradores/flags de retorno e toda escrita no hardware e no DSP-4 são
   comparados. Qualquer diferença reprova a rotina.

Trechos maiores, quando estiverem portados, são conferidos frame a frame (um hash da
RAM por frame de vídeo). A bancada é determinística: a mesma sequência de botões dá a
mesma RAM, frame a frame.

A bancada **pode** emular: ela é o instrumento de medição, nunca parte do jogo.

## Compilando a bancada

Linux (Debian/Ubuntu): `gcc`, `g++`, `make`, `git`, `python3`.

```sh
tools/bench/fetch.sh          # código de terceiros em ext/, em commits fixos
make -C tools/bench           # -> build/bench/bench
build/bench/bench TG3000.sfc 3600 \
    --movie tools/bench/movies/start_taps.txt \
    --dump /tmp/frames --every 120 \
    --dsp4-log /tmp/dsp4.log --hashes /tmp/wram.txt
```

Para remontar a ROM a partir de `asm/` (precisa da sua ROM para os dados que ele puxa com `incbin`):

```sh
tools/build_asm.sh            # confere o SHA-1 e que todo o código sai do texto do asm
```

O `--dump` grava prints em PNG fora do repositório. Eles são assets do jogo e nunca
são commitados.

## Organização do repositório

```
docs/          DECISIONS.md (escopo e fatos), WORKFLOW.md (como trabalhar)
tools/bench/   o executor de referência: LakeSnes + DSP-4, movies, prints
tools/         mapeador, gerador da listagem, relatório de progresso
map/           mapa de código/dados da ROM (em breve)
asm/           disassembly gerado (asar), remonta byte a byte
src/           C legível e portável da lógica do jogo
```

### O C em `src/`

| Arquivo | O que tem |
|---|---|
| `tg3000.h`, `platform.h` | acesso à memória do jogo; as chamadas que um port implementa (vídeo, som, controles, esperas) |
| `boot.c` | o liga, o laço principal (cartão de título, introdução, menus, os jogos) |
| `frame.c`, `race_frame.c` | as interrupções: quadros de menu e de corrida, o NMI completo da corrida |
| `race.c` | a corrida de um jogador: laço e quadro, carros, controles, HUD, sprites |
| `mode1.c` | o modo 1, a corrida de duas telas (1 PLAYER SPLIT) |
| `vs.c` | a corrida VS (dois a quatro jogadores): menus, projeção da estrada e sprites |
| `road.c`, `track.c` | as linhas e bordas da estrada, os objetos e eventos da pista; o movimento dos carros na pista |
| `dsp4.c` | o chip DSP-4 do cartucho, em C nativo (sem precisar do `dsp4.rom`) |
| `menus.c`, `password.c`, `shop.c` | menus, campeonato, opções, resultados, ticker; senhas e códigos; a loja |
| `title.c`, `ending.c`, `stars.c` | a abertura e suas cenas, a introdução; o final e os créditos; o campo de estrelas |
| `hud.c`, `text.c`, `sprites.c` | peças do HUD da corrida; texto e fontes; tabelas de sprites |
| `sound.c`, `pads.c`, `rng.c` | conjuntos e pedidos de som; os controles; os números aleatórios |
| `video_dma.c`, `vram_queue.c`, `decompress.c` | envios de vídeo, a fila de transferências da VRAM, o descompressor de gráficos |
| `scale.c`, `line_tables.c`, `scroll_tables.c` | o zoom da abertura e as tabelas por linha; as tabelas de rolagem das vistas |
| `util.c`, `misc.c` | pequenas ajudas; umas poucas rotinas que não cabem nos anteriores |

Cada rotina diz seu endereço na ROM (`TG3000_ROUTINE($BB:AAAA) nome`); `map/symbols.txt` lista todas.

## Contribuindo

PRs são bem-vindos, veja o [CONTRIBUTING.md](CONTRIBUTING.md) (em inglês). Nunca
inclua dados da ROM, prints ou assets extraídos.

## Créditos e licença

GPL-3.0-or-later, veja [LICENSE](LICENSE) e [CREDITS.md](CREDITS.md).
Top Gear 3000 é © 1994 Kemco / Gremlin Graphics. Este é um projeto não oficial de fã,
sem ligação com elas ou com a Nintendo.
