# Tonal Hub · Tonalify · IndieTonal

Player pessoal para **Windows e Android**, com catálogo Spotify no Tonalify,
fontes independentes no IndieTonal e uma biblioteca pessoal de favoritos,
playlists, estatísticas, letras e apresentação visual.

Este projeto deriva do **Tonal**, criado por **Matheus Nunes (natheus)**,
irmão de Maicon Nunes: [natheus/tonal-player](https://github.com/natheus/tonal-player).
A base original C++/Qt e a integração inicial Spotify são de Matheus. As
extensões deste fork preservam os [créditos](CREDITS.md) e a [licença MIT](LICENSE).
As entregas pessoais não são releases oficiais do projeto original ou do Spotify.

**0.29.0 · Logs dev e retomada da fila**

O Tonalify e o IndieTonal registram falhas, travamentos e quando está tudo bem em **Configurações → Logs dev**, com exportação em TXT. Fechar e reabrir o app passa a manter a fila inteira e o ponto da música. Vale no Windows e no Android. [O que é registrado, regras e testes](docs/DEV_LOGS_0290.md).

**0.28.0 · Text to Tonalify: sugestões, perfil certo e trocas em playlist cheia**

**Editar busca** sugere gravações enquanto você digita. A revisão percebe quando o artista tem outro nome no Spotify e pergunta se é o mesmo. Um rascunho de 500 músicas aceita trocar as que faltaram: o limite de 500 vale só ao salvar. Vale no Windows e no Android. [Regras, consultas e testes](docs/TEXT_SEARCH_IDENTITY_AUTOCOMPLETE_0280.md).

**0.27.0 · Text to Tonalify: log da busca**

Na revisão, **Baixar log da busca** salva um TXT com as músicas não encontradas, o motivo de cada uma, o que foi consultado e os resultados mais próximos. O arquivo começa com a lista do que falta, para trocar as músicas e fechar a playlist. Vale no Windows e no Android. [Conteúdo, regras e testes](docs/TEXT_SEARCH_LOG_0270.md).

**0.26.4 · Jam: a escolha do convidado, agora também pela sessão da Jam**

A Jam pode mandar a escolha do convidado como atualização da sessão inteira, e nesse formato a 0.26.3 ainda podia tocar outra música. O motor agora segue a música pedida, tenta de novo se ela não carregar e guarda um registro que o anfitrião pode compartilhar no Android. [Causas, regras e testes](docs/JAM_GUEST_SELECTION_0264.md).

**0.26.3 · Jam: a música escolhida e a fila dos convidados**

Quando um convidado da Jam escolhe uma música, o Tonalify toca exatamente ela, e não outra da mesma banda. As músicas que os convidados põem na fila deixam de sumir quando várias pessoas mexem juntas. Vale no Windows e no Android; basta atualizar o aparelho do anfitrião. [Causas, regras e testes](docs/JAM_GUEST_SELECTION_0263.md).

**0.26.2 · Abertura do Windows e cota do Spotify**

O Windows deixa de reaplicar esperas antigas do Spotify e de atribuir falha gráfica à segunda abertura que só ativa a janela. O Android acompanha a versão sem mudanças funcionais. [Diagnóstico e testes](docs/WINDOWS_STARTUP_0262.md).

**0.26.1 · Prévias de Natal e Ano-Novo no Windows e no Android**

Em **Configurações gráficas → Festas**, use **teste da virada** ou **teste do Natal**. A prévia dura 25 segundos e funciona em qualquer tema. Para ouvir os efeitos, deixe uma música tocando no aparelho. O Natal ganha contagem, trenó com renas, presentes e uma saudação falada. [Como testar e quando acontece](docs/TONALIFY_VIRADA.md).

**0.26.0 · [Virada no Guaíba](docs/TONALIFY_VIRADA.md)**

O novo tema traz fogos sobre a orla de Porto Alegre, relógio no play, marcador de cometa e contagem regressiva na passagem do ano. À meia-noite local, o último número vira o ano novo, com HAPPY NEW YEAR e fogos sonoros sobre a música. As letras ganham os fundos Virada no Guaíba e Reflexos de ouro e uma paleta opcional. Com Órbita estéreo, Fita ao contrário, Rádio de bolso, Pulso crescente e Jato de guitarra, o Tonalify oferece 11 transições e o modo Aleatório em qualquer tema.

**0.25.2 — Quota, navegação e letras mais limpas (Windows e Android):** o Tonalify para Windows não faz mais consultas periódicas ao Spotify enquanto está pausado; durante a reprodução, os intervalos são de 60 s no aparelho local e 30 s em Connect remoto. Na página da música, o nome do artista abre a página da banda e o nome do álbum abre o álbum. As fontes e as informações de privacidade das letras ficam recolhidas e aparecem com um clique em **Fontes e privacidade**. Detalhes: [docs/QUOTA_PLAYER_LYRICS_0252.md](docs/QUOTA_PLAYER_LYRICS_0252.md).

**0.25.1 — Tradução no Android:** o celular voltou a traduzir as letras. A 0.25.0 pedia a tradução sem se identificar, e o Google recusava o pedido. Agora o app sempre se identifica, e a cadeia passa ao aviso imediatamente se o Google recusar.

**0.25.0 — Letras e traduções gratuitas (Windows e Android):**
- **Sem IA e sem chaves:** as letras vêm de fontes gratuitas (LRCLIB, Unison, Karalyr, NetEase, QQ Music, KuGou, Migu e lyrics.ovh), com crédito a quem enviou a letra no Unison.
- **Tradução automática:** MyMemory até acabar a cota gratuita do dia; depois o Google Tradutor assume e o painel avisa.
- **Busca mais rápida:** até 8 s por música. Nas fontes asiáticas, o título também casa pela grafia japonesa romanizada ou pelo álbum.
- **Fontes das letras e das traduções:** Testar fontes, links para buscar a letra em outros sites e importação de TXT, LRC ou SRT.

Ver [docs/LYRICS_FREE_SOURCES_0250.md](docs/LYRICS_FREE_SOURCES_0250.md).

**0.24.0 — Letras e traduções (Windows e Android):**
- **Três modos no painel de letras:** Original, Original + tradução e Só tradução. A troca é imediata, sem parar a música.
- **Busca mais rigorosa:** confere artista (inclusive grafias japonesas, coreanas e chinesas), título, versão e duração, e mostra de onde veio a letra.
- **Traduções:** importada por você, IA contextual ou DeepL com a sua chave, Google por último, sempre alinhadas aos versos e com a fonte visível.

Ver [docs/LYRICS_TRANSLATIONS_0240.md](docs/LYRICS_TRANSLATIONS_0240.md).

**0.23.2 — Natal, Papai Noel e aba Letras (Windows e Android):**
- **Papai Noel:** dança, canta, toca guitarra, brinda e acena ao longo da música, trocando de clipe na batida. Ao toque ou clique, reage, às vezes com cócegas e um "Hô hô hô!".
- **Estrela do seek:** alterna entre ouro e prata enquanto gira.
- **Windows:** a aba Letras dos favoritos abre a página do próprio player e as Configurações gráficas foram reorganizadas.

Ver [docs/NATAL_SANTA_LYRICS_0232.md](docs/NATAL_SANTA_LYRICS_0232.md).

**0.23.1 — Fila restaurada (Windows e Android):** ao reabrir o app, a fila lembrada pela memória de reprodução volta a aceitar Limpar, Editar, modos, Ordenar e a troca de faixa. Uma fila que o Spotify só mostrou em parte, e que o app não tinha aceito, continua protegida. O app abre pausado. Ver [docs/PLAYBACK_QUEUE_0231.md](docs/PLAYBACK_QUEUE_0231.md).

**0.23.0 — Memória de reprodução nos apps (Windows e Android):** ao fechar e reabrir o Tonalify ou o IndieTonal, o app lembra a última música, a posição, o álbum/playlist e a fila em execução (até 500 faixas, mantendo ordem, Aleatório, Repetição e Descoberta). Ele reabre pausado, sem tocar sozinho — basta clicar em **Play** para continuar exatamente de onde estava, com o núcleo compartilhado em C++20 descartando credenciais e URLs autenticadas antes de salvar. Ver [docs/PLAYBACK_MEMORY_0230.md](docs/PLAYBACK_MEMORY_0230.md).

**0.22.2 — Música de convidado da Jam (Windows e Android):** a música que um amigo adiciona na Jam é pré-carregada a tempo da transição. No Android, ela aparece com o nome, os artistas e a capa informados pelo próprio motor, e a barra de tempo acompanha a nova faixa em vez de parar no fim da anterior. Ver [docs/JAM_GUEST_TRACK_0222.md](docs/JAM_GUEST_TRACK_0222.md).

**0.22.1 — Nome da faixa, origem em lote e modos sobre a seleção inteira (Windows e Android):** o Android não grava mais "Faixa Spotify • <código>" como nome de uma faixa ainda desconhecida e corrige os nomes antigos. A origem dos artistas da fila é consultada em lotes, cobre todos os artistas de cada faixa e mostra a porcentagem. Shake, Aleatório e Descoberta valem para a playlist inteira. Nova ordenação Posição 1 → fim / fim → 1. Ver [docs/TITLE_ORIGINS_FULL_MODES_0221.md](docs/TITLE_ORIGINS_FULL_MODES_0221.md).

**0.22.0 — Pesquisa na fila e ordenação da playlist inteira (Windows e Android):** ordenar uma playlist, álbum ou Músicas Curtidas carrega todas as páginas antes (até 10.000 músicas), em vez de só as já exibidas. A fila ganha **Pesquisar na fila**, com resultado enquanto digita, por música, artista, álbum, gênero, cidade e país de origem (MusicBrainz); **Tocar** toca um resultado sem mexer no resto da fila e **Fila só com esta busca** deixa só os resultados. Ver [docs/QUEUE_SEARCH_FULL_SORT_0220.md](docs/QUEUE_SEARCH_FULL_SORT_0220.md).

**0.21.2 — Natal vermelho e dourado, ícone com gorro e perfil das playlists (Windows e Android):** tema Natal no vermelho do Papai Noel com dourado; ícone vermelho com gorro; o Text to Tonalify confere no Spotify se a playlist ficou fora do perfil, corrige uma vez e explica que **Tornar privada** só existe no app do Spotify (botão Abrir no Spotify). Correção no Windows com a mesma numeração: o tema atualiza o ícone dos atalhos (barra de tarefas, Menu Iniciar e Área de Trabalho). Ver [docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md](docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md).

**0.21.1 — Janela no estilo do app e menu Backup (Windows; Android com a mesma versão):** minimizar, maximizar e fechar numa barra nas cores de cada app (Tonalify, IndieTonal e Tonal Hub), com arrastar, encaixe nas bordas e redimensionamento do Windows; o app reabre no mesmo lugar e tamanho, maximizado ou restaurado, como foi fechado. O backup fica só no menu principal, no submenu **Backup** (sincronizar agora, configurar o Google Drive, exportar e restaurar arquivo), sem abrir o painel Sua música, e o realce dos menus voltou a ser legível. Detalhes em [docs/WINDOW_CHROME_BACKUP_MENU_0211.md](docs/WINDOW_CHROME_BACKUP_MENU_0211.md).

**0.21.0 — Backup no Google Drive e correções de playlists:** digite o e-mail Google e confirme na tela do Google; preferências, escutas, estatísticas, favoritas, playlists pessoais e rascunhos vão para a pasta oculta do app no seu próprio Drive, ao abrir, diariamente, semanalmente ou à mão. Windows e Android com a mesma conta mesclam os dados sem apagar nada que você não tenha excluído. Editar uma playlist não falha mais com HTTP 400 por causa de texto com entidades ou quebras de linha, e o menu diz o que a API do Spotify realmente muda: mostrar ou ocultar do perfil; a privacidade do app do Spotify abre no próprio app. Detalhes em [docs/DRIVE_BACKUP_PLAYLIST_DETAILS_0210.md](docs/DRIVE_BACKUP_PLAYLIST_DETAILS_0210.md) e [docs/GOOGLE_DRIVE_SYNC_DESIGN.md](docs/GOOGLE_DRIVE_SYNC_DESIGN.md).

**0.20.0 — Exportar playlists, ações de playlist e limite da fila:** exporte playlists salvas (pessoais e da conta Spotify) em TXT reimportável ou CSV completo pelo Text to Tonalify; edite, torne pública ou privada, exclua, compartilhe com link e cartão personalizável e adicione playlists e álbuns inteiros à fila. A fila aceita até 500 músicas e avisa quando o limite corta uma adição. Detalhes em [docs/PLAYLIST_EXPORT_QUEUE_0200.md](docs/PLAYLIST_EXPORT_QUEUE_0200.md).

**0.19.2 — Animações que se mexem e Configurações gráficas no menu principal:** partículas visíveis e em movimento (antes quase paradas, pequenas e atrás da capa), Papai Noel acompanhando play/pausa/troca de faixa e reagindo a clique/toque, laço de quadros do Android que não morre mais na abertura, menu gráfico enxuto (qualidade, o que se mexe, tamanho da capa e do Papai Noel) e escolha das fontes das letras no menu principal. Ver [docs/GRAPHICS_SETTINGS_0192.md](docs/GRAPHICS_SETTINGS_0192.md).

**0.19.1 — Correção do esgotamento contínuo de quotas Spotify e Papai Noel 3D Multi-Clipes:** elimina o polling contínuo em pausa no Android/Windows, remove chamadas redundantes de `/artists/{id}` e rajadas na abertura do catálogo, corrige o cálculo de cooldown após reinicialização do aparelho, limpa bloqueios ao trocar de `Client ID`, adiciona cache de sessão com fallback `stale-while-429` e entrega 7 novas animações 3D dedicadas do Papai Noel (`idle`, `sway`, `dance-b`, `accent`, `handoff`, `skip-turn`, `farewell`) sincronizadas com `LivingSceneEngine` ao lado do clipe original de 81 quadros (`santa.webp`). [Detalhes e limites](docs/SPOTIFY_QUOTA_SANTA_0191.md).

**0.19.0 — Living Sound 3D em todos os temas/letras, Repertório V2 e 5+ fontes alternativas de letras:** fundos 3D cinematográficos e partículas interativas em 3 planos de profundidade para todos os 8 temas e 17 cenários animados das letras (6 perfis de qualidade com proteção de áudio e fallback ambiente honesto); busca de letras em cascata com LRCLIB + 5 fontes HTTPS alternativas (`NetEase`, `KuGou`, `QQ Music`, `Migu`, `lyrics.ovh`) + `.lrc`/`.txt`/tags locais configuráveis; normalização de gêneros (eliminando IDs numéricos e tags não musicais), estatísticas de período integral separando clima sonoro de temas das letras, formação estruturada de bandas encerradas e curvas de crossfade `equal-power`/`linear`/`adaptive`. [Detalhes e limites](docs/REDESIGN_REPERTOIRE_VALIDATION.md).

**0.18.3 — Rascunhos e discografia completa no Text to Tonalify:** a busca na discografia agora lê tudo (álbuns, singles, coletâneas, participações) e só diz "conferida" quando terminou; cadastros duplicados do mesmo artista são reconhecidos; rascunhos com pergunta ao sair e "Adicionar mais músicas" à mesma playlist. [Detalhes e limites](docs/TEXT_DRAFTS_DISCOGRAPHY_0183.md).

**0.18.2 — Text to Tonalify por artista e estilo das letras:** o Text to Tonalify confirma o artista antes do título, separa homônimos, procura na discografia do artista antes de desistir e mostra o motivo de cada decisão (encontrada, equivalente, versão alternativa, artista errado, não encontrada, indisponível, erro). Fontes e cores das letras ganham 12 fontes e 12 efeitos com prévia no próprio menu e um trilho arco-íris de 0 a 1000 com ajuste fino. [Detalhes, matriz antes/depois e limites](docs/TEXT_MATCHING_LYRIC_STYLE_0182.md).

**0.18.1 — Plays, ordenação da fila e bastidores:** plays abreviados (4,5M, 200,5K) em artistas, álbuns, playlists e na fila. A ordenação virou um botão **Ordenar**, também na fila. A posição no mundo só aparece para artistas realmente ranqueados. O Bastidores do artista mostra integrantes, origem, início, idades registradas e as cidades com mais ouvintes. O botão Seguir ganhou novo estilo. [Detalhes e limites](docs/PLAYS_SORT_ARTIST_0181.md).

**0.18.0 — Biblioteca, estatísticas e transições sem silêncio:** siga artistas e favorite álbuns/playlists no Spotify; no IndieTonal esses dados ficam no aparelho e no backup. Artistas exibem seguidores, ouvintes mensais, plays e ouvintes por cidade quando disponíveis. Playlists ganham nove ordenações temporárias. O resumo de gêneros e clima não usa mais modelo e apaga os pesos Qwen antigos. **Tirar silêncio** remove somente zeros digitais no fim da atual e começo da próxima, com ou sem crossfade. [Detalhes e limites](docs/LIBRARY_POPULARITY_SILENCE_0180.md).

**0.17.8 — Transições corrigidas pela auditoria TH-006/TH-009:** no Android a música atual volta a ser lida adiantada na velocidade do motor, então a mescla tem a próxima de verdade. A segunda transição não pula mais a música, e a barra e a letra contam o áudio guardado. No Windows, seek e pulo não perdem o começo da nova posição. Nas duas plataformas, o fim natural da fila toca até o fim. [Auditoria](docs/audit/TH006_TH009_AUDIT.md).

**0.17.7 — Transições com mais tempo de preparação:** a captura começa 6 s mais cedo para a próxima música carregar antes da mescla, evitando a troca sem efeito por `next-not-prepared`. A pré-rolagem de 2,5 s e a exigência de áudio real da próxima permanecem. [Detalhes](docs/TRANSITIONS_0170.md).

**0.17.6 — Correção do seek Android:** avançar pela seekbar não deixa mais o áudio esperando indefinidamente por um marcador de transporte, e as transições voltam a poder ser armadas depois do seek. [Detalhes](docs/TRANSITIONS_0170.md).

**0.17.5 — Motor e playlists mais robustos:** corrige o crash da página da música no Android, usa eventos tipados de transporte e fila limitada nas transições, permite adicionar playlists inteiras à fila e acrescentar textos revisados a playlists Spotify existentes pelo Text to Tonalify. [Detalhes](docs/TRANSITIONS_0170.md).

**0.17.4 — Transições corrigidas no Android:** a música atual e a próxima voltam a tocar juntas no fim. O fim da atual não é mais confundido com falta de dados, e a mescla só começa com o começo da próxima já guardado. Testado com o Spotify real no Windows. [Detalhes](docs/TRANSITIONS_0170.md).

**0.17.3 — Transições que mesclam de verdade:** a música atual e a próxima tocam juntas no fim, com o efeito, terminando exatamente no último instante da atual. Novo controle de quanto do começo da próxima entra na mescla (3 a 10 s). [Detalhes](docs/TRANSITIONS_0170.md).

**Windows 0.17.2 — Se o DirectX do Windows falhar ao abrir, o app troca para OpenGL e avisa o motivo.** [Detalhes](docs/WINDOWS_GRAPHICS_0172.md).

**0.17.1 — Transições fluidas:** o fim da música atual e o começo da próxima ficam no buffer antes da mescla, sem travar nem pausar.

**0.17.0 — Transições de DJ entre as músicas da fila.**

Ligue **Transições** e escolha um efeito fixo ou Aleatório: Fade cruzado, Eco
de despedida, Troca de graves, Freio de vinil, Banho de reverb ou Loop
acelerado, com mesclagem de 3 a 10 segundos. **Colocar como próxima** agora
fica sempre à frente de **Adicionar à fila**, e a letra ganhou um cabeçalho só
de ícones, com tradução automática e sincronia azuis quando ligadas.
[Transições, fila e letra](docs/TRANSITIONS_0170.md).

**Windows 0.16.4 — Corrige a abertura do instalador baixado pelo atualizador.**

**0.16.3 — Dois cliques ou toques iniciam a faixa escolhida e preservam as demais músicas da fila.**

O limite conta a faixa atual. O Windows e o Android consultam o portal ao
abrir e exibem as mudanças antes de oferecer o download.

Veja quantas músicas, álbuns e artistas vêm a seguir e quanto tempo a fila
dura. Arraste as músicas ou marque várias para subir, descer e excluir.
**Adicionar à fila** mantém a sequência em que você adicionou as músicas.
[Como editar a fila](docs/QUEUE_EDITOR_01514.md) · [Downloads](https://github.com/mikerock12/tonal-hub/releases/latest).

## Atualização 0.15.13 — Descoberta 2+1 sem gêneros do Spotify

A descoberta voltou a sugerir músicas usando os estilos da seleção e
dados públicos. [Pacotes e hashes](docs/artifacts-01513.json) · [Testes](docs/release-01513-tests.json).

## Atualização 0.15.12 — espera do Spotify por rota

Corrige uma regressão da 0.15.11: a espera do Spotify para a discografia estava
bloqueando a API inteira. O bloqueio agora acompanha a rota que o recebeu,
preservando o prazo exigido pelo serviço. Álbuns e playlists também mostram
causa e nova tentativa no Windows, sem modificar a reprodução ao navegar.

[Diagnóstico e correção](docs/COLLECTIONS_ROUTING_01512.md) ·
[Teste autenticado de leitura](docs/collections-routing-live-01512.json) ·
[Créditos](CREDITS.md) · [Contexto](contexto.md).

Verificação real confirmou HTTP 200 para álbuns/faixas e playlists/itens usando o
cliente corrigido com o bloqueio da discografia ativo. Sem streaming, comandos
de áudio ou teste no Android físico. A discografia permanece sujeita ao prazo
real do Spotify; esta versão não elimina um bloqueio do serviço.

## Atualização 0.15.3 — reprodução estável e Jam com avisos

Corrige as músicas que passavam sozinhas quando a sessão Spotify parava de
entregar chaves de áudio: o Tonal reconecta e volta à primeira faixa pulada.
No PC, o volume não salta mais após um reinício do motor e o mudo restaura o
volume anterior. No Android, fones e carro deixam de abrir o app Spotify em
segundo plano. O Jam mostra, no canto inferior esquerdo, quem entrou ou saiu e
o que mudou na fila; ao iniciar, o convite é compartilhado (Android) ou copiado
(PC), pois os amigos entram pelo link. Autoria de faixas não é inferida.
[Correções e limites](docs/SKIP_VOLUME_JAM_0153.md).

## Atualização 0.15.2 (histórico) — análise que pode continuar

Corrige o leitor que atingia o limite de tempo antes da primeira interpretação.
A preparação, geração e conferência agora têm retomada privada: **Continuar
análise** preserva o avanço mesmo com zero leituras concluídas. Cada ação
processa uma faixa pendente do lote de até oito, mantendo 90 s, uma thread e
execução somente com a música pausada pelo usuário. O APK inclui um backend
ARM64 otimizado, selecionado somente em CPUs compatíveis, com alternativa genérica.

Atualize sem desinstalar para reutilizar o mesmo modelo Qwen3.5 2B e os dados.
Os testes confirmaram retomada no Windows e em emulador Android com pesos reais;
o POCO X7 Pro físico ainda precisa de nova validação. A interpretação permanece
experimental: a conferência pelo próprio modelo não comprova o significado.
[Correção, uso e limites](docs/READER_RESUME_0152.md).

## Atualização 0.15.1 (histórico)

A tela inicial incorpora os álbuns ouvidos neste aparelho, mais ouvidos e
álbuns dos seus artistas para explorar. A página da música fica mais limpa,
com uma casa para voltar ao início. O menu da faixa permite colocá-la como
próxima ou última da fila. Os controles de letras em tela cheia incluem
**Atualizar letra**, com nova busca que ignora o cache da faixa.

Mover uma banda ativa o equalizador; o bypass mestre continua prevalecendo.
Há uma opção explícita de HRTF para caixas/carro, **experimental**, sem
calibração acústica ou cancelamento de crosstalk.
[Como funciona e limites](docs/HOME_QUEUE_AUDIO_0151.md).

O leitor local v4 apresenta leituras por faixa, cobertura e continuação de
resultados parciais. O modelo opcional passa a Qwen3.5 2B Q4_K_M (cerca de
1,2 GiB), com inferência apenas durante pausa escolhida pelo usuário nas duas
plataformas. A avaliação real ainda teve cobertura limitada, **1/4** leituras
aceitas: não é garantia de interpretação. [Avaliação](docs/LOCAL_STORIES_QUALITY_0151.md).

**Jam experimental:** painel de sessão e participantes, cópia de convite e
avisos de entrada/alteração da fila. Não simula aprovação de participantes nem
atribui músicas a alguém sem identificação do serviço. A participação entre
contas com Spotify nativo ainda precisa ser validada.
[Integração e evidências](docs/JAM_RESEARCH.md).

## Estatísticas e histórias 0.15.0 (histórico)

Estatísticas e backup ficam sempre no topo. Seu ritmo cobre de uma semana a
**Desde o começo**, com histórico SQLite sem expiração de 180 dias e tamanho
real da biblioteca/último backup no rodapé. O card de histórias da 0.15.0 usava
até oito letras do período com **Qwen2.5 0.5B + llama.cpp**, inteiramente local.
A frase genérica gerada falhou na aceitação física do usuário; consulte a
correção e as limitações da 0.15.1 acima.
O modelo aberto é opcional (468,6 MiB), carregado somente durante a análise em
processo separado. Não avalia seu humor ou saúde.

[Como usar, limites e validação](docs/STATISTICS_STORIES_0150.md) ·
[Proveniência e licenças](third_party/LOCAL-STORIES.md).

## Correção Windows 0.14.1

O volume acompanha o arraste, sem esperar soltar. Comandos são agrupados e
serializados por dispositivo; respostas antigas não puxam a barra de volta.
Roda do mouse: dois pontos percentuais por passo, respeitando o delta e
acumulando movimentos finos. O percentual aparece ao apontar/arrastar.
[Detalhes e validação](docs/VOLUME_WINDOWS_0141.md). Android permanece 0.14.0.
Validação complementar: **CTest Windows 10/10**, além dos 10 cenários de
volume, QML 20/20 e runtime dos três programas. Tentativas iniciais e limites
permanecem no [relatório](docs/volume-windows-0141-tests.json).

## Novidades 0.14.0

A página da música tem três seções que ocupam a área disponível: **Música,
Letra e Artista**, com navegação vertical e atalhos. Compartilhe o link Spotify
com um cartão de capa, cores e estilos personalizados. Fatos do MusicBrainz
com fonte identificada e sugestões editoriais por estilo completam a seção Artista.
No Android, **Criar playlist → Criar com setlist.fm** importa shows para a revisão
nativa do Text to Tonalify, com chave própria guardada no Android Keystore.
[Guia e limites](docs/SONG_PAGES_SHARE_SETLISTS_0140.md).

## Novidades 0.13.3

No Android, trocar o tema muda o ícone sem fechar o Tonalify; a música e a
tela continuam. [Detalhes](docs/NOTIFICACAO_ICONE_0132.md#0133-trocar-o-tema-sem-fechar-o-app).

## Novidades 0.13.2

A notificação do Android mostra a **capa do álbum, a música e a banda**, com a
barra de posição real. O **ícone** do app acompanha o tema: na tela inicial e
na notificação do Android e na janela/barra de tarefas do PC.
[Detalhes](docs/NOTIFICACAO_ICONE_0132.md).

## Novidades 0.13.1

Todos os controles ficam juntos da barra de progresso: **Shake, Aleatório,
anterior, tocar, próxima, Repetir e Descoberta 2+1**. No PC, os modos passam
a valer na hora para a fila atual, sem recomeçar a música, e o painel Fila
mostra a nova ordem. A **repetição** (fila ou uma faixa) agora funciona no PC
e chegou ao Android. [O que mudou e por quê](docs/REPETICAO_MODOS_0131.md).

## Novidades 0.13.0

Seis **temas** no PC e no celular, com os mesmos nomes: Tonal Azul, Aurora,
Pôr do sol, Neon, Oceano e Grafite suave. Cada um muda as cores e também a
barra de progresso e o marcador dela (anel, pílula, losango, halo, barra maior
para o toque). Escolha em **Conta → Temas**; vale na hora, sem parar a música.

**Aplicar e reproduzir fila** com Descoberta 2+1, Shake ou Aleatório não
recarrega mais a música atual no Android; no PC, o ajuste acontece na posição
em que o áudio já está. **Seek** fluido: a barra não volta sozinha e o PC envia
um único pedido ao soltar. [Causas, correções e limites](docs/TEMAS_SEEK_FILA_0130.md).

## Novidades 0.12.0

Descoberta 2+1 preservada ao usar Shake/Aleatório e ao reabrir a fila.
Busca automática de letras das candidatas, com análise local, cache limitado
e opção de desligar. A fila confirmada não muda durante a análise.
BPM, timbre e tonalidade ainda não são extraídos.
[Funcionamento e limites](docs/DISCOVERY_ENRICHMENT_0120.md).

## O que cada aplicativo faz

| Aplicativo | Função |
|---|---|
| **Tonal Hub** | Central para abrir e alternar os players; no Windows, mantém processos separados e não inicializa o motor de áudio no hub |
| **Tonalify** | Busca, biblioteca, artistas, álbuns, playlists e streaming Spotify por Web API/librespot, com sessão autorizada |
| **IndieTonal** | Busca e reprodução de conteúdo público de fontes independentes e bibliotecas próprias, com procedência identificada |

Windows usa **C++20 e Qt Quick/QML**, sem Electron ou navegador embutido.
Android usa interface **Java nativa**, regras/DSP **C++ por JNI** e o motor
**Rust/librespot** existente, com saída AudioTrack. Não há React/WebView no
Text to Tonalify, que foi portado para C++ compartilhado.

## Veja as funções

<table>
<tr><th>Windows: modos de reprodução</th><th>Android: página da música</th></tr>
<tr><td><img src="docs/screenshots/desktop-modos.png" width="650" alt="Tonalify Windows: álbum com Shake, Aleatório e Descoberta 2+1"></td><td><img src="docs/screenshots/android-musica-modos.png" width="280" alt="Tonalify Android: cabeçalho por ícones, favorito e modos abaixo do player"></td></tr>
</table>

Capturas reais de validação **0.11.0, com dados sintéticos**; não são novas
capturas dos binários 0.11.1. A capa ausente é intencional nas fixtures.
O [guia visual](docs/GUIA_VISUAL.md) também mostra capas reais, artistas,
letras/tradução, fila, playlists por texto, estatísticas, raridades e áudio,
com versão e origem de cada imagem.

## Funcionalidades implementadas

| Área | Recursos e como acessar |
|---|---|
| **Catálogo Spotify** | Início, busca com filtros e histórico recente, músicas, artistas, álbuns, playlists e biblioteca; páginas de artista e coleção |
| **Player e favoritos** | Play/pausa, anterior/próxima, posição, volume e coração azul preenchido; no celular, tocar no miniplayer abre a página da música |
| **Fila e modos** | Shake, Aleatório e Descoberta 2+1 junto da barra de progresso, aplicados direto à fila atual; janela Fila com prévia e Aplicar; descobertas identificadas |
| **Repetição** | Repetir a fila ou uma faixa no PC e no Android, mantida ao trocar de seleção |
| **Playlists** | Biblioteca pessoal local; criar/editar playlists Spotify e suas faixas conforme a API permite; assistente Text to Tonalify com revisão de versões, ordem, nome, descrição e capa |
| **Setlists no Windows e Android** | Buscar shows no setlist.fm e transformar músicas encontradas no Spotify numa playlist; exige chave própria setlist.fm |
| **Estatísticas** | Tempo realmente ouvido, escutas qualificadas e músicas distintas por artista, faixa, álbum, estilo e dia; barras clicáveis e resumos nas listas |
| **Clima do repertório** | Temas experimentais de letras, estilos, cobertura e sugestões editoriais; classificador local pequeno, sem diagnóstico emocional |
| **Letras e tradução** | Busca automática enquanto a página está aberta, tradução pt-BR com detecção de idioma, original/tradução juntos, TXT/LRC, sincronia opcional e alinhamento manual |
| **Temas** | Nove temas no PC e no Android com barra de progresso e marcador próprios em Conta → Temas |
| **Personalização** | 19 opções de fundo, incluindo Sem animação, com fontes, cores e tamanhos independentes, contorno, brilho, neon, piscante, negrito, itálico, sublinhado e tela cheia |
| **Áudio** | Streaming Spotify 96/160/320 kbps, EQ 10 bandas e presets, graves, compressor, limiter, normalização, HRTF e arquivos IAMF compatíveis; perfis de saída/buffer no Android |
| **Continuidade** | Buffer/cache temporário, recuperação limitada de conexão/saída, preservação de posição e respeito à pausa; não equivale a downloads offline garantidos |
| **Dados e backup** | SQLite pessoal por aparelho/player; exportar/restaurar favoritos, playlists, preferências e histórico; backup privado de fontes/instaláveis/documentos |
| **Integração Windows** | Teclas de mídia, painel de mídia do Windows, Spotify Connect, atalhos e idiomas Português/English |

### Descoberta 2+1: compatibilidade e novidade

Prepara **duas faixas da seleção → uma externa**, sem alterar a playlist salva.
Gêneros em comum têm mais peso; proximidade do ano e temas já analisados podem
contribuir. Artista e faixa inéditos no histórico local recebem multiplicador
16; artista conhecido/faixa inédita, 2; ambos conhecidos, 1.

É sorteio ponderado entre candidatos de páginas limitadas de busca, sem
promessa de nunca repetir. Busca letras do lote em segundo plano e reutiliza os
temas em preparações futuras; a cobertura depende do LRCLIB. Não extrai BPM,
timbre ou tonalidade. Shake e Aleatório preservam as descobertas aceitas.
Até 120 candidatos; fila até 500 entradas; se as originais ocupam todas as
posições, extras não cabem. Preparação: 15 s Windows e 6,5 s Android.

[Leia as regras completas, fórmulas, filtros e diferenças entre plataformas](docs/DESCOBERTA_2_MAIS_1.md).

### Playlist a partir de texto, nativa

**Criar playlist → Criar com Text to Tonalify:** colar → revisar gravações →
personalizar → salvar local. Depois escolha se quer copiar para Spotify,
privada ou pública. A sessão existente é reaproveitada; capa pode exigir
permissão OAuth adicional. Não publica automaticamente ao colar ou salvar local.

Porta o projeto [PlaylistSpotify](https://github.com/mikerock12/PlaylistSpotify)
para C++ compartilhado, sem React ou servidor JavaScript.
[Guia completo](docs/TEXT_TO_TONALIFY_090.md).

### Fontes do IndieTonal

| Fonte | Conteúdo | Condição |
|---|---|---|
| Audius | Faixas, artistas e coleções públicas | Conteúdo gated não oferece play |
| Internet Archive / Live Music Archive / Aadam Jacobs | Shows, gravações de fãs, raridades e demos disponíveis | Acervo e formatos públicos variam; itens restritos são recusados |
| MusicBrainz | Artistas, discografia, lançamentos e faixas | **Somente metadados**, sem áudio |
| Jamendo | Busca e streaming oferecido pela API | Client ID próprio ativo; sem credencial emprestada |
| OpenSubsonic | Biblioteca própria, inclusive conteúdo adquirido/importado pelo usuário | Servidor HTTPS, conta e credencial próprios |
| Arquivos locais | Arquivos compatíveis com os decoders incluídos | Sem login Spotify |

Jamendo/OpenSubsonic configuráveis não equivalem a validação autenticada com
uma conta real. Nenhuma fonte garante shows de toda banda. Não há agregação
universal de áudio nem sincronização bidirecional entre serviços.
[Fontes e raridades](docs/RARE_RECORDINGS_LOCAL.md) · [Hub](docs/TONAL_HUB_LOCAL.md).

## Desempenho: números medidos, com escopo

**Nova coleta 0.12.0, 19–20/10/2026**, contra os clientes oficiais instalados:
Spotify Windows 1.3.5.3058 e Android 9.1.90.2270.

| Plataforma/cenário | Tonalify: RAM mediana / CPU média | Spotify: RAM mediana / CPU média |
|---|---:|---:|
| Windows minimizado, mesma faixa reproduzindo | **110,30 MiB USS / 0,77%** | 496,83 MiB USS / 0,67% |
| Windows minimizado, pausado | 110,30 MiB USS / 0,21% | 469,32 MiB USS / 0,16% |
| Android emulado, sem login, tela inicial + Hub | **31,49 MiB PSS / 0,11%** | 156,84 MiB PSS / 1,20% |
| Android emulado, sem login, segundo plano + Hub | 27,63 MiB PSS / 0,08% | 151,37 MiB PSS / 0,47% |

CPU 100% = um núcleo. Processos auxiliares estão incluídos. USS e PSS são
métricas diferentes. PC i5-6500/16 GB/Windows 10; AVD Android 16 x86_64.
No Windows minimizado tocando, RAM foi **77,80% menor nessa amostra**. Não houve
vantagem consistente de CPU: a direção mudou entre as duas rodadas. DSP e
qualidade do Spotify não foram igualados; Tonalify manteve EQ, graves e
normalização pessoais ativos. Rodadas curtas não sustentam vantagem universal.

**Não há streaming autenticado equivalente do Spotify Android nessa medição.**
O login oficial retornou “Something went wrong” mesmo com código novo
fornecido pelo usuário e uma repetição. A tela sem login não prova economia
durante reprodução. Não foram medidos bateria,
latência acústica ou qualidade Bluetooth no POCO X7 Pro. Animações têm custo real.

Suplemento Tonalify tocando no Android, medido separadamente: **72,73 MiB PSS /
4,69% de um núcleo**, zero novos underruns nas duas janelas. Player de teste
depurável, sem Hub; não comparar esse número ao Spotify sem login.

[Resultados, gráficos e rodadas 0.12.0](docs/benchmarks/2026-10-19/RESULTADOS.md) ·
[Método e funcionalidades](docs/BENCHMARK_0120.md) ·
[JSON](docs/benchmarks/2026-10-19/summary.json) · [CSV](docs/benchmarks/2026-10-19/samples.csv) ·
[Índice e medições históricas](docs/BENCHMARKS.md).

![CPU e RAM medidos na versão 0.12.0, com os cenários identificados](docs/benchmarks/2026-10-19/comparison.png)

## Instalar a correção Windows 0.14.1

[Instalador privado Windows x64](https://drive.google.com/file/d/1mDaepCI5yVEVmrVBrvBw9ekfxaPHqyij/view)
— `out/release-local/Tonal-Hub-0.14.1.0-Windows-x64-Setup.exe`.
Feche os players e instale por cima; dados ficam separados dos executáveis.
Android permanece na entrega 0.14.0 abaixo.
[Validação e limites](docs/volume-windows-0141-tests.json) ·
[Backup privado 0.14.1](https://drive.google.com/drive/folders/1X5iQCZHdaGoflbjW2B9H4h_XEAtcSqqb).

## Instalar a entrega pessoal 0.14.0

| Plataforma | Arquivo local | Download privado |
|---|---|---|
| Windows x64 | `out/release-local/Tonal-Hub-0.14.0.0-Windows-x64-Setup.exe` | [Instalador](https://drive.google.com/file/d/18R2dKi_sQrA9WKpw26ZPq-MC15f9uMw7/view) |
| POCO X7 Pro / ARM64 | `out/android/Tonal-Android-0.14.0-arm64-v8a.apk` | [APK ARM64](https://drive.google.com/file/d/1WhvDGgmFMvLfrtoXKNTm-zynFJI_xrBD/view) |
| ARM64 + emulador x86_64 | `out/android/Tonal-Android-0.14.0-local.apk` | [APK universal](https://drive.google.com/file/d/1ih2ptr1HcbkUedtH1ymwOQfE0a-4UM1q/view) |

Atualize por cima da versão anterior. Android versionCode 19 e mesma assinatura
0.13.3; bibliotecas de áudio nativas idênticas. Os três programas Windows foram
abertos com o runtime do pacote em smoke offscreen; não houve teste de instalação
interativa. [Guia da versão](docs/SONG_PAGES_SHARE_SETLISTS_0140.md) e
[backup privado 0.14](https://drive.google.com/drive/folders/1iztlSwSWiDcCk5A6Wd1XIBHlJRGzEae4).

## Instalar a entrega pessoal 0.13.3

| Plataforma | Arquivo local | Download privado |
|---|---|---|
| Windows x64 | `out/release-local/Tonal-Hub-0.13.3.0-Windows-x64-Setup.exe` | [Instalador](https://drive.google.com/file/d/1kVLwonfkXs54YQlwVGlC5rbLT2wT_7ZW/view) |
| POCO X7 Pro / ARM64 | `out/android/Tonal-Android-0.13.3-arm64-v8a.apk` | [APK ARM64](https://drive.google.com/file/d/1A1dW24RqdHI6I_8GILAENqGlUtDPvT81/view) |
| ARM64 + emulador x86_64 | `out/android/Tonal-Android-0.13.3-local.apk` | [APK universal](https://drive.google.com/file/d/1cp_VX3bz7xz6oaIdbNuFjfGp82RqU4at/view) |

[Pacote e backup privado 0.13.3](https://drive.google.com/drive/folders/1QgE4Ja6iKKczifxhrirB-Dx9AJ3fTTqZ).
Acesso restrito ao proprietário. Mesma assinatura Android: instale por cima para manter os dados.

### Entrega anterior 0.13.2

| Plataforma | Arquivo local | Download privado |
|---|---|---|
| Windows x64 | `out/release-local/Tonal-Hub-0.13.2.0-Windows-x64-Setup.exe` | [Instalador](https://drive.google.com/file/d/1fb_llCK1VUkzRtO3iiL24T4iQEBrYutq/view) |
| POCO X7 Pro / ARM64 | `out/android/Tonal-Android-0.13.2-arm64-v8a.apk` | [APK ARM64](https://drive.google.com/file/d/1V65PenzYxXzVjf4A-nWjiNqEdUK8YHko/view) |
| ARM64 + emulador x86_64 | `out/android/Tonal-Android-0.13.2-local.apk` | [APK universal](https://drive.google.com/file/d/1j8HgrOU7v3UcXv0Xf-qzSp6-rlRwyQZX/view) |

[Pacote e backup privado 0.13.2](https://drive.google.com/drive/folders/1nW93Tq55vdBJcCv2pGtYjJNUgHvrSl99).
Acesso restrito ao proprietário. [Mudanças e testes](docs/NOTIFICACAO_ICONE_0132.md).
Mesma assinatura Android: instale por cima para manter os dados.

### Entrega anterior 0.13.1

| Plataforma | Arquivo local | Download privado |
|---|---|---|
| Windows x64 | `out/release-local/Tonal-Hub-0.13.1.0-Windows-x64-Setup.exe` | [Instalador](https://drive.google.com/file/d/1ARscw7fzIt3SlviGOzJ9LwHq1MqGGjum/view) |
| POCO X7 Pro / ARM64 | `out/android/Tonal-Android-0.13.1-arm64-v8a.apk` | [APK ARM64](https://drive.google.com/file/d/1G3BigRKzdVl4_4aiEvINH0RjVtVtdCy6/view) |
| ARM64 + emulador x86_64 | `out/android/Tonal-Android-0.13.1-local.apk` | [APK universal](https://drive.google.com/file/d/1ZFc4wvYQTXSyrU_7pO1dRDiA5fxA_SCb/view) |

[Pacote e backup privado 0.13.1](https://drive.google.com/drive/folders/12L0IbCaTwURRIcOoHaQMLcgVYnP3nMcV).
Acesso restrito ao proprietário. [Mudanças e testes](docs/REPETICAO_MODOS_0131.md).
Mesma assinatura Android: instale por cima para manter os dados.

### Entrega anterior 0.13.0

| Plataforma | Arquivo local | Download privado |
|---|---|---|
| Windows x64 | `out/release-local/Tonal-Hub-0.13.0.0-Windows-x64-Setup.exe` | [Instalador](https://drive.google.com/file/d/1XxI7mDI73Q_0Qh-zycogL_HnSvoRmJz8/view) |
| POCO X7 Pro / ARM64 | `out/android/Tonal-Android-0.13.0-arm64-v8a.apk` | [APK ARM64](https://drive.google.com/file/d/1gUuEMQc60heZAtPVFXibnSXFcarCoY10/view) |
| ARM64 + emulador x86_64 | `out/android/Tonal-Android-0.13.0-local.apk` | [APK universal](https://drive.google.com/file/d/1DgLz3vVf_vTQhCsRz-Xd_W9pk86XxxZX/view) |

[Pacote e backup privado 0.13.0](https://drive.google.com/drive/folders/1BR5bH6HQxCGUKrB0YAAMXTzp0ZQ0JBiI).
Acesso restrito ao proprietário. [Mudanças e testes](docs/TEMAS_SEEK_FILA_0130.md).
Mesma assinatura Android da 0.12.0: instale por cima para manter os dados.

### Entrega anterior 0.12.0

| Plataforma | Arquivo local | Download privado |
|---|---|---|
| Windows x64 | `out/release-local/Tonal-Hub-0.12.0.0-Windows-x64-Setup.exe` | [Instalador](https://drive.google.com/file/d/1zpXGG0ur089T4LiN68Fop9cjFeUsh2Vr/view) |
| POCO X7 Pro / ARM64 | `out/android/Tonal-Android-0.12.0-arm64-v8a.apk` | [APK ARM64](https://drive.google.com/file/d/15qz-5SYsuuQwwvkAW444NvrLstuAHIQo/view) |
| ARM64 + emulador x86_64 | `out/android/Tonal-Android-0.12.0-local.apk` | [APK universal](https://drive.google.com/file/d/1_2r5T0dIxxuvQD63a97hEL02iKZkKvlh/view) |

[Pacote e backup privado 0.12.0](https://drive.google.com/drive/folders/15bxn_XcZianWzzp9E5GdYI8deVqm1fy5).
Acesso restrito ao proprietário. [Mudanças e testes](docs/DISCOVERY_ENRICHMENT_0120.md).
As duas variantes Android têm os mesmos recursos; ARM64 é a menor para o POCO.

### Entrega anterior 0.11.1

| Destino | Arquivo local | Download no Drive privado |
|---|---|---|
| Windows x64 | `out/release-local/Tonal-Hub-0.11.1.0-Windows-x64-Setup.exe` | [Instalador](https://drive.google.com/file/d/1gzUJxmMUepI8se8KwSyOVmIRUpUd9Q_q/view) |
| POCO X7 Pro / ARM64 | `out/android/Tonal-Android-0.11.1-arm64-v8a.apk` | [APK ARM64](https://drive.google.com/file/d/1R-v2A1TstPsquKmq2zwnT5mr2uDtHPv1/view) |
| ARM64 + emulador x86_64 | `out/android/Tonal-Android-0.11.1-local.apk` | [APK universal](https://drive.google.com/file/d/1riHy14ZoplEntv9HS4tSdQYKvTQmrgIG/view) |

Instale por cima da anterior para preservar dados; exporte backup antes.
Universal tem os mesmos recursos e inclui outra arquitetura, por isso é maior.
Windows instala Tonal Hub, Tonalify e IndieTonal. O código deste fork é público por autorização do titular. Os links de
instaláveis exigem acesso ao Drive privado; não são releases do upstream. Veja [instalador](docs/WINDOWS_INSTALLER_LOCAL.md)
e [Android](docs/ANDROID_LOCAL.md) para configuração/build. Streaming Spotify
requer conta autorizada/Premium; arquivos locais e fontes independentes seguem
suas próprias condições.

No Windows, o login utiliza OAuth PKCE e Credential Manager. O guia de login
solicita Client ID próprio, sem Client Secret. Callback desktop:
`http://127.0.0.1:8898/callback`. Credenciais não entram no Git ou backup.

### Correções 0.11.1 e evidências

- **PC:** fila atual antes da prévia, recuperação de contexto álbum/playlist
  quando disponível, metadados preservados e mensagens claras de falha.
  Refresh da mesma música não cancela preparação; troca real invalida a prévia.
- **Android:** protege contra PCM/retomadas sem intenção de tocar, callbacks
  tardios e seleção iniciada em segundo plano. Pausa cancela recuperação.
  Retomar por Bluetooth/tela bloqueada após pausa exige a opção em Áudio;
  música já iniciada continua quando a tela é bloqueada.
- **Validação:** dez CTest Windows; QML oito fila/seis letras/três playlist;
  16 verificações Android host e 21 cenários dirigidos no emulador. A suíte
  ampla inicial teve timeout de persistência; não foi toda aprovada.
- **Instaláveis:** upgrade preservando dados e abertura sem SDK; APKs Release
  com assinatura compatível, ABI, CRC e alinhamento de 16 KiB conferidos.

[Correções](docs/DISCOVERY_PLAYBACK_0111.md) · [Registro dos testes](docs/discovery-playback-0111-tests.json).
Nenhum novo benchmark foi executado nessa entrega. A causa exata dos dois
inícios espontâneos relatados no telefone não foi reproduzida fisicamente.

## Dados, letras e áudio: limites práticos

O Text to Tonalify 0.18.5 começa pela busca rápida e permite investigar faixas
e artistas sob demanda. A espera indicada pelo Spotify aparece como duração,
inclusive após reabrir o app. Salvar uma seleção parcial mantém o rascunho
completo. [Busca e quotas](docs/TEXT_SPOTIFY_QUOTAS_0185.md).

A biblioteca 0.18.4 grava faixas em SQLite sem o teto de 3.000 músicas.
Em **Sua música → Biblioteca → Todas as músicas**, busque pelo título ou artista
e consulte o total de músicas únicas. O backup em fluxo pode ser restaurado
entre Windows e Android para o mesmo player.
[Guia da biblioteca V4](docs/PERSONAL_LIBRARY_V4_0184.md).

Favoritos, estatísticas, playlists pessoais e personalizações ficam no SQLite
local de cada player/aparelho. Não há sincronização automática PC/celular.
Use **Backup → Exportar/Restaurar** para guardar os dados fora do app.
Desinstalar pode apagá-los; login Spotify não restaura a biblioteca pessoal local.

Letras vêm do LRCLIB/importação e tradução do Google Tradutor. Quando traduz,
o texto é enviado ao serviço. A análise TonalMuse é local: classificador C++
int8 de 32.832 bytes, corpus sintético PT/EN/ES, sem LLM ou precisão demonstrada
em letras reais. Expõe cobertura e pode abster-se. Não diagnostica humor/saúde.
[Modelo e medições](docs/TONAL_MUSE_070.md).

HRTF é processamento binaural; IAMF depende de fonte IAMF compatível e não
converte Spotify estéreo em Atmos. Bluetooth é negociado pelo Android/receptor:
o app não força codec privilegiado. Buffer temporário não é download offline
permanente. EQ/mais volume não comprovam fidelidade superior.
[Áudio Android e testes](docs/ANDROID_AUDIO_LOCAL.md) · [Áudio desktop](docs/AUDIO_LOCAL.md).

## Build, testes e manutenção

Windows: Visual Studio C++, Qt 6.8.3 MSVC 2022, CMake/Ninja e dependências
fixadas em `third_party/`; Rust para librespot. Em Developer PowerShell:

```powershell
cmake --preset release
cmake --build --preset release
.\out\build\release\Tonal.exe
```

O executável de build mantém o nome Tonal.exe; o pacote pessoal usa Tonalify.exe.
Consulte os roteiros em `packaging/` e os guias de áudio/instalador antes de
empacotar, porque o release simples do upstream não equivale ao hub completo.

Android: JDK 17, Gradle 8.14.3, SDK 36 e NDK 27.0.12077973. O script
`packaging/build-android-local.ps1` gera universal; `-PhoneOnly` gera ARM64.
`-SkipNative -SkipAudio` reutiliza bibliotecas já compiladas compatíveis.

O [CI do projeto](.github/workflows/ci.yml) reproduz o modelo, compila/testa o
núcleo C++, verifica QML, política de reprodução e variantes Java Android.
Testes não medem automaticamente CPU/RAM ou Bluetooth real.

- [Contexto e estado da entrega](contexto.md).
- [Regras para manutenção](AGENTS.md).
- [Histórico de mudanças](CHANGELOG.md).
- [Backup completo privado](https://drive.google.com/drive/folders/1sNjL35fdHzoLY8QcqtBX2XF4YQJbeKlL).

O backup guarda fontes versionadas, histórico Git, instaláveis, fontes de áudio
correspondentes, documentos e dados pessoais disponíveis do PC. Exclui tokens,
Vault, senhas, assinatura privada, mídia externa e banco do telefone físico.
As instruções de restauração acompanham o pacote.

## Licenças e origem

Código derivado sob [MIT](LICENSE), com autoria original de **Matheus Nunes
(natheus)** preservada. Dependências têm licenças próprias distribuídas nos
pacotes: Qt, librespot, FFmpeg, OpenAL Soft, libiamf e outras; veja
[avisos de áudio](third_party/AUDIO-NOTICES.md) e [créditos](CREDITS.md).
Capas, fotos, letras e gravações pertencem aos respectivos titulares.
Projeto pessoal não oficial, sem afiliação com Spotify AB.
