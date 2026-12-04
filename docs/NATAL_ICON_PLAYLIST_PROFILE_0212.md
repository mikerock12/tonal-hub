# Natal vermelho e dourado, ícone com gorro e perfil das playlists — 0.21.2 (04/12/2026)

Windows e Android na mesma versão 0.21.2 (versionCode 62).

## Text to Tonalify: playlist "privada" aparecia como pública

O usuário viu no Spotify que todas as playlists criadas pelo Text to Tonalify estavam públicas,
mesmo com **Privada** escolhida no app.

- O app já enviava `"public": false` em `POST /me/playlists`. Esse campo da Web API só decide
  se a playlist aparece no perfil e na busca. Não é a opção **Tornar privada** do app do Spotify,
  que bloqueia o acesso pelo link. A API não expõe essa opção.
- Na comunidade do Spotify há relatos de playlists criadas pela API com `public:false` que
  aparecem como públicas:
  [Api to create a private playlist doesn't work](https://community.spotify.com/t5/Spotify-for-Developers/Api-to-create-a-private-playlist-doesn-t-work/m-p/6030637),
  [Web API Creating Playlist as Public](https://community.spotify.com/t5/Spotify-for-Developers/Web-API-Creating-Playlist-as-Public/m-p/6841563),
  [BUG when creating a private playlist via web api](https://community.spotify.com/t5/Spotify-for-Developers/BUG-when-creating-a-private-playlist-via-web-api/m-p/6931556).
- Agora, ao fim do envio (Windows `TextPlaylistImport::confirmVisibility`, Android
  `TextPlaylistWizard.confirmVisibility`):
  1. o app relê `GET /playlists/{id}?fields=public`;
  2. se o valor diferir do pedido, envia um único `PUT /playlists/{id}` só com `public`;
  3. relê e informa o que o Spotify confirmou.
  `spotifyPublic` guarda o valor confirmado, não o pedido.
- A escolha agora se chama **Fora do meu perfil / No meu perfil**. Uma nota avisa que, para
  ninguém abrir pelo link, é preciso usar **Tornar privada** no app do Spotify. O botão **Abrir no
  Spotify** abre a playlist (`spotify:playlist:` e, sem o app, `open.spotify.com`).
- Playlists criadas antes desta versão não são alteradas automaticamente. Para torná-las
  privadas, use o app do Spotify.
- Testes: `text_playlist_import` (fixture que ignora `public:false`, um único PUT, nenhum PUT
  novo ao repetir só a capa) e `tests/playlist/android_ui.py` na AVD (`visibility_puts` 1,
  mensagem, nota e botão). Sem escrita real em playlist Spotify.

## Tema Natal vermelho e dourado

- Pedido do usuário: o tema geral passa a ser vermelho e dourado. As cores mudam no catálogo
  compartilhado (`resources/themes.json`, com cópia idêntica no Android):

  | Token | Antes (azul) | Agora (vermelho) |
  | --- | --- | --- |
  | bg | `#071628` | `#2a0709` |
  | panel | `#0b2038` | `#3a0b0f` |
  | card | `#143245` | `#521318` |
  | cardHover | `#1d4258` | `#661a20` |
  | textSecondary | `#c2d3c9` | `#f2d2c2` |
  | textMuted | `#94b0b8` | `#dcaa98` |
  | accentDeep | `#6b2131` | `#8e0f0c` |
  | divider | `#284a54` | `#7a2228` |
  | seek.track | `#264652` | `#5e1a20` |

  A barra de progresso vai de `#cf1c19` (vermelho do Papai Noel) a `#ffd47c`.
- O destaque dourado (`#ffd47c`) e o texto creme ficam iguais. O contraste AA é conferido por
  `tests/themes/check_themes.py`.
- O preset **Natal legível** das letras usa contorno `#3A0B0F` em vez do azul-marinho.
- As imagens pré-renderizadas das cenas (Living 3D, Papai Noel, luzes) não foram recoloridas.

## Ícone do Natal com gorro

- A imagem é fornecida pelo usuário: recortes de um ícone 3D (círculo vermelho com as barras e
  gorro com pompom). Os recortes foram remontados nas posições originais sobre fundo
  transparente. Os furos do recorte nas barras foram preenchidos com o recorte das barras e com a
  cor vizinha.
- A fonte única é `resources/theme-icons/natal.png` (512 px), indicada no tema por `iconImage`.
  - **Windows:** `App::themedIcon` usa essa imagem como ícone da janela do Tonalify.
  - **Android:** `packaging/generate-theme-icons.py` gera `drawable-{mdpi…xxxhdpi}/ic_tonal_natal.png`
    (48–192 px) e remove o vetor antigo. O alias `HubIconNatal` continua igual.
- No CMake, o PNG fica no recurso `theme_icons` do Tonalify. O IndieTonal também gera um recurso
  `themes`, e o `.qrc` gerado com esse nome é compartilhado entre os dois programas: no primeiro
  build o PNG ficou de fora. O CTest `theme_icon_resource` confere que o nome do recurso está no
  `Tonal.exe`.
- O verificador de temas exige um PNG quadrado de 256 px ou mais, as cinco densidades no tamanho
  certo e nenhum `ic_tonal_natal.xml` restante.

## QueueEditor

O aviso "Detected anchors on an item that is managed by a layout" vinha do `MouseArea` dentro do
`ColumnLayout` dos rótulos da fila. Agora rótulos e área de duplo clique ficam num `Item` comum.

## Limites

Sem aparelho físico, Spotify ao vivo ou escrita real em playlist. O ícone no lançador Android e a
janela com o tema Natal não foram conferidos em aparelho físico.
