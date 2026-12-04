# Pesquisa na fila e ordenação da coleção inteira — 0.22.0 (04/12/2026)

Windows e Android na mesma versão 0.22.0 (versionCode 63).

## Problema relatado

- Ordenar uma playlist (ou álbum, ou Músicas Curtidas) usava só as páginas já carregadas.
  - No Android cada página tem 50 músicas. A ordenação era refeita a cada página e parava em 500.
  - No Windows a tela carregava até 500 músicas antes de ordenar.
  - Em playlists maiores, as músicas além desse ponto ficavam fora da ordenação. "Carregar mais"
    no fim da página não mudava isso.
- Pedido do usuário: os filtros (ordenações) valem para a playlist e para a fila **inteiras**. A
  fila ganha uma pesquisa instantânea por música, artista, álbum, gênero, cidade de origem e país
  de origem.

## Ordenação da coleção inteira

- Ao escolher uma ordenação, a tela carrega **todas** as páginas antes de ordenar, com progresso
  ("Carregando a seleção inteira para ordenar: N de T músicas…").
  - Windows: `CollectionPage.ensureAll`.
  - Android: `CatalogScreen.Pager.loadAll`.
  - O limite é de 10.000 músicas (`fullLoadMax` / `Pager.FULL_MAX`). Acima disso, o aviso diz que
    a ordenação ficou limitada às primeiras 10.000.
- Gêneros, seguidores e plays são pedidos depois que a coleção está completa. Assim, as músicas
  das últimas páginas também têm esses dados.
- As páginas entram de uma vez na lista, não música por música. No Windows, uma cópia de
  `sourceRows` e uma reordenação por página. Isso evita custo quadrático com milhares de faixas.
- No Android, a cópia guardada perde campos grandes que a tela não usa (`available_markets`,
  `external_urls`, `href`, `preview_url`).
- **Tocar e enfileirar continuam no teto da fila (500).**
  - Ao tocar a partir de uma música além da 500ª, a fila recebe as 500 a partir da escolhida.
    Isso já valia no Windows (`ListeningMix`) e agora vale no Android (`ListeningMix.prepare`).
  - "Adicionar à fila" envia só as primeiras 500.
  - `MainActivity.startTracks` só lembra a janela que vai à fila.
- A playlist salva no Spotify nunca é reordenada. A ordem continua temporária, como antes.
- A fila do Tonalify já tinha a fila inteira (até 500 com a atual) quando a ordem é conhecida.
  A ordenação da fila não mudou. Fila parcial do Spotify continua bloqueada para edição.

## Pesquisa na fila

- O campo **Pesquisar na fila** responde enquanto se digita, sem Enter.
  - Windows: `QueueEditor.qml`, tanto no painel da direita quanto na janela da música.
  - Android: janela Fila (`MixQueueDialog`).
- Campos pesquisados: música, artista, álbum, gênero, cidade e país de origem do artista.
- Exemplos do pedido:
  - "Nirvana" lista as músicas do Nirvana.
  - "Nevermind" lista as do álbum.
  - "Los Angeles" lista as bandas de Los Angeles.
  - "Japão" lista as bandas do Japão.
  - "Japan", "JP", "EUA" e "Tóquio" também funcionam.
- Regras de busca:
  - Acentos e caixa não importam ("japao" = "Japão").
  - "acdc" acha "AC/DC".
  - Várias palavras podem estar em campos diferentes ("nirvana lithium").
  - Os resultados ficam na ordem da fila.
- No Android, enquanto há texto na pesquisa, os controles de modo (Shake, Aleatório, Descoberta,
  Ordenar) e de letras ficam ocultos. Numa tela pequena com o teclado aberto eles ocupavam toda
  a altura e os resultados sumiam (visto na tela 320×640 do emulador do CI).
- Cada resultado mostra artista e álbum, a origem conhecida (cidade · país · gênero) e por qual
  campo foi encontrado.
- **Tocar** toca aquela música agora. A música sai da fila e as demais continuam como estavam.
  É a mesma operação do duplo clique na fila (Windows `Player::playQueueEntry`, Android
  `playQueueEntry`).
- **Fila só com esta busca**: ao marcar, as próximas músicas passam a ser só os resultados, na ordem
  atual. A música que toca continua.
  - Usa a mesma edição transacional da fila (Windows `editQueue`, Android `editQueue`).
  - Fila parcial ou alterada no meio da edição não é reescrita.
  - Mudar o texto da busca desmarca a opção. Para voltar à fila anterior, monte-a de novo: a edição
    não guarda as músicas removidas.

### Núcleo compartilhado

