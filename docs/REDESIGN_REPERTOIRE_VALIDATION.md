# Living Sound 3D, Repertório V2, Transições e Fontes Alternativas de Letras — 0.19.0

Data de validação: **01/12/2026** · Windows `0.19.0` (`0.19.0.0`) · Android `0.19.0` (`versionCode 56`).

## Resumo das entregas

1. **Living Sound 3D em todos os 8 temas e 18 cenários de letras (`TH-FX-001`, `TH-FX-002`, `TH-FX-003`, `TH-UX-002`, `TH-UX-003`)**:
   - Cenários atmosféricos 3D originais sem texto e sem rostos em WebP em `resources/living/` (espelhados byte a byte em `android/app/src/main/assets/living/`, 16 arquivos WebP + `manifest.json`, 402,8 KiB no total) cobrindo os 8 temas (`tonal`, `aurora`, `solar`, `neon`, `oceano`, `grafite`, `halloween`, `natal`) e o palco de letras de Natal (`lyrics_natal_scene.webp`).
   - Motor C++20 compartilhado (`src/visual/LivingSceneEngine.hpp/.cpp`, Windows Qt/QML e Android JNI `libtonal_muse.so`): pool fixo de 300 partículas (zero alocações por quadro), 3 planos de profundidade, campo de vento passivo por ponteiro/toque (sem capturar cliques, seek ou rolagem), todos os 8 temas e 17 cenários animados das letras (`Sem animação` mantém 0 partículas e arte fixa).
   - 6 perfis de qualidade (`Auto`, `Ultra`, `High`, `Balanced`, `Eco`, `Static`) com controlador adaptativo (tempo de quadro p95, quadros perdidos, térmica, memória baixa, economia de bateria e proteção de áudio contra underruns com janela de estabilização de 8 s) + botão **Testar novamente** e **Pausar animações decorativas**.
   - Reatividade musical honesta: tap lock-free SPSC (`VisualPcmRing`) pós-mix, análise Goertzel de 24 bandas fora da thread de áudio com detecção de onsets/BPM, guarda anti-cintilação (≤ 3 acentos fortes/s), compensação Bluetooth (−500 a +500 ms) e fallback ambiente automático em silêncio ou fontes não autorizadas.
   - Tema Natal refinado (`#071628`/`#0b2038`, `#fff4e2`, `#ffd47c`), Papai Noel com escala ajustável (padrão 28% da capa, configurável 20%–46%), sombra de contato e coreografia reativa do `VisualDirector`, além do botão **Restaurar preset Natal legível**.

2. **6 fontes de letras em cascata (LRCLIB + 5 alternativas HTTPS + local)**:
   - Ordem: **(0)** sidecar local `.lrc`/`.txt` ao lado do arquivo de áudio + tags embutidas (`FfmpegDecoder::embeddedLyrics()`, apenas em memória, nunca salvas no SQLite/backup); **(1)** LRCLIB (principal); **(2)** NetEase (LRC sincronizada); **(3)** KuGou (LRC sincronizada base64 UTF-8); **(4)** QQ Music (LRC sincronizada); **(5)** Migu (LRC sincronizada via `lyricUrl`); **(6)** `lyrics.ovh` (texto simples).
   - Limite de 256 KiB e timeout de 7 s por consulta, validação de artista/título/duração (±8 s), zero registro de texto de letras em log, aviso explícito de privacidade e ativação/desativação individual por fonte (todas habilitadas por padrão).

3. **Normalização de gêneros, Repertório V2 e Bastidores do artista (`TH-DATA-001`, `TH-DATA-002`, `TH-UX-004`, `TH-UX-005`)**:
   - `GenreNormalizer` compartilhado (C++20 + JNI + paridade Java) elimina IDs numéricos (ex.: `5646873`), UUIDs, URLs e tags não musicais do MusicBrainz (`seen live`, `american`, `favorite`, etc.), preservando gêneros legítimos com dígitos (`2 tone`, `2-step garage`, `8-bit`, `R&B`) e priorizando `genres[]` sobre `tags[]`.
   - `RepertoireReportV2` agrega **todo o período selecionado** (removido o teto de 8 faixas no universo; top 8 permanece apenas como lista de exemplos), aplica divisão fracionária `ms / k` sem dupla contagem pai+filho somando 100% com `"Não identificado"`, separa **Clima sonoro** (apenas DSP local autorizado) de **Temas das letras** (índice de evidência), exclui ausência de evidência do denominador do escore preservando-a na cobertura, e aplica guarda conservadora (`≥ 5` faixas, `≥ 50%` cobertura, `≥ 5 min`) e empate técnico (`< 5` pontos → `"Repertório misto"`).
   - Bastidores do artista nunca marca banda encerrada ou integrante falecido(a) como `"atual"` (seções estruturadas: Formação atual, Última formação conhecida, Ex-integrantes, Período não informado) + mini-barras das 5 principais cidades ouvintes no Spotify.

