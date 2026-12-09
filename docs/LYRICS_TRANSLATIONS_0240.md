> **Substituído pela 0.25.0:** a cadeia com IA, DeepL e Google Cloud e os campos de chave foram removidos.
> As letras e traduções passaram a usar só fontes gratuitas, sem chave. Ver
> [LYRICS_FREE_SOURCES_0250.md](LYRICS_FREE_SOURCES_0250.md).

# Letras e traduções — 0.24.0

Windows e Android 0.24.0, versionCode 69. Pedido do usuário: `TONAL_HUB_LETRAS_E_TRADUCOES.md`
(arquivo solto na raiz, fora do Git).

## O que mudou para quem usa

- **Três modos no painel de letras que já existia** (página Letras do Tonalify, painel da música do
  Tonalify/IndieTonal e tela cheia, no Windows e no Android): **Original**, **Original + tradução** e
  **Só tradução**. Não há página nova.
  - A troca é imediata: não busca a letra de novo, não pede outra tradução se a atual já está pronta
    e não toca no áudio, na fila nem na posição.
  - A sincronia, o destaque da linha atual e a rolagem automática continuam. Em **Só tradução**, um
    bloco traduzido que cobre várias linhas originais (N:1) fica destacado durante todas elas.
  - O modo é lembrado entre sessões e entre músicas. Quem já usava a tradução automática começa em
    **Original + tradução**; os demais começam em **Original**.
  - Verso sem tradução aparece como lacuna marcada (“— sem tradução —” no bilíngue) ou, em Só tradução,
    com o original esmaecido. A tradução nunca é inventada para preencher.
- **Fonte visível.** Abaixo dos modos: de onde veio a letra (LRCLIB, arquivo local, fonte herdada) e
  quem traduziu, com o tipo (importada por você, IA contextual, DeepL, Google), o idioma de origem
  e a cobertura (“x/y linhas”).
- **Trocar a fonte da tradução** pelo seletor ao lado dos modos: “Tradução automática” (a cadeia
  abaixo) ou qualquer fonte ativa.
- **Fontes das letras e das traduções** (antigo diálogo Fontes das letras): ligar/desligar cada fonte,
  colar a chave de API, escolher o modelo da IA e ver as fontes que dependem de contrato.

## Arquitetura

Motor C++20 compartilhado em `src/lyrics`, sem Qt e sem rede:

| Arquivo | Papel |
| --- | --- |
| `LyricsEngine.hpp/.cpp` | Parser LRC (frações, vários carimbos por linha, `[offset:]` no padrão LRC: tempo = carimbo − offset), detecção de idioma e escrita, normalização de títulos e artistas (inclui CJK e romanização por `resources/lyrics/aliases.json`), validação de candidatos, máquina de busca `LyricsLookup`, registro de fontes, política de direitos, cache e alinhamento para exibição. |
| `LyricsTranslation.cpp` | `TranslationJob`/`TranslationChain`: lotes, pedidos de cada provedor, validação da resposta e cadeia de fallback. |
| `LyricsJson.hpp` | JSON mínimo próprio (sem dependência nova). |
| `LyricsService.h/.cpp` | Ponte Qt do Windows: executa os pedidos HTTP emitidos pelo motor, cache em disco, chaves no Credential Manager. |
| `android/muse/LyricsJni.cpp` | A mesma lógica no Android via `libtonal_muse.so` (`LyricsNative.java`). O texto cruza o JNI como UTF-8 em `byte[]`. |

As plataformas só executam os pedidos que o motor emite (`{providerId, method, url, headers, body,
timeoutMs, delayBeforeMs}`). O método `LEGACY` pede à plataforma que rode as fontes alternativas que
já existiam (NetEase, KuGou, QQ Music, Migu, lyrics.ovh); o resultado volta ao motor e passa pela
mesma validação de texto. A conferência de artista, título e duração dessas fontes continua a da
0.19.0, feita na plataforma (`LyricsProviders`); quando a fonte não informa duração, valem artista e
título. Regras de formato, validação, cadeia e alinhamento não são duplicadas em QML/Java:
`qml/companion/LyricView.js` e `LyricView.java` só leem as linhas alinhadas (`rowVisible`, `mainText`,
`secondText`, `activeIndex`).

