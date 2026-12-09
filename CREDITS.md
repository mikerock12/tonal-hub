# Créditos

## Projeto original

**Tonal**, criado por **Matheus Nunes**, conhecido como **natheus** no GitHub,
é a base deste projeto pessoal derivado.

Repositório original: https://github.com/natheus/tonal-player

Matheus Nunes é irmão de Maicon Nunes. A autoria do projeto original permanece
explicitamente reconhecida, inclusive neste fork e nos pacotes.
O aviso de copyright e a licença MIT original permanecem em `LICENSE`.

## Extensões locais

**Text to Tonalify** adapta o projeto pessoal **PlaylistSpotify**, de
**Maicon Nunes (mikerock12)**: https://github.com/mikerock12/PlaylistSpotify.
As regras foram portadas para C++ compartilhado entre Windows e Android,
a pedido do próprio autor. Proveniência em `third_party/PLAYLISTSPOTIFY-PORT.md`.

Tonal Hub, Tonalify, IndieTonal, a versão Android e as extensões de áudio,
catálogo e biblioteca pessoal são alterações deste projeto derivado. Não são
apresentadas como lançamentos oficiais do projeto original ou do Spotify.

## Dependências e acervos

Os pacotes incluem os avisos e licenças de Qt, librespot, FFmpeg, OpenAL Soft,
libiamf e demais dependências em `licenses/`. No Android, esses avisos também
estão nos assets do aplicativo. Consulte `third_party/AUDIO-NOTICES.md`.

Desde a 0.21.0 o Android usa o Google Play services Auth (`com.google.android.gms:play-services-auth`
21.3.0, com as bibliotecas AndroidX que ele traz) para pedir acesso ao Google Drive; os termos são os
do Android SDK e das APIs do Google. O backup usa a Google Drive API v3 com o escopo `drive.appdata`.

Audius, Internet Archive, Live Music Archive, a coleção Aadam Jacobs,
MusicBrainz, Jamendo e bibliotecas OpenSubsonic mantêm a identificação de suas
fontes. Gravações e metadados pertencem aos respectivos autores e titulares.

## Letras e traduções (0.25.0)

As letras vêm de fontes gratuitas, sem conta e sem chave: [LRCLIB](https://lrclib.net) (acervo
comunitário), [Unison / Better Lyrics](https://github.com/better-lyrics/unison) (o painel mostra o link
da letra e quem a enviou, como pede a licença comunitária do Unison), [Karalyr](https://www.karalyr.com)
e [lyrics.ovh](https://github.com/NTag/lyrics.ovh), além das fontes herdadas NetEase Cloud Music, QQ
Music, KuGou e Migu (endpoints não documentados, só memória da sessão, desligáveis). A tradução
automática usa a API pública do [MyMemory](https://mymemory.translated.net) (Translated) até a cota
gratuita do dia e depois o serviço web do Google Tradutor. Os direitos das letras e das traduções
pertencem aos respectivos autores e titulares; o Tonal não guarda letras completas no backup.

## Resumo local por regras

O resumo de gêneros e clima usa regras e metadados da biblioteca, sem LLM,
runtime de inferência ou pesos externos. O TonalMuse Tiny sintético permanece
identificado separadamente; não interpreta saúde ou humor do usuário.

## Animação do tema Natal

A cena do Papai Noel em `resources/seasonal/santa.webp` deriva de um clipe fornecido pelo mantenedor deste fork para uso neste projeto. Fios, lâmpadas e estrela são renderizados por `packaging/generate-christmas-assets.py`.
