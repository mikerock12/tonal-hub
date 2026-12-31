# Contexto do Tonal Hub

Atualizado em **30/12/2026**. Versão de trabalho **Windows 0.29.0 e Android 0.29.0**, versionCode 80.

0.29.0 (30/12): log de sistema em Configurações → Logs dev (Tonalify e IndieTonal) e retomada que mantém a fila inteira e a posição. Ver [DEV_LOGS_0290.md](docs/DEV_LOGS_0290.md).

0.28.0 (30/12): Text to Tonalify com sugestões ao digitar, perfil fixado por ID, versão pelo álbum e limite de 500 só ao salvar (revisão até 1.000). Ver [TEXT_SEARCH_IDENTITY_AUTOCOMPLETE_0280.md](docs/TEXT_SEARCH_IDENTITY_AUTOCOMPLETE_0280.md).

O Text to Tonalify baixa um log da busca em TXT: o que não foi encontrado, por que, o que foi consultado e os resultados próximos. O formato fica em `src/playlist/SearchLog`, no núcleo das duas plataformas, e as consultas de cada música vêm de `Lookup::trace()`. Ver [docs/TEXT_SEARCH_LOG_0270.md](docs/TEXT_SEARCH_LOG_0270.md).

Na Jam, a escolha de um convidado toca a música pedida, também quando chega como transferência da sessão inteira, e a fila preserva as adições de todos. As regras ficam no motor compartilhado pelas duas plataformas. Ver [0.26.4](docs/JAM_GUEST_SELECTION_0264.md) e [0.26.3](docs/JAM_GUEST_SELECTION_0263.md). Falta confirmar numa Jam real; o registro da Jam no Android serve para isso.

O Windows deixa de reaplicar esperas antigas do Spotify e de atribuir falha gráfica à segunda abertura que só ativa a janela. O Android acompanha a versão sem mudanças funcionais. [Diagnóstico e testes](docs/WINDOWS_STARTUP_0262.md).

0.26.1 · Festas em Configurações gráficas

- Prévias de 25 s com tempo monotônico, independentes do tema e sem alterar a data. O evento automático segue o relógio local na página da música, à meia-noite de 25/12 ou de 01/01, conforme o tema.
- O motor compartilhado de Natal em src/visual/ChristmasFlight.hpp coordena o voo e os presentes. O atlas é uma nova ilustração baseada no Papai Noel da capa. A voz sintética e os sinos vêm de natal.wav. Os sons acompanham apenas reprodução local ativa. Ver docs/TONALIFY_VIRADA.md.

0.26.0 · [Virada no Guaíba](docs/TONALIFY_VIRADA.md)

- Nono tema, ícone, arte de fundo, fogos, contagem local e preset de cores independente para as letras. A interface Java e a biblioteca JNI de cenas devem ser reconstruídas juntas.
- Cinco transições novas no núcleo comum, com IDs de 0 a 5 preservados. O usuário pode escolher qualquer um dos 11 efeitos ou deixar no Aleatório.
- Virada no Guaíba e Reflexos de ouro são fundos das letras. A contagem usa a hora local e a geometria compartilhada de Virada.hpp. O som acompanha apenas reprodução local ativa na página da música.

0.25.2 (quota no Windows, navegação e fontes recolhidas):
- O Windows não faz mais polling periódico de `/me/player` enquanto pausado, como o Android já fazia. Em reprodução: 60 s no aparelho local e 30 s em Connect remoto; comandos/eventos seguem reconciliando o estado. Não encurta `Retry-After` nem contorna HTTP 429.
- Na página da música e no cabeçalho da letra, artista e álbum abrem suas páginas pelos IDs existentes, sem novas consultas só para navegar.
- Fonte da letra/tradução, crédito do Unison e privacidade aparecem ao clicar em **Fontes e privacidade**; o status da tradução continua visível.
- Ver docs/QUOTA_PLAYER_LYRICS_0252.md e docs/release-0252-tests.json. Sem aparelho físico ou Spotify autenticado ao vivo nesta correção.
- Entrega: PR116 merge `97c8612` (CI 4/4), release v0.25.2; portal PR145 merge `c2cd89c`, Worker `c7f2afd1`. Backups no Drive Desktop com 15 arquivos do app e 4 do portal, hashes/CRC/clone/fsck; conector `invalid_grant`, sem releitura remota/ACL. Detalhes: docs/artifacts-0252.json. Commits documentais posteriores não significam rebuild.

0.25.1 (tradução no Android):
- **User-Agent em toda a cadeia:** `ChainConfig.userAgent` → `TranslationJob::setUserAgent` → cabeçalho em cada pedido. No Android, `MusicLyrics.withUserAgent` também garante o cabeçalho na execução. Sem ele o `HttpURLConnection` manda `Dalvik/…` e o Google responde 302 para `/sorry` (captcha).
- **3xx encerra o tradutor:** `google_web:redirected`, sem refazer verso a verso.
- **Teste ao vivo no emulador:** ação `lyricLiveTranslation` do benchmark (`LyricLiveTranslation.java`), listas de versos só no aparelho de teste, relatório só com metadados.

0.25.0 (letras e traduções gratuitas):
- **Sem IA e sem chaves:** cadeia automática `automaticTranslationOrder()` = MyMemory → Google web. `ChainConfig.myMemoryCharsLeft` vem do saldo diário da plataforma (QSettings `translation/mymemory/*` no Windows, `lyrics-settings` `mymemory.*` no Android; 5.000 caracteres/dia UTC). O aviso de troca sai de `translationNotice`; o consumo por serviço vem nas tentativas `id:chars:N`.
- **Busca:** LRCLIB get → Unison → LRCLIB search → NetEase → QQ → Karalyr → cascata herdada (KuGou, Migu, lyrics.ovh). Limite rígido de 8 s (`LookupRunner::start` no Windows, `lookupExpire` no Android). `matchedBy` = title/romaji/album.
- **Sem cookies** nos pedidos de letra e tradução (o NetEase muda os resultados quando o cookie `NMTID` volta).
- **Validação:** UMAMI 4/11 (LRCLIB 1, NetEase 3); 32 faixas ao vivo em docs/lyrics-live-0250.json. Ver docs/LYRICS_FREE_SOURCES_0250.md.

0.24.0 (letras e traduções):
- **Motor compartilhado `src/lyrics`:** C++ sem Qt e sem rede (`LyricsEngine`, `LyricsTranslation`, `LyricsJson`). Windows usa `LyricsService`; Android usa `LyricsJni.cpp` + `LyricsNative.java`. As plataformas só executam os pedidos HTTP que o motor emite; `LEGACY` roda as fontes herdadas.
- **Três modos:** `original` / `bilingual` / `translation_only`. Persistidos em `lyricViewMode` (Windows) e `lyrics-settings` (Android), com migração da antiga tradução automática. A UI só lê as linhas alinhadas (`LyricView.js`, `LyricView.java`).
- **Cadeia de tradução:** importada → IA contextual (chave do usuário) → DeepL → Google Cloud → Google web legado. As fontes licenciadas (Musixmatch, LyricFind, PetitLyrics) estão registradas como pendentes; Uta-Net, UtaTen, LyricsTranslate e Letras são só link.
- **Circuito por fonte:** 3 transitórias = 5 min, quota = 1 h, 429 = Retry-After (mín. 30 s). No Android, a regra vem do núcleo pela operação `breaker`.
- **Validação ao vivo:** UMAMI 1/11 com letra (as outras 10 não existem no LRCLIB nem nas fontes herdadas). Ver docs/LYRICS_TRANSLATIONS_0240.md.

0.23.2 (Natal, Papai Noel e aba Letras):
- **Aba Letras dos favoritos (Tonalify):** leva à página Letras do player (`externalLyrics`/`lyricsRequested`), sem segundo player. O painel tem sempre o botão Fechar e consome cliques soltos. O IndieTonal mantém a letra embutida.
- **Configurações gráficas:** grade de perfis com botões arredondados e rodapé em pílula.
- **Estrela do seek:** gira e alterna ouro/prata (`star_silver*.webp`, `ChristmasMoves.starSilver`), no relógio existente.
- **Papai Noel:**
  - quatro clipes novos (cerveja, guitarra, canto, cócegas);
  - coreografia em `LivingSceneEngine::updateChoreography`: troca só na batida, pelo menos 4 s por clipe, sino com pelo menos 6 s de intervalo;
  - `santaTempo` controla a velocidade do clipe no Windows; o Android não muda a velocidade do `AnimatedImageDrawable`;
  - toque sorteia uma reação com a duração do clipe (`pokeSanta(pose, durationMs)`, `ChristmasMoves`);
  - no QML, transição entre duas camadas.
- **Validação:** apenas testes sintéticos. Ver docs/NATAL_SANTA_LYRICS_0232.md.

0.23.1 (fila restaurada editável):
- A fila aceita pela memória de reprodução deixa de ser tratada como janela parcial do Spotify. `spotifyWindowBlocksEditing` no núcleo C++ mantém Limpar, Editar, modos, Ordenar e a troca de faixa. Uma janela que o aparelho não conhece continua bloqueada, como na 0.16.0.
- O Android reaplica a memória com o motor pronto e pausado, e só abandona a sessão restaurada quando o poll ao vivo é deste aparelho e traz a faixa. Abrir o app continua pausado.
- Ver docs/PLAYBACK_QUEUE_0231.md. Sem Spotify autenticado, aparelho físico ou teste acústico nesta correção.

0.23.0 (memória de reprodução nos apps):
- Núcleo C++20 compartilhado `src/playback/PlaybackMemory.{hpp,cpp}` (schema v1, até 2 MiB e 500 faixas, descarte de segredos/URLs autenticadas de `OpenSubsonic`/`Jamendo`/`Spotify`, plano de retomada contexto vs fila vs faixa/stream e preservação de estado pausado restaurado contra HTTP 204 e polls pausados obsoletos).
- Windows: `PlaybackMemoryStore.{h,cpp}` com escrita atômica (`QSaveFile`), `librespot` `tonal-queue-ready-v3` (`playqueue_at`, `playcontext_at`) com fallback Web API, `Player` + `ListeningMix::restoreAppliedQueue` + `AudioEngine::openFileAt`/`openStreamAt` + `IndieMain.qml`.
- Android: `PlaybackMemoryJni.cpp` em `libtonal_muse.so` + `PlaybackMemoryNative`/`PlaybackMemory`, Rust `restore|...|queue|<index>|<uris>` com `PlayingTrack::Index`, `MainActivity` + `PlaybackService` + `MusicPanel`, e `IndieDecoder.play(url, startPositionMs)` + `IndiePlaybackService` + `IndieActivity`.
- Sempre restaura **pausado** (nunca auto-play ao abrir); basta clicar em Play para retomar. Logout limpa memória do Tonalify; Stop/troca de servidor limpa memória do IndieTonal.
- Ver docs/PLAYBACK_MEMORY_0230.md e docs/release-0230-tests.json. Sem Spotify autenticado ao vivo, servidor OpenSubsonic real ou aparelho físico.
- Entrega: PR103 merge 90345fb, release v0.23.0, portal PR124 merge 025d17f (Worker 5c899101), backups privados no Google Drive (`Tonal Hub 0.23.0 — Memoria de Reproducao — 2026-12-08` e `2026-12-08 — Portal e Tonal Hub 0.23.0 (025d17f)`). Ver docs/artifacts-0230.json.

