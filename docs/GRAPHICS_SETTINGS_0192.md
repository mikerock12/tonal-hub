# Animações que se mexem e Configurações gráficas — 0.19.2

Data: **01/12/2026** · Windows `0.19.2` (`0.19.2.0`) · Android `0.19.2` (`versionCode 58`).

## O que o usuário relatou

Depois da 0.19.0/0.19.1 as animações dos temas, dos cenários das letras e do Papai Noel
pareciam estáticas, e o menu de qualidade gráfica "não mudava nada". O menu ficava
dentro da página da música e misturava gráficos com as fontes das letras.

## Causas encontradas

1. **Física das partículas (Windows e Android, motor C++ compartilhado).** A gravidade
   era integrada contra um arrasto alto (`drag` 1,6–2,3/s), então a velocidade terminal
   ficava em cerca de 0,01–0,03 da cena por segundo. O teste novo de 2 s mediu 0,037–0,068
   de deslocamento médio no motor antigo (cinco temas abaixo de 0,06).
2. **Partículas pequenas e atrás da capa.** O tamanho base era 2,4% do lado menor e a
   camada inteira ficava sob a capa, visível só nas sobras laterais.
3. **Diretor visual sem eventos no Windows.** Nada chamava `onPlaybackState` /
   `onTrackChange` no `LivingSceneController`; o diretor ficava no estado inicial
   (parado) e o Papai Noel na pose `idle`. Cada superfície também chamava `stepFrame` no
   mesmo controlador, avançando o diretor várias vezes por quadro.
4. **Laço de quadros do Android morria na abertura.** `LivingSceneView` só agendava o
   próximo quadro se a view já estivesse visível no instante em que era anexada, ainda
   sem tamanho (`getGlobalVisibleRect` falso). Sem foco, rolagem ou outra página, o laço
   parava e nunca voltava, a não ser com um toque.
5. **Android destruía a cena ao desanexar.** `onDetachedFromWindow` liberava o motor nativo e,
   se a página voltasse a ser anexada (carrossel da página da música), a view ficava só com o
   fundo, sem partículas. Achado na AVD com o log `TonalLiving`.
6. **Partículas quase transparentes.** O sprite de faísca tem opacidade máxima de 67% e média
   de 10%; multiplicado pelo alpha da partícula (0,2–0,34 no plano de fundo) e sem halo nos
   perfis econômicos, sumia em telas pequenas.
7. **Menu sem efeito.** Escolher um perfil depois de uma redução automática não saía do
   perfil reduzido (`setSettings` só subia se não houvesse motivo de redução). Das 20
   opções, 6 não eram lidas por nenhuma tela (qualidade de imagem, paralaxe, giroscópio,
   padrão de luzes, transições, offset Bluetooth) e 5 só alteravam valores que nada
   desenhava (brilho/sombras, escala de efeito, FPS máximo, intensidade das luzes,
   economia de bateria).

## O que mudou

### Motor (`src/visual/LivingSceneEngine.*`)

- Opacidade base por plano 0,55 / 0,78 / 0,95 (antes 0,40 / 0,66 / 0,88).
- Velocidade relaxa para uma deriva-alvo (`kFallScale` 2,6, `kWindScale` 2,2) com
  balanço lateral por partícula; o arrasto só amortece o vento do ponteiro.
- Cada partícula nasce e some com fade, cintila e acende com a energia/ataques da música
  (escala +30% nos graves). Em pausa o cenário segue, mais calmo (55%).
- `adoptBeat` e `mirrorQuality`: superfícies secundárias reaproveitam a análise e o perfil
  decididos pelo controlador principal.
- Novas preferências guardadas: `themeDecorations` e `coverScale` (0,60–1,00).

### Windows (Qt/QML)

- `LivingSceneController` tem relógio próprio (30 Hz) enquanto alguma superfície anima,
  recebe play/pausa/troca de faixa do `Player` (Tonalify) e do `AudioEngine` (IndieTonal),
  diferencia pulo manual de fim natural (posição a mais de 4 s do fim) e lê os underruns
  do `AudioEngine` a cada 2 s para a proteção do áudio.
- `LivingSceneItem` desenha por planos (`planeMask`): fundo+meio atrás da capa e o plano
  da frente por cima (sem receber cliques), com halo por cor do tema nos perfis com brilho.
- Escolher perfil ou religar as animações aplica na hora (`retryRequestedProfile`).
- Papai Noel: passar o mouse faz ele acenar; clicar alterna sino e giro (1,6 s), mesmo com
  a música pausada. No perfil Parada ele fica parado.
