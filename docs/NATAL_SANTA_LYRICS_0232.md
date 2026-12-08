# Natal, Papai Noel e aba Letras — 0.23.2 (08/12/2026)

Windows e Android 0.23.2, versionCode 68.

## Aba Letras pelos favoritos (Windows)

- **O que acontecia:** em Sua música → favoritos → música, a aba **Letras** abria um segundo player flutuante e a letra separada. O painel não tinha botão de fechar, e um clique no centro do player parecia chegar aos álbuns por trás.
- **Tonalify:** `MusicPanel` recebe `externalLyrics: true` e emite `lyricsRequested()`. O `Main.qml` leva o usuário à página Letras do próprio player e fecha o painel, então não há mais dois players na tela.
- **IndieTonal:** o painel continua com a letra embutida (`externalLyrics` falso).
- **Fechar:** o cabeçalho do painel tem sempre o botão de fechar (`musicPanelClose`). O botão Início só aparece na aba Letras.
- **Cliques no painel:** o corpo do painel (`songPanelClickGuard`) e a borda (`songPanelEdgeGuard`) consomem cliques e rolagem que nenhum controle tratou.
- **Limite:** no harness QML não foi possível reproduzir um clique chegando aos álbuns por trás. O teste passa com e sem a proteção, que foi mantida como defesa. A correção principal é não abrir o segundo player. Confirmar no app instalado.

## Configurações gráficas (Windows)

- **Botões de qualidade:** os cinco perfis ficam numa grade de larguras iguais (`graphicsProfiles`): uma linha a partir de 440 px de largura, três colunas abaixo disso. São botões arredondados (raio = metade da altura) e o selecionado fica destacado.
- **Seções e espaçamentos:** os títulos de seção têm linha divisória. Interruptores, controles deslizantes e valores ficam alinhados pela mesma margem.
- **Rodapé:** **Restaurar padrão** e **Fechar** são botões em pílula; Fechar é o principal.
- **Teste:** `test_graphics_settings_aligned_and_rounded` em `tests/mix/run_ui.py` confere a linha única, o raio, as margens e a troca de perfil. A captura fica em `out/mix-ui/graphics-settings-0232.png`.

## Estrela do seek no Natal (Windows e Android)

- **Movimento:** o corpo gira 20°/s e alterna suavemente entre ouro e prata num ciclo de 7 s. O brilho gira mais devagar e acompanha a cor.
- **Imagens:** `star_silver.webp` e `star_glow_silver.webp` são derivadas das douradas por `packaging/generate-christmas-star-silver.py`, que mapeia a luminância numa rampa prata-azulada. Os arquivos em `resources/seasonal/` são cópia byte a byte dos do Android.
- **Relógio:** a estrela usa o relógio existente do Natal (15 fps no Android, `ChristmasLights.join`; fase das luzes no QML). Com a música pausada, ela para.
- **Fórmulas:** ficam em `ChristmasMoves.starSilver`/`starSpin` (Java) e são as mesmas do QML.

## Papai Noel

### Clipes novos

| Clipe | Quadros × ms | Ciclo |
| :--- | :--- | :--- |
| `santa_beer.webp` | 20 × 85 | 1,70 s |
| `santa_guitar.webp` | 20 × 80 | 1,60 s |
| `santa_sing.webp` | 20 × 85 | 1,70 s |
| `santa_tickle.webp` | 18 × 70 | 1,26 s |

- **Origem:** os quatro desenhos-base (quadros-chave) foram criados com o gerador de imagens. `packaging/generate-santa-clips.py --only beer,guitar,sing,tickle` anima esses quadros com deformações próprias de cada clipe (brinde, dedilhado, boca e notas, tremor de riso), com fundo transparente, 384×384 px, WebP q74.
- **Clipes anteriores:** `santa.webp` (81 quadros) e os sete clipes anteriores não mudaram; os hashes estão no manifesto.
- **Total:** 12 clipes, cerca de 3,1 MiB.

### Coreografia no motor (C++ compartilhado)

