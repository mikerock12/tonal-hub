# Instruções para trabalhar neste repositório

Leia [contexto.md](contexto.md), [README.md](README.md) e os documentos da área
afetada antes de alterar o produto. Estado documental: 25/10/2026, builds Windows 0.15.1 / Android 0.15.1.
As instruções diretas do usuário prevalecem; este arquivo não cria uma nova
exigência de confirmação para ações já autorizadas.

Estado atual: 30/12/2026, Windows 0.29.0 e Android 0.29.0, versionCode 80. Para Living Sound 3D, Repertório V2, letras e traduções, memória de reprodução e a fila restaurada, consulte as seções ao final. As seções anteriores são históricas.

## Autoria, Git e privacidade

- Preservar **Matheus Nunes (natheus)**, autor do Tonal original:
  https://github.com/natheus/tonal-player, MIT e CREDITS.md.
- Fork: https://github.com/mikerock12/tonal-hub; publicação pública autorizada
  pelo usuário em 19/10/2026. O nome do remoto continua `private`. Push somente para
  `private`, após conferir `git remote -v`. **Não fazer push para `origin`**,
  que aponta ao repositório original do irmão.
- Branches novas: `codex/`. Conferir estado local e preservar trabalho existente.
- O usuário autorizou publicação pública do fork, destaque no perfil,
  commit/push, PR/CI/merge e backup privado no Google Drive para as
  entregas solicitadas. Conferir CI antes de merge; não inventar aprovação.
- Nunca versionar/uploadar tokens, senhas, códigos de login, Vault, keystores,
  `.env`, dumps pessoais, bancos SQLite ou logs não revisados no GitHub público.
  Dados pessoais só no backup privado autorizado, excluindo credenciais.
- Não delegar a subagentes sem pedido explícito do usuário/instrução aplicável.

## Arquitetura e desempenho

- Preservar C++20/Qt/QML no Windows e Java nativo + C++ JNI/Rust existentes no
  Android. Novas regras portáveis devem preferir C++ compartilhado; não embutir
  React, Electron, navegador, servidor JavaScript ou LLM para recursos simples.
- Não colocar rede, banco, busca de letras, inferência ou trabalho de UI no
  callback de áudio. Usar limites de fila/cache, cancelamento e estados explícitos.
- Pausa/stop do usuário prevalecem sobre recuperação, callbacks tardios e seleção
  pendente; reproduzir em segundo plano só conforme a intenção autorizada.
- Bluetooth é rota PCM do sistema. Não prometer controle de codec, ausência
  absoluta de cortes, fidelidade superior ou latência física sem medição real.
- TonalMuse é um classificador local pequeno, sem diagnóstico de humor/saúde;
  corpus sintético e escores não calibrados devem continuar identificados.

## Contrato da Descoberta 2+1

A referência completa está em [docs/DESCOBERTA_2_MAIS_1.md](docs/DESCOBERTA_2_MAIS_1.md).
Atualize esse documento, contexto.md e os testes pertinentes se as regras mudarem:

- Duas originais → uma externa, numa fila temporária preparada, sem editar a
  playlist. Até 500 entradas; 500 originais podem impedir extras.
- Até 120 candidatos, seis consultas de gênero, duas páginas de dez por consulta;
  ano de referência ±8 mais busca sem ano; Windows 15 s, Android 6,5 s de busca
  após até 5 s de espera pelo estilo quando a seleção não tem nenhum conhecido.
- Excluir URI/artista normalizado da seleção; álbum de origem em modo álbum;
  não repetir artista externo na fila. Filtros textuais karaoke/tribute.
- Melhor afinidade entre até 12 originais de referência; gênero comum
  `3+interseção/max(tamanhos)`, ano `max(0,1-diferença/20)`, +0,2/tema comum.
  Rejeitar <1,1. Temas em cache local com escore ≥0,35; enriquecimento LRCLIB
  assíncrono limitado, cancelável e opcional. Consultar DISCOVERY_ENRICHMENT_0120.md.
- Peso = afinidade ×8 se artista inédito ×2 se faixa inédita; ordenar
  `log(U)/peso` decrescente. Novidade usa histórico deste aparelho, eventos >0 ms.
- Nova semente a cada preparação; sem promessa de sempre diferir. Não é sorteio
  uniforme do catálogo ou análise acústica. Letras são buscadas para o lote
  limitado; resultados só valem para preparações futuras, nunca alteram fila confirmada.
- Shake: Fisher–Yates visual; Aleatório: prioridades independentes de reprodução;
  respeitar primeira faixa explicitamente escolhida. A janela Fila preserva prévia
  antes de aplicar; os botões do player aplicam direto (pedido do usuário, 0.13.1).
- Descobertas aceitas permanecem ao mudar Shake/Aleatório e reabrir controles;
  só desligar Descoberta remove próximas externas. Atual não é interrompida.
- Cache derivado: 2.000 entradas, sem letras completas, 1 pedido/vez, 1,25 s,
  timeout 6 s, corpo 256 KiB, cooldown 429/503 preservado entre seleções.
- Repetição é do app: reaplicar após cada nova seleção (librespot zera); pular
  desliga só a de uma faixa. PC `Player::reapplyRepeat`; Android `RepeatMode`.
- Aplicar fila não recarrega a faixa audível: Android `requeue|…` com
  `keep_playing_track` no librespot embarcado; recuperação segue com `restore`.
  PC reenvia pela Web API com posição atual + latência medida, sem flush.

## Temas e seek (0.13.0)

- Catálogo único `resources/themes.json` = `android/.../assets/themes.json`;
  `tests/themes/check_themes.py` exige cópia idêntica, tokens e contraste AA.
  Novo tema: editar o JSON, copiar ao Android e rodar a verificação.
- Trocar tema não pode recriar a Activity Android nem tocar motor/fila; o PC
  troca ao vivo via `App.theme`. O usuário autorizou em 28/10 a animação da barra
  Halloween: até 15 fps, apenas visível e tocando, sem alterar seek/áudio.
  Restante dos controles do tema sem animação contínua ou shader personalizado.
- Ícone por tema: Android activity-alias `HubIcon<Tema>` (gerar com
  `packaging/generate-theme-icons.py`; ativar o novo antes de desativar o antigo);
  PC `App::themedIcon`. Notificação: metadados/capa da música atual na MediaSession.
  Tonalify/IndieTonal em tarefas próprias (taskAffinity): trocar o alias do Hub não
  pode fechar o player aberto; nunca trocar o ícone ao abrir o Hub.
- Seek: PC envia um pedido ao soltar (coalescido) e só descarta o buffer no
  `command=Seek(` do librespot; ambos ignoram poll remoto antigo (3 s/1,5 s).

## Evidências, testes e capturas

- [docs/BENCHMARKS.md](docs/BENCHMARKS.md) consolida as medições. Nova coleta
  0.12.0 em 19–20/10: Windows minimizado tocando 110,30 vs 496,83 MiB USS,
  CPU 0,77% vs 0,67% de um núcleo; sem vantagem consistente de CPU entre rodadas.
  Android com Hub: 31,49 vs 156,84 MiB PSS **sem login**; sem streaming oficial
  autenticado equivalente. Nunca misturar versões, USS/PSS ou cenários distintos.
  Método e dados em docs/BENCHMARK_0120.md; 0.8 permanece histórico separado.
  Suplemento Tonalify Android de teste sem Hub: 72,73 MiB PSS/4,69%, zero novos
  underruns; variante depurável, sem streaming oficial equivalente para dividir.
- CPU 100% significa um núcleo. Distinguir benchmark, teste funcional, emulador
  e aparelho físico. Animações consomem recursos e não devem ser chamadas gratuitas.
- Validação 0.11.1 em `docs/discovery-playback-0111-tests.json`: dez CTest,
  QML 8/6/3, Android host 16 e emulador 21; houve timeout na suíte ampla inicial.
- Rodar verificações proporcionais à mudança; docs não exigem rebuild de APK/EXE.
  Fluxo CI existente em `.github/workflows/ci.yml`; não desativar testes para ficar verde.
- Validação 0.12.0 em `docs/discovery-enrichment-0120-tests.json`: 10 CTest Windows,
  5 CTest portáteis, QML 9/6/3, 21 cenários Android e 24 verificações JNI/cache,
  além da interface com retenção dos modos. Houve interrupção por ANR do System UI
  da AVD antes da repetição final aprovada; não ocultar essa limitação.
- Validação 0.13.0 em `docs/temas-seek-fila-0130-tests.json`: CTest 10/6,
  QML 12/6/3, temas 172+86 checagens, política Java 21, smoke de temas Android
  com áudio local (0 underruns) e regressão da fila. Sem streaming real Spotify
  nem aparelho físico: não declarar fila/seek medidos com áudio real.
- Validação 0.13.1 em `docs/repeticao-modos-0131-tests.json`: CTest 10, QML
  15/6/3, Java 40, AVD repetição 8 + temas 9 + fila. Teste ao vivo `--verify-mix`
  pronto, não executado (permissão negada): não declarar fila/repetição com Spotify real.
- Validação 0.13.2 em `docs/notificacao-icone-0132-tests.json`: AVD 7 (notificação,
  capa IndieTonal, alias do ícone), temas 183, CTest 10. Sem capa Spotify real.
- Capturas: [guia](docs/GUIA_VISUAL.md) e `docs/screenshots/manifest.json`.
  Identificar versão e dados sintéticos; não fabricar telas ou números para marketing.

## Ambiente e backup

- Preferência do usuário (25/10/2026): o relatório final deve informar qualquer
  aplicativo ou ferramenta adicional instalado/baixado no PC durante a tarefa e
  por que foi necessário, incluindo ferramentas portáteis. Não confundir dependência
  local de build com componente instalado no produto.

- Workspace Windows: `D:/PROJETOS/Tonal-Player-Matheus`, PowerShell.
- Qt local: `out/tools/Qt/6.8.3/msvc2022_64`; Python:
  `out/tools/python/Scripts/python.exe`; build Windows: preset `release`.
- Android: JDK 17, Gradle 8.14.3, SDK 36, NDK 27.0.12077973. Scripts em
  `packaging/build-android-local.ps1`; ARM64 para POCO, universal inclui x86_64.
- AVD exclusiva Tonal_Local_20261015, porta 5560; não tocar em AVD de outro
  projeto. Evitar build pesado/compressão e emulador simultâneos em host de 16 GB.
- Drive privado autorizado (pastas 0.13.0: 1BR5bH6HQxCGUKrB0YAAMXTzp0ZQ0JBiI;
  0.13.1: 12L0IbCaTwURRIcOoHaQMLcgVYnP3nMcV; 0.13.2: 1nW93Tq55vdBJcCv2pGtYjJNUgHvrSl99;
  0.13.3: 1QgE4Ja6iKKczifxhrirB-Dx9AJ3fTTqZ):
  https://drive.google.com/drive/folders/15bxn_XcZianWzzp9E5GdYI8deVqm1fy5.
  Reutilizar a organização e verificar tamanho, hash quando disponível e privacidade.
- Backup de fontes via `git archive`, histórico via `git bundle --all`, ambos
  verificados. Dados PC via `packaging/backup-personal-windows.py`; telefone
  físico exige exportação própria. Não confundir backup com sincronização.
- Manter evidência dos binários 0.11.1 associada ao merge de produto
  `54babcf4adcda7ceb8a25dd9648527cdbe1f13fd`; commits documentais posteriores
  não tornam esses binários recompilados ou novamente benchmarkados.

## Página da música e compartilhamento (0.14.0)

- Referência: docs/SONG_PAGES_SHARE_SETLISTS_0140.md. Três seções completas
  abaixo do cabeçalho; respeitar rolagem interna da letra e encaixe de página.
  Não reiniciar áudio nem a seleção ao navegar, compartilhar ou abrir fatos.
- Compartilhar congela a faixa: URI Spotify de track com 22 caracteres,
  link canônico, PNG 600×1066. Android usa seletor nativo; Windows copia/salva.
  Não selecionar contatos nem enviar mensagens automaticamente.
- Provider Android não exportado, grants só de leitura para PNGs gerados em
  share-cards; nunca expor files/, banco, credenciais ou paths arbitrários.
- Artista: MusicBrainz identificado de forma única ou pelos créditos do álbum,
  cache por artista+álbum até 32 entradas; abster em homônimos. Sugestões por
  regras editoriais identificadas. Throttle MusicBrainz comum de 1,25 s e
  backoff 429/503, cancelamento de entregas e limites de resposta/timeout.
- Setlist.fm Android usa Secrets(namespace setlistfm), sem copiar token/chave
  para parser, playlist ou backup. Buscar/selecionar não escreve no Spotify;
  revisão e salvamento local pelo Text to Tonalify precedem cópia remota opcional.
- Capturas 0.14 usam dados sintéticos; não declarar teste físico, benchmark novo,
  busca autenticada setlist.fm ou envio para terceiros sem evidência.

- Validação 0.14: docs/song-pages-0140-tests.json (CTest 10, QML 17/6/3,
  temas 183, Java 40, Android 18 nativas + 10 UI, MusicBrainz ao vivo no C++).
  Drive privado 0.14: 1iztlSwSWiDcCk5A6Wd1XIBHlJRGzEae4.

## Volume Windows (0.14.1)

- Referência: docs/VOLUME_WINDOWS_0141.md. Throttle 150 ms, um PUT por rota
  em voo + último valor, geração para polls pré-intenção/pré-ACK e guarda 3 s.
- Nunca enviar volume pendente para outro dispositivo. Cancelar ao mudar rota,
  sessão ou entrar em arquivo local. 499 local opt-in libera pedido superado;
  não mudar o comportamento de cancelamento das demais chamadas da API.
- Roda: respeitar delta, acumular frações, ignorar eixo horizontal e zero;
  extremos da barra atingem 0/100. Persistência agrupada, fora do callback PCM.
- Não duplicar ganho: Spotify usa mixer librespot; arquivos locais usam OpenAL.
  Validação simulada de transporte não equivale a medição acústica/Spotify real.
- Android permanece 0.14.0 nesta correção exclusiva do Windows.

- Validação complementar 0.14.1: CTest final 10/10, zero falhas, 58,04 s.
  Preservar as tentativas anteriores no relatório; alvo AVD já ausente, outra
  AVD preservada, sem alteração do produto/limites e sem causalidade provada.
  Binários continuam no código d4c812d9cda8b66a1f40ccecd0c46aaddb3f5192;
  commits documentais de evidência não significam rebuild ou novo benchmark.

## Estatísticas e leitor local (0.15.0)

- Ler docs/STATISTICS_STORIES_0150.md. Estatísticas e backup ficam no cabeçalho
  global; período zero significa Desde o começo, sem fallback para 7 dias.