- Todas as decorações do tema (`ChristmasGarland/Ring/Surface`, `EmberRing`,
  `BloodSurface`, `CoverEffects`) obedecem a "Decorações do tema".

### Android

- `LivingSceneView` religa o laço em `onSizeChanged`, `onWindowFocusChanged`,
  `onVisibilityAggregated` e, fora da tela, confere de novo a cada 0,6 s sem desenhar.
- A cena nativa é recriada ao reanexar (`ensureNative`) e o log `TonalLiving` registra
  uma vez quando a cena começa ou por que está parada.
- Cada partícula ganha um núcleo colorido sempre visível sob o sprite (Windows e Android);
  o halo maior continua só nos perfis com brilho.
- `LivingSceneView.frontOf` desenha o plano da frente da mesma simulação por cima da capa.
- Play/pausa chega ao diretor pelo tick da página e da letra em tela cheia.
- `LivingConfig.listen` aplica as mudanças nas telas abertas; a capa só remonta a página
  ao soltar o controle de tamanho.
- Toque no Papai Noel (`ChristmasStage`) toca o sino ou gira.
- `SeasonalDrawables.visible`, `Ui.HalloweenTransport` e `Ui.BloodTrail` obedecem a
  "Decorações do tema"; o Papai Noel tem interruptor próprio.

### Menus

- **Configurações gráficas** e **Escolher fontes das letras das músicas** ficam no menu
  principal: menu da conta no Tonalify Windows, botão "Configurações" no IndieTonal
  Windows, menu da conta no Tonalify Android e ícone de configurações no IndieTonal Android.
- Os botões antigos na página da música, no cabeçalho da letra, na letra em tela cheia e
  em "Fontes e cores" foram removidos.

#### Opções que ficaram

| Opção | Efeito |
| :--- | :--- |
| Animações ligadas | Desligado: nada se mexe; capa, letras e controles continuam |
| Qualidade: Automática, Máxima, Equilibrada, Econômica, Parada | Quadros/s, número de partículas e brilho; Parada congela tudo |
| Partículas do cenário + Quantidade | Liga/desliga e escolhe 10–100% das partículas |
| Decorações do tema | Luzes, guirlanda, sangue, brasas, teias e aros do botão tocar |
| Papai Noel na capa | Mostra/esconde no tema Natal |
| Reagir à música | Batida acelera e acende partículas, luzes e dança |
| Reagir ao mouse / ao toque | Vento nas partículas |
| Capa da música | 60–100% do espaço da capa |
| Papai Noel (tamanho) | 20–46% da capa |
| Restaurar padrão | Volta tudo ao padrão |

Quem tinha "Reduzir movimento" ligado continua com as animações desligadas (agora pelo
interruptor principal) e quem tinha "Alta" passa a "Máxima".

## Validação

Ver [release-0192-tests.json](release-0192-tests.json). Destaques:

- `TonalLivingSceneChecks` ganhou a etapa 7: deslocamento médio em 2 s ≥ 0,06 da cena nos
  8 temas e cena em pausa mais calma, mas viva. O mesmo teste compilado contra o motor da
  0.19.1 reprova 5 temas e a pausa.
- IndieTonal real em modo de teste (perfil isolado, faixa sintética de 120 BPM, capa
  sintética): duas capturas a 1,5 s de distância mudaram 26.616 pixels do cenário no Natal,
  5.763 no Tonal e 9.282 no Halloween; com perfil Parada, 0 pixels. Capa 70% e Papai Noel
  46% conferidos na captura.

- AVD dedicada `Tonal_Local_20261015` (variante benchmark, página da música com tom
  sintético): log `scene running … particles=96 fps=30`; duas capturas a 1,5 s mudaram
  1.731 pixels no tema Tonal, 17.261 no Natal e 2.251 no Halloween. Sem GPU, a AVD baixou
  sozinha para Econômica (36 partículas). Menu da conta com os dois itens novos e diálogo de
  Configurações gráficas abertos na AVD. A AVD exibiu uma vez "System UI isn't responding",
  fechado com Wait antes das medições.

## Limites

- Sem aparelho Android físico e sem Spotify autenticado ao vivo. AVD não mede o custo real
  no celular.
- Medições de pixels são de capturas do próprio app em modo de teste, não de FPS, CPU ou
  bateria. Não há benchmark novo.
- "Reagir à música" usa o PCM local já autorizado; sem sinal, o cenário fica no movimento
  ambiente.