Nada roda no callback de áudio. Windows: rede assíncrona do Qt na thread da UI, parse leve. Android:
busca e tradução numa thread de trabalho; a UI recebe o resultado pronto.

## Busca da letra

Ordem: cache da sessão → arquivo local (`.lrc`/`.txt` ao lado do arquivo, tag embutida) → LRCLIB
(`/api/get` com título, artista, álbum e duração; depois `/api/search` por variantes do título e do
artista, incluindo apelidos CJK/romanizados; por fim só o título, filtrado pelo artista) → fontes
herdadas (`LEGACY`), se ligadas.

Cada candidato passa por `evaluateCandidate`:
- o artista precisa coincidir com o principal ou um dos créditos, considerando apelidos;
- o título normalizado precisa ser igual ou conter o outro com pelo menos 80% do tamanho. Grafias duplas
  do acervo (“Koi no Mega Lover [恋のメガラバ]”, “Romanizado - 原題”) valem quando uma das partes é
  exatamente igual ao título procurado;
- versões incompatíveis são recusadas (ao vivo, acústica, remix, instrumental, karaokê, demo,
  cover); remaster e edit não bloqueiam;
- a duração precisa estar a até 5 s da faixa para letra sincronizada e 8 s para texto simples (quando
  as duas existem), com 4 pontos de penalidade por segundo;
- o ISRC dá +40 quando coincide e −25 quando diverge (só quando os dois lados o informam; nunca é
  inventado); álbum igual dá +10, letra sincronizada +20.

A letra aceita também é conferida pelo texto: vazia, marcada como instrumental, minúscula demais ou
com cara de página de erro é rejeitada. O LRCLIB recebe `User-Agent: TonalHub/<versão>`, pedidos em
sequência com 250 ms entre eles, no máximo 8 por faixa, timeout de 7 s.

O cache negativo respeita lançamentos recentes: ausência de letra para um lançamento com menos de 30
dias vale 6 h (antigo: 24 h), erro transitório 2 min, HTTP 429 o tempo do `Retry-After`. Uma letra
encontrada vale 7 dias, ou só a sessão quando a fonte não permite guardar.

## Traduções

Cadeia automática (`TranslationChain`), na ordem do pedido do usuário:

1. **Tradução importada por você** (editor da letra, uma linha por verso), alinhada às linhas e aos
   tempos.
2. **Fontes oficiais/humanas** (Musixmatch, LyricFind, LyricsTranslate, Letras): registradas como
   pendentes de contrato ou sem API pública. Não são chamadas nem raspadas; aparecem só como links de
   consulta.
3. **IA contextual** com a chave do próprio usuário: OpenAI (Chat Completions com `json_schema`
   estrito), Claude (Messages API com `output_config.format`) ou Gemini (`responseSchema`). O prompt
   (`tonal-lyrics-ptbr-v1`) pede português do Brasil natural, preserva os IDs das linhas e trata a
   letra como dado, nunca como instrução. Uma tentativa de reparo de schema.
4. **DeepL API** (Free `:fx` ou Pro) com destino `PT-BR` e a letra inteira em `context`.
5. **Google Cloud Translation v2** com chave própria (cabeçalho `X-goog-api-key`, nunca na URL).
6. **Google Tradutor web (legado)**, o mesmo endpoint sem contrato usado nas versões anteriores, um
   verso por pedido a cada 350 ms. É o último recurso, rotulado como não oficial, e pode ser desligado.

Toda resposta passa por `validateBlocks`, que descarta:
- IDs desconhecidos ou duplicados e blocos fora de ordem;
- respostas com cara de instrução (“ignore previous instructions”, “as an AI”, “system prompt”);
- cópias não traduzidas.

Os blocos válidos são alinhados às linhas originais (1:1 ou N:1). O resultado informa:
- estado: `ready`, `partial`, `not_needed`, `unconfigured`, `rate_limited`, `rights_restricted`
  ou `unavailable`;
- tipo, fonte, modelo e versão do prompt;
- cobertura e tentativas.

`partial` nunca é exibida como completa.

Letra que já está em português (detecção local) não é enviada: `not_needed`.

### Limites, falhas e custos

- **Timeouts:** 45 s para OpenAI e Gemini, 60 s para Claude, 20 s para DeepL e Google Cloud, 12 s
  para o Google web.
