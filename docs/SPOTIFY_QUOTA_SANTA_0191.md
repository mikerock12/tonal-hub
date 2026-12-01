# Correção de Quotas Spotify e Papai Noel 3D Multi-Clipes — 0.19.1

Data: **01/12/2026** · Windows `0.19.1` (`0.19.1.0`) · Android `0.19.1` (`versionCode 57`).

## 1. Diagnóstico e correção da indisponibilidade constante na Web API do Spotify (6 h → 11 h)

Os relatos e capturas reais no celular (`Pronto • Spotify Connect: Tonalify Android` + `Quota de consultas do Spotify esgotada. Novas tentativas em 11 h 01 min 31 s.`) mostraram sete causas combinadas — sem burlar o `Retry-After` / HTTP 429 oficial do Spotify:

1. **Polling contínuo em segundo plano de `me/player`**:
   - No Android (`MainActivity`), um ticker rodava a cada `3 s` (~1.200 chamadas/hora) mesmo com o player pausado ou já bloqueado; agora zera o polling em pausa, consulta a cada `30 s`–`60 s` quando em reprodução/transporte ativo (complementado pelos eventos nativos de troca de faixa via `NativeBridge.trackInfoObserver`), ignora polling enquanto a API está em cooldown e atualiza a tela Início localmente ao fechar a página da música.
   - No Windows (`Player.cpp`), os intervalos foram ajustados para `30 s` tocando neste aparelho (`15 s` em dispositivo remoto, `60 s` em pausa e `120 s` inativo) com pausa automática durante bloqueio e retomada automática após vencer o cooldown.
2. **Rajadas repetidas na abertura de Início, Biblioteca, Álbuns e Artistas**:
   - Adicionado `SpotifySessionCache` no Android (LRU persistente em disco de até 64 entradas / 2 MiB, TTL fresco de 5 a 30 min, invalidação automática em mutações e fallback `stale-while-429` de até 7 dias para catálogo/biblioteca já carregados, mantendo `/me/player`, `/me/player/queue`, `/me/player/devices`, `/search` e `/artists/:id/albums` fora do cache fresco), coalescendo requisições GET cacheadas em voo.
   - Cache equivalente com persistência e `stale-while-429` adicionado em `SpotifyApi` no Windows (`m_sessionCache`, `spotify-session-cache.dat`, `m_inFlightGets` apenas para GETs cacheáveis).
   - Removida chamada redundante `/artists/{id}` que buscava gêneros já vazios no Development Mode (`/v1/artists/{id}` deixou de ser consultado apenas para gênero no `MusicMetadata.java` e `App.cpp`); removida duplicata de `me/top/artists` e chamada dupla `albums/{id}/tracks` no Android; paginada a discografia por abas sob demanda; `HomePage.qml` e `LibraryPanel.qml` no Windows limitam rajadas iniciais e oferecem carregamento manual de novas páginas.
3. **Congelamento de relógio após reboot/suspensão e preservação indevida entre Client IDs**:
   - `SpotifyRequestCoordinator` (Android, schema v2 com `bootCount` via `Settings.Global.BOOT_COUNT`) e `SpotifyApi` (Windows, registro volátil `HKLM\HARDWARE` `LastWriteTime` + `GetTickCount64()`) detectam reinicialização do aparelho e descontam corretamente o tempo real decorrido (`floor` monotônico + referência wall-clock segura).
   - A troca de `clientId` do desenvolvedor limpa o cooldown da credencial anterior (`clearForClientChange()` / `clientIdChanged`), enquanto `logout()` comum no mesmo `clientId` continua preservando o bloqueio ativo.
4. **Banner ao vivo e orientação ao usuário**:
   - Exibido banner claro com contagem regressiva até o horário de liberação (`unlockClock()` / `rateLimitMessage`), atalho para **Trocar Client ID** (`Main.qml` / `CatalogScreen.java`) e acesso ao **IndieTonal**, mantendo o motor `librespot` e itens cacheados utilizáveis.

## 2. Arte 3D dedicada para os 7 novos clipes multi-animação do Papai Noel

Além do clipe original [`resources/seasonal/santa.webp`](../resources/seasonal/santa.webp) de 81 quadros (`dance-a`, preservado intacto para compatibilidade e perfis econômicos/estáticos), foram criados **7 novos clipes WebP animados RGBA `384×384`** em [`packaging/generate-santa-clips.py`](../packaging/generate-santa-clips.py), espelhados byte a byte em `android/app/src/main/assets/seasonal/` com manifesto [`resources/seasonal/santa-clips.json`](../resources/seasonal/santa-clips.json):