0.22.2 (música de convidado da Jam):
- O Spirc (Android vendorizado e Windows via `prepare-librespot-windows.py`) chama `refresh_preload` depois de `AddToQueue`, `SetQueue`, contexto resolvido e, no Android, da atualização da Jam que mantém a faixa audível. Se o player já pediu a próxima, a nova próxima é pré-carregada. Antes, a música do convidado chegava sem pré-carga e a transição caía em "a próxima não chegou a tempo".
- Android: o motor envia nome, artistas e capas do `AudioItem` (`track_metadata` → `NativeBridge.onTrackMetadata`, 16 faixas por geração, cópias). `MainActivity.engineRow`: fila, biblioteca, motor, senão "Música do Spotify" com a duração do motor. A tela sempre troca para a faixa do motor com relógio em zero; a barra não fica parada no fim da anterior. O `PlaybackService` grava o nome do motor.
- Ver docs/JAM_GUEST_TRACK_0222.md. Sem Jam real entre contas, Spotify autenticado no Android ou aparelho físico.
- Entrega: PR101 merge ceff448, release v0.22.2, portal PR117 merge be1b2d2 (Worker d65965e4), backup privado 1pRjBMO5x7acVV3ImUmKR7nbfNMFhr_x8.

0.22.1:
- O `PlaybackService` Android não grava mais "Faixa Spotify • <id>". Faixa desconhecida = "Música do Spotify" com `unresolved` (`MusicStore.unresolvedSpotify`), e nunca sobrescreve título real. A tela resolve pela fila, pela biblioteca (chave `Spotify|||uri`) ou por `GET tracks/{id}` (`MainActivity.resolveTrack`). Registros antigos são reparados em lotes aleatórios de 20 por execução.
- `ArtistOrigins` (Windows/Android, mesmas regras) consulta em lotes de 25: um `/url` com vários resource, uma busca `arid`, nome só sem link (homônimos abstêm). Repete 503/429, cobre todos os artistas creditados, preenche o cache com a fila fechada e mostra a porcentagem.
- Shake/Aleatório/Descoberta da coleção carregam tudo antes (`Pager.applyModes`/`playWhenComplete`, `CollectionPage.ensureAll`). `tonal::mix::window` sorteia as 500 da fila na coleção inteira com Aleatório. `order` vai até 10.000. Nova ordenação "position".
- Ver docs/TITLE_ORIGINS_FULL_MODES_0221.md. Entrega: PR99 merge 2c06aee, release v0.22.1, portal PR116 merge e7e375b (Worker be9fad05), backup privado 1QUhPmPmioLdG_EUCWYJjK9ZpmQCMpxPV.

0.22.0: ordenar playlist/álbum/curtidas carrega a coleção inteira antes (Windows `CollectionPage.ensureAll`, Android `Pager.loadAll`, até 10.000; tocar/enfileirar seguem o teto de 500 a partir da escolhida). Pesquisa instantânea na fila por música, artista, álbum, gênero, cidade e país (`src/queue/QueueSearch`, C++ compartilhado; JNI `QueueSearchJni.cpp`), com Tocar (mesma operação do duplo clique) e Fila só com esta busca (edição transacional). Origem/gênero dos artistas pelo MusicBrainz (link Spotify ou nome único), cache descartável de 5.000 artistas fora do backup (`ArtistOrigins`). O fixture da fila longa Android simulava a falha do catálogo com temporizador fixo e corria contra a leitura; agora a falha começa após a última página. Ver docs/QUEUE_SEARCH_FULL_SORT_0220.md. Entrega: PR97 merge bf4beeb, release v0.22.0, portal PR115 merge 1e45b1c (Worker f1657d3d), backup privado 1DsIZZ8yt3fxpEdL1DJptez0pER0nJJYP.

0.20.0: exportação de playlists salvas (pessoais e da conta Spotify, só as suas/colaborativas) em TXT reimportável ou CSV completo, pelo núcleo `src/playlist/PlaylistExport.cpp` (Windows e JNI `PlaylistJni.cpp`). Ações de playlist: editar, pública/privada com releitura de `public`, excluir (`DELETE /me/library`), compartilhar link + cartão com frase e adicionar à fila; álbuns também na fila. Teto único da fila em `src/playback/QueueLimit.hpp` (500 entradas com a atual), com aviso de limite excedido. Ver docs/PLAYLIST_EXPORT_QUEUE_0200.md.

0.19.2: o usuário relatou que as animações da 0.19.0/0.19.1 estavam estáticas e que o menu de qualidade não mudava nada. Causas: física com velocidade terminal ~0,02 tela/s, partículas pequenas/transparentes atrás da capa, diretor visual do Windows sem eventos de reprodução (Papai Noel preso na pose parada), laço do Android que morria na abertura e cena nativa destruída ao desanexar a página, perfil escolhido que não saía de uma redução automática e 11 opções sem efeito. Corrigido nas duas plataformas, com o plano da frente por cima da capa, Papai Noel interativo (mouse/clique/toque) e menu enxuto **Configurações gráficas** + **Escolher fontes das letras das músicas** no menu principal (Tonalify e IndieTonal, Windows e Android). Validação: teste de movimento do motor (reprova o motor da 0.19.1), capturas reais do IndieTonal em modo de teste e AVD dedicada com tom sintético. Sem aparelho físico nem Spotify ao vivo. Ver [docs/GRAPHICS_SETTINGS_0192.md](docs/GRAPHICS_SETTINGS_0192.md). Publicação: PR85 merge `e510515`, release v0.19.2 (4 assets + SHA256SUMS, digests remotos iguais); portal PR101 merge `9dcb7e5`, Worker `9d9992da`; backup privado em https://drive.google.com/drive/folders/1ye_vAsqF4Mya69pvbzH5O80FEC8i8uzO (partes de 7 MB, somente proprietário).

0.19.1: corrige o bloqueio recorrente de 6 h → 11 h na Web API do Spotify sem burlar `Retry-After`/429 (polling Android/Windows desligado em pausa e reduzido em reprodução, `SpotifySessionCache` Android/Windows com fallback `stale-while-429` até 7 dias, coalescência de GETs cacheados em voo, remoção de chamadas redundantes `/artists/{id}` para gêneros no Dev Mode e paginação manual no catálogo/biblioteca, detecção real de reboot em `SpotifyRequestCoordinator` v2 / `SpotifyApi` registro `HKLM\HARDWARE`, reset de cooldown apenas ao trocar de `clientId` e banner com horário de desbloqueio + troca de Client ID). Adiciona 7 novos clipes WebP 3D animados do Papai Noel (`santa_idle.webp`–`santa_farewell.webp`, 1,91 MiB adicionados) + manifesto `resources/seasonal/santa-clips.json` espelhados no Android, preservando `santa.webp` (81 quadros, `dance-a`), com alternância por `LivingSceneEngine::SantaPose` em `ChristmasSanta.qml` e `ChristmasStage.java` (LRU de 3 clipes e histerese ambiente de 2,5 s). Validação: Release CTest 16/16 (`177,30 s`), Companion CTest 12/12 (`132,62 s`), QML offscreen 63/63 (`christmas_ui.py` 8/8), `check_themes.py` (358 checks), `check_style_lists.py`, Rust 3/3, Java host 5/5 (`SpotifyCatalogPolicyChecks` 87), Gradle 4/4, APKs 16 KiB verificados e ZIP/instalador Windows verificados. Limites: sem aparelho físico, AVD ou Spotify autenticado ao vivo. Ver [docs/SPOTIFY_QUOTA_SANTA_0191.md](docs/SPOTIFY_QUOTA_SANTA_0191.md).

0.19.0: aplica `TONAL_HUB_LIVING_SOUND_EXPERIENCE_3D_V3.md` para todos os 8 temas e todos os 18 cenários das letras + 5+ fontes alternativas de letras (além do LRCLIB). Cenários 3D originais em WebP (`resources/living/` = `android/app/src/main/assets/living/`, 16 WebP + manifesto); motor C++20 compartilhado (`LivingSceneEngine` em `src/visual/` + JNI `libtonal_muse.so`) com 300 partículas em 3 planos, vento passivo por ponteiro/toque, 6 perfis de qualidade com proteção de áudio, tap SPSC pós-mix e análise Goertzel 24 bandas fora da thread de áudio. Fontes de letras em cascata: local (`.lrc`/`.txt`/tag embutida em memória) → LRCLIB → NetEase → KuGou → QQ Music → Migu → lyrics.ovh (todas configuráveis). `GenreNormalizer` (elimina `5646873` e tags não musicais), `RepertoireReportV2` (período integral sem teto de 8 faixas, `ms / k` sem dupla contagem pai+filho, clima sonoro DSP separado de temas das letras), `ArtistNotes` (bandas encerradas/integrantes falecidos nunca `"atual"`), `PlaybackTimeline`/`SeekController` e `TransitionMixer` (`equal-power`/`linear`/`adaptive` + intensidade + de-click). Validação local: CTest Windows Release 16/16, Companion CTest 12/12, QML UI 62/62, temas 296 checks, Rust 3/3, Java host 5/5, Gradle Release/Benchmark/Comparison/Automation OK, APKs assinados e alinhados 16 KiB, ZIP/instalador Windows verificados. Limites: sem aparelho físico Android, AVD, Spotify autenticado ao vivo ou novos clipes 3D do Papai Noel além do `santa.webp`. Ver [docs/REDESIGN_REPERTOIRE_VALIDATION.md](docs/REDESIGN_REPERTOIRE_VALIDATION.md).

0.18.3: aplica TONALIFY_V3_1_RASCUNHOS_E_ADICIONAR_MUSICAS.md. Rastreamento real mostrou a causa dos casos Ohio: discografia limitada a 6 lançamentos e sem coletâneas, "conferida" sem varredura completa e dois cadastros Scrawl comparados só por ID. Agora a discografia é paginada inteira (até 3 cadastros), "completa" só quando lida toda, Part/Pt. e romanos equivalentes, cadastros com ≥3 músicas em comum = mesmo artista, cadastro fixado por lista, cache por importação e 350 ms entre consultas. Rascunhos JSON versionados (escrita atômica, conferência, cópia automática), pergunta de saída com 3 ações, "Adicionar mais músicas" (Adicionar/Substituir pendentes, duplicatas, desfazer). Leitura real: Scrawl recuperadas; 11 músicas de New Bomb Turks/Dopamines ausentes do catálogo da conta após varredura completa; o Spotify aplicou 429 com espera de ~17 h após as leituras de diagnóstico. Ver docs/TEXT_DRAFTS_DISCOGRAPHY_0183.md. Publicação: PR78 merge `7726c5a`, release v0.18.3 (4 assets + SHA256SUMS, digests remotos iguais); portal PR94 merge `bc623a7`, Worker `dc5580e0`; backup privado em https://drive.google.com/drive/folders/1mG_90dARQpVbqYcTmlXp9pm0dRMwCWHT (31 arquivos, partes de 7 MB, somente proprietário).