- **Onde fica:** `LivingSceneEngine::updateChoreography` escolhe o clipe pela energia suavizada (cerca de 1,5 s) e pelo espectro:
  - **música calma:** balanço, cerveja, balanço e aceno;
  - **vocal** (médios e agudos acima dos graves): canto, dança B, canto e balanço;
  - **animada:** dança A, guitarra, dança B e canto.
- **Quando troca:** cada clipe fica pelo menos 4 s (ou 8 batidas, o que for maior). A troca só acontece numa batida.
- **Sino:** toca só em ataques fortes de música animada, no máximo a cada 6 s, e dura um ciclo (1,44 s).
- **Ritmo:**
  - O balanço, o pulo e a inclinação seguem a fase da batida detectada (`santaTempo` = BPM/110, entre 0,8 e 1,35).
  - No Windows, os clipes de dança, guitarra, canto e balanço tocam nessa velocidade (`AnimatedImage.speed`).
  - No Android, `AnimatedImageDrawable` não permite mudar a velocidade: o clipe roda na velocidade original e só o movimento do corpo segue a batida.
- **Sem batida confiável:** a cena fica no modo ambiente (balanço e cerveja), sem fingir reação à música.
- **Teste:** `LivingSceneChecks` etapa 8, com batidas sintéticas a 120 BPM durante 60 s:
  - música animada: 14 trocas, intervalo mínimo de 4.026 ms e 9 sinos espaçados;
  - música calma: sem guitarra nem sino;
  - música vocal: canta.

### Toque e mouse

- **Toque ou clique:** sorteia uma reação, que dura o próprio clipe: aceno, cerveja, guitarra, canto ou sino.
- **Cócegas:** saem em 30% dos toques, ou 70% quando o toque anterior foi há menos de 1,5 s. Duram dois ciclos (2,52 s), com tremor curto e o balão **"Hô hô hô!"**. O canto mostra **"♪ Jingle bells! ♪"**.
- **Achatamento:** cada toque achata e estica o Papai Noel por 350 ms. Fica desligado com "Reduzir movimento".
- **Mouse por cima (Windows):** ele acena, desde que não tenha sido tocado nos últimos 3 s.
- **Duração:** `pokeSanta(pose, durationMs)` aceita a duração da reação (600 ms a 4 s). As regras puras do Android ficam em `ChristmasMoves.java`, testadas na JVM (`tests/android/ChristmasMovesChecks.java`), que conferem que as durações batem com `santa-clips.json` e com o QML.

### Troca suave de clipe

- **Windows:** `ChristmasSanta.qml` tem duas camadas `AnimatedImage`. A nova decodifica escondida e, quando fica pronta, entra numa transição de 220 ms. O decodificador da camada antiga é liberado em seguida. Escondido ou desligado, nenhum clipe fica carregado.
- **Android:** mantém a transição de 200 ms e o cache LRU de 3 clipes. A espera mínima entre trocas comuns caiu de 2,5 s para 1,2 s, porque o motor já segura cada clipe por 4 s ou mais.

### Regras preservadas

- **Quando roda:** a animação para com pausa (exceto durante uma reação pedida pelo usuário), ocultação, janela sem foco, perfil Parada e animações desligadas.
- **Perfis eco e Parada:** usam `santa.webp`, a não ser numa reação ao toque.
- **Relógio:** nenhum relógio novo no Android. O tick só desenha e nunca envia seek ou comandos de áudio. Nada roda no callback PCM.

## Limites

- **Sem teste real:** não houve teste em aparelho físico, com Spotify autenticado nem acústico. Não houve medição de CPU, GPU ou bateria da coreografia nova.
- **Testes sintéticos:** as capturas e os testes usam arte e batidas sintéticas.
- **Android:**
  - a velocidade dos clipes não acompanha o BPM, por limite do `AnimatedImageDrawable`;
  - o tremor e o achatamento rodam no relógio de 15 fps do Natal.
- **Clique atravessando o painel:** ver o limite da seção "Aba Letras pelos favoritos".