| Clipe | Poses associadas (`LivingSceneEngine::SantaPose`) | Quadros / Intervalo | Tamanho |
| :--- | :--- | :--- | :--- |
| `santa.webp` | `dance-a` (padrão e perfil eco/static) | 81 q @ 40 ms | 1.886.476 B |
| `santa_idle.webp` | `idle`, `paused`, `buffering` (caneca de chocolate quente + vapor) | 18 q @ 100 ms | 265.386 B |
| `santa_sway.webp` | `sway` (balanço leve estalando os dedos) | 18 q @ 90 ms | 279.220 B |
| `santa_dance_b.webp` | `dance-b` (palmas e passo animado) | 20 q @ 80 ms | 314.454 B |
| `santa_accent.webp` | `accent` (sino dourado nos acentos musicais) | 18 q @ 80 ms | 308.258 B |
| `santa_handoff.webp` | `handoff` (maestro regendo a transição entre faixas) | 18 q @ 90 ms | 273.232 B |
| `santa_skip.webp` | `skip-turn` (giro rápido ao pular/voltar de faixa) | 16 q @ 75 ms | 267.538 B |
| `santa_farewell.webp` | `farewell` (aceno de despedida) | 18 q @ 95 ms | 296.858 B |

- **Integração Windows (`ChristmasSanta.qml`) e Android (`ChristmasStage.java` + `LivingSceneView.java`)**:
  - Alternância automática dirigida pelo estado de `LivingSceneEngine::SantaPose`: histerese mínima de `2.500 ms` para poses ambiente, troca imediata para eventos urgentes (`accent`, `handoff`, `skip-turn`, `farewell`), crossfade suave (~`180–200 ms`, respeitando `reduceMotion`), cache LRU de 3 clipes decodificados fora da UI no Android e retorno para `santa.webp` nos perfis `eco`/`static`.

## 3. Validação executada (01/12/2026)

- **Windows Release CTest (`out/build/release`)**: **16/16 aprovados** (`177,30 s`), incluindo `seasonal_resources` (todos os 8 clipes WebP + manifesto embutido, `0,33 s`), `spotify_recovery` (`20,49 s`, cache de sessão, invalidação em mutações, fallback `stale-while-429`, detecção de reboot e reset só ao trocar `clientId`), `library_v4`, `audio_integration` e todos os smokes de UI.
- **Companion CTest (`out/ci`)**: **12/12 aprovados** (`132,62 s`), após corrigir vínculo `Qt6::Gui` de `TonalPlayerCompileCheck` e injetar `PATH` do Qt no CTest Windows.
- **Suítes QML offscreen**: **63/63 aprovados** (`lyrics` 9/9, `playlist` 6/6, `mix` 37/37, `halloween` 3/3, `christmas` 8/8 com verificação de todos os 7 novos clipes e diferença visual entre poses).
- **Verificações estáticas e Rust**: `check_themes.py` (**8 temas, 358 checagens**, paridade byte a byte de `seasonal/` e `living/`, orçamento ≤ 4,5 MiB), `check_style_lists.py` (PASS), `training/train_muse.py` (PASS, arquivo regenerado revertido), Rust `tonal-jam-transport` **3/3**.
- **Android Java + Gradle + APK**: **5/5 suítes JVM de host** (`PlaybackSafetyChecks` 20.084, `SpotifyCatalogPolicyChecks` 87, `CatalogFormatChecks` 21, `LyricColorChecks` 17, `LivingCoreJavaChecks`), **4/4 variantes Gradle**, `verify_apk.py` e `apksigner` nos dois APKs (alinhamento 16 KiB, `25` assets `seasonal/` com `santa-clips.json`, `17` assets `living/`, 0 segredos, certificado `464ae7cf...`).
- **Pacote portátil e instalador Windows**: `ZIP_CRC_OK` (`1.439` arquivos), smoke isolado em `TonalHub.exe`, `IndieTonal.exe` e `Tonalify.exe` (`exit 0`), instalador Inno Setup `0.19.1.0`.

## 4. Limites honestos

- Sem teste em aparelho físico Android (`POCO X7 Pro`), sem emulador AVD e sem sessão Spotify autenticada ao vivo contra os servidores do Spotify neste ciclo; o comportamento com HTTP 429, cooldown pós-reboot e cache `stale-while-429` foi validado com respostas sintéticas.
- Nenhuma ferramenta ou aplicativo adicional foi instalado ou baixado no PC durante esta tarefa (todo o pipeline de animação em `packaging/generate-santa-clips.py` usa apenas `Python + NumPy + Pillow` já presentes em `out/tools/python`).