0.18.2: aplica TONALIFY_Text_to_Tonalify_Auditoria_Correcao_Estrutural.md. Motor C++ compartilhado com classes de decisão, barreira de artista (ID Spotify, homônimos, participações), política de versão e disponibilidade (`market=from_token`, `is_playable`); busca progressiva `Lookup` (dirigida, artista, variantes, discografia, título) com repetição de falhas transitórias, cache de artista por importação e orçamento. Revisão com seções, Só pendências, Ignorar/Tentar de novo, UserOverride e auditoria `importAudit`. Leitura real (só GET) dos 15 casos dos prints: 9 selecionadas corretas, 0 de outro artista; as 4 do Free Energy de *Stuck on Nothing* não estão no catálogo disponível para a conta. Fontes e cores das letras: 12 fontes e 12 efeitos com prévia no menu, trilho arco-íris de 16 cores 0–1000 com −/+. Ver docs/TEXT_MATCHING_LYRIC_STYLE_0182.md. Publicação: PR76 merge `45c4dea`, release v0.18.2 (4 assets + SHA256SUMS, digests remotos iguais); portal PR92 merge `b3875df`, Worker `32c7fb46`; backup privado em https://drive.google.com/drive/folders/11vlfhiU0yeLnq7qiQI6qtWJAPS5-wOpX (31 arquivos, partes de 7 MB, somente proprietário).

0.18.1: plays por faixa em álbuns, playlists e fila via `albumPlays` (consulta persistente `getAlbum` na sessão nativa, 8 álbuns por pedido, canal separado do Jam, cache 6 h), em formato abreviado. Ordenação num botão com menu, também na fila (edição transacional existente; "Ordem anterior" desfaz). `worldRank` 0 = fora do top 500 de ouvintes mensais, não exibido. Bastidores: identidade pelo link do Spotify no MusicBrainz, integrantes/instrumentos/período/idades registradas e cidades com mais ouvintes; 503 da busca mostra Tentar novamente. Botão Seguir/Seguindo estilizado. Ver docs/PLAYS_SORT_ARTIST_0181.md. Publicação: PR74 merge `6add8cc`, release v0.18.1; portal PR90 merge `0d09f4a`, Worker `129cd767`; backup privado `1k2V_yKKjUry8L9J8oJBphcovM8SBmnBS`.

0.18.0: seguir artistas e favoritar álbuns/playlists no Spotify nas duas plataformas; seguidos/favoritos locais de coleções no IndieTonal entram no backup. Artistas mostram seguidores, ouvintes mensais, plays e ouvintes por cidade via sessão nativa quando disponíveis, com fallback Web API. Listas têm nove ordenações temporárias sem alterar a playlist salva. O leitor Qwen foi removido: resumo determinístico de gêneros/clima e limpeza automática dos pesos antigos. Novo botão remove somente silêncio digital no fim da atual e começo da próxima, sozinho ou com transição. Ver docs/LIBRARY_POPULARITY_SILENCE_0180.md. Publicação: PR72 merge `bca01f7`, release v0.18.0; portal PR88 merge `27ac80f`, Worker `534e0934`; backup privado em https://drive.google.com/drive/folders/1Nx2lz-4vLZmP5QpWJcUYEohVw5lKY6WF (31 arquivos, somente proprietário).

0.17.8 (auditoria TH-006/TH-009, 23/11, versionCode 49): a fila Android da 0.17.5 entregava um pacote por bloco tocado (mescla vazia com pacotes reais), descartava a fila ao armar a segunda transição e deixava a fila fora do atraso informado; o Windows esvaziava o pipe no evento tipado (0,38 s perdidos por seek) e o fim natural da fila era tratado como stop do usuário. Corrigido com testes que falham antes; Spotify real Android e aparelho físico pendentes. Ver docs/audit/TH006_TH009_AUDIT.md. Publicação: PR70 merge `7f018e9`, release v0.17.8; portal PR85 merge `f0a03ea`, Worker `87a07c0b`; backup privado em https://drive.google.com/drive/folders/1ZuDEpXy3a3p9b3X2KfYofldtxCfDqrpL (33 arquivos, remontagem verificada, pasta privada).

0.17.7: o usuário relatou trocas naturais sem efeito. A janela antiga podia abortar com `next-not-prepared` quando B demorava a carregar. A captura de A agora tem 6 s extras de antecedência, sem aumentar a pré-rolagem de 2,5 s nem permitir mescla sem B. Regressão com carga lenta, CTest 12/12, Java 20.080 e AVD aprovados (0 underruns/0 fallbacks). Spotify real Windows 3/3 com A+B na repetição; primeira tentativa teve 1 underrun no eco e fica registrada. Sem Spotify real Android, aparelho físico ou teste acústico. Ver docs/TRANSITIONS_0170.md. Publicação: PR68 merge `7422df085173e160c3a3f311b40b5f543f57b2db` (CI 5/5 + visual), release v0.17.7; portal PR83 merge `50c771949c8e0fc47d15762fe6d11813e642a80f`, Worker `c675e3a7-9c21-4de9-98c9-53b8450b3a82`, verify 60/60 e produção/downloads/hashes/privado 401 aprovados após falhas transitórias do edge. Backup privado em https://drive.google.com/drive/folders/1j-glW_ZkM8VSVSrJhDaIKKQrtFfoA3mv: 403.358.262 bytes/384,7 MB exibidos, 15 arquivos, CRC e restauração aprovados; pasta privada, proprietário `eu`, sem compartilhamento adicionado, hash remoto não fornecido.

## Contexto histórico até 0.17.6

0.17.6: corrige a regressão relatada na 0.17.5. A proteção `transportChanging` podia descartar PCM indefinidamente após um seek se o marcador esperado não chegasse, parando posição e novas transições. O bloqueio foi removido; o evento tipado continua fazendo flush ao chegar, sem parar o PCM. AVD: PCM com marcador atrasado, nova mescla após seek, 0 underruns/0 fallbacks; crash 30 gestos/renders aprovado. Teste real Android indisponível sem login na AVD; sem aceite físico/acústico. Publicação: PR66 merge `d6739e95507a7c12ff3ff936b5b2ebe60111e9ab` (CI 5/5 + visual), release v0.17.6; portal PR81 merge `933775e8d89be3f58702bdaee8c0b2f37e734d9a`, Worker `027e235f-3fd2-4deb-9999-b510d0fe1afc`, downloads/hashes/privado 401 conferidos. Backup privado em https://drive.google.com/drive/folders/1fpxLJK8HIBzHl8BaGW0qIKr4aH561dAH: 403.360.272 bytes locais/384,7 MB exibidos, CRC e restauração aprovados, pasta privada com proprietário `eu` e sem compartilhamento adicionado; hash remoto não fornecido.

## Contexto histórico até 0.17.5

Atualização anterior: **22/11/2026**, Windows 0.17.5 e Android 0.17.5, versionCode 46.

0.17.5: aplica TH-006 e TH-009 do plano estrutural e corrige o crash Android dos prints (SongPager substituído durante o cancelamento de um gesto). O Android entrega PCM/marcadores numa fila SPSC limitada de 256 entradas, com epoch para cancelamento, writer reutilizado e uma exclusão separada só para operações nativas do AudioTrack. O motor diferencia carga natural, retomada e comandos do usuário por marcadores tipados no PCM; o Windows não decide mais flush por `command=Load`/`Seek` em logs. A compensação temporária de volume é zerada fora da transição/cancelamento. Playlists do Spotify/pessoais podem entrar na fila por uma única edição transacional, até 500 entradas. Text to Tonalify melhora parsing/ranking de artistas, remasters e versões e acrescenta faixas revisadas a playlist Spotify existente com POST + appendBase/appendBaseReady, sem PUT nem repetição cega após resposta perdida. Validação: CTest Windows, QML, Java SPSC, AVD AudioTrack, 30 gestos/renders sem crash e fixtures de append/fila; sem Spotify real Android, aparelho físico, acústica ou benchmark novo. Ver docs/TRANSITIONS_0170.md, docs/QUEUE_EDITOR_01514.md e docs/TEXT_TO_TONALIFY_090.md. Publicação: PR63 merge `5521d56fec5ba2b7e75f8453071484cf0377f66d` (CI 5/5 + visual), release v0.17.5; portal PR78 merge `dd4c02185813f5637bea285be0a2035843b83e21`, Worker `9cf4757d-24dc-4d20-97a3-9a3532a1eb01`, downloads e hashes ao vivo conferidos. Backup privado concluído no Drive em https://drive.google.com/drive/folders/1rVB_8yTmFKRUxbWVhvgm2eK8QHAlqYhm, com tamanho compatível (384,5 MB) e acesso somente ao proprietário; hash remoto não fornecido pela interface.

## Contexto histórico até 0.17.4

Atualização anterior: **21/11/2026**, Windows 0.17.4 e Android 0.17.4, versionCode 45.

0.17.4: o usuário relatou de novo o mesmo sintoma (atual baixa/oscila, próxima sem efeito) e escreveu o plano estrutural PLANO_CORRECAO_ESTRUTURAL_TRANSICOES_TONAL_HUB.md (TH-001 a TH-010). Causa no Android: a recuperação de buffering do Spirc vendorizado tratava o fim de A lido em rajada (posição por evento segundos atrás) como falta de dados, pausava, recarregava o fim de A e esse trecho entrava no lugar de B. Correção: posição exata antes de cada EndOfTrack (player.rs `tonal_end_of_track`), marcador com posição > 0 = mesma faixa retomada (`resumeCapture`), mescla só com B guardada (1 s) ou troca normal com motivo, trace por transição, aceite assíncrono e ocorrência por sequência de marcadores (Windows e Android), JNI sem alocação por bloco e mixer recriado na troca de taxa. Spotify real no Windows (`--verify-natural-transitions`, saída nula): 3/3 transições com A e B na mescla, 0 quadros de B faltando, 0 underruns. Android com Spotify real não testado (sem login na AVD). Ver a seção 0.17.4 de [TRANSITIONS_0170.md](docs/TRANSITIONS_0170.md). Publicação: PR61 merge 7b7b125 (CI 5/5), release v0.17.4 (Windows e Android), portal PR77 em f3bcf9b (Worker efb6b362) com os dois downloads na v0.17.4 e hashes conferidos, backup privado em https://drive.google.com/drive/folders/1p_5Zq_DdLgzS6Bo8aDiljktN_UmeAo5g. Nenhuma ferramenta nova instalada ou baixada no PC.

0.17.3: o usuário relatou que as transições só baixavam ou oscilavam o volume da atual e a próxima começava sem efeito. Causa: o fim de A no PCM vinha de uma estimativa (duração − posição da Web API/eventos), errada em segundos, e o fim real de A entrava no lugar de B. Agora o librespot (Android vendorizado; Windows via prepare-librespot-windows.py) marca o começo de cada faixa no fluxo, o mixer fixa o fim de A nesse quadro e há duas durações: fim da atual com efeito e começo da próxima na mescla (3–10 s cada). Ver a seção 0.17.3 de [TRANSITIONS_0170.md](docs/TRANSITIONS_0170.md). Publicação: PR59 merge 8ac31be (CI 5/5), release v0.17.3 (Windows e Android), portal PR76 em 012f1e2 (Worker 4f98344b) com os dois downloads na v0.17.3 e hashes conferidos, backup privado em https://drive.google.com/drive/folders/1YMQg-tNvsiZuiUML58LIN7F5QlmfUnLb. Nenhuma ferramenta nova instalada ou baixada no PC.