- Não apagar sessões por idade ou evicção do cache (10.000 sessões recentes).
  SQLite é o arquivo histórico. Exclusão explícita usa historyEpoch; restauração
  usa libraryEpoch. C++ deve comparar epochs com value(), sem inserir null por
  operator[] mutável. Queries/agrupamento e seleção do lote ficam no worker.
- Android fixa uma transação durante o uso de tabelas TEMP no WAL: conexões do
  pool não compartilham tabelas temporárias. Não ocultar falha como total completo.
- Backup completo inclui o arquivo histórico, mede bytes efetivamente gravados e
  não inclui pesos/credenciais/letras completas. Guardas JSON: 64 MiB, 250.000
  sessões, 100.000 metadados, 100 playlists. Não confundir com retenção por idade.
- O usuário autorizou explicitamente um LLM para interpretar letras e, em 25/10,
  priorizou qualidade com modelo opcional de cerca de 1,2 GiB: Qwen3.5 2B
  Q4_K_M (quantização Unsloth) + llama.cpp, aberto, opcional e nativo. Isso não autoriza LLMs em recursos
  simples ou no motor de áudio. Não substituir o Tiny por marketing de LLM.
- Não treinar nem chamar de treinado pelo Tonal o Qwen pré-treinado. Preservar
  Apache 2.0/MIT, revisões e hashes em resources/local-stories-model.json.
- Só iniciar inferência por ação do leitor, máximo 8 letras, 1 thread CPU tanto na geração quanto na preparação,
  1024 contexto / 768 entrada por passe / 64 saída por faixa + 64 de síntese
  (até 585 tokens no lote), orçamento 90 s e supervisão 105 s.
  Processo separado TonalStories.exe / serviço privado :stories; fechar cancela
  também seleções ainda pendentes. Nunca carregar pesos no player/callback PCM.
- Cache 128 letras limitadas + 20 resumos, privado e descartável. Mostrar fontes,
  lote e período. Não inventar temas para preencher o card, nem inferir saúde.
  Downloads verificam 1.280.835.840 bytes e SHA-256 antes da ativação; usar HTTPS.
- Build: packaging/build-stories-local.ps1 (Windows) ou -Android. Fontes externas
  fixadas e verificadas; pesos baixados pelo app, não embutidos em EXE/APK.

- Prioridade de áudio no leitor 0.15: preparação/cache/rede fora da UI, captura
  pendente agrupada até 128 faixas; inferência CPU 1 thread, processo ocioso PC /
  preparação Android BACKGROUND (+10); inferência só durante pausa, nice +2,
  sem forçar perfil de I/O ocioso
  durante mmap (Bionic setpriority no JNI, antes dos pesos; erro impede inferência). O serviço
  continua BIND_NOT_FOREGROUND. Download e LRCLIB deste leitor aguardam pausa.
  Exigir pesos + 512 MiB disponíveis antes de carregar; encerrar só inferência
  sob pressão (<256 MiB; lowMemory no Android). Aguardar/cancelar nunca toca fila.
  Prioridade segue intenção de reproduzir, não simples presença de frames;
  buffering não é pausa para liberar downloads.
  Guardas não autorizam prometer impacto absoluto zero ou encerrar outros apps.


## Leitor 0.15.1 e Jam em desenvolvimento (25/10/2026)

- A frase “O conjunto reúne letras que contrastam e contrastam.” da 0.15.0
  falhou na aceitação física do usuário. Testes sintéticos de execução não
  comprovam interpretação real. Preservar a limitação nos relatórios históricos.
- Leitor v4: leitura por faixa, síntese das leituras aceitas, rejeição de formato
  genérico/repetitivo/cópia e relatório tipado com cobertura e índices conferidos.
  Os filtros são heurísticos, não garantem correção semântica. Não expor escores
  não calibrados como confiança de interpretação.
- Inferência também no Windows só em pausa, por escolha explícita do usuário.
  Retomar reprodução encerra só o processo do leitor, mantendo a solicitação
  pendente. Não pausar a música automaticamente para liberar inferência.
- Orçamento de 90 s por ação: preservar leituras parciais válidas e permitir
  Continuar análise com cache do lote exato (modelo/prompt/período/textos/nomes).
  Não chamar pendência de tempo de faixa analisada nem recalcular leituras já válidas.
- Qwen3.5 2B é pré-treinado, não treinado pelo Tonal. Troca de pesos é manual,
  verificada; só remover os pesos 0.15.0 após ativar/verificar os novos.
- Nova solicitação: Jam com amigos no Spotify, moderação de entrada e avisos
  leves no canto inferior esquerdo com subida/fade. Referência: docs/JAM_RESEARCH.md.
  A API pública da fila não informa autor nem controla participantes; preservar
  a distinção entre protocolo experimental, recurso simulado e teste ao vivo.

- Esclarecimento Jam do usuário (25/10): se não houver controle de aprovação,
  basta aviso de quem entrou. Faixas adicionadas/alteradas e autoria são exibidas
  quando o protocolo as identificar; não inventar atribuição a participantes.

## Início, fila e áudio em validação (0.15.1)

- Ler docs/HOME_QUEUE_AUDIO_0151.md. Recência usa escutas >0 ms e ID de álbum;
  consultas ao arquivo histórico ficam no worker. Abrir um álbum não é ouvi-lo.
- Atualização manual da letra ignora apenas o cache corrente. Tela cheia deve
  atualizar o provider da letra exibida e permitir tradução automática novamente.
- Inserir na fila preserva pausa, ocorrências repetidas e descobertas. Edição
  atrasada Android deve conferir a faixa antes de tocar no contexto. Windows
  prepara a edição pausada para o próximo play explícito pelo Tonalify.
- HRTF para caixas/carro é binaural experimental, sem crosstalk cancellation ou
  calibração do ambiente. Não declarar equivalência acústica com fones nem teste
  no rádio físico sem evidência. Bypass mestre prevalece sobre EQ/HRTF.

## Entrega 0.15.1 e limites

- Atualizar letra também na tela cheia: busca explícita ignora cache; preservar
  primeiro toque para revelar controles e serialização de busca/tradução.
- Home deriva álbuns de escutas >0 ms; consultas/agrupamento no worker.
- Próxima/última preservam ocorrências e pausa. Jam reconcilia janela parcial
  por ocorrências; conserva marcadores de Descoberta e cauda conhecida. Acima de
  500, recusar reaplicar modos sem truncar músicas. Não atribuir autoria por inferência.
- Jam permanece experimental: o teste nativo read-only respondeu 404 sem sessão;
  não prova participação entre contas. HRTF caixas/carro não tem crosstalk/calibração.
- Leitor 2B ainda limitado: 1/4 leituras aceitas no lote real, duas inconclusivas
  e uma pendente. Revisor do próprio modelo é heurístico; não declarar problema
  semântico totalmente resolvido. Trechos agora até 3.000 bytes antes do limite
  de tokens; stdin do auxiliar até 64 KiB. Pesos não treinados pelo Tonal.
- Evidências: docs/release-0151-tests.json e docs/artifacts-0151.json. Binaries
  associados ao commit de produto d2bc7cb51b3f6fe022ba881263eab9b2c3691790;
  commits documentais posteriores não significam novo build ou benchmark.
- Backup privado 0.15.1: 10OdK5GvZoO_7RinWatT8eHzwS2ITDgh6. Modelos/fontes
  externas regeneráveis, credenciais, letras completas e telefone físico não
  integram o snapshot privado SQLite deste PC. Nunca confundir com sincronização.

## Leitor 0.15.2 — retomada e backend ARM64

- Ler docs/READER_RESUME_0152.md e docs/release-0152-tests.json. V5/schema 3;
  zero leituras aceitas com pendências é resultado parcial válido, sem frase
  inventada. Cada ação processa uma faixa pendente, até oito por lote.
- Checkpoint vinculado a modelo/prompt/período/textos/nomes exatos: até 64 MiB
  mais temporário, checksum e limites antes do restore, escrita atômica. Privado,
  descartável, fora do backup. Não publicar checkpoint, letras ou rascunhos.
- O estado llama não preserva logits. Próximo token e margem de conferência
  precisam ser salvos junto; não amostrar logits inexistentes após restore.
- Continuam 90 s/105 s, uma thread e inferência somente durante pausa explícita.
  Retomar áudio mata o leitor sem aguardar snapshot; retoma o último já válido.
- ARM64 fast é opcional: HWCAP exige NEON, FP16 escalar/vetorial, DotProd,
  I8MM e atomics. Ausência mantém baseline. Não usar nome do aparelho como guarda.
- Mesmo modelo/hash 0.15.1; nenhum novo treinamento. A conferência pelo próprio
  modelo é heurística. 4 propostas aceitas no teste desktop não são 4 acertos
  semânticos; não declarar validação física ou velocidade medida no POCO X7 Pro.
- Instaláveis identificados em docs/artifacts-0152.json, código de produto
  93ef7455a5c98b3ee8aa66d0ab56c3bcee1b08bf. Commits documentais não são rebuild.
- Backup privado 0.15.2: 1rVGPhTHvN79-CplhB5wJyEe3DeR_CZZl. Preservar verificação
  de tamanho e privacidade; SHA remoto só quando o conector o fornecer.

## Reprodução e Jam 0.15.3

- Ler docs/SKIP_VOLUME_JAM_0153.md. Cascata de pulos só conta com timeout de
  chave de áudio (PC: linha do librespot nos 10 s anteriores; Android:
  `KEY_TIMEOUTS` do core vendorizado). Dois em 30 s reiniciam e retomam pela
  primeira faixa pulada; faixa realmente indisponível não reinicia o motor.
- Volume: só o valor inicial do motor (15 s após Ready, >10 pontos, aparelho
  local) é reafirmado, uma vez. Não bloquear volume vindo de outro aparelho/app.
- MediaButtonReceiver ignora teclas com o player fechado; não iniciar
  reprodução por ele nem contornar a política de intenção/tela bloqueada.
- Jam: avisos só dentro do app (sem overlay), fila de 8, nomes limitados;
  convite por seletor/cópia escolhidos pelo usuário. Não atribuir autoria de
  faixas. Consultas automáticas limitadas (Android 2 min, PC 5 min).
- Validação 0.15.3: docs/release-0153-tests.json e docs/artifacts-0153.json,
  código de produto f5bd00d. Smoke `tests/android/media_button_smoke.py` exige o
  app Spotify na AVD. Commits documentais posteriores não significam rebuild.

## Halloween 0.15.4

- Ler docs/HALLOWEEN.md. Catálogo compartilhado de sete temas; cenários de letras
  independentes Halloween/Bruxas/Monstros/Vampiros. Capturas sintéticas devem ser identificadas.
- BloodSurface QML é compartilhado pelas três barras Windows. Android usa
  BloodTrail/BloodDrop nativos com objetos de desenho reutilizados. Até 15 fps;
  pausa, ocultação, janela sem foco e outro tema encerram o relógio. Android
  respeita ValueAnimator.areAnimatorsEnabled(). Volume/prévias são estáticos.
- Essa animação foi explicitamente solicitada pelo usuário, sem promessa de
  custo zero ou simulação física. Nenhum tick envia comandos de seek/áudio.
- APK versionCode 24; conferir certificado da 0.15.3 e instalação de atualização
  na AVD sem desinstalar. Nunca versionar/copiar/enviar credenciais de assinatura.

- Evidências 0.15.4: docs/release-0154-tests.json e docs/artifacts-0154.json.
  Código Windows 8e96297; Android 72d5c81 com árvore idêntica no commit seguinte.
  Assinatura da 0.15.3 e alinhamento 16 KiB verificados; instalação por cima,
  execução visual Android e POCO físico pendentes. Emulador falhou antes do ADB;
  cópia isolada de dependências existentes em out/tools, sem instalar/baixar apps.
  Capturas públicas usam dados sintéticos. Preservar timeouts de UI e tentativas
  de CI, sem declarar testes físicos, acústicos ou benchmark novo.

## Entrega Halloween 0.15.6 — 30/10/2026

- Android: APKs assinados pelo certificado existente, versionCode 26 e alinhamento 16 KiB conferidos; teste em aparelho relatado pelo usuário. SHA-256 na release. Não alegar que o teste visual valida reprodução autenticada no desktop.
- Windows: código de produto da árvore do merge a133e12; CI Windows 40996835093 compilou com IAMF, executou 10 grupos de testes e instalou, iniciou, reinstalou preservando arquivo de teste e removeu a cópia isolada. Também há testes QML sintéticos; teste acústico/hardware físico não foi feito.
- O FFmpeg exato de versions.lock deixou de estar disponível no endereço original. Uma cópia privada fornecida pelo usuário foi verificada pelo SHA-256 fixado. Para um build futuro, disponibilizar o pacote original em out/audio-deps/ffmpeg-pinned.zip; não substituir por outro build sem revisão.
- O workflow de empacotamento era específico desta release, dependia de uma transferência temporária e foi removido após a conclusão para não bloquear PRs futuros. A release e o resultado do CI permanecem registrados no GitHub.

## Natal e player 0.15.7 — 31/10/2026

- Ler docs/NATAL_PLAYER_0157.md. Oito temas compartilhados; Natal tem luzes sobre capas, seek com fio/lâmpadas/estrela e grinalda. Capa/seek/aros ficam limitados a cerca de 15 fps quando visíveis; respeitar foco, ocultação e animações do sistema. Nenhum tick emite seek/áudio.
- Play/pause usa transição nos dois sentidos e segue o estado real do player. Halloween compartilha o comportamento; o botão das coleções deve manter contraste entre ícone e fundo.
- Teias/aranha e sangue são vetoriais estilizados, não fotografia nem simulação física. A aranha desce, tece e sobe apenas em capas grandes visíveis. Há 18 cenários de letras; Halloween/Bruxas/Monstros/Vampiros e Natal/Neve/Lareira permanecem independentes do tema.
- Corações junto das faixas atualizam biblioteca local/Spotify sem reconstruir a coleção. Em paisagem Android, player à esquerda e letra à direita; preservar cabeçalho, página ao retornar, motor e fila. Modos secundários podem usar rolagem horizontal.
- Text to Tonalify filtrava apenas status Não encontrada e atualizava somente o cartão marcado, sem mover a rolagem. Desde a 0.15.8 o filtro lista todas as não selecionadas. Busca/revisão não escreve na conta.
- Evidências locais: temas 243, QML 25/6/3, CTest final 10/10, componentes nativos e fluxos sintéticos na AVD. Preservar a falha intermitente de Halloween e a suíte CTest inicial 4/10 com repetições posteriores. Não declarar teste físico, Spotify autenticado, escrita real de playlist, acústica ou benchmark novo.

## Text to Tonalify 0.15.8 — 01/11/2026