4. **Linha do tempo audível e curvas de transição (`TH-AUDIO-010`, `TH-AUDIO-011`)**:
   - `PlaybackTimeline` e `SeekController` (`Unavailable`/`Following`/`Dragging`/`Pending`/`Settling`) com handoff sem reset artificial para zero após crossfade e desligamento imediato dos LEDs da barra Natal ao voltar o seek (`bulbReached`).
   - `TransitionMixer`: curvas `equal-power` (padrão), `linear` e `adaptive` (compensação por correlação estéreo sem pico acima de 0 dBFS), intensidade configurável (`0%`–`100%`), micro-rampa de de-click (5–20 ms) e telemetria aditiva no `TransitionTrace`.

## Validação executada (01/12/2026)

- **Windows Release CTest**: **16/16 aprovados** (0 falhas, 190,52 s), incluindo `living_data`, `living_scene`, `lyrics_providers`, `transition_mixer`, `audio_integration`, `spotify_recovery`, `library_v4` e smokes de UI (`companion_ui_smoke`, `indie_ui_smoke`, `hub_ui_smoke`, `audio_ui_smoke`).
- **Companion CTest (`out/ci-local`)**: **12/12 aprovados**.
- **Suítes QML offscreen**: **62/62 aprovados** (`lyrics` 9/9, `playlist` 6/6, `mix` 37/37, `halloween` 3/3, `christmas` 7/7).
- **Verificações estáticas**: `check_themes.py` (**296 checagens**, 8 temas, paridade byte a byte de `themes.json`, `seasonal/` e `living/`, contraste WCAG AA/AAA), `check_style_lists.py` (12 fontes, 12 efeitos, 16 paradas), `training/train_muse.py` (0 diff).
- **Rust (`jam-transport`)**: **3/3 aprovados**.
- **Android Java host JVM**: **5/5 suítes aprovadas** (`PlaybackSafetyChecks` 20.084 checks, `SpotifyCatalogPolicyChecks` 70 checks, `CatalogFormatChecks` 21 checks, `LyricColorChecks` 17 checks, `LivingCoreJavaChecks`).
- **Android Gradle + NDK 27**: compilação limpa de `Release`, `Benchmark`, `Comparison` e `:automation:Debug`; `libtonal_muse.so` compilada para `arm64-v8a` e `x86_64` com alinhamento ELF `0x4000` (16 KiB); ambos os APKs assinados com o certificado existente (`464ae7cf...`), `zipalign -P 16` OK, 17 assets `living/` embutidos e 0 bibliotecas Qwen legadas.
- **Pacote Windows portátil e instalador**: `ZIP_CRC_OK` (1.439 arquivos), zero arquivos privados empacotados, smoke isolado aprovado em `TonalHub.exe`, `IndieTonal.exe` e `Tonalify.exe`; instalador Inno Setup `0.19.0.0` gerado e verificado.

## Limites honestos e pendências externas

- **Sem teste em aparelho físico Android** (ex.: POCO X7 Pro) nem coleta de FPS/térmica/bateria em hardware físico nesta entrega.
- **Sem sessão Spotify autenticada ao vivo** para streaming real, busca autenticada ou medição acústica/Bluetooth; a validação de áudio/batida/transições usa sinais sintéticos, OpenAL nulo e fixtures locais.
- **Sem testes na AVD nesta entrega** (alvo `Tonal_Local_20261015` ausente no host; validação Android cobre compilação Gradle, NDK 16 KiB, verificação de APK e 5 suítes JVM de host).
- **Animação 3D multi-clipe customizada do Papai Noel**: permanece pendente de fornecimento de novos sprites/clips 3D; esta versão utiliza o `santa.webp` de 81 quadros existente com escala reduzida configurável (28% padrão), sombra de contato e transformações musicais do `VisualDirector`.
- **Ferramentas no PC**: nenhum aplicativo ou ferramenta adicional foi instalado ou baixado no PC durante esta tarefa.