Windows 0.17.2: após instalar a 0.17.1 os apps fechavam sozinhos por queda no `dxgi.dll`. Investigado: código do dxgi alterado na memória afetava qualquer app Direct3D, inclusive versões antigas e uma sonda sem Qt; reiniciar resolveu; Warsaw descartado (continua injetado sem falhas). Agora a abertura seguinte troca para OpenGL/software com aviso visível. Ver [WINDOWS_GRAPHICS_0172.md](docs/WINDOWS_GRAPHICS_0172.md). Publicação: PR57 merge af19fd3 (CI 4/4), release v0.17.2 só Windows, portal PR75 em 3505fe0 (Windows na v0.17.2, APK na v0.17.1), backup privado https://drive.google.com/drive/folders/1l4GeRgmc8A9cTgsB2CkpssjAk_sryu-E. Nenhuma ferramenta nova instalada ou baixada; as sondas Direct3D foram compiladas com o Visual Studio já existente, fora do repositório.

0.17.1: o usuário relatou travamento, transição e pausa antes da próxima. Corrigido com leitura antecipada de A e de 2,5 s de B, saída independente do motor e limitador com antecipação. Ver a seção 0.17.1 de [TRANSITIONS_0170.md](docs/TRANSITIONS_0170.md). Publicação: PR55 merge 1f73844 (CI 5/5), release v0.17.1, portal PR74 em 249eca6 (Worker 209a7b91) com downloads e hashes conferidos, backup privado em https://drive.google.com/drive/folders/10mYdEA1r9MrB8BGL6elMTTVgocgZKUDD. Nenhuma ferramenta nova instalada ou baixada no PC.

## Transições, próxima da fila e cabeçalho da letra 0.17.0

Pedido do usuário em 20/11: efeitos de transição de DJ nas listas, fixo ou
aleatório, mesclagem de 3 a 10 s; "Colocar como próxima" sempre à frente de
"Adicionar à fila"; tradução automática, sincronia e baixar ajuste como ícones
no cabeçalho da letra (azul ligado, branco desligado). Mixer C++ compartilhado
lê o fim da faixa adiantado e mescla com o início da próxima; seis efeitos e
testes sintéticos. Sem teste acústico, físico ou com Spotify real.
Referência: [TRANSITIONS_0170.md](docs/TRANSITIONS_0170.md).

Publicação 0.17.0: PR53 mesclado em b3fd54bef693b58d813365baef2ed27d48af508f
(CI 5/5), release v0.17.0 com APKs, instalador, ZIP e SHA256SUMS. Portal PR73 em
9d86981, Worker 562006a9; downloads Windows e Android redirecionam à v0.17.0 com
hash igual ao validado. Backup privado em
https://drive.google.com/drive/folders/1iK5CeW5dxYkhdnqX4FTvxohsV4mq4wJr (partes
de 7 MB, limite do conector). Nenhuma ferramenta nova instalada ou baixada no PC.
Responsável: Claude. Leia também [AGENTS.md](AGENTS.md).

## Edição da fila sem recarregar a faixa 0.15.15

A edição altera o contexto das próximas músicas diretamente no motor local,
durante reprodução, pausa ou buffering. O Windows recebe a ordem pela entrada
do processo auxiliar e o Android pelo JNI. O comando preserva o relógio, a
repetição e o decoder atual. O motor confere a faixa antes de aplicar a ordem.

## Edição da fila 0.15.14

A fila do Tonalify ganhou resumo das próximas músicas, álbuns, artistas e
duração, além de limpar, editar em lote e arrastar com animação. **Adicionar
à fila** acumula músicas em ordem de inclusão após a faixa atual, antes
das próximas do contexto. As ações Próxima e Última continuam disponíveis.
[Funcionamento da fila](docs/QUEUE_EDITOR_01514.md).

## Coleções 0.15.12

A 0.15.11 generalizou a espera da discografia para toda a API e impediu abrir
álbuns/playlists que respondiam 200 no servidor. Corrigido para método/família de
rota, com IDs e query normalizados para preservar a espera. Página Windows tem
erro persistente e nova tentativa, preservando dados já carregados e pausa/fila.
Leitura autenticada confirmou álbum/faixas e playlist/itens 200 com a espera da
discografia ativa no cliente; zero novos pedidos de discografia ao servidor.
Sem streaming ou Android físico. Ver docs/COLLECTIONS_ROUTING_01512.md.

## Discografia 0.15.11 — 04/11/2026 (publicada)

A captura Android revelou HTTP 429 nas categorias do artista; o Windows ocultava
Discografia quando todas falhavam. Correção em [CATALOG_RATE_LIMITS.md](docs/CATALOG_RATE_LIMITS.md):
cache de sessão limitado, cooldown comum sem encurtar Retry-After, recuperação
limitada e estados visíveis. Windows carrega categorias por seleção; Android
serializa as três seções. Bloqueio ativo do Spotify ainda precisa expirar.
Testes sintéticos/compilação não equivalem a catálogo autenticado ou teste físico.
Não altera a identificação dos binários 0.15.10 já entregues.

## 0.15.8 — filtro e revisão do Text to Tonalify

Referência: [TEXT_REVIEW_0158.md](docs/TEXT_REVIEW_0158.md). O filtro **Só não encontradas** lista todas as referências não selecionadas (incluindo Revisar versão e desmarcadas), corrigindo o caso de 100 músicas com 89 correspondências em que o filtro mostrava zero. Os cartões de revisão e o diálogo Versão exibem música, artista, álbum e miniatura da capa nas duas plataformas. Testes sintéticos no QML e na AVD dedicada; sem teste físico, streaming autenticado, escrita real de playlist ou benchmark novo.

## 0.15.7 — Natal, Halloween e revisão do player

Referência: [NATAL_PLAYER_0157.md](docs/NATAL_PLAYER_0157.md). Oito temas compartilhados; Natal tem luzes nas capas, fio de luzinhas/estrela no seek e transição play/pause. Halloween recebe a mesma transição, aranha/teias detalhadas, sangue mais vívido e correção do botão das coleções. Há 18 cenários de letras, incluindo Natal, Neve e Lareira. Corações ficam junto das músicas; a rotação Android apresenta player e letra lado a lado sem recriar motor/fila. Text to Tonalify filtra não encontradas e preserva a rolagem ao marcar. Testes locais: temas 243, QML 25/6/3, CTest final 10/10, componentes e fluxos sintéticos na AVD. Sem teste físico, streaming autenticado, escrita real de playlist ou benchmark novo. Tentativas e timeouts anteriores estão documentados.

## Windows 0.15.6 — Halloween em validação

Tonalify e IndieTonal receberam a gota conectada abaixo do ponto da barra e aro de brasa animado nos controles principais, com até 15 fps em janela ativa e visível. A atualização da posição Spotify passa a 100 ms durante reprodução, e pequenos recuos de polling são absorvidos sem impedir saltos maiores ou seeks explícitos. O código Android do merge 17ca481 permanece igual ao dos APKs 0.15.6 enviados pelo usuário. QML local com dados sintéticos não representa reprodução Spotify, teste físico nem validação acústica. Compilação e instalação Windows devem ser validadas no CI antes da release. Detalhes: [HALLOWEEN.md](docs/HALLOWEEN.md).

## Android 0.15.6 — gota e play/pause em revisão

Após teste do usuário no celular com a 0.15.5, a gota foi redesenhada com a ponta na barra e o corpo arredondado pendendo abaixo, nos mesmos vermelhos do rastro. O controle principal de reprodução recebe aro de brasa animado limitado a 15 fps enquanto visível, com foco e animações do sistema habilitadas. Teste visual sintético e aceite no telefone são distintos. Android avança para versionCode 26; o APK precisa da assinatura original e de instalação por cima antes da publicação. Detalhes: [HALLOWEEN.md](docs/HALLOWEEN.md).

## Android 0.15.5 — correção da barra em preparação

Ver [HALLOWEEN.md](docs/HALLOWEEN.md): posição interpolada mais frequente na página da música, prioridade aos eventos recentes do motor e gota invertida abaixo da barra. O streaming real, a aparência em aparelho e a atualização assinada ainda precisam de validação. O código Android avança para versionCode 25; não substituir o APK instalado com outra chave.

## Halloween 0.15.4

Referência: [HALLOWEEN.md](docs/HALLOWEEN.md). Continuação local Windows do PR22,
base 4678641edfe64c6e2c0178b8c0988b924c8378b0. Novo tema compartilhado, teias,
controles em brasa e quatro cenários de letras. Pedido de 28/10 acrescenta
escorrimentos animados e gota com volume/reflexos. Desenho nativo limitado a
15 fps e apenas durante reprodução com a barra visível; não envia comandos
ao motor. Volume e prévias ficam estáticos. Não é simulação física de fluidos.
Android usa código 24 e mantém o certificado da 0.15.3, conferido nos dois APKs.
Código Windows: 8e96297de2a3268fb14109ef372835546970e605; Android compilado em
72d5c811ca270a3bec50f017c5e9cbe4d3bd4c3b, sem alteração da árvore Android no
commit seguinte. Manifestos: docs/artifacts-0154.json e docs/release-0154-tests.json.
Windows: QML 25/6/3 + Halloween 3, temas 213, inicialização dos três executáveis
empacotados e CRC dos 1.444 arquivos passaram. Houve timeouts intermitentes de
inicialização; manter tentativas e não atribuir causa sem prova.
Android: builds e política de reprodução 47 passaram; assinatura v2 e alinhamento
16 KiB conferidos. Emulador 37.2.12 falhou antes do ADB (launcher 0xC0000135;
engine isolado parou na checagem do hipervisor). Teste visual, instalação por
cima e POCO físico pendentes. Nenhuma outra VM foi encerrada. Apenas uma cópia
local de dependências SDK/CRT existentes foi montada em out/tools para diagnóstico;
nenhum aplicativo/ferramenta nova foi instalado ou baixado nesta tarefa.
CI, release, portal e backup finais registrados no PR22 e recibos privados.

## 0.15.3 — faixas puladas, volume, botões de mídia e Jam

Referência: [SKIP_VOLUME_JAM_0153.md](docs/SKIP_VOLUME_JAM_0153.md). Timeouts de
chave de áudio faziam o librespot pular a fila inteira; agora dois pulos com
timeout em 30 s reiniciam a sessão e retomam pela primeira faixa pulada, do
começo. Faixa realmente indisponível continua só pulada. Volume inicial do motor
nos primeiros 15 s após Ready (>10 pontos de diferença) é substituído uma vez
pelo do usuário; mudo persiste o volume anterior. Android registra
MediaButtonReceiver nas sessões (tecla com player fechado é ignorada, não acorda
o Spotify). Jam: cliente Android criado na abertura, eventos SessionUpdate do
dealer, avisos de entrada/saída/fila, compartilhamento do convite ao iniciar
(PC copia). Sem teste entre contas reais, sem fone/carro físico e sem
reprodução da falha de chaves com Spotify real.

