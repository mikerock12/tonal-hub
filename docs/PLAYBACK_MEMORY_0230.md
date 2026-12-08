# Memória de reprodução — Tonal Hub 0.23.0

**Data:** 07/12/2026  
**Versões:** Windows `0.23.0` · Android `0.23.0` (`versionCode 66`)  
**Aplicativos cobertos:** Tonalify e IndieTonal (Windows e Android)

---

## Objetivo

Preservar automaticamente o estado da reprodução ao fechar o aplicativo — última música, posição em milissegundos, playlist/álbum/contexto em execução, fila ativa (até 500 faixas), modo aleatório, repetição e modos do ListeningMix — para que, ao reabrir o Tonalify ou o IndieTonal, o usuário encontre tudo exatamente onde parou e só precise clicar em **Play** para continuar do mesmo ponto.

---

## Regras invariantes do contrato

1. **Nunca inicia reprodução sozinho ao abrir:** o estado restaurado abre sempre **pausado**, respeitando a política de intenção explícita do usuário.
2. **Retomada exata ao clicar em Play:**
   - **Contexto puro** (álbum, playlist ou Músicas Curtidas sem edição/Descoberta): retoma o `context_uri` na faixa e índice exatos com `positionMs`, `shuffle` e `repeat`.
   - **Fila ordenada / editada / Descoberta / pessoal:** retoma a fila completa preservando a faixa atual, o índice exato (inclusive com músicas repetidas), as faixas anteriores/próximas e os marcadores `_mixExternal` e `_queueAdded`.
   - **Faixa local / IndieTonal:** retoma o arquivo local ou stream no segundo salvo (`openFileAt`/`openStreamAt` no Windows; `IndieDecoder.play(url, startPositionMs)` no Android). Se um stream de rede não suportar seek, inicia do começo com aviso discreto.
   - **Perto do fim:** se a posição salva estiver a menos de 1 s do fim de uma faixa (> 5 s), a retomada reinicia a faixa em `0 ms`.
3. **Proteção contra estado vazio/obsoleto:** enquanto a sessão restaurada aguarda o Play, respostas HTTP 204 ou polls remotos pausados não apagam a memória restaurada (`shouldPreserveRestoredState`). Se o Spotify já estiver tocando ao vivo (`is_playing == true`), o estado vivo prevalece.
4. **Interação antes do Play:** antes de clicar em Play, o usuário ainda pode dar seek na barra, trocar para Próxima/Anterior, escolher outra música na fila, editar a fila, alterar Aleatório/Repetição ou iniciar outra seleção.
5. **Fora do callback de áudio:** toda serialização e gravação atômica acontece fora da thread PCM/áudio.
6. **Segurança e privacidade:**
   - Schema v1 (`kPlaybackMemorySchemaVersion = 1`), limite de 2 MiB no JSON e até 500 faixas (`kQueueMaxEntries`).
   - Credenciais, tokens, senhas e URLs de stream autenticadas **nunca** são gravadas em disco: URLs `stream` de provedores `Spotify`, `OpenSubsonic` e `Jamendo` são descartadas pelo núcleo C++ antes de salvar (e reconstruídas na hora do Play a partir do `id` + Keystore/Vault).
   - URLs remotas exigem `https://`, rejeitam `user:pass@` e parâmetros sensíveis (`t`, `s`, `p`, `u`, `password`, `token`, `access_token`, `client_id`, `api_key`, `sig`, `secret`). Caminhos locais rejeitam `..`. URIs internas (`spotify:internal:`, `spotify:web-api`) são descartadas.
   - Arquivos de memória ficam apenas no armazenamento local privado do aparelho (`playback-memory.json` / `indie-playback-memory.json` no Windows; `playback-memory-tonalify.json` / `playback-memory-indie.json` no Android).
   - Logout do Spotify limpa a memória do Tonalify; **Stop** ou troca de conexão limpa a memória do IndieTonal.

---

## Arquitetura implementada