- `src/queue/QueueSearch.{hpp,cpp}` (C++20) é usado pelo Windows e, via JNI, pelo Android
  (`android/muse/QueueSearchJni.cpp`, `QueueSearchNative.java`).
  - O índice dobra cada campo uma vez: minúsculas, sem acentos (Latin-1, Latin Extended-A, grego
    e cirílico), pontuação vira espaço.
  - Também guarda a versão sem espaços, para "acdc".
  - Países têm código ISO, nome em inglês do MusicBrainz, nome em português e apelidos (EUA,
    Inglaterra…). Algumas cidades têm o nome em português (Nova York, Tóquio…).
- O índice é refeito quando a fila muda ou chega a origem de um artista. Cada tecla só percorre as
  linhas já dobradas. Medição local (CTest `queue_search`, fila de 500): 1,44 ms para refazer o
  índice e 0,073 ms por tecla.
- Nada disso roda no callback de áudio nem usa rede ou banco.

### Origem e gênero dos artistas

- Fonte: MusicBrainz.
  - Windows: `src/queue/ArtistOrigins.cpp`, pelo throttle comum de `MusicCompanion` (1,25 s).
  - Android: `ArtistOrigins.java`, pelo throttle comum de `WebRequest.musicBrainz`, numa thread
    própria de baixa prioridade.
- Ordem de consulta, um artista por vez:
  1. Link Spotify→MusicBrainz (`/ws/2/url?resource=https://open.spotify.com/artist/<id>`). Com
     um único artista ligado, lê `/ws/2/artist/<mbid>?inc=genres+tags`.
  2. Sem link, busca pelo nome. Só aceita quando há **um único** cadastro com aquele nome exato.
     Homônimos ficam sem origem.
  3. Mais de um artista ligado ao mesmo link: abstenção.
- Campos lidos:
  - País: `country` ou o código ISO da área.
  - Cidade: `begin-area` (onde começou) e a área quando não é um país.
  - Gêneros: `genres`/`tags` pelo `GenreNormalizer` existente, até 4.
- O Spotify não envia mais gêneros de artistas (0.15.13), por isso o gênero vem do MusicBrainz.
- Cache privado e descartável, fora do backup:
  - Windows: `artist-origins.json` em CacheLocation.
  - Android: `cacheDir/artist-origins.json`.
  - Até 5.000 artistas: 180 dias para encontrados, 30 dias para "não encontrado".
  - Gravação em segundo plano.
  - Falha de rede não entra no cache: tenta de novo na próxima abertura do app.
- A consulta começa quando a fila é aberta e cobre só os artistas da fila. A pesquisa por
  música, artista e álbum funciona na hora. Cidade, país e gênero aparecem conforme os artistas
  são consultados; o status mostra "N de M artistas da fila consultados". Uma fila com 150
  artistas novos leva alguns minutos na primeira vez, por causa do limite do MusicBrainz.
- Sem origem registrada no MusicBrainz, a música não aparece por cidade ou país. O app não
  inventa origem.

## Teste da fila longa no Android

- A verificação de 499 próximas músicas após falha do catálogo (`tests/android/queue_editor_smoke.py`,
  `queueLongFixture`) falhava também com o código da 0.21.2 ("A música ou o dispositivo mudou").
- Causa: o fixture simulava a falha do catálogo com um temporizador fixo de 3,5 s, que incrementa a
  revisão da fila. Na AVD lenta, a primeira leitura das 10 páginas ainda não tinha terminado, e a
  leitura válida era descartada.
- Correção, só no fixture de depuração: a falha é simulada 1,5 s depois de a última página ser
  entregue. O comportamento do app não mudou.

## Testes

- CTest `queue_search` (`tests/queue/QueueSearchChecks.cpp`): exemplos do pedido, apelidos,
  acentos, AC/DC, várias palavras, limite e tempo com 500 entradas.
- QML (`tests/mix/run_ui.py`):
  - `test_queue_search_play_and_keep_only`: busca, Tocar e Fila só com esta busca.
  - `test_collection_sort_loads_every_page`: 606 faixas em 6 páginas. A música da última página
    vai para o topo da ordenação A–Z.
- Android:
  - Executável nativo `tonal_queue_search_checks` (mesmas verificações) no build do `tonal_muse`.
  - Teste de interface na AVD com fila sintética, quando executado. Ver
    `docs/release-0220-tests.json`.
- Limites: sem teste com Spotify real, aparelho físico ou conta com playlist de 10.000 músicas.
  A medição de 0,073 ms por tecla é do PC de desenvolvimento, não de celular. O MusicBrainz pode
  não ter origem para muitos artistas.