## Leitor 0.15.2 — retomada após timeout (histórico)

O POCO X7 Pro físico do usuário atingiu o limite antes de entregar leituras na
0.15.1. O leitor v5/schema 3 agora prepara uma faixa pendente por ação e salva
o estado também durante preparação, geração e conferência. Continuação funciona
mesmo com zero leituras aceitas, usando o lote exato. Mesmo Qwen3.5 2B, sem novo
download de pesos; atualizar sem desinstalar. Checkpoint privado de até 64 MiB
mais temporário, fora do backup da biblioteca. Uma thread, 90/105 s, separado do
player e somente em pausa escolhida pelo usuário. ARM64 tem backend acelerado
com verificação HWCAP e alternativa genérica. Não prometer ganho físico medido.
Referência: [READER_RESUME_0152.md](docs/READER_RESUME_0152.md).

Retomada validada com pesos reais no desktop e na AVD; não houve teste físico
no POCO. Quatro propostas passaram no filtro do próprio modelo no desktop,
mas a leitura manual ainda encontrou nuances discutíveis. Isso não é acurácia
semântica de 4/4. Jam permanece experimental; alterações da home/fila/áudio
0.15.1 foram entregues e têm limites em
[HOME_QUEUE_AUDIO_0151.md](docs/HOME_QUEUE_AUDIO_0151.md).

## Entrega 0.15.0 — estatísticas e histórias (histórico)

Referência: [STATISTICS_STORIES_0150.md](docs/STATISTICS_STORIES_0150.md).
Atalhos Estatísticas/Backup no cabeçalho global dos players, retirados das abas
internas da música. Seu ritmo: 7/30/90/180/365 dias ou zero para Desde o começo.
SQLite conserva sessões sem expiração de 180 dias; cache recente limitado,
agregação assíncrona e exportação/restauração completas do arquivo histórico.
Rodapé mede arquivo local e último backup exportado, sem confundir com sync.

Qwen2.5 0.5B Q4_K_M (Apache 2.0), 468,6 MiB opcionais, com llama.cpp MIT nativo.
Não foi treinado pelo projeto. Até oito letras do período, cache privado limitado,
resumo dos trechos com fontes explícitas; pode errar e não avalia saúde/humor.
Inferência CPU de uma thread na geração e na preparação, processo separado Windows/Android :stories,
90 s de orçamento e supervisão de 105 s, cancelamento ao fechar. No Android,
a inferência aguarda pausa e é suspensa quando a reprodução retorna; a
preparação permanece em segundo plano. Pesos não
acompanham instaladores e não entram no backup JSON. Não há novo benchmark
Spotify nesta versão. Evidências em docs/statistics-stories-0150-tests.json.

## Projeto, autoria e objetivo

Projeto pessoal de Maicon Nunes, derivado do **Tonal de Matheus Nunes
(natheus)**, seu irmão: https://github.com/natheus/tonal-player.
Preservar créditos e MIT original em [CREDITS.md](CREDITS.md) e [LICENSE](LICENSE).
O trabalho busca um player leve, com navegação musical completa, efeitos de
áudio, letras/tradução, estatísticas locais e descoberta de músicas.

Repositório de trabalho: https://github.com/mikerock12/tonal-hub, com publicação
pública autorizada pelo usuário em 19/10/2026. Branch principal `main`. O remoto
chamado `private` continua sendo o destino autorizado de push, mesmo após a
mudança de visibilidade. O backup e os dados pessoais permanecem privados.
O remoto `origin` aponta ao projeto do irmão: **não publicar alterações nele**.
Branches de trabalho usam `codex/`. Conferir `git status` antes de agir.

## Aplicativos e arquitetura real

- **Tonal Hub:** central leve; abre/alternar players em processos próprios no
  Windows, sem inicializar catálogo ou motor de áudio no hub.
- **Tonalify:** Spotify Web API para catálogo/conta e librespot para reprodução.
  Streaming depende de sessão adequada/Premium. Motor não é o Spotify oficial.
- **IndieTonal:** fontes independentes. Audius e acervos públicos Archive/LMA,
  incluindo a coleção Aadam Jacobs; MusicBrainz fornece metadados, não áudio.
  Jamendo exige credencial ativa; OpenSubsonic exige servidor/conta do usuário.
  Integrações autenticadas sem validação devem continuar identificadas como tal.
- Windows: C++20, Qt 6.8.3/QML; FFmpeg/OpenAL Soft no áudio avançado.
- Android: interface e integração Android nativas Java, núcleo C++ por JNI,
  Rust/librespot já existente e AudioTrack na saída. Não é um app inteiramente
  C++, nem usa React, Electron, Chromium ou WebView para esses recursos.
- Text to Tonalify porta as regras de PlaylistSpotify para C++ compartilhado:
  https://github.com/mikerock12/PlaylistSpotify. Reutiliza OAuth existente.

## Recursos implementados e uso

| Área | Comportamento |
|---|---|
| Catálogo Tonalify | Busca de músicas/artistas/álbuns/playlists; páginas de artista/álbum; biblioteca e buscas recentes |
| Reprodução | Player, fila, prévia, favoritos com coração preenchido azul, Shake, Aleatório e Descoberta 2+1 |
| Text to Tonalify | Colar texto, revisar versões e ordem, editar nome/descrição/capa; salvar local antes da cópia opcional privada/pública no Spotify |
| Biblioteca pessoal | SQLite por aparelho/player, favoritos, playlists, histórico, preferências, parâmetros de apresentação e dados estatísticos |
| Estatísticas | Tempo realmente ouvido, escutas qualificadas, faixas distintas, músicas/álbuns/artistas/estilos/dias; barras e detalhes clicáveis; resumos nas listas |
| Repertório | TonalMuse Tiny local, temas de letras e regras editoriais de gêneros, cobertura e abstenção; sem diagnóstico pessoal |
| Letras | LRCLIB/importação TXT/LRC; acompanhamento opcional, alinhamento manual local, exportar ajuste, tradução pt-BR com idioma automático |
| Apresentação | 18 cenários; fontes/cores/tamanhos independentes da letra/tradução, contorno, brilho, neon, piscante, negrito, itálico e sublinhado |
| Áudio | EQ 10 bandas, presets, graves, compressor, limiter, normalização, HRTF; IAMF somente com fonte compatível; perfis de saída no Android |
| Backup | Exportar/importar biblioteca pessoal; backup consistente SQLite/DSP/preferências no PC; pacote privado no Drive sem credenciais |

Na tela cheia de letras: primeiro toque com controles ocultos apenas os
revela. Com os controles visíveis, tocar numa linha alinha a letra e os oculta.
Rolagem não deve sincronizar. Controles se recolhem automaticamente.
Traduzir envia o texto ao serviço Google Tradutor; só a análise temática é
inteiramente local. Falhas temporárias do LRCLIB têm tentativas limitadas.

TonalMuse Tiny v1: classificador linear multilabel C++, pesos int8 de
32.832 bytes, sem runtime de ML/LLM. Treinado com corpus sintético original
PT/EN/ES; sem precisão estabelecida para letras reais. Sugestões editoriais
não são fatos gerados pelo modelo. Ver [documentação](docs/TONAL_MUSE_070.md).

## Descoberta 2+1: contrato atual

[Especificação completa, fórmula e limites](docs/DESCOBERTA_2_MAIS_1.md).

1. Prepara uma fila temporária: duas originais e uma sugestão externa. Não
   edita a playlist salva e não consulta outra música a cada terceiro play.
2. Busca até seis consultas de gênero, com ano de referência ±8 e sem ano;
   até duas páginas de dez por consulta, até 120 candidatos. Prazo Windows
   15 s; Android 6,5 s. Metadados/gêneros podem ser insuficientes.
3. Exclui faixas e nomes normalizados de artistas da seleção, álbum de origem
   em modo álbum, entradas indisponíveis/locais e filtros textuais karaoke/tribute.
   Sugestões não repetem URI nem nome normalizado de artista na mesma fila.
4. Melhor afinidade contra até 12 originais a partir da escolhida, com retorno
   ao início; não contra especificamente as duas anteriores. Gênero comum:
   `3 + interseção/max(tamanhos)`; ano: `max(0,1-diferença/20)`; tema comum: +0,2.
   Rejeita afinidade <1,1. Temas só contam se já analisados localmente, escore ≥0,35.
5. `peso = afinidade × (artistaInédito?8:1) × (faixaInédita?2:1)`.
   Ordena `log(U)/peso` em ordem decrescente, U estritamente entre zero e um.
   Novos artista/faixa têm multiplicador 16; artista conhecido/faixa nova, 2;
   ambos conhecidos, 1. Não são garantias nem probabilidades finais fixas.
6. Histórico é local, eventos com tempo >0, inclusive parcial; não é o histórico
   Spotify completo nem se sincroniza automaticamente entre aparelhos.
7. Semente renovada a cada preparação, repetições possíveis; candidatos vêm de
   páginas limitadas de busca, sem sorteio uniforme de todo o catálogo. Não há
   fator de popularidade, BPM, timbre, tonalidade ou leitura de toda letra nova.
8. Fila final até 500: reserva espaço para originais, portanto 500 originais
   podem impedir qualquer extra. Falta de candidatos permite seguir só originais.
9. Shake é Fisher–Yates visual; Aleatório usa prioridades independentes para
   reprodução. A música explicitamente escolhida permanece primeira.

Núcleo: `src/playback/ListeningMixCore.cpp`. Catálogo/integração:
`src/playback/ListeningMix.cpp` e `android/.../ListeningMix.java`.

## Correções e validação 0.11.1

No PC, a prévia espera a fila atual; consulta parcial Connect pode recuperar
álbum/playlist exatos; mantém artista/álbum/ano; explica seleção insuficiente,
falta de estilos, erro e timeout. Refresh de metadados da mesma música não
cancela a fila; uma troca real de faixa cancela a prévia antiga.

No Android, intenção explícita de tocar governa PCM e recuperação. Pausa/stop
cancelam retomadas pendentes, callbacks tardios não devem sobrepor pausa e
preparações em segundo plano não iniciam uma seleção. Reprodução já iniciada
continua bloqueada/em segundo plano. Retomada externa após pausa com aparelho
bloqueado fica desabilitada por padrão; opção em Áudio permite Bluetooth/tela
bloqueada. Recuperação limitada, incluindo janela de dois minutos.

Validação registrada em [discovery-playback-0111-tests.json](docs/discovery-playback-0111-tests.json):
10 CTest Windows; QML oito fila/seis letras/três playlist; 16 verificações
Android no host e 21 cenários dirigidos no emulador. O primeiro teste amplo
teve timeout de persistência; não declarar toda a suíte ampla aprovada.
Instalador/upgrade e APKs validados. Sem aparelho físico/car Bluetooth conectado.