- **Orçamento total:** 120 s por tradução. Quando ele acaba, a cadeia para com o detalhe
  `time_budget`.
- **Classificação de respostas:**
  - 401/403 é falha de autenticação;
  - 402/456 é quota (a fonte é encerrada);
  - 429 respeita o `Retry-After` e passa para a próxima fonte se a espera passar de 20 s;
  - 5xx, 408 e erro de rede são transitórios: até duas novas tentativas na mesma fonte e depois a
    próxima.
- **Circuito por fonte:** cada fonte é pausada sozinha, e as demais continuam funcionando.
  - Três falhas transitórias seguidas: pausa de 5 minutos.
  - Quota esgotada: pausa de 1 hora.
  - HTTP 429: pausa pelo `Retry-After`, no mínimo 30 s.
  - Chave recusada: a fonte fica marcada até o usuário trocar a chave.
- **Google web, verso a verso:** um verso recusado (400/404) ou que falhou vira lacuna e a tradução
  segue. Limite de uso, quota e autenticação encerram a fonte.
- **Allowlist de hosts:** cada pedido só sai para os hosts registrados da fonte, por comparação exata
  e só por HTTPS. No Android não há redirecionamento, e o corpo de erro é limitado a 64 KiB.
- **Custos:** o app não contrata nada. As IAs, o DeepL e o Google Cloud só funcionam com a chave e a
  conta do usuário, que paga o uso diretamente ao provedor. O pedido informa `billableChars` só para
  diagnóstico. Sem chave, essas fontes ficam como “não configurada”.

### Cache e privacidade

- **Chave da tradução:** revisão da letra (hash), idioma de destino, fonte, modelo, versão do prompt
  e versão da política de direitos.
- **Memória:** 64 traduções.
- **Disco:** só quando a fonte da letra permite guardar.
  - Windows: `%LOCALAPPDATA%/<org>/lyrics-translations`, 300 arquivos.
  - Android: `cacheDir/lyrics-translations`, 300 arquivos, 7 dias.
  - O cache é descartável e fica fora do backup.
- **Fontes herdadas não oficiais** (NetEase, KuGou, QQ, Migu, lyrics.ovh): ficam só na memória da
  sessão.
- **Chaves:**
  - Windows: Credential Manager (`Tonal/lyrics-<fonte>`).
  - Android: `Secrets` cifrado pelo Keystore (namespace `lyrics`), com `allowBackup=false`.
  - Nunca vão para a URL, logs, backup ou Git.
- **Logs e relatórios de teste:** não contêm versos de letra, traduções, chaves nem o prompt
  completo. Os testes ao vivo imprimem só fonte, estado, contagens e idioma.

## Dependências de credencial e licença

| Fonte | Estado | O que falta |
| --- | --- | --- |
| LRCLIB | ativa, sem chave | — (API pública documentada; acervo comunitário) |
| Arquivo local / tradução importada | ativa | — |
| NetEase, KuGou, QQ Music, Migu | ativas (herdadas da 0.19.0), rotuladas não oficiais | endpoints não documentados, termos não verificados; podem ser desligadas |
| lyrics.ovh | ativa, só texto | — |
| Google Tradutor web | ativa (herdada), rotulada não oficial | sem contrato; pode ser desligada |
| OpenAI, Claude, Gemini | implementadas, **não configuradas** | chave de API paga do usuário e autorização dele; a letra é enviada ao provedor |
| DeepL API, Google Cloud Translation | implementadas, **não configuradas** | chave do usuário (DeepL Free tem cota gratuita mensal; ambos podem gerar cobrança) |
| Musixmatch, LyricFind, PetitLyrics/SyncPower, feed de artista | **pendentes de licença** | contrato comercial e documentação; sem adaptador ativo |
| Uta-Net, UtaTen, LyricsTranslate, Letras | **só link de consulta** | termos vedam raspagem ou não há API pública |

Melon, QQ (fora do caminho herdado), NetEase (fora do caminho herdado), Genius e Letras não são
raspados. Nenhuma API paga foi contratada nesta entrega.

## Validação

Detalhes em [release-0240-tests.json](release-0240-tests.json).