- Ler docs/TEXT_REVIEW_0158.md. O filtro **Só não encontradas** lista todas as referências não selecionadas (Não encontrada, Revisar versão e desmarcadas), corrigindo a contagem zero em playlists com correspondências duvidosas. A regra é `!selected` nas duas plataformas.
- Cartões de revisão e diálogo Versão mostram música, artista, álbum e miniatura da capa no Android (tags review-check/status/track/album/cover, Artwork fechado no dismiss) e no Windows (versionDialog QML, chooseReview preserva rolagem).
- Evidências locais: QML 3/3, temas 243, CTest 10/10, smoke sintético na AVD dedicada com o extra textPlaylistUncertain. Sem teste físico, streaming autenticado, escrita real de playlist ou benchmark novo.

## Natal, seek e início de faixa 0.15.9 — 04/11/2026

- Ler docs/NATAL_PLAYER_0159.md. Assets em resources/seasonal, cópia idêntica no Android; gerar com packaging/generate-christmas-assets.py e, para o clipe do usuário, packaging/generate-christmas-santa.py. Pipeline fora do produto.
- Papai Noel só na capa da música atual: página da música e Tocando agora no Windows (usuário, 04/11). Nunca em início, grades ou miniaturas. Capas comuns usam imagem parada, sem relógio. check_themes.py protege essa regra.
- 24 fps só para a animação pedida. Decorações Android num relógio único de 15 fps (ChristmasLights.join): relógios separados redesenhavam a janela fora de fase. Não criar timers próprios por componente.
- Parar com pausa, ocultação, sem foco, economia de bateria, RAM baixa e animações desligadas; underruns repetidos em reprodução estável (3 em 20 s, fora de 8 s após transição) silenciam decorações por 15 s. Atraso de rede na faixa nova não é culpa da tela: não reagir a ele. Nada no callback PCM.
- Troca de faixa descarta a sobra da fila: SinkStatus::TemporarilyClosed + PlaybackIntent.movesAudio. Pausa simples, requeue e editqueue preservam. A sobra de 74 ms foi medida em AudioTrack real, mas não está confirmado que era o apito do carro.
- Na AVD o Natal custa 36–43% de um núcleo contra 4–5% do tema Tonal, 0 underruns; GPU emulada, não é benchmark de celular. Não declarar custo no aparelho, bateria, Spotify real, Bluetooth, carro ou acústica sem evidência.
- Evidências: docs/release-0159-tests.json e docs/artifacts-0159.json. Código de produto 6f3c4a3; commits posteriores de CI/documentação não são rebuild. O CI precisa do módulo Qt qtimageformats para WebP.
- Entrega: PR34 merge ab75378, release v0.15.9, portal PR45 merge d098c78, Worker bd47e92f. Backup privado 1rPWbcrsvQ0WYOJtb9HKGkeEMxsREokSl inclui o clipe original do Papai Noel, que não vai ao Git. `history_stories` falhou uma vez no CI sem relação com a entrega e passou na repetição; causa não estabelecida.
- 0.15.10: testes de decoração precisam incluir falta real de áudio; sem ela a AVD não mostra a parada ao trocar de faixa. Barras novas no Windows: conferir a altura real em PlayerBar, MusicPanel e prévias de tema. CTest seasonal_resources prova recursos compilados; o harness QML lê do disco.
- Entrega 0.15.10: PR36 merge e56f127, código de produto 74a5080, release v0.15.10, portal PR47 merge 0cf5b3f, Worker 8b3cf6eb. Backup privado 1YGceS2ZdSVEYzUj2LLSpHt8XFarnFUzV. Pendente: confirmar em aparelho físico com Spotify real a correção das animações e o apito do carro.

## Discografia 0.15.11 — publicação em preparação (04/11/2026)

- Ler docs/CATALOG_RATE_LIMITS.md. HTTP 429 na captura Android comprova limitação de consultas; o prazo Retry-After daquele caso não foi capturado. Não declarar queda geral do Spotify nem catálogo real corrigido sem teste autenticado.
- Windows mantém categorias visíveis e carrega por seleção; Android serializa as três seções. Cache de sessão: 10 min, 32 páginas, limitado a discografia pública; limpa em mudança de conta e ignora cache tardio da conta anterior.
- Cooldown comum da Web API conserva Retry-After completo; esperas até 30 s admitem recuperação limitada. Não limpar por respostas antigas bem-sucedidas nem repetir volume superado. Não altera callback PCM/motor.
- Nova versão 0.15.11, Android versionCode 31. Candidatos 0.15.10-discografia-teste são históricos locais, não os pacotes da nova release. Preservar certificado e alinhamento 16 KiB.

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

## Coleções 0.15.12 — limite por rota (04/11/2026)

- Ler docs/COLLECTIONS_ROUTING_01512.md. A 0.15.11 generalizou indevidamente um 429 da discografia e bloqueou álbuns/playlists que o servidor permitia acessar. Não repetir essa política global.
- Cooldown por método/família, normalizando IDs e ignorando query para não permitir repetir o endpoint limitado por paginação/categoria/mercado. Respeitar Retry-After integral; no máximo 64 famílias + excesso, sem evicção de espera ativa.
- Erros de coleção têm estado persistente e nova tentativa. Paginação falha preserva linhas/link e cancela mix pendente; navegar/repetir consulta não inicia áudio ou muda fila.
- Leitura autenticada real: álbum, faixas, playlist e itens HTTP 200 com bloqueio da discografia ativo; nenhum novo pedido desse endpoint. Sem streaming, teste físico Android ou benchmark novo. Não publicar credenciais, nomes/IDs de playlist ou corpos dos diagnósticos.
- Preparação 0.15.12/versionCode 32, com certificado anterior.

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

- O Spotify não envia `genres` em artistas (9/9 medidos, busca e `/artists/{id}`, HTTP 200 sem o campo). O guia oficial de fevereiro de 2026 não lista essa remoção: não declarar motivo nem data. O filtro `genre:` da busca funciona.
- Nunca depender do gênero do Spotify. Ordem: dado local, regras editoriais, vizinhas da seleção, MusicBrainz com a regra de homônimos existente. Sem estilo não há consulta inventada. Falha ou limite numa rota não pode encerrar a busca em silêncio; a mensagem diz o motivo.
- `--discovery-readonly --artist-genres` mede o serviço com leitura real, sem reprodução nem credenciais no relatório. Android não tem login na AVD: lá a validação usa MusicBrainz real e o núcleo compartilhado, não Spotify autenticado.
- Entrega 0.15.13: PR42 merge 8d8308e, código de produto 115a005, release v0.15.13, portal PR58 merge 313864a, Worker a7b5ab3c. Evidências em docs/release-01513-tests.json e docs/artifacts-01513.json. Commits documentais posteriores não são rebuild. Pendente: Descoberta no Android com Spotify autenticado e aparelho físico.

## Edição da fila 0.15.14

- Ler docs/QUEUE_EDITOR_01514.md. Contagens cobrem próximas ocorrências;
  metadados faltantes e janelas parciais do Spotify limitam o resumo.
- Inserção manual segue a última ocorrência marcada como adicionada.
  Edição usa posições da versão consultada, preservando ocorrências repetidas
  e marcadores de Descoberta. Limpar mantém a música atual.
- Preservar o transporte de edição sem retomar uma pausa. A prévia dos modos
  continua distinta da edição da fila atual. Android versionCode 34.

## Transporte da fila 0.15.15

- No Windows e no Android, edições e aplicação dos modos alteram o contexto
  das próximas faixas no motor local. A faixa atual, o relógio, o estado de
  buffering e a repetição ficam sob controle do player existente.
- A edição nunca envia play, seek, pausa ou pré-carga. O motor rejeita a edição
  quando a faixa atual mudou. Windows requer o librespot empacotado com o canal
  local de comandos. Android usa o mesmo código de fila pelo JNI, versionCode 35.

## Fila longa e atualização Windows 0.15.16

- Completar a janela do Spotify com páginas da playlist ou álbum quando a
  sequência observada identificar uma ocorrência inequívoca da faixa atual.
  Preservar o prefixo observado, repetições e faixas inseridas. Ordem externa
  incerta, catálogo indisponível ou mais de 500 entradas resulta em fila parcial
  sem reescrita. Android versionCode 36.
- Sobre no Tonalify mostra os créditos e consulta a versão pública do portal.
  Atualizar a edição instalada somente com versão mais nova, instalador oficial,
  tamanho e SHA-256 conferidos. Manter o diretório instalado e reiniciar o
  Tonalify após a instalação. Portátil usa os downloads do portal.

## Contexto da fila no Android 0.15.17

- Ao abrir a fila sem contexto conhecido, consultar o estado do player e
  conferir a faixa atual. Se o contexto vier ausente, reconciliar a seleção
  local com a sequência observada. Uma janela de 20 sem contexto verificável
  é parcial e não pode ser editada. Nenhum comando de áudio nessa leitura.
- Testar o diálogo sem pré-carregar a fila, com 20 próximas da API e três
  páginas de playlist. Android versionCode 37. Windows segue 0.15.16 no canal
  latest. A atualização Android tem tag própria no portal.

## Fila e atualização 0.16.0

- Até 500 entradas incluindo a faixa atual. Preservar fila longa confirmada
  se a janela parcial coincidir e o contexto e a faixa atual continuarem
  válidos. Bloquear edição de resultado parcial. O comando Windows
  playqueue é para iniciar uma seleção, editqueue não toca o decoder.
- Publicar a nota resumida por tag no portal e junto dos binários. Mostrar
  nota antes da sugestão de download. Consulta automática em segundo plano
  sem usar o motor de áudio. Instalar após ação do usuário e verificar
  tamanho e SHA-256. No Android, confirmação e abertura pelo instalador
  do sistema. VersionCode 38.

## Transições e fila 0.17.0

- Ler docs/TRANSITIONS_0170.md. Núcleo `src/playback/TransitionMixer.cpp`
  compartilhado (Windows AudioEngine; Android JNI em libtonal_muse). Buffers
  reservados no construtor; push/pull sem alocação, sem rede/banco/UI.
- Seis efeitos + Aleatório (sem repetir o anterior), 3–10 s, até 1/3 da faixa.
  Pulos, seleções, seeks e troca de aparelho cancelam; pausa preserva.
  Sem transição em repetição de uma faixa, arquivo local, IndieTonal ou Connect remoto.
- Windows: o `command=Load` da troca natural não limpa o buffer enquanto o
  mixer está ativo (`transitionContinuesOnLoad`); o Player cancela antes de
  pulos/seleções. Requer processamento de áudio ligado.
- Android: gatilho pelos eventos do motor (`onTrackInfo`, posição), também em
  segundo plano; escrita não bloqueante enquanto lê o fim de A; drenagem se
  o sink fechar no fim natural. versionCode 42.
- Fila: `queueAdded` < 0 marca "Colocar como próxima" (logo após a atual);
  adições entram depois do bloco contíguo de próximas. Windows e Android iguais.