Commits de produto concluídos: PRs [7](https://github.com/mikerock12/tonal-hub/pull/7)
e [8](https://github.com/mikerock12/tonal-hub/pull/8), ambos merged com CI verde.
Merge de produto: `54babcf4adcda7ceb8a25dd9648527cdbe1f13fd`. Novos commits
documentais devem ser consultados no Git; não substituir a evidência histórica
dos binários pelo HEAD documental.

## Benchmarks: o que já foi medido

[Índice consolidado](docs/BENCHMARKS.md) e [relatório completo 0.8](docs/BENCHMARK_080.md).

| Execução | Resultado e escopo |
|---|---|
| Android 0.1, 15/10 | Sem login: 16,5 vs 158,9 MiB PSS em primeiro plano; sem comparação autenticada |
| Android 0.3 | Streaming Tonalify: Flat 67,1 MiB/3,97%; EQ+graves 69,1/4,47%; +HRTF 74,5/6,05%; sem equivalente Spotify |
| Android 0.7 | Áudio local 48,4 MiB/4,1%; com apresentação 55,6/15,0%; janelas exploratórias de oito segundos |
| Windows 0.8, 17/10 | Mesma faixa tocando: Tonalify 122,55 MiB USS/0,50%; Spotify 540,53 MiB/2,87%; RAM 77,33% menor nessa amostra |
| Android 0.8, 17/10 | Sem login: 16,99 vs 154,78 MiB PSS; streaming Tonalify separado 72,59 MiB/5,23%; sem streaming Spotify equivalente |
| Windows 0.12, 19–20/10 | Minimizado, mesma faixa: 110,30 vs 496,83 MiB USS; CPU 0,77% vs 0,67%; 77,80% menos RAM nessa amostra, sem vantagem consistente de CPU |
| Android 0.12, 19–20/10 | Sem login, com Hub: 31,49 vs 156,84 MiB PSS na tela inicial; CPU 0,11% vs 1,20%; sem streaming oficial autenticado equivalente |
| Android 0.12, suplemento | Streaming Tonalify de teste sem Hub: 72,73 MiB PSS/4,69%, zero novos underruns; variante depurável, sem equivalente Spotify autenticado |

CPU 100% corresponde a um núcleo. USS e PSS não são intercambiáveis.
Coleta 0.12 em [docs/BENCHMARK_0120.md](docs/BENCHMARK_0120.md), com CSV/JSON e gráficos.
Sem conclusão de vantagem em streaming Android,
bateria, fidelidade superior ou latência/estabilidade Bluetooth física.

## Artefatos e restauração

- Windows: `out/release-local/Tonal-Hub-0.11.1.0-Windows-x64-Setup.exe`.
- POCO X7 Pro ARM64: `out/android/Tonal-Android-0.11.1-arm64-v8a.apk`.
- Universal ARM64+x86_64: `out/android/Tonal-Android-0.11.1-local.apk`.
- Versão Android 0.11.1-local, versionCode 13. Atualizar por cima preserva dados;
  desinstalar pode removê-los. Exportar backup antes. Backup não é sincronização.
- Drive privado: https://drive.google.com/drive/folders/1sNjL35fdHzoLY8QcqtBX2XF4YQJbeKlL.
  Contém instalador/APKs, fontes, histórico Git, fontes de áudio correspondentes,
  dados pessoais disponíveis do PC, evidências e guia de restauração.
- Credenciais, Vault, senhas, OTP, keystores, cache de SDK e mídia externa ficam
  fora. Banco do telefone físico precisa de exportação no próprio telefone.
- Windows SQLite/DSP: restaurar conforme manifesto sob `%LOCALAPPDATA%/Tonal`.
  `preferences.json` documenta valores do Registro; copiar o JSON não os aplica.
- Exportação/importação da biblioteca pelo app é o caminho para troca de aparelho.

## Continuidade e cuidados de implementação

Não bloquear callback de áudio com rede, metadados, inferência, I/O de banco ou
animações. Não mudar volume do carro/global para compensar diferenças. DSP não
controla o codec Bluetooth; Android e receptor o negociam. Buffer/cache temporário
não equivale a downloads offline garantidos. Testar recuperação sem ignorar pausa.

Manter PC e Android coerentes em recursos; atualizar os instaláveis quando houver
mudança de produto. Documentação não exige rebuild. Para entregas autorizadas,
concluir commit/push no fork, PR/CI/merge e backup verificado no Drive. Nunca
declarar CI verde, upload, teste físico ou benchmark sem evidência do resultado.

Guia didático com capturas e origem/versão: [GUIA_VISUAL.md](docs/GUIA_VISUAL.md).
Capturas históricas/testes não devem ser apresentadas como a sessão atual.

Incidente Codex, distinto do app: capacidade do modelo reportada em
https://github.com/openai/codex/issues/54283#issuecomment-6257960326.
Não reenviar nem atribuir automaticamente à cota do usuário.

## Publicação e perfil

Em 19/10/2026, o usuário autorizou tornar este fork público e adicioná-lo aos
projetos em destaque do perfil mikerock12. A revisão dos 39 commits/1.060 blobs
locais anteriores à mudança encontrou apenas seis falsos positivos de teste/código,
sem credenciais confirmadas. Isso é uma revisão heurística com inspeção manual,
não uma garantia absoluta de ausência de segredos. Novos commits devem manter
a separação entre fontes públicas e backup pessoal privado.
O perfil tem um README no repositório mikerock12/mikerock12 com a seção
Projetos em destaque; preservar os projetos existentes ao acrescentar o Tonal Hub.

## Entrega 0.12.0 — Descoberta independente e letras

As descobertas aceitas pertencem à fila; Shake/Aleatório as preservam sem nova
consulta de catálogo. Desligar Descoberta remove as próximas externas na prévia;
Aplicar confirma. A faixa atual permanece. O estado acompanha a fila ao reabrir.
Cache efêmero por seleção permite reaplicar os modos de uma mesma coleção.

DiscoveryLyrics busca letras LRCLIB em segundo plano (12 referências/120 candidatas),
um pedido por vez, intervalo 1,25 s, prazo 6 s, resposta 256 KiB, cache de até
2.000 escores com expiração. Não guarda as letras nem cria escutas; não altera
a fila confirmada. Opt-out na Fila, cancelamento e espera de serviço preservada
entre seleções. TonalMuse usa até 12 mil caracteres. Sem extração acústica
de BPM/timbre/tonalidade. A entrega de produto não teve nova coleta CPU/RAM;
o benchmark posterior de 19–20/10 está documentado acima. Detalhes e testes:
[DISCOVERY_ENRICHMENT_0120.md](docs/DISCOVERY_ENRICHMENT_0120.md).

Validação 0.12.0: 10 CTest Windows, 5 portáteis, QML 9/6/3, Android 21 de serviço
e 24 JNI/cache; teste da fila confirmou Shake/Aleatório/reabertura/desativação.
Upgrade Windows preservou dados e APKs mantêm identidade/assinatura (código 14).
Tentativas interrompidas, limitações e hashes constam no relatório JSON.
Backup privado 0.12: https://drive.google.com/drive/folders/15bxn_XcZianWzzp9E5GdYI8deVqm1fy5.
Pasta privada da atualização de benchmark:
https://drive.google.com/drive/folders/1e3ii--ACPMW4hH97EGIEVxf4pbdc6bF_.

## Entrega 0.13.0 — Temas, seek e fila sem recarregar

Seis temas (Tonal Azul, Aurora, Pôr do sol, Neon, Oceano, Grafite suave) com
os mesmos nomes no PC e no Android, incluindo barra de progresso e marcador.
Catálogo único `resources/themes.json`, copiado para os assets Android e
verificado por `tests/themes/check_themes.py` (cópia idêntica, tokens,
contraste AA). PC: `ThemeCatalog` (C++) exposto como `App.theme`; `Theme.qml`
lê o tema ativo; escolha em `appearance/theme`. Android: `AppTheme` aplica as
cores em `Ui` e reconstrói as views no lugar, sem recriar a Activity nem tocar
no motor/fila; escolha em `files/theme.txt`. Tonal Hub e IndieTonal no PC
mantêm o visual atual; cenários de letras são independentes.

Aplicar fila: o Android usa `requeue|…`; o librespot embarcado ganhou
`keep_playing_track`, que troca só a ordem seguinte quando a faixa atual
continua a mesma. Recuperação continua usando `restore`. O PC (librespot
oficial via Web API) reenvia a faixa com a posição atual mais a latência medida.
Seek no PC: um pedido ao soltar, coalescido em 60 ms, sem flush antecipado;
respostas remotas a mais de 1,5 s da posição pedida são ignoradas por 3 s.
No Android, relógio ancorado no pedido e nos eventos `Seeked/PositionChanged`.

Validação 0.13.0 em [temas-seek-fila-0130-tests.json](docs/temas-seek-fila-0130-tests.json)
e [TEMAS_SEEK_FILA_0130.md](docs/TEMAS_SEEK_FILA_0130.md). Sem streaming real
nem aparelho físico nesta sessão; sem novo benchmark.
Instaláveis: `Tonal-Hub-0.13.0.0-Windows-x64-Setup.exe`,
`Tonal-Android-0.13.0-arm64-v8a.apk` e `-local.apk` (versionCode 15).
Backup privado 0.13: https://drive.google.com/drive/folders/1BR5bH6HQxCGUKrB0YAAMXTzp0ZQ0JBiI.

## Entrega 0.13.1 — Repetição e modos da fila

PC: Shake/Aleatório/Descoberta junto da barra (inferior e página da música)
aplicam direto pela `ListeningMix::applyModes`, a partir da faixa que toca; a
janela Fila mantém prévia + Aplicar. O Player guarda a fila do mix
(`setOrderedQueue`) para o painel Fila e a encerra numa seleção comum
(`selectionReplaced`). Na coleção que toca, os modos também valem na hora.
Repetição: o librespot a zera a cada carga; o Player guarda a escolha e a
reaplica (`reapplyRepeat`), ignora GET antigo por 3 s e reverte com aviso se
o Spotify recusar. Pular desliga só a repetição de uma faixa.
Android: `RepeatMode` + `NativeBridge` reaplicam `repeat:*`/`repeat-track:*`
após cada seleção ou recuperação; botão Repetir na página da música, salvo em
`settings/repeatMode`. Detalhes: [REPETICAO_MODOS_0131.md](docs/REPETICAO_MODOS_0131.md).
Sem execução com Spotify real nesta sessão (permissão negada ao teste ao vivo).
Instaláveis 0.13.1 (versionCode 16) e backup privado:
https://drive.google.com/drive/folders/12L0IbCaTwURRIcOoHaQMLcgVYnP3nMcV.

## Entrega 0.13.2 — Notificação com capa e ícone no tema

PlaybackService publica na MediaSession título, artista, álbum, duração e capa
da música atual (MusicStore.current), com `Artwork.fetch` fora da thread
principal e o mesmo cache de capas; posição real e `onSeekTo` (Spotify).
IndiePlaybackService ganhou a capa. Ícone: activity-alias `HubIcon<Tema>` por
tema (só o escolhido ativo; `AppTheme.applyLauncherIcon`, DONT_KILL_APP),
desenhos gerados por `packaging/generate-theme-icons.py`; notificação colorida
com o destaque; no PC, `App::themedIcon` define o ícone da janela/barra.
Detalhes: [NOTIFICACAO_ICONE_0132.md](docs/NOTIFICACAO_ICONE_0132.md).
Instaláveis 0.13.2 (versionCode 17) e backup privado:
https://drive.google.com/drive/folders/1nW93Tq55vdBJcCv2pGtYjJNUgHvrSl99.

## Entrega 0.13.3 — Tema sem fechar o app

Tonalify e IndieTonal têm `taskAffinity` próprio e são abertos pelo Hub com
`NEW_TASK`; desativar o alias de ícone só recria a tarefa do Hub. Voltar no
Tonalify abre o Hub. O ícone é ajustado só ao escolher o tema, nunca ao abrir
o Hub. Teste: `tests/android/theme_keep_open_smoke.py` (reproduziu na 0.13.2).
Instaláveis 0.13.3 (versionCode 18) e backup privado:
https://drive.google.com/drive/folders/1QgE4Ja6iKKczifxhrirB-Dx9AJ3fTTqZ.

## Entrega 0.14.0 — Música, letra, artista e compartilhar

Página com três seções ajustadas à área disponível e navegação vertical com
encaixe; rolagem interna da letra preservada. Compartilhamento congela a faixa
escolhida, usa link Spotify canônico e cartão 600×1066, cores e três estilos.
Android abre seletor nativo, provider privado/read-only para cache PNG;
Windows copia link e salva PNG. Sem envio automático ou acesso a contatos.

Artista: fatos estruturados MusicBrainz, identificação única ou pelos créditos
do álbum; abstenção para homônimos. Sugestões editoriais por gênero/artista,
identificadas na tela. Consulta sob demanda, cache limitado e throttle comum
MusicBrainz. Não há LLM, inferência de biografia nem trabalho no callback PCM.
Setlist.fm Android usa chave própria criptografada, até cinco páginas de shows,
seleção/reprises/covers e revisão no Text to Tonalify (C++ compartilhado) antes
de salvar local e optar pela cópia Spotify. Windows mantém seu assistente.

Detalhes: [SONG_PAGES_SHARE_SETLISTS_0140.md](docs/SONG_PAGES_SHARE_SETLISTS_0140.md).
Testes e limites: `docs/song-pages-0140-tests.json`. Sem novo benchmark;
sem teste físico. Automação Windows recebeu GetCursorPos/acesso negado;
conferência por componentes Qt renderizados e AVD dedicada, sem chamar isso
validação manual da janela nativa. APKs versionCode 19, mesma identidade.

Validação 0.14: CTest Windows 10; QML 17/6/3; temas 183; política Java 40;
Android 18 verificações nativas e 10 cenários de interface na AVD. MusicBrainz
consultado ao vivo no C++ para Veruca Salt e Nirvana. Backups privados desta
entrega: https://drive.google.com/drive/folders/1iztlSwSWiDcCk5A6Wd1XIBHlJRGzEae4.

Instaláveis finais 0.14.0 verificados: Windows Setup com os três programas
abertos em smoke offscreen usando o runtime do pacote; APKs de produção com
mesma assinatura 0.13.3, versionCode 19, bibliotecas de áudio nativas idênticas.
Upgrade e abertura do APK universal conferidos na AVD. Código dos binários:
`8e2ce30d432b45dc6cb308b56906cddafc18e3bd`; atualizações documentais posteriores
não representam nova compilação. A instalação interativa Windows não foi testada.


## Correção Windows 0.14.1 — Volume

Volume: throttle de 150 ms enquanto arrasta, um PUT por rota em voo e apenas
o último valor pendente. Polls anteriores à intenção/ACK não alteram o volume;
guarda adicional de 3 s após confirmação. Trocar dispositivo, sair da sessão
ou entrar em arquivo local cancela a rota anterior. Retry obsoleto recebe
cancelamento local 499 opt-in e libera o slot; demais chamadas mantêm contrato.
Falha atual é mostrada e libera reconciliação. Persistência agrupada, fora do
callback de áudio. Master do Spotify continua uma única vez no librespot.
Roda: 2 pontos/120 unidades; deltas pequenos acumulados, horizontal/zero ignorados.
Extremos 0/100 e mudo/restaurar preservados. Percentual na barra do PC.
Ver docs/VOLUME_WINDOWS_0141.md e docs/volume-windows-0141-tests.json.
Android sem alteração/rebuild; permanecem os APKs 0.14.0 e suas evidências.

Validação focada: 10 cenários C++ de volume e QML 20/20; três runtimes do
pacote aprovados em offscreen. Primeira suíte CTest 7/10; repetição dos três
falhos aprovou UI, mas recuperação/integração de áudio continuaram com falha
ou timeout enquanto outra AVD/Java rodavam. Causa não estabelecida; não
chamar a suíte ampla de aprovada nem desativar/afrouxar testes. Instalador
0.14.1 gerado; instalação interativa/medição acústica não realizadas.
Backup privado: https://drive.google.com/drive/folders/1X5iQCZHdaGoflbjW2B9H4h_XEAtcSqqb.


Validação complementar 0.14.1 em 24/10: nova suíte CTest completa **10/10**,
zero falhas, 58,04 s, incluindo recuperação de processos, integração e UI de
áudio. A AVD cuja parada foi autorizada já não estava ativa; outra AVD e os
processos Java foram preservados. Sem mudanças de produto ou limites de teste
entre as tentativas; não atribuir causa definitiva às falhas anteriores.
As duas primeiras execuções permanecem no histórico do relatório JSON.
Binários mantêm código `d4c812d9cda8b66a1f40ccecd0c46aaddb3f5192` e hash
original; este complemento documental não recompila EXE/APK nem é benchmark.

## Ambiente Git local em 24/10/2026

A instalação do Git do sistema estava sem o helper HTTPS. Para concluir a
entrega, foi usada uma cópia portátil oficial, sem mudar a instalação global:
`out/tools/git-repair/mingit/cmd/git.exe` (MinGit 2.56.0.3, Git for Windows).
ZIP oficial verificado por SHA-256
`2e5619966e588fde5f8122c5557cad50c0fbafcaed736689f40ec1dfb1d78ea7`.
Operações de rede usam temporariamente o helper do GitHub CLI já autenticado;
nenhuma credencial foi exportada ou salva no workspace. Push continua só para
`private`. Essa ferramenta local não faz parte do instalador do player.


## Ferramentas adicionais — preferência de relatório (25/10/2026)

Informar no relatório final quais aplicativos/ferramentas extras foram instalados
ou baixados no PC e o motivo. Inclui ferramentas portáteis. O Nightly Private
Browsing foi instalado por outro projeto para testes de navegador; sua permanência
foi aceita pelo usuário. Nesta entrega do Tonal, o MinGit portátil foi necessário
porque a instalação Git do sistema não tinha o helper HTTPS. Não mudou o Git global.


## Leitor 0.15.1 em desenvolvimento (25/10/2026)

O usuário rejeitou o resumo vazio da 0.15.0 e autorizou explicitamente priorizar
a qualidade com um modelo opcional de cerca de 1,2 GiB, carregado só durante
pausa e descarregado ao terminar. Candidato: Qwen3.5 2B Q4_K_M, quantização
Unsloth, Apache 2.0, runtime C++ llama.cpp existente. Não houve treino pelo Tonal.
Leituras por faixa, síntese, guardas de formato e cache v4 estão em validação.
Não confundir compilação ou quantidade de letras com qualidade semântica.
A nova solicitação de Jam Spotify com aprovação de participantes e avisos leves
de fila faz parte da sequência de trabalho. A API pública não cobre sessões;
a investigação do protocolo nativo está em docs/JAM_RESEARCH.md.

Jam: o usuário dispensou aprovação se indisponível. Priorizar avisos de entrada
e das músicas adicionadas/alteradas, com pessoa identificada só se houver dado
real. Sala de espera própria/servidor extra não são necessários para esse escopo.

## Validação local 0.15.1 — 25/10/2026

Atualizar letra incluído nos controles de tela cheia Windows/Android, com busca
explícita que ignora o cache. Contraste corrigido no painel Windows. Início usa
álbuns realmente ouvidos; página da música sem Agora/Biblioteca/Letras/X no topo,
casa para o início e Voltar Android conserva a rota anterior. Próxima/última na
fila preservam pausa e ocorrências. EQ ativa ao mover bandas; HRTF para caixas
é opção experimental explícita, sem crosstalk/correção de sala.

Jam experimental implementado em Rust compartilhado + C++/QML e Java. HTTP fora
do loop de comandos Spirc; transferências que retêm a faixa conservam decoder e
pausa. Cache de fila alinha ocorrências, conserva marcadores de Descoberta e
cauda conhecida; não atribui autoria sem dado. Sem teste com amigos reais.

Leitor v4 rejeita a frase genérica da 0.15.0 e mostra por-faixa/cobertura. Qwen3.5
2B pré-treinado autorizado, opcional; roda só durante pausa explícita. No lote
real obtido, 1/4 leituras passou, duas inconclusivas e uma pendente em 90 s.
Não tratar isso como qualidade semântica resolvida ou modelo treinado no Tonal.

CTest Windows 10, complementar 7, QML 23/6, Java três variantes, política 43,
Android 35 cenários instrumentados + 13 UI e suíte digital de áudio aprovada.
Ver docs/release-0151-tests.json e docs/LOCAL_STORIES_QUALITY_0151.md.
Backup privado 0.15.1 preparado em 10OdK5GvZoO_7RinWatT8eHzwS2ITDgh6;
pacotes e hashes em docs/artifacts-0151.json. O CI do produto d2bc7cb passou
no run 40253559819. O estado final do merge e dos checks está no PR #19.
O manifesto privado do backup registra uploads e verificações; não inclui
credenciais, pesos opcionais nem dados do telefone físico.

## Publicação 0.15.6 — 30/10/2026

Release v0.15.6 publicada com APKs ARM64 e universal assinados, instalador e ZIP Windows e SHA256SUMS.txt. Código integrado em a133e12f1df279bbf591e0be90f079823b391a4d; a árvore é a mesma testada no CI e a pasta Android coincide com o merge 17ca481 dos APKs. Usuário relatou teste Android físico. CI geral 40996835088 e Windows 40996835093 passaram; no Windows, 10 grupos, instalação isolada, inicialização, reinstalação preservando arquivo e desinstalação. QML de demonstração usou dados sintéticos; sem teste acústico ou streaming autenticado Windows. FFmpeg fixado recuperado de cópia privada do usuário e conferido por SHA-256; fornecedor retornava 404. Workflow temporário específico da release removido após publicação. Responsável: Codex.

## Natal, seek e início de faixa 0.15.9 — 04/11/2026

Pedido do usuário: fios mais reais passando pela frente e por trás da capa, seek que acende conforme a estrela passa, Papai Noel com renas, brinquedos e árvore em loop perfeito no canto da capa, sem comprometer a música, e investigar um apito no início de músicas ouvido no carro. O usuário restringiu depois a animação à página da música.

Fio, soquetes e sombras são pré-renderizados; em execução mudam só as opacidades das lâmpadas. O clipe dele era opaco, com xadrez gravado, câmera à deriva e sem loop: foi recortado, estabilizado e fechado em 81 quadros. Medição por partes mostrou que o custo vinha de relógios separados, não do Papai Noel nem das lâmpadas: relógio único aplicado. Na AVD o Natal segue bem mais caro que um tema comum, com 0 underruns; não é medição de aparelho.

Apito: no Android a troca de faixa pausava sem descartar a fila, e 74 ms da música anterior tocavam antes da nova; o Windows já descartava. Corrigido, sobra medida em 0. Não foi possível confirmar no carro que era esse o som. Detalhes em docs/NATAL_PLAYER_0159.md e docs/release-0159-tests.json.

Publicação 0.15.9: PR34 mesclado em ab75378e34bdeb29c4d09f35951404c6b1a8acbc, release v0.15.9 com APKs, instalador, ZIP e SHA256SUMS. Portal PR45 em d098c78, Worker bd47e92f, downloads ao vivo redirecionando para a v0.15.9. Backup privado em https://drive.google.com/drive/folders/1rPWbcrsvQ0WYOJtb9HKGkeEMxsREokSl. Responsável: Claude.

## Correções 0.15.10 — 04/11/2026

O usuário relatou que as animações paravam ao trocar de música no Android, que a seek do Natal passava da janela no Windows e que não via o Papai Noel lá. A primeira era defeito da proteção de áudio da 0.15.9, reproduzido com falta real de áudio depois do pulo. A segunda vinha da altura da barra. A terceira, de o painel Tocando agora não ter recebido a cena. Correções em docs/NATAL_PLAYER_0159.md; sem teste físico nem Spotify real.

Publicação 0.15.10: PR36 mesclado em e56f127217a757f4fab304a08209eb1e9298468f, release v0.15.10. Portal PR47 em 0cf5b3f, Worker 8b3cf6eb, downloads ao vivo na v0.15.10 e APK baixado pelo site com hash igual ao validado. Backup privado em https://drive.google.com/drive/folders/1YGceS2ZdSVEYzUj2LLSpHt8XFarnFUzV. Responsável: Claude.

## Entrega 0.15.11 — 04/11/2026

App PR38/merge 2383f6e1c510b525d752da540cd63c0b7ad7b98a, código de produto faff12a; release https://github.com/mikerock12/tonal-hub/releases/tag/v0.15.11.
CI principal e regressão visual Android aprovados. CTest 11/11, QML 29, Java 13,
portátil Windows e APKs assinados/alinhados conferidos. Portal PR50/merge
97f7c7e514fc4dc03702270db0186fe2e6c0a954, Worker 369bd845-9e13-4b6a-8439-f69df3fa730b; verify local 60/60,
build/dry-run e produção conferidos. Backups privados preservam fontes, histórico,
pacotes e dados permitidos do PC; o portátil está em duas partes verificadas
por limite de upload do Drive. Sem Spotify autenticado/aparelho físico,
instalação interativa Windows, acústica ou benchmark novo. Commits documentais
posteriores não significam rebuild dos binários. Evidências em
docs/release-01511-tests.json e docs/artifacts-01511.json.

## Entrega 0.15.12 — 04/11/2026

Corrige a regressão da espera global da 0.15.11. Código de produto aa6d87ab435fccddc60a3c8fd42723c82903fc27;
PR40/merge 764866d3b6232c3cff3742dd40792265d6423ac4, release v0.15.12. CI principal
41918415044 e visual 41918414926 aprovados. CTest 11/11 (94,05 s), QML 31, Java 20,
três variantes Android; portátil Windows três inicializações e 1.448 arquivos/CRC.
APKs code32, certificado anterior, v2 e 16 KiB conferidos. Leitura Spotify real:
álbum/faixas e playlist/itens HTTP200; discografia bloqueada localmente sem
novo pedido. Isso não é streaming, teste físico ou benchmark. Portal PR52/merge
d0f2a1e6619f8c46320d80603153baa4c491af83, Worker 901de0e5-f40a-421e-9230-93de865204a2; verify60/60,
build/dry-run e produção/API/hashes/redirects/privado401 conferidos. Backup
privado mantém fontes, histórico, pacotes, dados permitidos do PC, portal e clipe
original; portátil em partes verificadas pelo limite do Drive. Commits documentais
posteriores não significam rebuild. Evidências: docs/artifacts-01512.json e
docs/release-01512-tests.json. Nenhuma ferramenta adicional instalada/baixada no PC.

## Descoberta 0.15.13 — 07/11/2026

O usuário relatou que a Descoberta 2+1 quase sempre dizia não haver sugestões e pediu para saber qual atualização a quebrou. O código da Descoberta Android estava igual desde 19/10. Medição real: o Spotify deixou de enviar o campo `genres` para artistas, e sem gênero da âncora o Android não fazia nenhuma busca; no print a âncora era The Muffs, fora das regras editoriais, ao lado de artistas conhecidos. O Windows já tinha defesa parcial que nunca foi levada ao Android. Correção nas duas plataformas com vizinhas da seleção e MusicBrainz sob demanda.

Publicação 0.15.13: PR42 mesclado em 8d8308e7be5c85cd3ccd69da007fbd7fab293dfe, release v0.15.13. Portal PR58 em 313864a, Worker a7b5ab3c; `.exe` e `.apk` baixados pelo site com hash igual ao validado. Backup privado na pasta Tonal do Drive. Responsável: Claude.


## Biblioteca pessoal V4 — 0.18.4

A remoção do teto de 3.000 faixas e do bloqueio de 7 MiB na importação usa gravações SQLite incrementais, páginas de 100 e busca local. O esquema 3 preserva as linhas anteriores e compartilha capas idênticas conforme as playlists são gravadas. O formato de backup v2 usa streaming, contagens e SHA-256, com restauração transacional entre Android e Windows para o mesmo player. O leitor legado e a confirmação local dos rascunhos continuam. Ver [contrato e rollback](docs/PERSONAL_LIBRARY_V4_0184.md).


## Publicação da biblioteca V4 e do resumo do repertório

A release [v0.18.4](https://github.com/mikerock12/tonal-hub/releases/tag/v0.18.4) foi publicada a partir do PR80 e merge `e9ec4d8`. O resumo consulta até oito faixas do período em operação independente dos rankings e mostra andamento, resultado, ausência de escutas ou falha. O clique real foi validado na AVD.

A matriz sintética chegou a 100.000 faixas nos dois sistemas e fez a restauração cruzada. A AVD também abriu, paginou e buscou em uma base isolada com 30.000 faixas. O CTest Windows passou em 12/13 na suíte e o teste de áudio passou na repetição isolada. Teste Ohio 188 + 12 sintético. O telefone físico e o rascunho real permanecem pendentes.

Portal PR96/97, Worker `8e402eb0`, downloads e hashes em produção conferidos. Backup privado com 59 arquivos, 356.019.837 bytes, somente proprietário. Os binários correspondem ao código de produto `9a60f2a`. [Resultados](docs/release-0184-tests.json) e [artefatos](docs/artifacts-0184.json).

## Text to Tonalify V4.1 — 0.18.5

A busca rápida consulta a faixa e confirma o cadastro do artista quando há
uma correspondência possível. Pendências podem ser investigadas em lotes
agrupados por artista ou em uma busca profunda sob demanda. O importador
mostra as consultas efetivas e mantém a lista completa após salvar um recorte.
Android e Windows guardam o bloqueio HTTP 429 entre sessões e apresentam a
duração em horas, minutos, segundos e dias. [Contrato e limites](docs/TEXT_SPOTIFY_QUOTAS_0185.md).

## Backup no Google Drive e playlists — 0.21.0 (03/12/2026)

O backup no Google Drive funciona como o do WhatsApp, com um arquivo por aparelho na pasta
oculta do app (`drive.appdata`). A pessoa digita o e-mail e confirma na tela do Google. Windows
usa OAuth com PKCE e loopback; o Android usa o Google Play services. A mescla em C++ compartilhado
une escutas, favoritas, playlists e preferências; exclusões só viajam como lápide de uma ação do
usuário. Antes de restaurar, o app grava `antes-da-sincronizacao.tonal-backup`. Ver
[desenho](docs/GOOGLE_DRIVE_SYNC_DESIGN.md).

Playlists: o campo `public` da Web API significa só "no perfil"; a privacidade do app do Spotify
não é acessível pela API, então o menu passou a dizer "Ocultar/Mostrar no perfil" e ganhou
"Privacidade no app do Spotify…". A edição limpa nome/descrição no núcleo C++ e tenta de novo só
com o nome após HTTP 400. Ver [correções](docs/DRIVE_BACKUP_PLAYLIST_DETAILS_0210.md).

Entrega 0.21.0: PR #89 (merge `fba2d8c`), release v0.21.0, portal PR #109 com a seção de privacidade do
backup no Google Drive e backup privado no Drive. Registro em [docs/artifacts-0210.json](docs/artifacts-0210.json).

## Natal vermelho e dourado, ícone com gorro e perfil das playlists — 0.21.2 (04/12/2026)

Windows e Android em 0.21.2 (versionCode 62).

Correção Windows com a mesma numeração (pedido do usuário): o ícone do tema não aparecia na barra
de tarefas nem nos atalhos, que usam o ícone fixo do `.exe`. `src/ThemeIcon` grava o `.ico` do tema em
`%LOCALAPPDATA%/Tonal/theme-icons` e atualiza só os `.lnk` do usuário que apontam para os programas
desta instalação (Menu Iniciar, Área de Trabalho, `User Pinned`). Tonal Hub segue o tema do Tonalify.
Ver docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md.
- O `public` da Web API só controla perfil e busca, e o Spotify pode ignorá-lo na criação. O
  Text to Tonalify relê, corrige uma vez com `PUT` e informa o valor confirmado. A privacidade
  pelo link (Tornar privada) só existe no app do Spotify; o app oferece **Abrir no Spotify**.
- Tema Natal em vermelho do Papai Noel com dourado. O ícone usa uma imagem fornecida pelo usuário
  (`resources/theme-icons/natal.png`, `iconImage` no catálogo): PNG por densidade no Android e
  ícone da janela no Windows.
- O QueueEditor deixa de gerar aviso de anchors em layout.

Ver [docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md](docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md).

## Janela no estilo do app e menu Backup — 0.21.1 (04/12/2026)

A pedido do usuário, Windows e Android ficam na mesma versão 0.21.1 (versionCode 61). O Android não
muda de comportamento. No Windows:
- Tonalify, IndieTonal e Tonal Hub usam barra de título própria (`WindowTitleBar.qml`) sobre uma
  janela sem moldura que mantém os estilos nativos (`src/WindowFrame.h`): Snap, bordas, sombra e
  maximizar sem cobrir a barra de tarefas.
- `WindowMemory.qml` reabre a janela como foi fechada.
- O backup fica só no submenu **Backup** do menu principal (`BackupActions.qml`).
- O realce dos menus volta a ser legível.

Ver [docs/WINDOW_CHROME_BACKUP_MENU_0211.md](docs/WINDOW_CHROME_BACKUP_MENU_0211.md).

Entrega 0.21.1: PR #91 (merge `8f1a469`), release v0.21.1, portal PR #112 e backup privado no Drive.
Registro em [docs/artifacts-0211.json](docs/artifacts-0211.json).