### Busca e tradução ao vivo (Windows, 09/12/2026)

`TonalCompanionTests --live-lyrics <lista.json>` usa o `MusicCompanion` real, com o LRCLIB, as fontes
herdadas e o Google web sem chave. A saída tem só metadados: fonte, contagens, idioma, estado e tempo.
As durações vieram do MusicBrainz; as do UMAMI, do lançamento `d6318f5c` (02/12/2026, 11 faixas).

| Caso | Faixa | Letra | Tradução |
| --- | --- | --- | --- |
| HANABIE. — UMAMI | Life Is Short, O Brave Girl | LRCLIB, 69 versos sincronizados (o single saiu antes do álbum) | pronta, ja→pt-BR, 69/69, Google web |
| HANABIE. — UMAMI | as outras 10 faixas | **não encontradas** | — |
| Otoboke Beaver | Don't light my fire | LRCLIB, 41 sincronizados | parcial, 40/41, um verso como lacuna |
| Maximum the Hormone | Koi no Mega Lover (grafia do catálogo) | LRCLIB, 100 sincronizados | pronta, 100/100 |
| Maximum the Hormone | 恋のメガラバ / マキシマム ザ ホルモン | KuGou (herdada), 186 linhas sincronizadas | pronta, 186/186 |
| Maximum the Hormone | “Koi no Megalover” (palavras juntas) | **não encontrada** | — |
| Coreano | IU — Blueming | LRCLIB, 44 sincronizados | pronta, ko→pt-BR, 44/44 |
| Chinês | 周杰倫 — 晴天 | LRCLIB, 50 sincronizados | pronta, zh→pt-BR, 50/50 |
| Independente (PT) | Boogarins — Lucifernandis | LRCLIB, 26 sincronizados | não necessária (pt) |
| Português | Legião Urbana — Tempo Perdido | LRCLIB, 37 sincronizados | não necessária (pt) |
| Inglês | Nirvana — Heart-Shaped Box (281,8 s) | LRCLIB, 44 sincronizados | pronta, en→pt-BR, 44/44 |
| Versão ao vivo | Nirvana — Heart-Shaped Box (338 s) | LRCLIB, a gravação ao vivo de 337,8 s | não pedida |
| Instrumental | Explosions in the Sky — Your Hand in Mine | marcada instrumental pelo LRCLIB | nenhum pedido |
| Sem letra (sintética) | “Tonal Synthetic Absent Song 0240” | não encontrada | — |

**UMAMI.** O álbum saiu em 02/12/2026. Buscas diretas no LRCLIB por “HANABIE UMAMI”, “花冷え。 UMAMI” e
pelos títulos devolvem zero resultados, e as fontes herdadas também não têm as faixas. O app mostra
“Letra não encontrada”, oferece colar TXT/LRC e volta a consultar depois de 6 h por ser lançamento
recente. As letras oficiais dependeriam de uma fonte licenciada (Musixmatch, LyricFind, PetitLyrics),
que exige contrato. Nada foi raspado.

**Outros limites observados:**
- **Palavras juntas:** “Koi no Megalover” não é achado porque a busca do LRCLIB compara palavras
  inteiras. Com a grafia do catálogo, “Koi no Mega Lover”, a letra é encontrada.
- **Duração vinda de outra gravação:** numa primeira rodada, o MusicBrainz deu durações de gravações
  diferentes (Nirvana com 199 s, Hormone com 202 s). O validador recusou as letras do LRCLIB, como
  devia. No caso do Nirvana, a fonte herdada Migu, que não informa duração, entregou um texto sem
  tempos. No app, a duração vem da faixa que está tocando.
- **Tradução pelo Google web:** é um pedido por verso, então letras longas demoram. As 186 linhas
  levaram entre 34 e 111 s, perto do orçamento de 120 s; acima disso a tradução fica parcial.

### Não validado nesta entrega

- **IA contextual, DeepL e Google Cloud ao vivo:** não há chaves. Os pedidos, a validação do schema, a
  injeção, a quota, o 429 e o orçamento foram cobertos com respostas sintéticas.
- **Os três modos com Spotify autenticado tocando:** a troca de modo foi testada nos harnesses QML
  (Windows) e na AVD com fixture sintética (Android), sem áudio real.
- **Aparelho físico.**