### Núcleo C++20 compartilhado (sem dependência de Qt ou Android)
- `src/playback/PlaybackMemory.hpp` e `src/playback/PlaybackMemory.cpp` (reaproveitando `src/sync/SyncJson.hpp` e `src/playback/QueueLimit.hpp`).
- Funções compartilhadas: `parsePlaybackMemory`, `serializePlaybackMemory`, `sanitizePlaybackMemory`, `buildResumePlan`, `androidRestoreCommand`, `shouldPreserveRestoredState`.

### Windows (Qt 6.8 / C++20 / librespot)
- `src/playback/PlaybackMemoryStore.{h,cpp}`: gravação atômica com `QSaveFile`, leitura e conversão de metadados.
- `packaging/librespot-queue-stdin.rs`: protocolo `tonal-queue-ready-v3` com comandos `playqueue_at|<pos>|<index>|<repeat>|<uris>` e `playcontext_at|<pos>|<shuffle>|<repeat>|<offset_kind>|<offset_value>|<context_uri>`, preservando os comandos anteriores.
- `src/LibrespotProcess.{h,cpp}`, `src/Player.{h,cpp}`, `src/playback/ListeningMix.{hpp,cpp}`, `src/App.cpp`, `qml/pages/CollectionPage.qml`, `qml/panels/RightPanel.qml`: captura periódica (10 s tocando), em pausa/seek/troca de faixa/edição da fila e no encerramento (`~App()`), restauração pausada na abertura, espera pelo motor quando ainda iniciando (`Starting`) e fallback pela Web API quando tocando em dispositivo remoto.
- `src/audio/AudioEngine.{hpp,cpp}`, `src/indie/main.cpp`, `qml/indie/IndieMain.qml`: `openFileAt`/`openStreamAt`, gravação periódica (5 s tocando), em pausa/seek/troca e fechamento da janela (`onClosing`), retomada pausada na abertura e limpeza no Stop.

### Android (Java 17 / JNI / Rust)
- `android/muse/PlaybackMemoryJni.cpp` (compilado em `libtonal_muse.so` para `arm64-v8a` e `x86_64`) + `PlaybackMemoryNative.java` + `PlaybackMemory.java`.
- `android/native/src/lib.rs`: `restore|<pos>|<track>|queue|<index>|<uris>` agora usa `PlayingTrack::Index(index)` quando `tracks[index]` corresponde à faixa, preservando toda a fila e ocorrências repetidas.
- `MainActivity.java`, `PlaybackService.java`, `CatalogScreen.java`, `MusicPanel.java`: gravação fora da thread de áudio (trocas, pausa, 10 s tocando em primeiro ou segundo plano, `onStop`/`onDestroy`), restauração pausada no `onCreate` (exceto fixtures de teste), retomada no Play pelo miniplayer ou `MusicPanel`, limpeza no logout.
- `IndieDecoder.java`, `IndiePlaybackService.java`, `IndieActivity.java`: `play(url, startPositionMs)` com `MediaExtractor.seekTo(..., SEEK_TO_CLOSEST_SYNC)`, persistência da fila/índice/posição/contexto do IndieTonal e retomada pausada na abertura.

---

## Limites e o que não foi medido ao vivo

- A entrega foi validada com compilação real Windows (`0.23.0`) e Android (`0.23.0`, `versionCode 66`), testes unitários e de integração C++/Qt/Rust/Java, pacote portátil Windows verificado isoladamente, APKs verificados (16 KiB, certificado, `aapt2`) e execução na AVD `Tonal_Local_20261015` (`tonal_playback_memory_checks` nativo x86_64 e `DebugTrackChecks` via JNI real).
- **Não foi executado** teste ao vivo com conta autenticada do Spotify (Windows ou Android), servidor OpenSubsonic real ou aparelho físico Android nesta entrega.
- Streams HTTP que não suportam busca aleatória (ex.: transmissões contínuas) iniciam do começo ao retomar.

## Correção 0.23.1

A fila restaurada deixava de responder porque uma janela parcial do Spotify passava a valer no lugar da fila aceita pela memória. A correção está em [PLAYBACK_QUEUE_0231.md](PLAYBACK_QUEUE_0231.md). A pausa ao abrir o app permanece.
