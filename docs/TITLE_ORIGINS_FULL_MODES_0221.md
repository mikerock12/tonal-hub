# Nome da faixa, origem em lote e modos sobre a seleção inteira — 0.22.1 (04/12/2026)

Windows e Android na mesma versão 0.22.1 (versionCode 64).

## Problemas relatados

1. Às vezes a página da música no Android mostrava um nome como "Faixa Spotify • F0GsiRkE".
2. A pesquisa na fila mostrava "5 de 74 artistas da fila consultados…" e não achava "Japão".
   - Cidade, país e gênero de muitos artistas ainda não tinham chegado.
   - Não havia porcentagem do carregamento.
3. Filtros, Shake e Aleatório precisam valer para a fila inteira (até 500 músicas), não só para o
   que aparece na página.
   - O pedido inclui ordenar da 1 à 500 e da 500 à 1.
   - O carregamento deve ser silencioso, visível e leve, sem atrapalhar o motor do player.

## 1. Nome provisório da faixa (Android)

### Causa

- O serviço de reprodução (`PlaybackService.historyTick`) registra cada faixa que o motor
  anuncia.
- Quando a faixa ainda não estava na biblioteca local, ele criava o título
  `"Faixa Spotify • " + 8 últimos caracteres do URI` e o **gravava** na biblioteca.
  - Isso acontecia com o app fechado ou em segundo plano, por exemplo numa playlist tocando pelo
    contexto.
- A tela também tinha uma falha própria. `MainActivity.onEngineTrackInfo` procurava a faixa
  guardada com a chave errada (`"Spotify|"` em vez de `"Spotify|||"`).
  - Sem achar a faixa, só consultava o player com a tela em primeiro plano.
- O título gravado ficava para sempre. A capa podia aparecer certa porque o enriquecimento de
  metadados completava álbum e imagem.

### Correção

- O serviço nunca grava um título inventado.
  - A faixa desconhecida entra como "Música do Spotify", marcada `unresolved` (`MusicStore.unresolvedSpotify`).
  - Um título provisório nunca substitui um título real (`MusicStore.select` e `mergedTrack`).
- A tela procura a faixa:
  1. na fila conhecida inteira;
  2. na biblioteca, com a chave correta;
  3. em `GET tracks/{id}` (`MainActivity.resolveTrack`), também em segundo plano.
  - A consulta respeita o bloqueio por limite da Web API. Bloqueada, usa a consulta do player como
    antes.
  - Ao voltar ao app, uma faixa atual sem dados é resolvida.
- O enriquecimento (`MusicMetadata`) trata a faixa marcada como incompleta. Ele busca
  `tracks/{id}` e não consulta o MusicBrainz com o título provisório.
- Registros antigos com "Faixa Spotify • …":
  - aparecem como "Música do Spotify";
  - são reparados em lotes de até 20 por execução, escolhidos ao acaso para que uma faixa que o
    Spotify não devolve mais não bloqueie as outras (`PersonalDatabase.unresolvedSpotifyTracks`,
    `MainActivity.repairUnresolvedTracks`): um `GET tracks/{id}` a cada 1,5 s, numa thread de
    baixa prioridade para a consulta ao banco;
  - param ao primeiro bloqueio por limite.
- O Windows não tinha esse título provisório.

## 2. Origem e gênero dos artistas em lote

### Causa

- A 0.22.0 consultava um artista por vez, com dois ou três pedidos ao MusicBrainz cada (1,25 s
  entre pedidos).
- Uma fila com 74 artistas novos levava minutos.
- Só o primeiro artista de cada faixa entrava. Por isso o cabeçalho dizia 79 artistas e a
  consulta, 74.
- A consulta parava ao fechar a janela Fila.
- Um 503 ("servidor ocupado") marcava o artista como falho até reiniciar o app.

### Correção (Windows `src/queue/ArtistOrigins.cpp`, Android `ArtistOrigins.java`, mesmas regras)

- Lotes de até 25 artistas, pelo mesmo throttle comum de 1,25 s:
  1. **Um** pedido `/ws/2/url` com vários `resource=https://open.spotify.com/artist/<id>`, para
     os links Spotify→MusicBrainz.
  2. **Uma** busca `arid:<mbid> OR arid:<mbid>…` (limite 100) para os artistas ligados. Ela traz
     país, área, `begin-area` e tags com contagem.
     - Um id que não volte na busca (fundido ou fora do índice) é consultado direto.
  3. Busca por nome só para quem não tem link. Ela continua aceita só quando há **um único**
     cadastro com aquele nome; homônimos ficam sem origem.
  4. Link ligado a mais de um artista: abstenção.
