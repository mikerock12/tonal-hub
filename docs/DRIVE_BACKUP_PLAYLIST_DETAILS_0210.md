# 0.21.0 — Backup no Google Drive, edição e perfil das playlists (03/12/2026)

## Backup no Google Drive

Desenho, formato, regras de mescla e testes em [GOOGLE_DRIVE_SYNC_DESIGN.md](GOOGLE_DRIVE_SYNC_DESIGN.md).
Resumo: a pessoa digita o e-mail Google e confirma na tela do Google; preferências, escutas,
estatísticas, favoritas, playlists pessoais e rascunhos vão para a pasta oculta do app no Drive
dela (`drive.appdata`), um arquivo por aparelho. Windows e Android com a mesma conta mesclam os
dados sem apagar nada que não tenha sido excluído pelo usuário. Frequência: ao abrir, diária,
semanal ou manual.

## Playlist "privada" que aparecia como pública

Relato do usuário (Android, 0.20.0): toda playlist própria mostrava "Tornar privada", inclusive
uma que já é privada no app do Spotify.

Causa: o campo `public` da Web API não é a privacidade do app do Spotify. Para a API ele indica
só se a playlist aparece no perfil e na busca. A opção "Tornar privada" do app do Spotify é outra
configuração, que a Web API não lê nem altera (relatos na comunidade de desenvolvedores do
Spotify). Por isso uma playlist privada no app pode continuar com `public: true` na API.

Correção:

- O menu diz o que o pedido realmente faz: **Ocultar do perfil no Spotify** / **Mostrar no perfil
  no Spotify**, e o resultado é relido (`GET /playlists/{id}?fields=public`) antes do aviso.
- Nova opção **Privacidade no app do Spotify…** (Windows e Android) abre a playlist no app do
  Spotify (`spotify:playlist:<id>`; sem o app, no navegador) e explica onde fica o menu.
- O rótulo "Playlist privada" virou "Playlist fora do perfil"; a exportação usa "No perfil do
  Spotify" / "Fora do perfil do Spotify".

## HTTP 400 ao editar uma playlist

Relato do usuário: "Não foi possível editar a playlist: Spotify HTTP 400: Bad request". O erro não
foi reproduzido com o Spotify real (sem sessão Web API salva no PC). A descrição devolvida pelo
Spotify vem com entidades HTML (`&amp;`, `&#x27;`, `&#x2F;`) e às vezes com tags e quebras de linha;
o diálogo a reenviava assim, junto com o nome, mesmo sem mudança.

Correção, igual nas duas plataformas (núcleo C++ `src/playlist/PlaylistDetails.{hpp,cpp}`, JNI
`PlaylistNative.cleanDetails`, Windows `App.cleanPlaylistDetails`):

- Nome e descrição são limpos antes do envio: entidades decodificadas, tags removidas, quebras de
  linha e caracteres de controle viram espaço, limites de 100 (nome) e 300 (descrição) caracteres
  contados por ponto de código.
- Só os campos alterados vão no `PUT /playlists/{id}`; sem mudança, nada é enviado.
- Se o Spotify ainda responder HTTP 400 com a descrição no pedido, o app tenta de novo só com o
  nome e avisa que a descrição foi recusada.
- A descrição exibida na página da playlist também é decodificada.

Diagnóstico somente leitura: `TonalSpotifyRecoveryTests --playlist-details-readonly` (só GET)
lista, para as playlists próprias, `public`, `collaborative` e estatísticas da descrição, sem
gravar nomes nem textos no relatório.

## Validação

Ver `docs/release-0210-tests.json`. Sem teste com o Spotify real, conta Google real ou aparelho
físico nesta entrega.
