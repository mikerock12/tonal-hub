# Letras e traduções gratuitas — 0.25.0 (09/12/2026)

Windows e Android 0.25.0, versionCode 70. Esta versão substitui a cadeia da 0.24.0 por fontes gratuitas,
sem conta, sem chave e sem IA. O motor continua em C++ compartilhado (`src/lyrics`): o Windows o usa direto
e o Android pelo JNI (`android/muse/LyricsJni.cpp`). As plataformas só executam os pedidos HTTP que o motor
emite.

## O que mudou

- **IA, modelos e chaves removidos.** Saíram OpenAI, Anthropic, Gemini, DeepL e Google Cloud
  Translation, os campos de chave e de modelo, e o prompt. Na primeira abertura, a 0.25.0 apaga uma vez as
  chaves guardadas pela 0.24.0:
  - Windows: Credential Manager `Tonal/lyrics-<fonte>`, sinalizador `purgedRemovedProviders0250`;
  - Android: `Secrets("lyrics")` e a entrada `tonal.lyrics.v1` do Keystore, sinalizador `purgedRemoved0250`.
- **Novas fontes de letra, sem chave:**
  - [Unison (Better Lyrics)](https://github.com/better-lyrics/unison);
  - [Karalyr](https://www.karalyr.com/docs).

  NetEase e QQ Music passaram para o motor, com a mesma validação de identidade do LRCLIB. KuGou, Migu e
  lyrics.ovh continuam na cascata herdada.
- **Tradução automática: MyMemory até a cota gratuita do dia, depois Google Tradutor, com aviso nos apps.**
  Pedido do usuário em 09/12/2026. O Google Tradutor web continua disponível como escolha manual.
- **Orçamentos:**
  - busca: até 8 s por faixa somando todas as fontes, com limite rígido (resposta atrasada é ignorada);
  - tradução: 10 s.
- **Cache de ausência:** 30 min para lançamento recente e 6 h para os demais.
- **Diálogo Fontes das letras e das traduções** (Windows e Android):
  - fontes de letra com chave liga/desliga e resultado do último teste;
  - serviços de tradução, com o saldo do MyMemory no dia;
  - Buscar em outras fontes (só links);
  - Testar fontes;
  - Importar letra ou tradução (TXT, LRC ou SRT, até 256 KiB);
  - Fechar.
- **Créditos do Unison:** o painel mostra o link da letra e quem a enviou, como pede a licença comunitária.
- **Pedidos de letra e tradução saem sem cookies.** Motivo: o NetEase grava o cookie `NMTID` no primeiro
  pedido e, quando o cookie volta nos pedidos seguintes, responde com resultados genéricos. No Windows esse
  efeito escondia 3 das 4 letras de UMAMI que existem. O `HttpURLConnection` do Android não guarda cookies
  sem um `CookieHandler`, e o app não define nenhum.

## Ordem da busca

1. Arquivo local (`.lrc`/`.txt` ao lado da música ou tag), só no aparelho.
2. LRCLIB `/api/get`, com duração.
3. Unison `GET /lyrics` por metadados, com ISRC quando houver. O Spotify em modo de desenvolvimento não
   entrega ISRC, então o player busca por metadados.
4. LRCLIB `/api/search`: variantes do nome do artista (inclusive a grafia nativa) e, por último, só o título.
5. NetEase: artista + título, depois a grafia nativa do artista + o álbum.
6. QQ Music: os mesmos dois passos, com `Referer: https://y.qq.com/`.
7. Karalyr `/api/get`, com o cabeçalho `X-Karalyr-Client`.
8. Cascata herdada: KuGou, Migu e lyrics.ovh.

Um HTTP 429 passa à fonte seguinte. Uma letra só é aceita com o artista certo (com apelidos e grafias de
`resources/lyrics/aliases.json`), título, versão compatível e duração dentro da tolerância (5 s com tempos,
8 s sem tempos). Nos catálogos asiáticos, o título também casa de duas outras formas:

- `romaji`: kana romanizado. "バリバリBuddy" casa com "Bari Bari Buddy".
- `album`: mesmo artista, mesmo álbum, ±2 s e uma única faixa do álbum nessa janela.

O resultado informa por onde casou (`matchedBy`: `title`, `romaji` ou `album`).

## Tradução

- Só os versos únicos vão ao serviço, sem os tempos. O Google recebe blocos de até 5.500 caracteres
  codificados ou 60 linhas; o MyMemory, consultas de até 480 bytes.
- Se o número de linhas devolvido não bater, o bloco é refeito verso a verso. Verso sem resposta vira lacuna
  marcada, nunca inventado.
- **Cota do MyMemory:** o app conta, por dia UTC, os caracteres enviados (5.000 por dia). Esgotado o saldo,
  a cadeia vai direto ao Google sem consultar o MyMemory.
  - Quando o próprio serviço avisa que a cota acabou (HTTP 429 com "MYMEMORY WARNING … FOR TODAY" no corpo,
    ou `quotaFinished`), o saldo do dia é zerado.
  - Esse aviso de cota não passa pelo disjuntor da fonte: só o saldo do dia decide.
- **Avisos no painel:** o rodapé da letra e o status recebem o aviso (regra em `translationNotice`, no núcleo):
  - "Cota diária gratuita do MyMemory esgotada: tradução feita pelo Google Tradutor até a cota renovar."
  - "Letra longa demais para a cota gratuita do MyMemory: tradução feita pelo Google Tradutor."
  - "MyMemory indisponível agora: tradução feita pelo Google Tradutor."
  - "Cota diária gratuita do MyMemory esgotada e o Google Tradutor não respondeu agora."
- Letra já em português: `not_needed`, nada é enviado.

## Matriz de fontes (verificada em 09/12/2026)

| Fonte | Acesso | Chave | Situação no app | Observação |
|---|---|---|---|---|
| LRCLIB | API pública documentada | Não | Automática | Fonte principal; acervo de voluntários |
| Unison (Better Lyrics) | API pública documentada | Não para leitura | Automática | Licença comunitária: crédito ao Unison e a quem enviou; cache de 1 dia |
| Karalyr | API compatível com LRCLIB | Não | Automática | Acervo pequeno; 404 é o caso comum |
| NetEase Cloud Music | Endpoint não documentado | Não | Automática, herdada | Termos não verificados; só memória; desligável; sem cookies |
| QQ Music | Endpoint não documentado | Não | Automática, herdada | Idem; exige `Referer` |
| KuGou, Migu | Endpoints não documentados | Não | Cascata herdada | Idem |
| lyrics.ovh | API pública simples | Não | Cascata herdada | Só texto, sem tempos |
| Uta-Net, UtaTen | Sites | — | Só link | Termos vedam extração automatizada / exigem pedido |
| Genius, LyricsTranslate, Letras.mus.br | Sites | — | Só link | Sem API pública de leitura de letras confirmada |
| MyMemory | API pública documentada | Não (5.000 caracteres/dia sem e-mail) | Tradução automática, 1ª | 500 bytes por consulta |
| Google Tradutor web | Endpoint não documentado | Não | Tradução automática, 2ª | Sem garantia de disponibilidade |

Não há raspagem de páginas nem endpoints privados autenticados. Fontes licenciadas, como Musixmatch,
LyricFind e PetitLyrics, ficaram de fora: exigem contrato pago, e o usuário pediu que nada fosse contratado.

## UMAMI (HANABIE., 11 faixas): verificação fora do player e no motor

As cotas do Spotify estavam esgotadas. A pedido do usuário, a verificação foi feita fora do player:
primeiro pesquisando cada fonte diretamente e comparando as letras entre fontes, depois pelo mesmo motor e
serviço dos apps (`TonalCompanionTests --live-lyrics`). Durações vêm do MusicBrainz, lançamento
`d6318f5c-3b11-4ee0-b78f-f72bea50acb8`.

| # | Faixa (Spotify) | Título no catálogo | Fontes com a letra | Concordância entre fontes | Motor 0.25.0 |
|---|---|---|---|---|---|
| 1 | Perfect Matcha Day | 抹茶日和 | nenhuma | — | não encontrada (8,0 s) |
| 2 | Edomo | えぇ どうも | nenhuma | — | não encontrada (8,0 s) |
| 3 | Life Is Short, O Brave Girl | 命短し対する乙女よ | LRCLIB, NetEase, QQ | LRCLIB=NetEase 1,00; com QQ 0,92 | LRCLIB, `title`, sincronizada (2,7 s) |
| 4 | Karu Garu Everyday!! | かるガルEveryday!! | LRCLIB (grafia japonesa), NetEase | 0,90 | NetEase, `romaji`, sincronizada (5,9 s) |
| 5 | No No Kuwazu Girai | No No 食わず嫌い | nenhuma | — | não encontrada (8,1 s) |
| 6 | Uma Uma Paradise | うまうま☆パラダイス | nenhuma | — | não encontrada (8,1 s) |
| 7 | Bari Bari Buddy | バリバリBuddy | NetEase, QQ (versão single) | 0,93 | NetEase, `romaji`, sincronizada (4,6 s) |
| 8 | Hyper OMUSUBI Story | Hyper OMUSUBI物語 | nenhuma | — | não encontrada (8,1 s) |
| 9 | MIDNIGHT BLAST | ミッドナイトBLAST | nenhuma | — | não encontrada (8,0 s) |
| 10 | Tasty Survivor | おいしいサバイバー | NetEase, QQ | 0,94 | NetEase, `album`, sincronizada (5,0 s) |
| 11 | BBB! | ビビビ！ | nenhuma | — | não encontrada (8,0 s) |

A concordância é a similaridade do texto normalizado entre as fontes; nenhum verso foi copiado para este
documento.

**Cobertura: 4 de 11.** As sete faixas exclusivas do álbum não têm letra em nenhuma fonte gratuita
consultada: LRCLIB (nas duas grafias), Unison (por ISRC e por metadados), Karalyr, NetEase, QQ, KuGou, Migu
e lyrics.ovh. Para elas o app oferece Buscar em outras fontes (Uta-Net, UtaTen, Genius) e a importação de
TXT, LRC ou SRT.

Na rodada com cota do MyMemory, Life Is Short foi traduzida pelo MyMemory em 4,8 s. Na rodada final, com a
cota esgotada, as quatro faixas foram traduzidas pelo Google em 0,16–0,38 s, com o aviso da cota.

## Teste complementar (32 faixas)

Fonte: `docs/lyrics-live-0250.json`, lista em `tests/lyrics/live-list-0250.json`. Além de UMAMI, a lista
tem:

- japonês: Otoboke Beaver, Maximum The Hormone, BABYMETAL, BAND-MAID, YOASOBI, Ado;
- coreano: IU, NewJeans, BTS;
- chinês: Jay Chou, Teresa Teng;
- português: Legião Urbana, Pitty;
- inglês: Nirvana, Queen;
- espanhol e francês: ROSALÍA, Stromae;
- ao vivo: Nirvana, MTV Unplugged;
- instrumentais: Explosions in the Sky, Hans Zimmer;
- uma faixa sintética inexistente.

**Busca:**
- 22 letras encontradas, 2 instrumentais reconhecidas e 8 sem letra (as 7 de UMAMI e a sintética).
- Tempo quando encontra: mediana de 0,29 s e máximo de 5,9 s.
- Sem letra, a busca termina no limite de 8,0–8,1 s.

**Tradução na rodada final** (cota do MyMemory já esgotada neste IP):
- 20 traduzidas pelo Google, mediana de 0,17 s e máximo de 1,0 s.
- Uma ficou parcial, com 1 verso marcado como lacuna.
- Todas trazem o aviso da cota.
- As duas letras em português não foram enviadas (`not_needed`).

**Rodada anterior, com cota:**
- O MyMemory traduziu 14 letras em 0,8–4,9 s.
- YOASOBI (3.033 caracteres) chegou ao limite de 10 s do MyMemory.
- O francês ficou com o Google: o motor não identificou o idioma de origem que o MyMemory exige.
- Ao esgotar a cota, o serviço respondeu HTTP 429 com o aviso no corpo. A 0.25.0 trata esse 429 como cota
  diária. A rodada de confirmação registrou:
  - 1ª faixa: `mymemory:quota`, depois Google;
  - faixas seguintes: `mymemory:daily_quota`, Google em 135–170 ms;
  - saldo gravado: 5.000 de 5.000.

**Leitura honesta:**
- Com cota, o MyMemory é mais lento que o Google: 2–5 s por letra contra menos de 1 s.
- Gastam a cota do dia em cerca de 5 a 8 letras.
- O app segue a escolha do usuário (MyMemory primeiro) e informa a troca.

## Validação

- Motor: `TonalLyricsEngineChecks`, 219 checagens, 0 falhas.
- CTest Windows 26/26.
- QML das letras: 10/10, incluindo o diálogo novo e o aviso de troca.
- Android:
  - variantes Java compiladas (release, benchmark, comparison, automation);
  - APK local gerado;
  - `LyricPipelineTests` atualizado para a tradução em bloco.
- O registro de cada versão fica em `docs/release-0250-tests.json`.

## Limites

- Sem Spotify autenticado (cotas esgotadas), sem aparelho físico e sem execução do app Android em aparelho
  nesta entrega.
- NetEase, QQ, KuGou, Migu e o Google Tradutor web são endpoints não documentados: podem mudar ou sair do ar
  sem aviso. Continuam rotulados como não oficiais, só em memória e desligáveis.
- A cota do MyMemory é por IP. O saldo local é uma estimativa conservadora: o serviço tem a palavra final, e
  o aviso dele zera o saldo.
- A similaridade entre fontes compara textos; não garante que a letra esteja certa.

## Próximos passos gratuitos

- Contribuir com as letras de UMAMI no LRCLIB ou no Unison, a partir de fonte autorizada, quando o usuário
  quiser publicá-las.
- Usar o ISRC quando o player tiver acesso a ele (o Spotify em modo de desenvolvimento não fornece), para a
  busca exata no Unison.
- Permitir informar um e-mail ao MyMemory (cota maior, 50.000 caracteres por dia), só por escolha explícita
  do usuário.

## Correção 0.25.1 — tradução no Android

**Sintoma (aparelho do usuário):** na primeira música aberta, o painel mostrou "Tradução indisponível • Cota
diária gratuita do MyMemory esgotada e o Google Tradutor não respondeu agora." Nenhum verso foi traduzido.

**Causa, reproduzida no emulador com a rede real:**
- A cota do MyMemory é por IP. No celular, o IP da operadora pode ser compartilhado e a cota pode já estar
  esgotada. O HTTP 429 com aviso é tratado como cota diária e a cadeia passa ao Google, como esperado.
- O Google falhava sempre no Android. O `HttpURLConnection` do Android manda o User-Agent `Dalvik/…`, e o
  Google responde **302 para `/sorry`** (página de captcha). Com o mesmo pedido identificado como Tonal, ou
  sem User-Agent, a resposta foi 200.
- A 0.25.0 tratava esse 302 como bloco recusado: refazia verso a verso até gastar os 10 s, sempre 302.
- O Windows não foi afetado porque o Qt já enviava o User-Agent do Tonal. A 0.23.2 também enviava esse
  cabeçalho no Android; a regressão veio da troca para o motor compartilhado.

**Correção:**
- `ChainConfig.userAgent`, repassado a cada `TranslationJob`: todo pedido da cadeia leva
  `TonalHub/<versão> (https://github.com/mikerock12/tonal-hub)`. O Android passa o próprio `USER_AGENT`,
  e `MusicLyrics.withUserAgent` acrescenta o cabeçalho a qualquer pedido de letra ou tradução sem ele.
- Resposta 3xx de um tradutor encerra aquele serviço na hora (`google_web:redirected`) e o aviso diz que o
  Google não respondeu.

**Validação:**
- Motor: `TonalLyricsEngineChecks` 225 checagens, 0 falhas (User-Agent nos pedidos do MyMemory e do Google;
  302 encerra sem novos pedidos).
- Emulador Android (AVD Tonal_Local_20261015, rede real, benchmark `lyricLiveTranslation`, cinco letras
  sincronizadas do LRCLIB: quatro em japonês e uma em inglês):
  - 0.25.0, só Google: 0/5, todos os pedidos 302;
  - 0.25.0, automática: 0/5, `mymemory:quota` e `google_web:time_budget`;
  - 0.25.1, só Google: 5/5 prontas, cobertura 100%, 119–1.430 ms;
  - 0.25.1, automática: 5/5 pelo Google com aviso de cota, 118–2.264 ms (a primeira inclui o 429 do
    MyMemory).
- `LyricPipelineTests` na AVD: aprovado, com um Google sintético que responde 302 a pedidos sem o
  User-Agent do Tonal.
- Windows: CTest 26/26; `--live-lyrics` com três faixas de UMAMI: uma letra encontrada, 69/69 versos
  traduzidos pelo Google com o aviso.
- Registro: `docs/release-0251-tests.json` e `docs/lyrics-live-android-0251.json` (só metadados).

**Limites:** não testado no aparelho físico do usuário nem com outra operadora. O Google Tradutor web
continua não documentado e pode voltar a pedir verificação para um IP com muitos pedidos; nesse caso o
painel avisa e a tradução fica indisponível até nova tentativa.