- Medição com respostas simuladas para 74 artistas (CTest `artist_origins`):
  - 3 pedidos de links + 3 buscas `arid` + 2 buscas por nome + 1 consulta direta;
  - antes eram ~150 pedidos.
  - O tempo real depende do MusicBrainz, que às vezes responde 503 a todos ("busy", visto durante
    o desenvolvimento).
- 503/429 ou conexão caída: o pedido é repetido mais duas vezes depois da espera comum
  (Retry-After no Windows, 30 s no Android).
  - Sem resposta, o artista fica para o próximo pedido (fila aberta ou alterada), sem laço.
- Todos os artistas creditados de cada faixa (até 8) entram na consulta e no índice da pesquisa.
  - Países são separados por `;`. Um dueto com uma banda japonesa aparece em "Japão".
- O cache passa a ser preenchido com a fila fechada.
  - Android: ao montar ou editar a fila (`MainActivity.prefetchOrigins`).
  - Windows: o editor da fila manda as linhas ao índice mesmo oculto.
  - Fechar a janela não interrompe a consulta.
  - A consulta corre numa thread de baixa prioridade (Android) ou na rede do Qt (Windows), nunca
    no callback de áudio.
- Status com porcentagem:
  - durante a consulta: "Origem e gênero (MusicBrainz): 50% · 37 de 74 artistas da fila
    consultados…";
  - ao terminar: "Origem e gênero conhecidos para N de M artistas da fila (MusicBrainz).", e quantos
    ficaram sem resposta do serviço;
  - enquanto consulta, a pesquisa diz que o resultado é parcial: "… até agora: cidade, país e
    gênero ainda estão chegando".
- O app não inventa origem. Um artista sem cadastro no MusicBrainz continua fora da pesquisa por
  cidade ou país.

## 3. Shake, Aleatório e ordenação sobre a seleção inteira

### Causa

- Na página de playlist, álbum ou curtidas do Android (50 músicas por página), o Shake sorteava só
  as páginas já carregadas.
- Tocar uma música enquanto as demais carregavam usava a lista parcial.
- No Windows, Shake e tocar com modos carregavam só até 500 músicas.
- O Aleatório de uma coleção maior que a fila ficava preso às 500 a partir da escolhida.
- O embaralhamento do núcleo parava em 3.000 posições.

### Correção

- Shake, Aleatório e Descoberta carregam a seleção inteira antes de valer, até o limite de 10.000
  da ordenação. O progresso mostra "N de T músicas (P%)".
  - Android: `CatalogScreen.Pager.applyModes`/`playWhenComplete`.
  - Windows: `CollectionPage.ensureAll`.
- Tocar uma música ou Reproduzir durante o carregamento espera o fim e toca a música escolhida
  na ordem final.
- Novo núcleo compartilhado `tonal::mix::window` (`src/playback/ListeningMixCore`; Android pelo JNI
  `ListeningMixNative.window`):
  - sem Aleatório: as 500 a partir da escolhida, como antes;
  - com Aleatório numa coleção maior que a fila: a escolhida e 499 sorteadas da coleção inteira.
- `order` (Shake) cobre até 10.000 posições.
- Nova ordenação **Posição 1 → fim / fim → 1**:
  - Na coleção: a ordem da playlist e o inverso dela.
  - Na fila: a ordem anterior à primeira ordenação e o inverso dela. Com a fila ainda sem
    ordenação, a primeira escolha inverte (fim → 1).
- A fila do Tonalify continua com até 500 entradas, contando a atual. Shake, Aleatório e as
  ordenações da janela Fila já usavam todas as entradas; agora as origens também cobrem todas.

## Testes

- CTest:
  - `artist_origins` (novo): lotes, `arid`, nome sem link, abstenções, 503, porcentagem;
  - `listening_mix_core`: Shake de 10.000 e janela com Aleatório sobre a coleção inteira.
- AVD (`tests/android/queue_editor_smoke.py`):
  - ordenação Posição fim → 1 e de volta;
  - relatório `track-placeholder-checks.json` do fixture depurável, com título provisório nunca
    gravado, título real preservado, reparo de registro antigo, consulta de reparo e janela do
    Aleatório pelo JNI.
- Resultados registrados em `docs/release-0221-tests.json`.
- Limites:
  - sem Spotify autenticado, aparelho físico ou conta com playlist de 10.000 músicas;
  - a consulta em lote ao MusicBrainz real foi conferida com leituras pontuais de artistas
    conhecidos, não com a fila do usuário.
