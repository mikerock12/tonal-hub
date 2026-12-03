# Exportar playlists, ações de playlist e limite da fila — 0.20.0

Data: **03/12/2026** · Windows `0.20.0` (`0.20.0.0`) · Android `0.20.0` (`versionCode 59`).

## O que foi pedido

1. No Text to Tonalify, escolher playlists salvas e exportá-las em **TXT** ou **CSV**
   (mais completo).
2. Ações nas playlists: modificar, excluir, alternar entre privada e pública, compartilhar
   com link e cartão personalizável e **Adicionar à fila** (a playlist inteira).
3. **Adicionar à fila** também nos álbuns dos artistas.
4. Um teto de músicas na fila; ao ultrapassá-lo, entram só as músicas até o teto e o app
   avisa para remover músicas ou limpar a fila.

## Limite da fila: 500 entradas

O teto é **500 entradas contando a música atual**. Não é um valor novo: é o limite que o
motor já usava desde a 0.16.0 em `editqueue`/`requeue`, na Descoberta 2+1, no Jam e nas
edições da fila (acima disso a edição era recusada sem truncar). Agora ele mora num só
lugar, `src/playback/QueueLimit.hpp` (`tonal::playback::kQueueMaxEntries`), usado pelo
`Player` do Windows e, via JNI (`PlaylistNative.queueMax()`), pela `MainActivity` do Android.

Por que 500 e não mais: cada edição da fila reescreve o contexto das próximas faixas no
motor local e na janela da Web API; o editor, a reconciliação do Jam e a Descoberta
percorrem a fila inteira a cada mudança. Com 500 essas operações continuam limitadas e já
medidas nas versões anteriores; não houve benchmark novo para um valor maior, então ele
não foi aumentado.

`fitQueue(atual, pedidas)` devolve quantas cabem. Ao adicionar uma playlist ou álbum:

- tudo coube → "N músicas adicionadas à fila.";
- cortou → "Limite de 500 músicas na fila excedido: X de Y músicas adicionadas. Remova
  músicas da fila ou limpe a fila para adicionar mais.";
- fila cheia → "A fila já está no limite de 500 músicas. Nenhuma música foi adicionada.
  Remova músicas da fila ou limpe a fila para adicionar mais."

A carga das páginas para quando a fila já não comporta mais músicas (não lê 3.000 faixas
para usar 500). Nesse caso o total informado vem do `total` da página do Spotify, ou seja,
"X de Y" usa o tamanho real da coleção quando o Spotify o informa. Faixas locais, episódios
e itens sem URI de faixa não entram.

## Exportação TXT e CSV

Formato no núcleo C++ compartilhado `src/playlist/PlaylistExport.{hpp,cpp}`
(`tonal::playlist::exporting`), idêntico byte a byte nas duas plataformas:

- **TXT:** cabeçalho em linhas `# ` (nome, descrição, contagem, origem, visibilidade,
  dono, link, data da exportação, aviso de lista incompleta) e uma linha
  `Artista - Música` por ocorrência. O parser do Text to Tonalify passou a ignorar linhas
  que começam com `# `, então o arquivo pode ser colado de volta (até 500 músicas por
  importação, o limite já existente do assistente).
- **CSV:** RFC 4180, CRLF, UTF-8 com BOM, separador `,` ou `;` (padrão `;`, para o Excel
  em português). Colunas: `posicao, musica, artistas, album, lancamento, duracao,
  duracao_ms, adicionada_em, explicita, origem, uri, link_spotify, playlist`. Uma linha por
  ocorrência (repetições preservadas). Células que começam com `= + - @`, tab ou CR recebem
  um apóstrofo para não virarem fórmula.
- Nome do arquivo: caracteres proibidos no Windows/Android trocados, nomes reservados
  (`CON`, `NUL`…) prefixados, até 80 bytes UTF-8; nunca sobrescreve (" (2)", " (3)"…).
- Limite de 20.000 faixas por playlist e 4 KiB por campo.

Windows: **Text to Tonalify → Exportar playlists salvas…** e o menu de cada playlist
(`PlaylistExportDialog.qml` + `App::exportPlaylists`, gravação atômica com `QSaveFile` em
`src/playlist/PlaylistFiles.cpp`). Android: o mesmo botão no assistente, no painel da
playlist pessoal e no menu ⋯ da playlist Spotify (`PlaylistExportDialog.java`, pasta
escolhida pelo seletor do sistema, `ACTION_OPEN_DOCUMENT_TREE`).

Origem dos dados: biblioteca pessoal (SQLite local) e playlists da conta Spotify. Só
leitura (GET); nada muda na conta. Desde fevereiro de 2026 o Spotify só entrega os itens
de playlists **suas ou colaborativas**; as demais aparecem desabilitadas com esse motivo.

## Ações das playlists

| Ação | Spotify (dono) | Playlist pessoal |
| --- | --- | --- |
| Adicionar à fila | álbum e playlist, página e linhas | painel da playlist |
| Editar nome/descrição | `PUT /playlists/{id}` | Renomear (já existia) |
| Tornar pública/privada | `PUT /playlists/{id}` + releitura de `public` | — (local) |
| Excluir | `DELETE /me/library?uris=spotify:playlist:{id}` com confirmação | Excluir (já existia) |
| Compartilhar | link + cartão PNG 600×1066 | cartão; link só se houver cópia no Spotify |
| Exportar TXT/CSV | sim (dono ou colaborativa) | sim |

O Spotify às vezes responde 200 e mantém a visibilidade antiga. O app relê
`GET /playlists/{id}?fields=public` e diz o que o Spotify confirmou, sem afirmar uma troca
que não aconteceu. Mutações invalidam o cache de sessão de `/v1/playlists/{id}` nas duas
plataformas.

O cartão é o mesmo da página da música (cor, degradê ou papel, capa opcional), agora com
uma **frase opcional** de até 90 caracteres. Links aceitos só no formato
`https://open.spotify.com/(playlist|album)/<22 caracteres>`.

Álbuns de artista: no Windows, botão de fila ao passar o mouse e menu do clique direito
(Tocar / Adicionar álbum à fila / Abrir álbum); no Android, ícone de fila em cada linha de
álbum ou playlist e no topo da página do álbum.

## Testes

- `tests/playlist/ExportChecks.cpp` (`playlist_export_queue_limit`): TXT com ida e volta
  pelo parser, aspas/BOM/separador/fórmulas do CSV, nomes de arquivo, `fitQueue` e
  mensagens. Roda no CTest do Windows e com g++ no job Android do CI.
- `tests/playlist/ImportChecks.cpp`: gravação em pasta, sem sobrescrever e com pasta
  inexistente recusada.
- Resultados registrados em `docs/release-0200-tests.json`.

## Limites

- Sem Spotify autenticado no Android nem aparelho físico nesta entrega; a mudança de
  visibilidade, a edição e a exclusão reais dependem da resposta do Spotify.
- A exclusão tira a playlist da biblioteca da conta; a recuperação fica a cargo da página
  da conta Spotify.
- 500 é o teto já validado do motor; não foi medido um teto maior.