- Letra: ícones no cabeçalho; tradução/sincronia azuis (#35A7FF) quando ligadas.
- Não declarar teste acústico, CPU/bateria, aparelho físico ou Spotify real
  das transições sem evidência; os testes atuais usam tons sintéticos.
- Entrega 0.17.0 (20/11/2026): PR53 merge b3fd54b, código de produto 825f50d,
  release v0.17.0 (inclui a correção do atualizador da 0.16.4, que não teve
  release própria). Portal PR73 merge 9d86981, Worker 562006a9. Backup privado
  1iK5CeW5dxYkhdnqX4FTvxohsV4mq4wJr. O conector do Drive aceita até 10 MB por
  envio após base64: arquivos grandes vão em partes de 7 MB com drive-parts.json;
  APK universal e ZIP portátil ficam só na release (hashes registrados).
  Evidências: docs/release-0170-tests.json e docs/artifacts-0170.json.

## Transições com buffer 0.17.1

- Arma quando faltam mescla + 2,5 s + 0,5 s no som; lê todo o restante de A e
  até 2,5 s de B antes da mescla. A mescla começa num ponto fixo do fim de A.
- A saída nunca depende do ritmo do motor: Windows lê no máximo 8 blocos por
  ciclo; Android usa a thread TonalTransitionOut e escrita não bloqueante.
- Limitador com antecipação (256 quadros, teto 0,999) só durante a mescla; não
  reintroduzir saturação. A pré-rolagem vira atraso constante: UI desconta
  `transitionLatencyMs`; Windows compensa o volume do librespot nesse trecho.
- Testes: TransitionChecks (B atrasada, duas transições, limitador), AudioTests
  spotifyTransitionTest (motor Windows real, 0 underruns), transitionSuite na AVD.
  Android versionCode 43. Sem teste com Spotify real ou aparelho físico.
- Entrega 0.17.1 (20/11/2026): PR55 merge 1f73844, código de produto c37e4ea,
  release v0.17.1, portal PR74 merge 249eca6, Worker 209a7b91, backup privado
  10mYdEA1r9MrB8BGL6elMTTVgocgZKUDD (partes de 7 MB). Evidências em
  docs/release-0171-tests.json e docs/artifacts-0171.json.

## Renderização Windows 0.17.2

- Ler docs/WINDOWS_GRAPHICS_0172.md. `src/GraphicsSafety.h` nos três programas:
  marcador antes da janela, confirmação 3 s após o primeiro quadro ou no
  fechamento normal; queda → OpenGL → software; boot novo → tenta Direct3D.
- A troca deve ser sempre visível (aviso, Sobre e registro), pedido do usuário.
  Não decidir por módulos de terceiros: o Warsaw foi falso positivo (continuou
  injetado sem falhas após reiniciar). Não parar/alterar software de segurança.
- Android segue 0.17.1 (versionCode 43).
- Entrega Windows 0.17.2 (21/11/2026): PR57 merge af19fd3, código de produto
  4d74018, release v0.17.2 (sem APK), portal PR75 merge 3505fe0 com APK fixado
  na v0.17.1, Worker 6f30a2be, backup privado 1l4GeRgmc8A9cTgsB2CkpssjAk_sryu-E.

## Transições com marcador exato 0.17.3

- O fim de A no PCM vem do marcador de começo de faixa que o librespot grava
  em `start_playback` (quadro f32 esquerda 0x7FA07A1B, direita NaN com a
  posição em ms). Android: vendor/librespot-playback + AndroidSink →
  `NativeBridge.onTrackBoundary`. Windows: prepare-librespot-windows.py corrige
  o librespot-playback 0.8.0 fixado; NativePcmPipe remove o quadro.
- Nunca voltar a posicionar a mescla só pela posição da Web API: ela erra em
  segundos e o fim de A virava "B" (A oscilava e B entrava crua). Sem marcador
  e com buffer cheio, tocar sem efeito; a estimativa só vale sem marcador.
- Duas durações 3–10 s: fim da atual com efeito (`transitionSeconds`) e começo
  da próxima na mescla (`transitionIntroSeconds` / `transitionIntroSeconds`
  nas prefs). Ambas terminam no último quadro de A. versionCode 44.
- Sem teste com Spotify real, aparelho físico ou medição acústica.
- Entrega 0.17.3 (21/11/2026): PR59 merge 8ac31be (CI 5/5), release v0.17.3
  com Windows e APKs, portal PR76 merge 012f1e2 (Worker 4f98344b, sem fixação
  do APK), backup privado 1YMQg-tNvsiZuiUML58LIN7F5QlmfUnLb. O teste de toque
  duplo da fila espaça os toques em 120 ms (DOUBLE_TAP_MIN_TIME de 40 ms).
  Evidências: docs/release-0173-tests.json e docs/artifacts-0173.json.

## Transições estruturais 0.17.4

- Ler a seção 0.17.4 de docs/TRANSITIONS_0170.md. Android: o Spirc vendorizado
  trata um EndOfTrack >2 s antes da duração como falta de dados (pausa, recarrega).
  Todo fim de faixa vai precedido da posição exata (`tonal_end_of_track` em
  player.rs). Nunca remover isso enquanto houver leitura adiantada.
- Marcador com posição > 1 s = mesma faixa retomada: `resumeCapture`, sem nova
  ocorrência. A mescla só começa com B guardada (`kTransitionReadyMs`); sem o
  mínimo de 1,5 s, troca normal com motivo. Nunca A com efeito sobre silêncio.
- O fim de A é sempre o próximo marcador (arm com exact=true nas duas plataformas).
  Status "Última transição" só com trace concluído e `overlapVerified`.
  Ocorrência = sequência de marcadores, não URI. versionCode 45.
- Spotify real no Windows: `TonalSpotifyRecoveryTests --live-session
  --verify-natural-transitions` (aparelho isolado, OpenAL nulo, álbum por contexto;
  pula se a conta já estiver tocando). Android real e acústica não testados.
- Entrega 0.17.4 (21/11/2026): PR61 merge 7b7b125 (CI 5/5 + visual), código de produto
  dc8eddd, release v0.17.4 com Windows e APKs, portal PR77 merge f3bcf9b (Worker
  efb6b362), backup privado 1p_5Zq_DdLgzS6Bo8aDiljktN_UmeAo5g (33 arquivos, partes de
  7 MB). Evidências: docs/release-0174-tests.json e docs/artifacts-0174.json.

## Fila, contraste e distribuição 0.16.1

- Jam não pode transformar uma janela curta em fila autoritativa sem uma
  fila conhecida da faixa atual. Preservar a cauda e ocorrências.
- Android carrega até 500 faixas ao iniciar uma playlist no Tonalify.
  Se falhar, oferece reprodução pelo contexto com aviso de fila parcial.
- Android consulta versão e notas, mas delega download e instalação
  ao navegador e ao sistema. Não declara REQUEST_INSTALL_PACKAGES.
  Preservar o certificado atual e conferir o manifesto final. VersionCode 39.


## Robustez, playlists e Text to Tonalify 0.17.5

- Android TH-006: PCM e marcadores compartilham uma fila SPSC de 256 entradas, limitada e cancelável por epoch. Só o writer chama push/pull; onPcm não segura o monitor do mixer e não há `wait(50)`, `wait(4)` ou `sleep(2)` no loop de saída. O writer é reutilizado. Uma exclusão distinta serializa somente as operações nativas do AudioTrack (write/pause/flush/play/stop/release), pois a primeira versão da fila apresentou SIGSEGV por escrita concorrente na AVD e foi corrigida antes da entrega.
- TH-009: o marcador PCM `0x7FA07A1C` informa UserLoad (1), UserSeek (2) e UserStop (3), em ordem com os quadros e na geração da sessão. NaturalLoad e ResumeLoad não geram flush. O Windows consome esses eventos pelo NativePcmPipe; logs do librespot continuam apenas para diagnóstico/estado, não para decidir descarte. O Android retém PCM antigo entre o pedido e a fronteira aplicada e limpa o AudioTrack no evento.
- A compensação temporária de volume do Windows volta a 1 ao cancelar, mudar de geração ou sair da transição. Isso evita levar um ganho antigo para a mescla seguinte; não é uma promessa de ausência absoluta de alterações audíveis ou de medição acústica.
- Crash dos prints: `MusicPanel.render()` anula o pager antes de `removeAllViews()`, que pode cancelar o toque e chamar `showPage()` no objeto antigo. Os callbacks agora capturam o pager daquela instância e retornam se ele tiver sido substituído/fechado.
- Playlists Spotify e pessoais podem ser adicionadas à fila atual. O carregamento paginado termina antes de uma única edição transacional, preservando atual, ordem, duplicatas, Descoberta e o limite de 500 entradas. Fila parcial ou falha de catálogo não é reescrita.
- Text to Tonalify reconhece `Música by Artista`, confirma ordem invertida pelo artista padrão, normaliza artigos/remasters e artistas colaboradores e penaliza troca não pedida entre estúdio/live/remix/acoustic/demo. Busca seguinte quando o resultado é fraco, mantendo a melhor candidata para revisão.
- Destino existente no Text to Tonalify: as adições são salvas localmente e enviadas somente com POST. `appendBase` guarda a sequência original e `appendBaseReady` distingue playlist vazia de base não confirmada. Retomada confere prefixo original + sufixo já recebido; alterações interrompem o envio. Não altera a capa nem usa PUT. A conferência mantém o limite existente de 12 páginas e falha sem escrever se não puder consultar toda a base.
- Validação local: CTest Windows 12/12, QML, Java SPSC e AVD com AudioTrack real; 30 gestos/renders sem crash; fila 5/5; diálogo de transições; append com resposta perdida e retomada sem duplicar/zero PUT em Windows e Android sintético. Spotify real no Windows: 3/3 transições naturais com A+B, 0 B faltando e 0 underruns no OpenAL nulo. Sem Spotify real no Android, telefone físico, Bluetooth, medição acústica, CPU/bateria ou escrita real em playlist Spotify nesta versão.

- Entrega 0.17.5 (22/11/2026): PR63 merge `5521d56fec5ba2b7e75f8453071484cf0377f66d` (CI 5/5 + visual), release v0.17.5 com assets/digests remotos conferidos; portal PR78 merge `dd4c02185813f5637bea285be0a2035843b83e21`, Worker `9cf4757d-24dc-4d20-97a3-9a3532a1eb01`, downloads/hashes/privado 401 verificados. Backup privado concluído no Drive na pasta `1rVB_8yTmFKRUxbWVhvgm2eK8QHAlqYhm`: `Tonal-Hub-0.17.5-backup.zip`, 384,5 MB exibidos (403.207.985 bytes locais), SHA-256 local `543e38207d22ec397836a81e1b19bea842cf09f73065215e2a38a61343794971`, 18 arquivos, CRC/archives/bundles restaurados. Upload concluído, tamanho compatível e acesso “Só você tem acesso a este arquivo”; hash remoto não fornecido pela interface. Evidências: docs/release-0175-tests.json e docs/artifacts-0175.json.


## Regressão de seek e transições 0.17.6

- A 0.17.5 introduziu `transportChanging`: depois de um seek, o Android descartava todo PCM até receber um marcador específico. Se esse evento não chegasse numa retomada/mudança inesperada, o áudio ficava mudo e a posição parava, impedindo novas transições.
- A 0.17.6 remove esse bloqueio indefinido. O PCM continua sendo processado e o evento tipado faz o flush quando efetivamente chega. `trackLock`, fila SPSC, cancelamento por epoch e NaturalLoad/ResumeLoad permanecem.
- Regressão na AVD: PCM avança com marcador atrasado, `transportDiscontinuity()` não interrompe a retomada e outra mescla conclui após o seek. Resultado: 0 underruns, 0 fallbacks diretos; 47 esperas/1.024 ms incluindo a transição adicional. Crash dedicado repetiu 30 gestos/renders sem falha.
- O teste real Android não iniciou porque a AVD estava sem login após a limpeza dos testes anteriores. Não declarar seek/transições com Spotify real no Android nem aceite físico. Windows mantém o motor 0.17.5 já medido; recompilação da versão não é novo benchmark.
- Android versionCode 47. Publicação/backup devem ser registrados somente após evidência correspondente.
- Entrega 0.17.6 (23/11/2026): PR66 merge `d6739e95507a7c12ff3ff936b5b2ebe60111e9ab` (CI 5/5 + visual), código de produto `af2df8e6a6a8e34a68e356bf3e0d2db2bb324ee5`, release v0.17.6 com quatro binários; portal PR81 merge `933775e8d89be3f58702bdaee8c0b2f37e734d9a`, Worker `027e235f-3fd2-4deb-9999-b510d0fe1afc`, downloads/hashes/privado 401 conferidos. Backup privado `1fpxLJK8HIBzHl8BaGW0qIKr4aH561dAH`: ZIP de 403.360.272 bytes/384,7 MB exibidos, SHA-256 local `a738ec95d2540e99a91136a7525877e9fb4459c8fec336aee03272d1cc687545`, 16 arquivos, CRC/archives/bundles restaurados; pasta privada, proprietário `eu`, nenhum compartilhamento adicionado e hash remoto não fornecido. Evidências: docs/release-0176-tests.json e docs/artifacts-0176.json. Commits documentais posteriores não significam rebuild.


## Preparação da próxima em transições 0.17.7

- Ler a seção 0.17.7 de docs/TRANSITIONS_0170.md. A captura começa 6 s mais cedo para dar tempo à carga de B. A pré-rolagem continua 2,5 s; não aceitar mescla sem B nem reintroduzir efeito sobre silêncio.
- Regressão com B 8 s atrasada: janela antiga aborta, antecipada conclui A+B com a mesma latência final. AVD 0 underruns/0 fallbacks; Java 20.080; CTest 12/12. Spotify real Windows 3/3 na repetição, após uma primeira tentativa com 1 underrun no eco. Sem Spotify real Android, aparelho físico ou acústica. Android versionCode 48.
- Publicação e backup devem ser registrados somente após evidência correspondente.
- Entrega 0.17.7 (23/11/2026): PR68 merge `7422df085173e160c3a3f311b40b5f543f57b2db` (CI 5/5 + visual), código de produto `84bf3e3a821f2d60664e920cfb33bf0ec7e02bba`, release v0.17.7 com quatro assets/digests conferidos; portal PR83 merge `50c771949c8e0fc47d15762fe6d11813e642a80f`, Worker `c675e3a7-9c21-4de9-98c9-53b8450b3a82`, verify 60/60 e produção/downloads/hashes/privado 401 aprovados após 403/503 transitórios do edge. Backup privado `1j-glW_ZkM8VSVSrJhDaIKKQrtFfoA3mv`: 403.358.262 bytes/384,7 MB exibidos, SHA-256 local `65f3b119e2c11d1dbe2650121606dd5eb1fa0073880aa93fd54eb28593965670`, 15 arquivos, CRC/archives/bundles restaurados; pasta privada, proprietário `eu`, nenhum compartilhamento adicionado, hash remoto não fornecido. Evidências: docs/release-0177-tests.json e docs/artifacts-0177.json. Commits documentais posteriores não significam rebuild.


## Auditoria TH-006/TH-009 — 0.17.8 (23/11/2026)

- Ler docs/audit/TH006_TH009_AUDIT.md. O writer Android entrega ao mixer tudo o que ele aceitar a cada ciclo; nunca voltar a um pacote por bloco tocado (a leitura adiantada ficava no tempo real e a mescla, vazia). Testar com pacotes de 1024 quadros (`transitionRealSuite`), não só com as fixtures de 2048.
- Armar não muda `mixEpoch`: a fila é a continuação de A. Só cancelamento, liberação ou falha do writer invalidam a fila. O atraso informado (`transitionLatencyMs`) inclui a fila (16 entradas).
- Windows: o evento tipado limpa saída, DSP e mixer, mas não esvazia o pipe (`commandFlush` só para pedidos do Player). Fim natural da fila = `NaturalStop`, sem `UserStop`; o vigia trata `command=NaturalStop` como reprodução encerrada.
- Pendente: Spotify real no Android, aparelho físico, rotas/BT, CPU/GC e ciclos de AudioTrack. Não declarar aceite ponta a ponta.
- Entrega 0.17.8 (23/11/2026): PR70 merge `7f018e9f543bac32513ac16f3f40b8054264b99a` (CI 5/5 + visual), release v0.17.8 com Windows e APKs (versionCode 49), portal PR85 merge `f0a03ea` (Worker `87a07c0b-5790-467b-8bc2-1e50801b9f0a`), backup privado `1ZuDEpXy3a3p9b3X2KfYofldtxCfDqrpL` (33 arquivos, partes de 7 MB). Evidências: docs/release-0178-tests.json e docs/artifacts-0178.json. Commits documentais posteriores não significam rebuild.


## Biblioteca, popularidade, resumo local e silêncio — 0.18.0 (26/11/2026)

- Ler docs/LIBRARY_POPULARITY_SILENCE_0180.md. Spotify segue artistas e salva
  álbuns/playlists por `/me/library`; Android pede `user-follow-modify` e pode
  exigir nova autorização. IndieTonal guarda até 500 coleções favoritas locais
  em `collectionFavorites`, validadas no backup, sem sincronizar plataformas.
- Web API não fornece plays/ouvintes mensais. A sessão nativa lê
  `queryArtistOverview`: seguidores, ouvintes mensais, rank, plays populares e
  cidades com **ouvintes**, não seguidores regionais. Falha mantém fallback e
  nunca inventa números. Não há escrita nesse caminho; consulta pública pode mudar.
- Nove ordenações temporárias, direção invertível, desconhecidos no fim e sem
  reordenar a playlist salva. Plays globais só quando disponíveis; demais casos
  identificam escutas locais. Spotify não informa favoritos totais de álbuns.
- Qwen/llama.cpp/TonalStories/serviço :stories foram removidos. Resumo usa até 8
  faixas, gêneros e climas já registrados, sem rede/modelo/pausa. A inicialização
  apaga pesos e checkpoints antigos; preserva histórico, letras e TonalMuse Tiny.
- `TransitionMixer` corta somente quadros estéreo exatamente 0,0 no fim de A e
  começo de B, com ou sem crossfade; amplitude baixa não é silêncio. Trace grava
  `trimmedA`/`trimmedB`. Não prometer corte por limiar ou teste acústico/físico.
- Publicação e backup só devem ser registrados após evidência correspondente.
- Entrega 0.18.0 (26/11/2026): PR72 merge `bca01f70706c5b3218d847ea6356022d3a25d9ab` (CI 4/4; o
  job do leitor Qwen saiu), código de produto `9be7cd4`, release v0.18.0 com Windows, ZIP, APKs e
  `SHA256SUMS.txt` (digests remotos iguais). Portal PR88 merge `27ac80f`, Worker
  `534e0934-45b1-48cc-8998-0422a23aa8da` (publicado após renovar o login do wrangler; nota,
  APIs, hashes, redirects e privado 401 conferidos). Backup privado `1Nx2lz-4vLZmP5QpWJcUYEohVw5lKY6WF` (31 arquivos, partes de 7 MB,
  remontagem local verificada, somente proprietário). Evidências: docs/release-0180-tests.json e
  docs/artifacts-0180.json. `jniLibs` é ignorado pelo Git e guarda .so antigos: `verify_apk.py`
  recusa bibliotecas do leitor. Commits documentais posteriores não significam rebuild.


## Plays, ordenação da fila e bastidores — 0.18.1 (26/11/2026)

- Ler docs/PLAYS_SORT_ARTIST_0181.md. `albumPlays` (jam-transport) usa a consulta
  persistente `getAlbum`: até 8 álbuns por pedido, 150 faixas/álbum, 1 MiB por
  corpo. Canal próprio: Android `catalog_busy` + `PlayCounts` (ids de pedido a
  partir de 1.000.000.000); Windows `CatalogStats` com processo TonalJam próprio.
  Nunca ocupar o slot do Jam nem estimar plays; desconhecido fica no fim.
- `worldRank` só vale >0 (top 500 de ouvintes mensais). Não voltar a exibir 0.
- Ordenação compartilhada: Android `TrackSort`, Windows `QueueEditor`/`CollectionPage`.
  Na fila, ordenar usa a mesma edição transacional (fila parcial e >500 recusadas).
- Bastidores: identidade pelo link Spotify→MusicBrainz antes da busca por nome;
  idades só a partir de datas registradas (`CatalogFormat.age` / `MusicCompanion::memberAge`).
  Até 6 consultas de integrantes no throttle comum de 1,25 s.
- Sem Spotify autenticado no Android, aparelho físico ou garantia de estabilidade
  da consulta persistente. Publicação e backup só após evidência.
- Entrega 0.18.1 (26/11/2026): PR74 merge `6add8cc6e71d51efd53c81c7568b8b0500332548` (CI 4/4), código de
  produto `12e3eb1`, release v0.18.1 com Windows, ZIP, APKs e `SHA256SUMS.txt` (digests remotos iguais).
  Portal PR90 merge `0d09f4a`, Worker `129cd767-cc6f-4e55-be83-455fc9c1c0cc` (API, hashes, redirects,
  nota e privado 401 conferidos). Backup privado `1k2V_yKKjUry8L9J8oJBphcovM8SBmnBS` (31 arquivos, partes
  de 7 MB, somente proprietário). Evidências: docs/release-0181-tests.json e docs/artifacts-0181.json.
  Commits documentais posteriores não significam rebuild.


## Text to Tonalify por artista e estilo das letras — 0.18.2 (27/11/2026)

- Ler docs/TEXT_MATCHING_LYRIC_STYLE_0182.md. Decisão em C++ compartilhado (`TextPlaylistCore`):
  barreira de artista antes do título (ID Spotify confirmado pela busca de artista; mesmo nome com
  outro ID = homônimo, nunca automático; participação não substitui o intérprete). Nunca voltar a
  pré-escolher candidato de outro artista nem aprovar só por título.
- `Lookup` é máquina de estados pura; Windows e Android só executam os pedidos. Ordem: busca dirigida,
  artista, variantes, discografia (até 2 IDs, 6 lançamentos), título. Orçamento 18; falha transitória
  repete 2× com espera; erro técnico = LOOKUP_ERROR, nunca NOT_FOUND. `market=from_token`.
- Feb/2026 Development Mode: sem popularity, ISRC, linked_from, top-tracks, lotes e `country` de /me.
  Token de usuário só vê o catálogo do país da conta: não afirmar que a música não existe no Spotify.
- Escolha/ignorar manual é UserOverride; "Buscar pendentes" não refaz selecionadas. Seções e
  contadores derivam dos mesmos campos nas duas plataformas (`sectionOf`/`section`). `importAudit`
  guarda referência, URI, código e motivo (até 500, saneado no backup, sem tokens).
- Leitura real: `TonalSpotifyRecoveryTests --text-lookup-readonly` (só GET, recusa outros métodos).
  Não publicar tokens; o relatório não tem credenciais.
- Letras: 12 fontes e 12 efeitos com nomes iguais em C++/QML/Java (`check_style_lists.py`); fontes
  do sistema, nada embutido. Trilho `LyricRail`/`LyricColors.js`: 16 cores, 0–1000, −/+.
  Não usar `shadowScale` ≠ 1 em MultiEffect de linhas (desloca o brilho) e manter texto visível no
  renderizador por software. Sem animação nova além do Piscante existente.
- Sem Spotify autenticado no Android, aparelho físico ou escrita real de playlist nesta versão.
- Entrega 0.18.2 (27/11/2026): PR76 merge `45c4dead88426d808be1687285ffe63993a8650f` (CI 4/4), código de produto
  `fdd6c4e`, release v0.18.2 com Windows, ZIP, APKs e `SHA256SUMS.txt` (digests remotos iguais). Portal PR92 merge
  `b3875df`, Worker `32c7fb46-572f-4c61-a781-20629da2d4b9` (verify 62/62; API, hashes, redirects, nota e privado 401
  conferidos; o Android serviu a 0.18.1 por até 5 min de cache do Worker). Backup privado
  `11vlfhiU0yeLnq7qiQI6qtWJAPS5-wOpX` (31 arquivos, partes de 7 MB, PRIVATE). Evidências: docs/release-0182-tests.json e
  docs/artifacts-0182.json. Commits documentais posteriores não significam rebuild.


## Rascunhos, discografia completa e mais músicas — 0.18.3 (28/11/2026)

- Ler docs/TEXT_DRAFTS_DISCOGRAPHY_0183.md. Discografia: todas as páginas de `album,single,compilation` e depois
  `appears_on`, faixas de cada lançamento; "discografia completa" só com `discographyComplete()`; corte/erro =
  SEARCH_INCOMPLETE/LOOKUP_ERROR. Nunca voltar ao limite de 6 lançamentos nem omitir coletâneas.
- Cadastros com o mesmo nome: `ARTIST_AMBIGUOUS`; ≥3 títulos em comum nas discografias = mesmo artista; créditos
  de integrantes nunca provam outro intérprete. Cadastro fixado por lista (`pins`) é decisão do usuário.
- Rascunhos: JSON schema 1 em `text-drafts/` (atômico + conferência); pergunta de saída com exatamente 3 ações em
  X/Fechar/Voltar/Esc/Interpretar; autosave só para recuperação; até 20 rascunhos, nada apagado sem pedido.
- Lotes: Adicionar/Substituir pendentes, impressão digital da lista, chave de duplicata, "Já está na playlist",
  desfazer último lote; só linhas novas são buscadas.
- Leituras reais de diagnóstico custam quota: o Spotify respondeu 429 com Retry-After de ~17 h após ≈500 pedidos.
  Usar listas pequenas no `--text-lookup-readonly`; intervalo do app 350 ms.
- Entrega 0.18.3 (28/11/2026): PR78 merge `7726c5a1624eec3aa6a9b84cee06fe09dc957351` (CI 4/4), código de produto
  `d27eb3d`, release v0.18.3 com Windows, ZIP, APKs e `SHA256SUMS.txt` (digests remotos iguais). Portal PR94 merge
  `bc623a7`, Worker `dc5580e0-533b-4794-9158-0f14d74eb03b` (verify 62/62; API, hashes, downloads e privado 401 conferidos).
  Backup privado `1mG_90dARQpVbqYcTmlXp9pm0dRMwCWHT` (31 arquivos, partes de 7 MB, somente proprietário). Evidências:
  docs/release-0183-tests.json e docs/artifacts-0183.json. Commits documentais posteriores não significam rebuild.


## Biblioteca pessoal V4 — 0.18.4

- Ler docs/PERSONAL_LIBRARY_V4_0184.md. SQLite é o catálogo de faixas, com operações por identidade e páginas de 100 no worker. O overlay guarda gravações pendentes e o cache de consulta descarta entradas só da RAM.
- Preservar as ocorrências e a ordem em playlist_items. O importador usa o ID do rascunho como identidade da playlist local. Só conclua/exclua o rascunho após o commit.
- Backup v2 tem uma linha por registro, rodapé com contagens e SHA-256 e restauração transacional. Manter o leitor v1 e validar o módulo em ambos os protocolos. Capas antigas embutidas preservam leitura.
- Separar limites de fila, playlist, imagem e backup dos dados únicos persistidos. Registrar evidência física e streaming autenticado apenas se executados.

- Entrega 0.18.4. App PR80 merge `e9ec4d8`, quatro checks no PR e CI principal da main aprovados. Release v0.18.4 com Windows, ZIP e APKs assinados/alinhados. Portal PR96/97, Worker `8e402eb0` e verificação em produção. Backup privado com 59 arquivos verificados por tamanho, acesso somente proprietário e remontagem local. Evidências em docs/release-0184-tests.json e docs/artifacts-0184.json. O registro posterior e os ajustes da fixture Android não alteram os binários.

## Text to Tonalify V4.1 — 0.18.5

- Ler docs/TEXT_SPOTIFY_QUOTAS_0185.md. Busca rápida é a passagem inicial. Investigar pendências tem orçamento por artista e lote, e busca profunda exige escolha explícita. Resultados parciais mantêm a origem, a ordem e as escolhas.
- HTTP 429 preserva razão e Retry-After operacional entre sessões. Prazo desconhecido admite uma sondagem manual controlada. Nenhuma investigação começa automaticamente ao vencer a espera. O relógio visível nunca consulta a Web API.
- Deduplicar consultas sem eliminar repetições intencionais de linhas. Resultados em cache expiram e a troca de conta invalida dados reaproveitáveis. Salvar uma seleção parcial mantém o rascunho completo.
- Validar lotes grandes e bloqueios com respostas sintéticas. Leitura autenticada de validação usa lote pequeno, somente GET e para no primeiro HTTP 429. O orçamento local não mede a quota oficial.

## Living Sound 3D, Repertório V2 e Fontes Alternativas de Letras — 0.19.0 (01/12/2026)

- Ler docs/REDESIGN_REPERTOIRE_VALIDATION.md. Assets 3D em `resources/living/` devem permanecer cópia byte a byte de `android/app/src/main/assets/living/`, verificados por `tests/themes/check_themes.py` (296 checagens).
- `LivingSceneEngine` (C++20 compartilhado entre Windows Qt e Android JNI `libtonal_muse.so`): pool fixo de 300 partículas, 3 planos de profundidade, vento passivo (nunca consome cliques/seek/rolagem), todos os 8 temas e 17 cenários animados das letras (`Sem animação` = 0 partículas). Tap PCM SPSC lock-free pós-mix; toda análise Goertzel/BPM roda fora do callback de áudio; silêncio ou fonte não autorizada mantêm fallback ambiente honesto.
- 6 perfis de qualidade (`auto`/`ultra`/`high`/`balanced`/`eco`/`static`) com proteção adaptativa de áudio (underruns fora da janela de 8 s de troca). Nunca remover controles de pausa decorativa ou escala ajustável do Papai Noel (28% padrão).
- Fontes alternativas de letras (`LyricsProviders`): 0. local (`.lrc`/`.txt` + tag embutida apenas em memória, nunca salva no banco/backup), 1. LRCLIB, 2. NetEase, 3. KuGou, 4. QQ Music, 5. Migu, 6. `lyrics.ovh`. Limite 256 KiB, timeout 7 s, validação artista/título/duração (±8 s), zero texto de letra em logs, toggles individuais.
- `GenreNormalizer` (C++20 + JNI + Java): fronteira única rejeitando IDs numéricos (`5646873`), UUIDs, URLs e tags não musicais, preservando `2 tone`, `2-step garage`, `8-bit`, `R&B`. `RepertoireReportV2` agrega todo o período (sem teto de 8 faixas), divide `ms / k` sem dupla contagem pai+filho, separa Clima Sonoro (DSP local) de Temas das Letras. `ArtistNotes` nunca marca banda encerrada ou integrante falecido como `"atual"`.
- `TransitionMixer` suporta curvas `equal-power`, `linear` e `adaptive` (correlação estéreo), intensidade 0–1 e micro-rampa de de-click; `PlaybackTimeline`/`SeekController` garante LEDs de progresso sincronizados e handoff pós-crossfade sem reset para 0.
- Validação 0.19.0: `docs/release-0190-tests.json` e `docs/artifacts-0190.json`. Sem teste em aparelho físico Android, AVD ou Spotify autenticado ao vivo nesta entrega; nenhum aplicativo/ferramenta adicional instalado no PC.

## Correção de Quotas Spotify e Noel 3D Multi-Clipes — 0.19.1 (01/12/2026)

- Ler [docs/SPOTIFY_QUOTA_SANTA_0191.md](docs/SPOTIFY_QUOTA_SANTA_0191.md). Nunca burlar `Retry-After` / HTTP 429 oficial do Spotify nem restaurar polling contínuo de `me/player` com reprodução pausada ou API bloqueada.
- Cache de sessão (`SpotifySessionCache` Android, `m_sessionCache` Windows) guarda apenas GETs cacheados de catálogo/biblioteca para fallback `stale-while-429` até 7 dias; `/me/player`, `/me/player/queue`, `/me/player/devices`, `/search` e `/artists/:id/albums` permanecem fora do cache fresco; trocas de `clientId` limpam cooldown da credencial anterior e `logout()` no mesmo `clientId` preserva o bloqueio ativo; coordenadores persistem referência wall+monotônica/boot para detectar reinicializações do sistema.
- Os 7 novos clipes 3D do Papai Noel (`resources/seasonal/santa_*.webp` + `santa-clips.json`) devem permanecer idênticos byte a byte em `android/app/src/main/assets/seasonal/`, mantendo `santa.webp` intacto com 81 quadros (`dance-a` e fallback `eco`/`static`), validados por `tests/themes/check_themes.py` (358 checagens), `seasonal_resources` e `tests/themes/christmas_ui.py` (8/8).
- Validação 0.19.1: `docs/release-0191-tests.json` e `docs/artifacts-0191.json`. Sem teste em aparelho físico Android, AVD ou Spotify autenticado ao vivo; nenhuma ferramenta adicional instalada no PC.

## Animações e Configurações gráficas — 0.19.2 (01/12/2026)

- Ler docs/GRAPHICS_SETTINGS_0192.md. O motor relaxa a velocidade para uma deriva-alvo (`kFallScale`/`kWindScale`); não voltar a integrar gravidade contra arrasto alto. `LivingSceneChecks` etapa 7 exige deslocamento médio ≥ 0,06 da cena em 2 s nos 8 temas e reprova o motor da 0.19.1.
- Windows: `LivingSceneController` tem relógio próprio e recebe play/pausa/troca de faixa em `src/main.cpp` (Player) e `src/indie/main.cpp` (AudioEngine). Superfícies não chamam mais `stepFrame`; usam `adoptBeat`/`mirrorQuality`. `planeMask` 3 atrás da capa e 4 por cima, sem aceitar cliques.
- Android: `LivingSceneView` religa o laço em tamanho/foco/visibilidade e recria a cena nativa ao reanexar (`ensureNative`); `frontOf` espelha o plano da frente. Não voltar a depender de `ChristmasLights.allowed` para as partículas (a proteção de áudio está no motor).
- Menu enxuto no menu principal (Tonalify e IndieTonal, Windows e Android): Animações ligadas, Qualidade (Automática/Máxima/Equilibrada/Econômica/Parada), Partículas + quantidade, Decorações do tema, Papai Noel, Reagir à música, Reagir ao mouse/toque, tamanho da capa (60–100%) e do Papai Noel (20–46%). Não reintroduzir opções sem efeito visível. Escolher perfil aplica na hora (`retryRequestedProfile`).
- "Decorações do tema" desliga luzes/guirlanda/sangue/aros; o Papai Noel tem interruptor próprio e reage a mouse/clique/toque por 1,6 s. Fontes das letras ficam em diálogo separado.
- Validação 0.19.2: docs/release-0192-tests.json e docs/artifacts-0192.json. Capturas de teste e AVD sem GPU não medem custo em aparelho; sem teste físico ou Spotify ao vivo.
- Entrega 0.19.2 (02/12/2026): PR85 merge `e5105150c2f284365b368b7cd6a11785d3664c42` (CI 4/4; o job android-components passou na reexecução, a primeira tentativa falhou por foco roubado pelo aviso "System UI isn't responding" do emulador, reproduzido e explicado na AVD local), release v0.19.2 com Windows, ZIP, APKs e `SHA256SUMS.txt` (digests remotos iguais). Portal PR101 merge `9dcb7e5`, Worker `9d9992da-3f45-481c-a3df-071235a3a05d` (verify 62/62; API, hashes, redirects, catálogo e privado 401 conferidos). Backup privado `1ye_vAsqF4Mya69pvbzH5O80FEC8i8uzO` (partes de 7 MB, somente proprietário). Commits documentais posteriores não significam rebuild.

## Exportar playlists, ações e limite da fila — 0.20.0 (03/12/2026)

- Ler docs/PLAYLIST_EXPORT_QUEUE_0200.md. Formato TXT/CSV só no núcleo C++ `src/playlist/PlaylistExport.{hpp,cpp}`
  (Windows direto, Android via `PlaylistJni.cpp`/`PlaylistNative`); não duplicar regras de formato em QML/Java.
  TXT começa com linhas `# ` que o parser ignora (reimportável). CSV com BOM, CRLF, `;` opcional e proteção contra fórmulas.
- Arquivos nunca sobrescrevem (" (2)"…). Exportar é só GET; Spotify Dev Mode só entrega itens de playlists suas ou colaborativas.
- Teto da fila: `tonal::playback::kQueueMaxEntries` (500 com a atual). Toda inserção passa por `fitQueue`; quando corta,
  mensagem de limite excedido com "X de Y". Carregar coleções para de paginar no teto. Não aumentar sem medição.
- Visibilidade: reler `GET /playlists/{id}?fields=public` após o PUT e só afirmar o que o Spotify confirmou.
- Validação: CTest `playlist_export_queue_limit`, QML playlist (exportação) e mix (álbum na fila). Sem teste físico,
  Spotify autenticado no Android ou escrita real de visibilidade nesta entrega.
- Entrega 0.20.0 (03/12/2026): PR87 merge `b7dcdc7dc311dfabe96d8a23a8892173e64f5d69` (CI 4/4), código de produto
  `c8bcad8`, release v0.20.0 com Windows, ZIP, APKs (versionCode 59) e `SHA256SUMS.txt` (digests remotos iguais).
  Portal PR108 merge `e5134f0`, Worker `995bd371-faa3-469c-87c8-4c5cb0a4dace` (npm test 67/67; API, hashes,
  redirects, catálogo e privado 401 conferidos). Backup privado `1559XXxm_JiI6R31G93au_AuBHtjHqtq0` (18 arquivos,
  partes de 7 MB, somente proprietário). Evidências: docs/release-0200-tests.json e docs/artifacts-0200.json.
  Commits documentais posteriores não significam rebuild.

## Backup no Google Drive e playlists — 0.21.0 (03/12/2026)

- Ler docs/GOOGLE_DRIVE_SYNC_DESIGN.md e docs/DRIVE_BACKUP_PLAYLIST_DETAILS_0210.md. Núcleo em
  `src/sync` (SyncMerge/SyncCodec/SyncBackup), Windows `DriveSync` (Qt), Android `DriveSync.java` +
  `SyncJni.cpp`. Um arquivo por aparelho `tonal-sync-v1-<modulo>-device-<origin>.z` em appDataFolder.
- Nunca apagar por idade, nem transformar base vazia/restauração manual em lápides (`forgetBase`).
  Restaurar só sem música tocando e com a revisão lida; antes, `antes-da-sincronizacao.tonal-backup`.
  Rede/compressão/banco fora da UI e do callback PCM.
- Segredo OAuth do cliente de computador só em `out/google-oauth/` (Git ignorado), via
  `TONAL_GOOGLE_OAUTH_JSON`; sem ele o build mostra o backup como indisponível. Nunca no Git/CI público.
- Android depende de `play-services-auth` 21.3.0 (`android.useAndroidX=true`). Conta digitada
  ausente no aparelho → seletor de contas do Google. Sem novas permissões no manifesto.
- Playlist: `public` da Web API = perfil/busca, não a privacidade do app Spotify (não exposta pela
  API). Não voltar a rotular como "Tornar privada". Nome/descrição passam por
  `tonal::playlist::details::cleanLine`; só campos alterados; HTTP 400 com descrição → reenviar só o nome.
- Sem teste com conta Google real, Spotify real, dois aparelhos reais ou aparelho físico nesta entrega.
- Entrega 0.21.0 (03/12/2026): PR89 merge `fba2d8ccb87340e1e150b21ed869ae519835b9d9` (CI 4/4), código de produto
  `0052896`, release v0.21.0 com Windows, ZIP, APKs (versionCode 60) e `SHA256SUMS.txt` (digests remotos iguais).
  Portal PR109 merge `ff5069e`, Worker `b1634c31-44c5-4416-a87e-864d79f7652a` (npm test 67/67; API, hashes,
  redirects, catálogo e seção /privacidade/#tonal-google-drive conferidos). Backup privado
  `1IUtsnZ1wLtWQRBV68WUHdxOImioBNs-V` (19 arquivos, partes de 7 MB, somente proprietário). Evidências:
  docs/release-0210-tests.json e docs/artifacts-0210.json. Commits documentais posteriores não significam rebuild.

## Janela própria e menu Backup — 0.21.1 (04/12/2026)

- Ler docs/WINDOW_CHROME_BACKUP_MENU_0211.md. Windows e Android sempre com a mesma versão
  (pedido do usuário, 04/12); 0.21.1 / versionCode 61, Android sem mudança funcional.
- Janelas principais sem moldura (`Qt.FramelessWindowHint`) + `src/WindowFrame.h` (estilos
  nativos, WM_NCCALCSIZE limitado a rcWork quando maximizada, WM_NCHITTEST nas bordas, sombra
  DWM). Barra `qml/companion/WindowTitleBar.qml` some em tela cheia. Nunca voltar a `showNormal()`
  na ativação da segunda instância: usar `WindowFrame::bringToFront`.
- `qml/companion/WindowMemory.qml`: janela começa `visible: false`; grava normal + maximizada com
  400 ms de espera; área fora das telas → centraliza; minimizada conta como o estado anterior.
- Backup só no submenu Backup do menu principal (`BackupActions.qml`), sem abrir Sua música nem
  ícone separado. Menus Basic precisam de `palette.light`/`midlight` do tema.
- Sem teste com dois monitores, DPI misto, Windows 11 Snap Layouts, aparelho físico ou contas reais.
- Entrega 0.21.1 (04/12/2026): PR91 merge `8f1a469c30cc539d30af9f0a769da61435587894` (CI 4/4), código de
  produto `15e21d1`, release v0.21.1 com Windows, ZIP, APKs (versionCode 61) e `SHA256SUMS.txt` (digests remotos
  iguais). Portal PR112 merge `7f0e3fc`, Worker `3937fbb0-10f2-412e-8cf7-12b5e1ecb3d7` (npm run verify 67/67; API,
  hashes, redirects e catálogo conferidos). Backup privado `1rRgmqB-dzp7FpS7f5HiS-aJv9bWwZFBo` (18 arquivos, partes de
  7 MB, somente proprietário). Evidências: docs/release-0211-tests.json e docs/artifacts-0211.json. Commits
  documentais posteriores não significam rebuild.

## Natal vermelho, ícone com gorro e perfil das playlists — 0.21.2 (04/12/2026)

- Ler docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md. Windows e Android 0.21.2 / versionCode 62.
- Text to Tonalify: `public` = perfil/busca. Depois do envio, reler `?fields=public`, no máximo
  um `PUT` só com `public`, reler e guardar o valor confirmado. Não chamar isso de privada; Tornar
  privada só existe no app do Spotify (botão Abrir no Spotify). Não alterar playlists antigas.
- Tema Natal vermelho (#cf1c19) e dourado (#ffd47c). Tema com `iconImage` usa PNG fornecido
  pelo usuário: `packaging/generate-theme-icons.py` gera as densidades Android e remove o vetor;
  Windows lê o PNG dos recursos Qt em `App::themedIcon`. `check_themes.py` confere tudo.
- Sem aparelho físico, Spotify ao vivo ou escrita real em playlist nesta entrega.
- Windows: barra de tarefas e atalhos mostram o ícone do `.lnk`, não o da janela. `src/ThemeIcon`
  aponta os atalhos do usuário para `%LOCALAPPDATA%/Tonal/theme-icons/<tema>-<hash>.ico`, somente os
  que apontam para programas desta instalação; nunca em testes. Correção saiu como 0.21.2 (pedido
  do usuário: mesma numeração, binários Windows substituídos, nota de correção).
- Correção Windows 0.21.2 (04/12/2026): PR95 merge `09919686f56cc004966a0bac42bd3dda24a78e9b` (CI 3/3), código de
  produto `c41085b`; Setup e ZIP substituídos na release v0.21.2 (digests remotos iguais), APKs inalterados.
  Portal PR114 merge `66140f3`, Worker `326cb658-7d3e-4350-aeb2-3fef000b0f71`. Backup privado na subpasta
  `1Qfb9tbsRSiDyBF_8VjwYzFTbfwcwT9J7`. Quem já tinha a 0.21.2 precisa rodar o instalador de novo.
- Entrega 0.21.2 (04/12/2026): PR93 merge `fc2c648c1e741b6448dcca57b068baba777af418` (CI 4/4), código de
  produto `53bb59e`, release v0.21.2 com Windows, ZIP, APKs (versionCode 62) e `SHA256SUMS.txt` (digests remotos
  iguais). Portal PR113 merge `c4cf41b`, Worker `37594626-0491-4098-a69f-95608eefbb59` (npm run verify 68/68; API,
  hashes, redirects e catálogo conferidos). Backup privado `1gWi-sLeM72TWqfT3GX8TpohVSR7Qcyg_` (19 arquivos, partes de
  7 MB, somente proprietário, inclui o ZIP original dos recortes do ícone). Evidências: docs/release-0212-tests.json e
  docs/artifacts-0212.json. Commits documentais posteriores não significam rebuild.

## Pesquisa na fila e ordenação da coleção inteira — 0.22.0 (04/12/2026)

- Ler docs/QUEUE_SEARCH_FULL_SORT_0220.md. Ordenar coleção carrega todas as páginas antes
  (`ensureAll` / `Pager.loadAll`, até 10.000, uma inserção por página). Não voltar a ordenar só as
  páginas exibidas nem misturar esse teto com o da fila: tocar/enfileirar seguem `kQueueMaxEntries`
  (janela de 500 a partir da escolhida, `ListeningMix` nas duas plataformas).
- Pesquisa da fila no núcleo `src/queue/QueueSearch` (Windows direto, Android `QueueSearchJni.cpp`);
  não duplicar dobra/países em QML/Java. Tocar = `playQueueEntry`; "Fila só com esta busca" =
  `editQueue` com os resultados, nunca em fila parcial.
- Origem/gênero: `ArtistOrigins` (C++ e Java), MusicBrainz pelo throttle comum, link Spotify antes
  do nome, abstenção em homônimos; cache descartável fora do backup (5.000, 180/30 dias). Não
  inventar origem.
- Fixture da fila longa Android: a falha simulada do catálogo começa após a última página, não por
  temporizador. Sem Spotify real, aparelho físico ou playlist real de 10.000 músicas.
- Android: modos e letras saem da janela Fila enquanto há pesquisa (tela pequena com teclado
  escondia os resultados). O job android-components compila `libtonal_muse` do commit: as
  bibliotecas da 0.15.4 não têm o JNI novo. Não voltar a usar só os `.so` antigos.
- Entrega 0.22.0 (04/12/2026): PR97 merge `bf4beeb7a869701d0744b884ca54ed1e2b577234` (CI 4/4 na
  terceira rodada; as duas primeiras falharam no android-components, registradas em
  docs/release-0220-tests.json), release v0.22.0 com Windows, ZIP, APKs (versionCode 63) e
  `SHA256SUMS.txt` (digests remotos iguais). Portal PR115 merge `1e45b1c`, Worker
  `f1657d3d-4d24-43ef-9cb2-00348cc6b80c` (npm run verify 68/68; API, hashes, redirects e catálogo
  conferidos). Backup privado `1DsIZZ8yt3fxpEdL1DJptez0pER0nJJYP` (18 arquivos, partes de 7 MB,
  somente proprietário). Evidências: docs/release-0220-tests.json e docs/artifacts-0220.json.
  Commits documentais posteriores não significam rebuild.

## Nome da faixa, origem em lote e modos inteiros — 0.22.1 (04/12/2026)

- Ler docs/TITLE_ORIGINS_FULL_MODES_0221.md.
- Faixa sem metadados:
  - Nunca gravar título inventado. `MusicStore.unresolvedSpotify` marca `unresolved`, e um título provisório nunca substitui um real.
  - A chave da biblioteca para faixas Spotify é `Spotify|||<uri>`.
  - Resolver por `GET tracks/{id}` respeitando `isBlocked`. O reparo de registros antigos é limitado (20 por execução, 1,5 s entre pedidos).
- Origem dos artistas:
  - Em lotes de 25 (`/url` com vários resource, busca `arid`, nome só sem link), pelo throttle comum.
  - Não voltar a um artista por vez nem só ao primeiro artista da faixa.
  - Homônimos e links ambíguos continuam sem origem. 503/429 repetidos com espera; sem laço.
- Shake/Aleatório/Descoberta da coleção esperam a seleção inteira.
  - Aleatório com mais de 500 usa `tonal::mix::window` (escolhida + 499 sorteadas da coleção toda).
  - `order` cobre até 10.000. A fila continua com teto de 500.
- Sem Spotify real, aparelho físico ou playlist real de 10.000 músicas nesta entrega.
- Entrega 0.22.1 (04/12/2026): PR99 merge `2c06aee480f75934ddb8446f8bf80c10f1c5439e` (CI 4/4 na primeira rodada),
  código de produto `dbe0979`, release v0.22.1 com Windows, ZIP, APKs (versionCode 64) e `SHA256SUMS.txt` (digests
  remotos iguais). Portal PR116 merge `e7e375b`, Worker `be9fad05-6a06-455a-ae4f-5681392d5ac8` (npm run verify 68/68;
  API, hashes, redirects, nota e catálogo conferidos). Backup privado `1QUhPmPmioLdG_EUCWYJjK9ZpmQCMpxPV` (18 arquivos,
  partes de 7 MB, somente proprietário). Evidências: docs/release-0221-tests.json e docs/artifacts-0221.json.
  Commits documentais posteriores não significam rebuild.

## Música de convidado da Jam — 0.22.2 (05/12/2026)

- Ler docs/JAM_GUEST_TRACK_0222.md. O player pede a próxima uma vez por faixa (`TimeToPreloadNextTrack`).
  Toda mudança de fila depois disso (`AddToQueue`, `SetQueue`, contexto resolvido, atualização da Jam) chama
  `refresh_preload` no Spirc. Nunca voltar a zerar `preloading_of_next_track_triggered` sem pedir a nova próxima.
  O Windows recebe o mesmo trecho por `prepare-librespot-windows.py`.
- Android: o nome, os artistas e a capa vêm do `AudioItem` do motor (`track_metadata` → `NativeBridge.onTrackMetadata`),
  limitados e sem letras/credenciais. `MainActivity.engineRow` sempre troca a tela para a faixa do motor, com a
  duração dele. Nenhuma leitura da Web API é necessária para mostrar a faixa; `tracks/{id}` só completa álbum/data.
- Sem Jam real entre duas contas, Spotify autenticado no Android ou aparelho físico: não declarar a transição
  com a música do convidado como testada ao vivo.
- Entrega 0.22.2 (05/12/2026): PR101 merge `ceff4489c40958f616ac5ac706f0124b661e8731` (CI 4/4 na primeira rodada),
  código de produto `de29454`, release v0.22.2 com Windows, ZIP, APKs (versionCode 65) e `SHA256SUMS.txt` (digests
  remotos iguais). Portal PR117 merge `be1b2d2`, Worker `d65965e4-5498-4c43-9337-b12deb19047a` (npm run verify 68/68;
  API, hashes, redirects, nota e catálogo conferidos). Backup privado `1pRjBMO5x7acVV3ImUmKR7nbfNMFhr_x8` (18 arquivos,
  partes de 7 MB, somente proprietário). Evidências: docs/release-0222-tests.json e docs/artifacts-0222.json.
  Commits documentais posteriores não significam rebuild.

## Memória de reprodução nos apps — 0.23.0 (07/12/2026)

- Ler docs/PLAYBACK_MEMORY_0230.md. O núcleo compartilhado fica em `src/playback/PlaybackMemory.{hpp,cpp}`
  (Windows direto via `PlaybackMemoryStore` + `QSaveFile`; Android via `android/muse/PlaybackMemoryJni.cpp` em
  `libtonal_muse.so`). Não duplicar regras de sanitização, plano de retomada ou `shouldPreserveRestoredState` em QML/Java.
- Nunca iniciar reprodução automaticamente ao abrir o app: restaurar sempre **pausado** e só iniciar som por ação
  explícita do usuário (Play, Próxima/Anterior ou escolha na fila). Enquanto aguarda o Play, preservar o estado
  restaurado frente a HTTP 204 e polls pausados obsoletos; ceder imediatamente a `is_playing == true`.
- Nunca gravar credenciais, tokens, senhas ou URLs autenticadas (`OpenSubsonic`/`Jamendo`/`Spotify` `stream` removidos
  na sanitização; apenas `https://` remoto; rejeitar `user:pass@`, parâmetros sensíveis, `..` e URIs internas).
  Arquivos locais privados (`playback-memory*.json`) não entram no Git, nos pacotes nem no backup público; logout do
  Spotify e Stop do IndieTonal apagam a memória local.
- Windows `librespot` usa `tonal-queue-ready-v3` (`playqueue_at` e `playcontext_at`) com fallback Web API; Android Rust
  `restore|...|queue|<index>|<uris>` usa `PlayingTrack::Index` para preservar ocorrências repetidas.
- Sem Spotify autenticado ao vivo, servidor OpenSubsonic real ou aparelho físico nesta entrega; registrar limites
  honestamente em docs/release-0230-tests.json.
- Entrega 0.23.0 (07–08/12/2026): PR103 merge `90345fbe45f9ca1bb34721fd41263478459c4d58` (CI 4/4 na primeira rodada),
  código de produto `5df3b5c`, release v0.23.0 com Windows, ZIP, APKs (versionCode 66) e `SHA256SUMS.txt` (digests
  remotos iguais). Portal PR124 merge `025d17fb3b638c144521f8943c565c3f189dfa6d`, Worker
  `5c899101-5196-46c1-b0ad-a54af1b1d5ef` (npm run verify 70/70 local; API, hashes, redirects, nota, catálogo e
  `/server/download` 401 conferidos em produção; Actions do repositório privado do portal bloqueado por limite de
  cobrança da conta). Backup privado sincronizado pelo Google Drive Desktop em
  `G:\Meu Drive\Tonal\Tonal Hub 0.23.0 — Memoria de Reproducao — 2026-12-08` (18 arquivos, 359.154.095 bytes) e
  `G:\Meu Drive\Softwares Smells Like Tech — Site e Apps\2026-12-08 — Portal e Tonal Hub 0.23.0 (025d17f)` (4 arquivos,
  66.712.956 bytes), ambos verificados por tamanho, SHA-256, CRC e clone de teste. Evidências:
  docs/release-0230-tests.json e docs/artifacts-0230.json. Commits documentais posteriores não significam rebuild.

## Fila restaurada — 0.23.1 (08/12/2026)

- Ler docs/PLAYBACK_QUEUE_0231.md. A fila que a memória de reprodução já aceitou não volta a ser janela parcial do Spotify. A regra é `spotifyWindowBlocksEditing` em `src/playback/PlaybackMemory` (Windows direto; Android via JNI). Não duplicar em QML/Java.
- Janela desconhecida continua bloqueada, como na 0.16.0. Abrir o app continua pausado; Play, Próxima, Anterior ou uma faixa da fila é que inicia o som.
- Windows e Android 0.23.1 / versionCode 67. Sem Spotify ao vivo, aparelho físico ou teste acústico nesta correção.

## Natal, Papai Noel e aba Letras — 0.23.2 (08/12/2026)

- Ler docs/NATAL_SANTA_LYRICS_0232.md. Windows e Android 0.23.2 / versionCode 68.
- Coreografia do Papai Noel no C++ compartilhado (`updateChoreography`). Regras:
  - trocar só na batida;
  - manter cada clipe pelo menos `kSantaMinClipMs` (4 s) ou 8 batidas;
  - sino no máximo a cada `kSantaAccentGapMs` (6 s);
  - sem batida confiável, modo ambiente.
  Não voltar a trocar clipe a cada pico de energia. `LivingSceneChecks` etapa 8 protege isso.
- Poses 10–13 (cerveja, guitarra, canto, cócegas) são números do JNI: não reordenar o enum. As regras puras do Android ficam em `ChristmasMoves.java` (checagem na JVM do CI), e as durações das reações batem com `santa-clips.json` e o QML.
- Toque no Papai Noel: reação sorteada com a duração do clipe; as cócegas duram dois ciclos e mostram o balão. O tick só desenha; nenhum relógio novo no Android.
- Estrela do seek: os sprites prata vêm de `packaging/generate-christmas-star-silver.py`, como cópia byte a byte para o Android.
- `MusicPanel` do Tonalify usa `externalLyrics`: a aba Letras vai à página do player. Não reintroduzir o segundo player flutuante.
- Sem teste físico, Spotify ao vivo, acústica ou medição de CPU/bateria nesta entrega. O clique atravessando o painel não foi reproduzido no harness.
- Entrega 0.23.2 (08/12/2026):
  - **App:** PR106, merge `92aac71ad1a45fd69b249ff0c8b4419f320e6c30` (CI 4/4), código de produto `093308d`.
  - **Release:** v0.23.2 com Windows, ZIP, APKs (versionCode 68) e `SHA256SUMS.txt`; digests remotos iguais.
  - **Portal:** PR131, merge `cfe4e82`, Worker `7da896cd-2206-4073-9c88-429b9e7dd8ee`.
    - `npm run verify` local 70/70.
    - O Actions do portal não iniciou por limite de cobrança da conta.
    - Em produção: API, hashes, redirects e catálogo conferidos.
  - **Backup privado:** Drive Desktop em `G:\Meu Drive\Tonal\Tonal Hub 0.23.2 — Natal, Papai Noel e aba Letras — 2026-12-08` (19 arquivos, inclui os quatro quadros-chave JPG) e no backup do portal (4 arquivos). Pastas `1AG2WaSCkGhNfx5pYh_nDEmLhGsjwALdK` e `1CeO2Wd9iuMdOUEVSRZr0-cpm0KB9v956`, ambas privadas.
  - **Evidências:** docs/release-0232-tests.json e docs/artifacts-0232.json.
  - Commits documentais posteriores não significam rebuild.

## Letras e traduções — 0.24.0 (09/12/2026)

- Ler docs/LYRICS_TRANSLATIONS_0240.md. Regras de busca, validação, cadeia de tradução, circuito, cache e alinhamento ficam em `src/lyrics` (Windows direto; Android via `LyricsJni.cpp`). Não duplicar em QML/Java: a UI só lê as linhas alinhadas (`LyricView.js` / `LyricView.java`).
- Três modos no painel existente, sem página nova. Trocar o modo nunca busca a letra de novo, nunca refaz uma tradução pronta e nunca toca no áudio ou na fila.
- Ordem da tradução: importada → IA contextual com a chave do usuário → DeepL → Google Cloud → Google web legado. IA e APIs pagas só com chave e autorização do usuário; isso não autoriza LLM em recursos simples nem modelo local.
- Validar artista (apelidos em `resources/lyrics/aliases.json`, cópia idêntica no Android), título, versão, duração (5 s sincronizada, 8 s texto) e ISRC. Nunca inventar ISRC, duração, licença ou tradução; lacuna fica marcada.
- Não raspar Melon, Genius, Letras, Uta-Net ou UtaTen. As fontes licenciadas continuam pendentes de contrato. NetEase, KuGou, QQ, Migu e o Google web seguem herdados, rotulados não oficiais, só em memória e desligáveis.
- Chaves só no Credential Manager (`Tonal/lyrics-<fonte>`) ou em `Secrets(lyrics)`. Logs e relatórios sem versos, traduções, chaves ou prompt.
- `[offset:]` LRC: tempo = carimbo − offset (padrão). Mudou no Android.
- Validação ao vivo: `TonalCompanionTests --live-lyrics <lista.json>` (só metadados na saída). Sem chaves de IA/DeepL/Google Cloud, Spotify tocando ou aparelho físico nesta entrega.

## Letras e traduções gratuitas — 0.25.0 (09/12/2026)

- Ler docs/LYRICS_FREE_SOURCES_0250.md. Sem IA, modelos ou chaves nas letras e traduções (pedido do usuário). Não reintroduzir APIs pagas, campos de chave ou LLM; a 0.25.0 apaga uma vez as chaves da 0.24.0.
- Tradução automática: MyMemory até a cota gratuita do dia, depois Google Tradutor, sempre com aviso (`translationNotice`). HTTP 429 do MyMemory com "MYMEMORY WARNING" no corpo é cota diária, não limite passageiro. Cota do MyMemory não passa pelo disjuntor.
- Busca: no máximo 8 s por faixa, com limite rígido; tradução 10 s. Pedidos de letra e tradução sem cookies (o NetEase devolve resultados genéricos quando o cookie `NMTID` volta).
- Unison exige crédito: link da letra e quem enviou. Sem raspagem; Uta-Net, UtaTen, Genius, LyricsTranslate e Letras são só link.
- O executável de teste precisa de `resources/lyrics/aliases.json` nos recursos, como os apps. `--live-lyrics` usa a organização `TonalLiveTests` para o saldo do MyMemory.
- Validação: motor 219/0, CTest 26/26, QML das letras 10/10, ao vivo em docs/lyrics-live-0250.json (UMAMI 4/11). Sem Spotify autenticado, aparelho físico ou app Android executado nesta entrega.
- Entrega 0.25.0 (09/12/2026): PR110 merge `fd72eac9f84e600794d8a28920fe949572eb8c1c` (CI 4/4; android-components passou na reexecução após HTTP 429 do Maven Central), código de produto `64499fa`, release v0.25.0 com Windows, ZIP, APKs (versionCode 70) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR138 merge `49270b6`, Worker `f4c6b7b0-b346-449d-96f0-e756086a0439` (npm run verify 70/70; API, hashes, redirects, catálogo e `/server/download` 401 conferidos). Backup privado pelo Drive Desktop: pastas `15wRy-6FI9ezSd61DSjHvdXMVMhuk8HzM` (15 arquivos) e `1v5aBJJJ8F8GktX_hUS8GUKQBICHfzKPy` (4 arquivos), ambas privadas. Evidências: docs/release-0250-tests.json e docs/artifacts-0250.json. Commits documentais posteriores não significam rebuild.

## Tradução no Android — 0.25.1 (09/12/2026)

- Ler a seção 0.25.1 de docs/LYRICS_FREE_SOURCES_0250.md. Todo pedido de letra e tradução leva o User-Agent do Tonal (`ChainConfig.userAgent`, `MusicLyrics.withUserAgent`). Sem ele o Android manda `Dalvik/…` e o Google devolve 302 para o captcha: foi a causa de "Tradução indisponível" no celular na 0.25.0.
- Redirecionamento de um tradutor encerra aquele serviço (`redirected`); não refazer verso a verso até estourar o orçamento.
- A cota do MyMemory é por IP; no celular (IP de operadora) pode vir esgotada na primeira música. Isso é esperado: o Google assume com aviso.
- Teste ao vivo Android: ação `lyricLiveTranslation` do benchmark, listas em files/lyric-live só no emulador. Nunca versionar as listas de versos. Sem teste em aparelho físico nesta correção.
- Entrega 0.25.1 (09/12/2026): PR112 merge `24bd04a86c4c57a89f5f6dcdee8813a9c97b40b2` (CI 4/4), código de produto `c4f3758`, release v0.25.1 com Windows, ZIP, APKs (versionCode 71) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR141 merge `1f39492`, Worker `598151e1-0fa3-4ecb-8527-8eb4893249cc` (npm run verify 70/70; API, hashes, redirects, catálogo e `/server/download` 401 conferidos). Backup privado pelo Drive Desktop: pastas `1RdN3axGycVywOACpFmtbQXyM2m3bukgp` (15 arquivos) e `1YUXt4Ob8VdLqy14n6FsXksLe3OxrGkbp` (4 arquivos), ambas privadas. Evidências: docs/release-0251-tests.json e docs/artifacts-0251.json. Commits documentais posteriores não significam rebuild.

## Quota, navegação no player e fontes recolhidas — 0.25.2 (14/12/2026)

- Ler docs/QUOTA_PLAYER_LYRICS_0252.md. O Windows não faz polling periódico de `/me/player` pausado, alinhado ao Android. Reprodução local 60 s, Connect remoto 30 s; comandos/eventos continuam reconciliando. Não encurtar `Retry-After` nem apagar bloqueios reais para esconder quota.
- Na página da música e no cabeçalho da letra, artista e álbum abrem suas páginas pelos IDs existentes de 22 caracteres, no Windows e no Android, sem consulta adicional nem mudança no motor/fila.
- Fonte da letra/tradução, crédito/link do Unison e privacidade ficam recolhidos em **Fontes e privacidade**. Um clique mostra, outro recolhe; o status e os avisos da tradução continuam visíveis.
- Validação: docs/release-0252-tests.json e docs/artifacts-0252.json. Sem Spotify autenticado ao vivo ou aparelho físico nesta correção. Publicação e backup devem ser registrados somente após evidência correspondente.
- Entrega 0.25.2 (14/12/2026): PR116 merge `97c86127638ec0775d497a356fe76a1c3418ea82` (CI 4/4), código de produto `827c468`, release v0.25.2 com Windows, ZIP, APKs (versionCode 72) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR145 merge `c2cd89c68669771281e45d99d7b89076fd114ba1`, registro PR146 merge `fb3edb83d7701efa21686fd4e266e93fed80eead`, Worker `c7f2afd1-7827-4af8-948a-13011da9851c` (npm run verify 70/70; Actions remoto sem etapas por cobrança; APIs, hashes, redirects, catálogo e `/server/download` 401 conferidos). Backup pelo Drive Desktop: `G:\Meu Drive\Tonal\Tonal Hub 0.25.2 — Quota, navegação e fontes — 2026-12-14` (15 arquivos/374.446.564 bytes) e `G:\Meu Drive\Softwares Smells Like Tech — Site e Apps\2026-12-14 — Portal e Tonal Hub 0.25.2 (c2cd89c)` (4 arquivos/87.195.139 bytes), com SHA-256/CRC/clone/fsck; conector `invalid_grant` e navegador indisponível, sem releitura remota/ACL. Commits documentais posteriores não significam rebuild.

## Virada no Guaíba — 0.26.0

- Ler docs/TONALIFY_VIRADA.md. Nove temas, 20 fundos de letra e 11 efeitos de transição. Preservar IDs antigos, JNI e catálogos em paridade.
- Relógio local entre −10 s e +15 s. Geometria compartilhada em src/visual/Virada.hpp. Android usa o relógio decorativo existente durante a festa. Fogos em voz separada e apenas com música local em reprodução e janela ativa. Nada no callback PCM.
- Som original gerado por packaging/generate-virada-sound.py e empacotado da mesma origem nas duas plataformas. Não alterar o relógio do sistema para testar.

## Testes da virada e do Natal — 0.26.1

- Ler docs/TONALIFY_VIRADA.md. Configurações gráficas → Festas executa uma prévia explícita com qualquer tema. Não alterar relógio, preferências, estado do player ou fila. Encerrar deve liberar o áudio imediatamente. Sem reprodução local, a prévia fica silenciosa.
- Natal real na página da música entre 24/12 às 23h59min50s e 25/12 às 00h00min15s. Virada mantém a janela anterior. Em ambos, respeitar as configurações de movimento.
- A arte de voo é uma pose nova ilustrada a partir do Papai Noel existente. Manter flight.webp idêntico no Android e no Windows. O voo e o lançamento dos presentes usam ChristmasFlight.hpp, JNI e o relógio decorativo. Cada WAV é PCM mono 24 kHz, 16 bits, 15 s. Sem trabalho novo no callback PCM.

## Abertura no Windows — 0.26.2

- Ler docs/WINDOWS_STARTUP_0262.md. Nunca comparar uptime de inicializações diferentes. Migrar política v1 sem recriar limites vencidos. Respeitar Retry-After e tentativa manual para 429 sem prazo.
- GraphicsSafety escolhe o backend antes do Qt e arma a tentativa apenas na instância principal antes de carregar a janela. Preservar nova tentativa manual e confirmação no primeiro quadro ou saída normal. Testar graphics_safety e spotify_recovery.

## Convidados da Jam — 0.26.3

- Ler docs/JAM_GUEST_SELECTION_0263.md. Um pedido que identifica a música toca essa música ou informa falha. Nunca voltar ao índice 0 quando `uid` ou endereço não são encontrados; campo vazio significa "não informado".
- `selection.rs`, `state/*.rs`, `model.rs`, `context_resolver.rs`, `queue_edit.rs` do librespot-connect e a leitura de comandos do librespot-core são as mesmas fontes no Windows, copiadas por `prepare-librespot-windows.py`. Mudança em `spirc.rs` precisa do trecho equivalente nesse script.
- `spotify:list:jam-list:` não se resolve (403). A lista da Jam é a fila do anfitrião.
- Músicas adicionadas por pessoas (`provider` queue) não são descartadas por pulos, corte de 80, contexto novo ou edição baseada em revisão antiga (16 revisões; 8 s sem revisão conhecida).
- Testes em `jam_tests.rs`, pelo motor real e sem rede. Sem Jam real entre duas contas, Spotify autenticado no Android ou aparelho físico nesta entrega.
- Entrega 0.26.3 (24/12/2026): PR121 merge `87afbcaaf3845ee6bd3ea01580e089f01662de0d` (CI 4/4), código de produto `7745af0`, release v0.26.3 com Windows, ZIP, APKs (versionCode 76) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR175 merge `6909122`, Worker `c5be3a6f-1854-4491-91f5-91a0974cf5f3` (npm run verify local 74/74; Actions sem iniciar por cobrança). Backup privado pelo Drive Desktop: pastas `1oA_rlvWC5MVXCH7x6CXjX9miM4ATQ6fM` (16 arquivos) e `1YgRuu5eo_4wJ5Rp1Z1MLU75hKfBu0Uc6` (4 arquivos). Evidências: docs/release-0263-tests.json e docs/artifacts-0263.json. Commits documentais posteriores não significam rebuild.

## Escolha do convidado na Jam — 0.26.4

- Ler docs/JAM_GUEST_SELECTION_0264.md. A Jam manda a escolha também como `transfer` da sessão inteira (`retain_original`). Testar sempre esse formato, com fila `q0`, `q1`… própria da Jam, ordem aleatória e `is_playing_queue`.
- O endereço decide: um `uid` que o contradiz é de outra música. Nunca voltar a casar só por `uid` quando há endereço, nem a usar a primeira da fila se `current_track` nomeia outra.
- Posição só vale na lista que veio no pedido. Com `uid` desconhecido, só em álbuns.
- `begin_load` zera o `play_request_id` em toda carga; `handle_failed_load` tenta três vezes antes de trocar de faixa. A cascata de chaves reinicia na terceira falha nas duas plataformas (lib.rs e LibrespotProcess).
- Registro da Jam: linhas `Tonal pedido` (`selection::describe`), sem nomes, contas ou aparelhos. Android compartilha pelo seletor do sistema; nunca enviar sozinho.
- Sem Jam real entre duas contas, Spotify autenticado ou aparelho físico. A causa exata da Jam relatada não está confirmada.
- Entrega 0.26.4 (26/12/2026): PR123 merge `5823195d82dbbcf201a5ec47522d4cd2e52574e1` (CI 4/4), código de produto `ba4350d`, release v0.26.4 com Windows, ZIP, APKs (versionCode 77) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR176 merge `f98bb10`, Worker `03a4e8f9-0631-4256-915f-979622b408d4` (npm run verify local 74/74; produção conferida). Backup privado pelo Drive Desktop: pastas `1yeQaIR5HjoGmcLmRB1InLtspa5t9tXWY` (16 arquivos) e `1b6IAmyJ9wDoCvETLTF9VsguQbauKAuxv` (4 arquivos). Evidências: docs/release-0264-tests.json e docs/artifacts-0264.json. Commits documentais posteriores não significam rebuild.

## Log da busca do Text to Tonalify — 0.27.0

- Ler docs/TEXT_SEARCH_LOG_0270.md. Texto e nome do arquivo só em `src/playlist/SearchLog` (Windows direto, Android por JNI). Não duplicar o formato em QML ou Java.
- `Lookup::trace()` explica o que foi consultado: ao criar uma etapa nova na busca, registrar também a consulta e a falha. Máximo de 48 linhas por música; discografia resumida por cadastro.
- Falha técnica ou busca incompleta nunca aparece como "não encontrada". Seções do log usam as mesmas chaves da tela de revisão.
- O log não leva conta, token, aparelho ou identificador do rascunho, e só sai do app pelo seletor de arquivos. Logs reais do usuário não entram no Git.
- Smoke `tests/android/text_log_smoke.py` salva de verdade pelo seletor do sistema na AVD.
- Entrega 0.27.0 (30/12/2026): PR125 merge `6a7f13bc2caae37845072615c4428b80766b767e` (CI 4/4; android-components passou na repetição, após falha de foco no emulador do CI), código de produto `8fd4b18`, release v0.27.0 com Windows, ZIP, APKs (versionCode 78) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR202 merge `c51c8e1`, Worker `3464056a-8411-47d1-ac83-c3c5de50e89e` (npm run verify local 82/82; produção conferida). Backup privado pelo Drive Desktop: pastas `1e1w1Jgl1Lk4rTvKriRh_UPU9ORUZSi7c` (16 arquivos) e `1iC2Hd7kUAygI7UetTW0uIEo1d7bOdOxB` (4 arquivos). Evidências: docs/release-0270-tests.json e docs/artifacts-0270.json. Commits documentais posteriores não significam rebuild.

## Perfil, sugestões e limite ao salvar — 0.28.0

- Ler docs/TEXT_SEARCH_IDENTITY_AUTOCOMPLETE_0280.md. Regras em `TextPlaylistCore` e `SearchSuggest` (C++ compartilhado); QML e Java só desenham, marcam o tempo e consultam.
- O limite de 500 vale só ao salvar (pedido do usuário, 30/12). A revisão aceita até 1.000 linhas ativas; `addProblem` e `overLimit` são as únicas contas. Não voltar a recusar música nova por causa do total da lista.
- Perfil fixado decide pelo ID. Nomes em alfabetos diferentes só se juntam com a confirmação da pessoa; título em outro alfabeto nunca entra sozinho.
- Busca rápida sem resultado continua em uma consulta. Buscas por texto vêm antes da discografia. Medir consultas ao mexer na ordem.
- Sugestões: abrir a janela não consulta; 400 ms, 4 por janela, 40 por lista, zero durante 429. Escolher uma sugestão é UserOverride e não consulta.
- O Cursor instalou em `core.hooksPath` um gancho que acrescenta `Co-authored-by` com o e-mail pessoal. Conferir `git log --format=%B` antes do push.
- Smoke `tests/android/text_identity_smoke.py` na AVD dedicada. Sem Spotify ao vivo ou aparelho físico nesta entrega.
- Entrega 0.28.0 (30/12/2026): PR127 merge `b91d3a89cc8e8e37b14f9ac2058231ac13e58420` (CI 4/4), código de produto `883664e`, release v0.28.0 com Windows, ZIP, APKs (versionCode 79) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR205 merge `4aa47b0`, Worker `7d8287e1-56be-4397-89f7-ef959ca09afb` (npm run verify local 82/82; Actions sem iniciar por cobrança; produção conferida). Backup privado pelo Drive Desktop: pastas `10bGUNNZds_k-PGqE53ThXy-Bp2KhMBou` (16 arquivos) e `1PEHhae15LqFlkQBByoK34GK-WOczO8Wg` (4 arquivos). Evidências: docs/release-0280-tests.json e docs/artifacts-0280.json. Commits documentais posteriores não significam rebuild.

## Logs dev e retomada — 0.29.0

- Ler docs/DEV_LOGS_0290.md. Formato, privacidade, arquivo, vigia de travamento e resumo só em `src/diagnostics/DevLog` (Windows direto, Android por `DevLogJni.cpp`). QML e Java só entregam textos e mostram a tela.
- `note()` / `DevLog.write` nunca no callback PCM nem em laço rápido. Sinais frequentes (como `diagnosticsChanged`, a cada 100 ms) só registram quando o texto muda, sem os contadores.
- O log não leva conta, token, e-mail, URL ou nome de aparelho, e só sai do app pelo seletor ou pelo compartilhamento escolhido. Logs reais do usuário não entram no Git.
- No Android, encerramento pelo sistema não é queda: o motivo vem de `ApplicationExitInfo`.
- Memória de reprodução: gravar sempre por `mergePlaybackMemory` com a origem da fila. Uma gravação que só conhece a música atual nunca substitui a fila salva.
- A retomada só acaba com a confirmação do motor (`awaitingResume` no Windows, `confirmResume` no Android). Não voltar a apagar o estado restaurado ao enviar o comando, nem a usar `transferTo` com motor vazio quando há fila conhecida.
- Entrega 0.29.0 (30/12/2026): PR130 merge `bd86be84a7f977c4b7cc3cb5ed6992fa32b74445` (CI 4/4; android-components passou na repetição, após falha de foco no emulador do CI), código de produto `3ad7fc1`, release v0.29.0 com Windows, ZIP, APKs (versionCode 80) e `SHA256SUMS.txt` (digests remotos iguais). Portal PR207 merge `c4aeae3`, Worker `256eb320-b57d-4bff-a21b-64e59f7e939c` (npm run verify local 85/85; Actions sem iniciar por cobrança; produção conferida). Backup privado pelo Drive Desktop: pastas `1aVKhfKTFwyfwPS4aZa3FRXPg91KoFuPg` (16 arquivos) e `1ZTAoSvD8fTg-8ppL9zGhDzcUGVB4kpiL` (4 arquivos). Evidências: docs/release-0290-tests.json e docs/artifacts-0290.json. Commits documentais posteriores não significam rebuild.
- Notas de atualização: o Android até a 0.29.0 recusa a atualização inteira quando `notes` da API do portal passa de 2.000 caracteres (aconteceu na 0.28.0 e na 0.29.0; corrigido no portal em 31/12, PR208). O `main` já corta o texto (`CatalogFormat.updateNotes`), mas aparelhos antigos continuam recusando: escrever no portal só a novidade da versão, até 2.000 caracteres.
