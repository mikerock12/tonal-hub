# Changelog

## Próxima versão

- **Android: a atualização não falha mais por causa do texto de novidades.** Quando as notas são longas, o app corta o texto, como no Windows, em vez de dizer que não foi possível verificar.

## 0.29.0 — 30/12/2026

- **A fila e o ponto da música voltam.** Ao fechar e abrir o app, continuar uma música mantém a fila inteira e a posição. Antes, a música podia recomeçar e ficar sozinha na fila.
- **Logs dev.** Em Configurações, o Tonalify e o IndieTonal mostram falhas, erros, travamentos e quando está tudo bem. O registro sai em TXT, sem conta, senha ou token.
- **Sem pesar no áudio.** A gravação roda à parte, em baixa prioridade, com espaço limitado. [O que é registrado, regras e testes](docs/DEV_LOGS_0290.md).

## 0.28.0 — 30/12/2026

- **Text to Tonalify: playlist cheia aceita trocas.** Num rascunho de 500 músicas, as novas não entravam no lugar das que faltavam. O limite de 500 agora vale só ao salvar; se passar, o app diz quantas desmarcar.
- **Sugestões ao digitar.** Em Editar busca, o app sugere gravações já carregadas e consulta o Spotify só quando falta resultado. Tocar numa sugestão resolve a música.
- **Artista com outro nome no Spotify.** A revisão percebe quando os resultados são de um mesmo perfil (HANABIE. e 花冷え。) e pergunta se é o mesmo artista.
- **Versão certa.** Faixas de álbuns ao vivo ou acústicos não entram sozinhas quando o pedido é de estúdio, e escolhas duvidosas pedem confirmação.
- **Menos consultas na investigação.** Buscas por texto vêm antes da discografia. [Regras, consultas e testes](docs/TEXT_SEARCH_IDENTITY_AUTOCOMPLETE_0280.md).

## 0.27.0 — 29/12/2026

- **Text to Tonalify: baixar o log da busca.** Na revisão, um arquivo TXT mostra as músicas não encontradas, o motivo, o que foi consultado e os resultados mais próximos, com links.
- **Lista pronta para trocar.** O log começa com as músicas que faltam, em texto simples, para fechar a playlist.
- **Fica no aparelho.** A pessoa escolhe onde salvar no Android e no Windows; não há dados de conta no arquivo. [Conteúdo, regras e testes](docs/TEXT_SEARCH_LOG_0270.md).

## 0.26.4 — 26/12/2026

- **Jam: corrige a escolha do convidado que chegava como atualização da sessão.** A música pedida não é mais confundida com outra da fila do anfitrião.
- **Nova tentativa antes de trocar.** Se a música não carregar na primeira vez, o motor tenta mais duas vezes antes de tocar outra.
- **Registro da Jam no Android.** Em Jam com amigos, dá para compartilhar o que foi pedido e o que tocou, sem nomes nem contas. [Causas, regras e testes](docs/JAM_GUEST_SELECTION_0264.md).

## 0.26.3 — 24/12/2026

- **Jam: toca a música escolhida.** Quando um convidado escolhe uma música, toca exatamente ela, e não outra da mesma banda.
- **Jam: a fila não perde músicas.** Adições simultâneas, pulos e edições no Tonalify preservam as músicas dos convidados.
- **Jam: atualizações não reiniciam a música atual** nem iniciam um player parado. A correção vale no Windows e no Android. [Causas, regras e testes](docs/JAM_GUEST_SELECTION_0263.md).

## 0.26.2 — 16/12/2026

O Windows deixa de reaplicar esperas antigas do Spotify e de atribuir falha gráfica à segunda abertura que só ativa a janela. O Android acompanha a versão sem mudanças funcionais. [Diagnóstico e testes](docs/WINDOWS_STARTUP_0262.md).

## 0.26.1 — 15/12/2026

- Configurações gráficas ganha os testes da virada e do Natal em qualquer tema, com som durante a reprodução local e encerramento antecipado.
- Contagem natalina, Feliz Natal, voz com sinos, renas, trenó e presentes animados no Windows e no Android.


## 0.26.0 — 15/12/2026

- Virada no Guaíba com ícone, capa, relógio, cometa, contagem animada e fogos com som na passagem do ano.
- Dois cenários de letras e cores opcionais. Cinco novas transições disponíveis em qualquer tema.
- [Guia da Virada](docs/TONALIFY_VIRADA.md).


## 0.25.2 — 14/12/2026 (Quota, navegação e letras mais limpas)

- **Menos consultas ao Spotify no Windows:** o Tonalify não consulta mais `/me/player` periodicamente enquanto está pausado, alinhando o comportamento ao Android. Durante a reprodução, consulta a cada 60 s no aparelho local e 30 s em Connect remoto; comandos e eventos do motor continuam reconciliando o estado. O `Retry-After` e os bloqueios reais do Spotify continuam respeitados.
- **Artista e álbum clicáveis:** na página da música e no cabeçalho da letra, o nome do artista abre a página da banda e o nome do álbum abre suas faixas, usando os IDs já presentes nos metadados. Vale no Windows e no Android.
- **Fontes sob demanda:** fonte da letra/tradução, crédito do Unison e informações de privacidade ficam recolhidos atrás de **Fontes e privacidade**. O status e os avisos da tradução continuam visíveis.
- Windows e Android em 0.25.2 (versionCode 72). Detalhes e validação: [docs/QUOTA_PLAYER_LYRICS_0252.md](docs/QUOTA_PLAYER_LYRICS_0252.md).

## 0.25.1 — 09/12/2026 (Tradução no Android)

- **Tradução voltou a funcionar no celular:** na 0.25.0 o Android pedia a tradução sem se identificar. O Google trata esse pedido como robô e devolve a página de verificação; nenhum verso era traduzido e o painel mostrava "Tradução indisponível". Agora todo pedido de letra e de tradução sai identificado como Tonal, no Android e no Windows.
- **Recusa do Google encerra na hora:** um redirecionamento do Google não é mais repetido verso a verso até gastar os 10 s; a cadeia registra `google_web:redirected` e o aviso diz que o Google não respondeu.
- **A cota do MyMemory é por IP:** no celular, a operadora pode compartilhar o mesmo IP com muita gente, e a cota do dia pode já vir esgotada na primeira música. Isso continua normal: o Google assume e o painel avisa.
- Teste ao vivo no emulador Android com a rede real: 5 de 5 letras traduzidas pelo Google (antes 0 de 5), em 0,1 a 2,3 s. Windows e Android em 0.25.1 (versionCode 71). Detalhes: [docs/LYRICS_FREE_SOURCES_0250.md](docs/LYRICS_FREE_SOURCES_0250.md#correção-0251--tradução-no-android).

## 0.25.0 — 09/12/2026 (Letras e traduções gratuitas)

- **IA, modelos e chaves removidos das letras e traduções:** OpenAI, Claude, Gemini, DeepL e Google Cloud saíram, com os campos de chave e modelo. As chaves guardadas pela 0.24.0 são apagadas uma vez na primeira abertura.
- **Novas fontes gratuitas de letra:** Unison (Better Lyrics) e Karalyr, sem chave. O painel mostra o link da letra no Unison e quem a enviou. NetEase e QQ Music passam pela mesma validação de artista, título, versão e duração do LRCLIB, inclusive título em japonês romanizado e identificação pelo álbum.
- **Tradução automática MyMemory → Google Tradutor:** o MyMemory traduz até acabar a cota gratuita do dia; então o Google Tradutor assume e o painel informa a troca. Versos vão em blocos, sem os tempos.
- **Busca limitada a 8 s por música e tradução a 10 s.** Ausência de letra é lembrada por 30 min em lançamentos recentes e 6 h nos demais.
- **Pedidos de letra sem cookies:** o NetEase mudava os resultados quando recebia de volta o próprio cookie, o que escondia letras existentes no Windows.
- **Fontes das letras e das traduções:** fontes que funcionam de verdade, Testar fontes, links Buscar em outras fontes (Uta-Net, UtaTen, Genius…) e importação de letra ou tradução em TXT, LRC ou SRT.
- Windows e Android em 0.25.0 (versionCode 70). UMAMI (HANABIE.): 4 de 11 faixas com letra nas fontes gratuitas. Detalhes e limites: [docs/LYRICS_FREE_SOURCES_0250.md](docs/LYRICS_FREE_SOURCES_0250.md).

## 0.24.0 — 09/12/2026 (Letras e traduções)

- **Três modos no painel de letras (Tonalify e IndieTonal, Windows e Android):** Original, Original + tradução e Só tradução, no painel que já existia (página Letras, painel da música e tela cheia). A troca não interrompe a música, não busca a letra de novo e mantém sincronia, destaque e rolagem. O modo é lembrado entre sessões e músicas.
- **Motor de letras compartilhado em C++ (`src/lyrics`):** Windows direto e Android pelo JNI. Valida artista (com grafias nativas e romanizadas), título, versão, duração e ISRC antes de aceitar uma letra. Mostra a fonte da letra e da tradução. Ausência de letra de lançamento recente volta a ser consultada depois de 6 h.
- **Traduções contextuais:** cadeia com tradução importada por você, IA contextual com a sua chave (OpenAI, Claude ou Gemini), DeepL, Google Cloud Translation e, por último, o Google Tradutor web legado. Cada linha fica alinhada aos tempos; verso sem tradução aparece como lacuna, nunca inventado. Dá para trocar a fonte da tradução ao lado dos modos.
- **Fontes das letras e das traduções:** ligar e desligar cada fonte, guardar a chave (Credential Manager no Windows, Keystore no Android), escolher o modelo e ver as fontes que dependem de contrato. Cada fonte tem circuito próprio: falha, quota ou limite de uma não derruba as outras.
- **`[offset:]` de arquivos LRC segue o padrão:** tempo = carimbo − offset. O Android somava o valor; arquivos ajustados para o comportamento antigo podem precisar de revisão.
- Nenhuma API paga foi contratada. Windows e Android em 0.24.0 (versionCode 69). Detalhes, validação ao vivo e limites: [docs/LYRICS_TRANSLATIONS_0240.md](docs/LYRICS_TRANSLATIONS_0240.md).

## 0.23.2 — 08/12/2026 (Natal, Papai Noel e aba Letras)

- **Aba Letras pelos favoritos (Tonalify, Windows):** abre a página Letras do próprio player, em vez de um segundo player flutuante. O painel da música ganhou botão de fechar e passou a consumir cliques e rolagem que nenhum controle tratou.
- **Configurações gráficas (Windows):** perfis numa grade de botões arredondados de mesma largura, seções com divisória, controles alinhados e rodapé com botões em pílula.
- **Estrela do seek no Natal (Windows e Android):** gira devagar e alterna suavemente entre ouro e prata a cada 7 s. Para com a música pausada.
- **Papai Noel (Windows e Android):**
  - quatro clipes novos: cerveja, guitarra, canto e cócegas;
  - coreografia no motor C++ compartilhado: troca de clipe na batida, pelo menos 4 s por clipe, sino raro (no máximo a cada 6 s) e repertório conforme a energia da música;
  - balanço e pulo na fase da batida; no Windows, a velocidade dos clipes segue o BPM;
  - toque ou clique sorteia uma reação: aceno, cerveja, guitarra, canto, sino ou cócegas com o balão "Hô hô hô!";
  - no Windows, a troca de clipe é uma transição suave entre duas camadas.
- Windows e Android em 0.23.2 (versionCode 68). Detalhes e limites: [docs/NATAL_SANTA_LYRICS_0232.md](docs/NATAL_SANTA_LYRICS_0232.md).

## 0.23.1 — 08/12/2026 (Fila restaurada)

- **A fila lembrada deixa de travar (Tonalify, Windows e Android):**
  - Reabrir o app mostrava a fila e a frase «Fila parcial do Spotify. A ordem atual foi preservada.». Limpar, Editar, modos, Ordenar e a troca de faixa não faziam efeito.
  - A fila que a memória de reprodução já aceitou permanece editável. A regra está no núcleo C++ (`spotifyWindowBlocksEditing`). Uma janela do Spotify que o app não conhece continua bloqueada.
  - O app abre pausado. O som só volta com Play, Próxima, Anterior ou uma faixa escolhida na fila.
- Windows e Android em 0.23.1 (versionCode 67). Detalhes e limites: [docs/PLAYBACK_QUEUE_0231.md](docs/PLAYBACK_QUEUE_0231.md).

## 0.23.0 — 07/12/2026 (Memória de reprodução nos apps)

- **Continuar de onde parou (Tonalify e IndieTonal, Windows e Android):**
  - Ao fechar e reabrir o app, ele preserva a última música, a posição exata (ms), o álbum/playlist/contexto e a fila de reprodução ativa (até 500 faixas, incluindo ordem personalizada, Descoberta, Aleatório e Repetição).
  - O app abre sempre **pausado** (nunca toca sozinho ao iniciar): basta clicar em **Play** para retomar do mesmo ponto, ou usar barra de progresso, Próxima/Anterior e fila antes de dar Play.
- **Núcleo C++20 compartilhado (`src/playback/PlaybackMemory`) e segurança:**
  - Mesmas regras de normalização, plano de retomada e privacidade no Windows e no Android (JNI em `libtonal_muse.so`).
  - Credenciais, tokens e URLs autenticadas de stream (`OpenSubsonic`, `Jamendo`, `Spotify`) nunca são salvas em disco; logout do Spotify e Stop do IndieTonal limpam a memória local.
- **Motor nativo:**
  - Windows `librespot` atualizado para `tonal-queue-ready-v3` (`playqueue_at` e `playcontext_at` com posição e índice exato, mais fallback Web API); `AudioEngine` ganha `openFileAt`/`openStreamAt`.
  - Android Rust `restore|...|queue|<index>|<uris>` preserva o índice exato (inclusive em faixas repetidas) e `IndieDecoder` passa a retomar na posição salva (`seekTo`).
- Windows e Android em 0.23.0 (versionCode 66). Detalhes e limites: [docs/PLAYBACK_MEMORY_0230.md](docs/PLAYBACK_MEMORY_0230.md).

## 0.22.2 — 05/12/2026 (Música de convidado da Jam)

- **Transição com a música de um amigo na Jam:**
  - Quando alguém adicionava uma música à fila depois de o motor já ter pré-carregado a próxima, a nova não era pré-carregada.
  - Ela chegava atrasada e a troca era feita sem efeito.
  - Agora o motor pré-carrega a música que passou a ser a próxima (adição à fila, fila trocada ou atualização da Jam), no Android e no Windows.
- **Nome e barra de tempo (Android):**
  - O motor informa nome, artistas e capa da faixa que carregou. A música do convidado aparece com o nome real, também com a Web API limitada e com o app em segundo plano.
  - A tela passa para a nova faixa na hora, com a duração do motor. A barra não fica mais parada no fim da música anterior.
- Windows e Android em 0.22.2 (versionCode 65). Detalhes e limites: [docs/JAM_GUEST_TRACK_0222.md](docs/JAM_GUEST_TRACK_0222.md).

## 0.22.1 — 04/12/2026 (Nome da faixa, origem dos artistas em lote e modos sobre a seleção inteira)

- **Nome estranho na música (Android):** com o app fechado ou em segundo plano, o serviço gravava "Faixa Spotify • <código>" como título de uma faixa ainda desconhecida, e o título ficava salvo.
  - O serviço não grava mais esse título. A faixa entra como "Música do Spotify" até a tela buscar os dados reais.
  - A tela busca a faixa na fila inteira e na biblioteca, que antes era consultada com a chave errada. Se não achar, pede `tracks/{id}` ao Spotify, também em segundo plano, respeitando os limites da API.
  - Registros antigos com esse nome aparecem como "Música do Spotify" e são corrigidos aos poucos (até 20 por abertura).
- **Pesquisa na fila completa:**
  - A origem dos artistas (cidade, país e gênero, do MusicBrainz) agora é pedida em lotes de 25. Uma fila com 74 artistas novos usa uns 8 pedidos, em vez de cerca de 150.
  - Todos os artistas de cada faixa entram na consulta, não só o primeiro.
  - O cache é preenchido em segundo plano assim que a fila muda, também com a janela Fila fechada.
  - O status mostra a porcentagem ("50% · 37 de 74 artistas"). Enquanto consulta, a pesquisa avisa que o resultado ainda é parcial.
  - Serviço ocupado (503) é repetido; o que ficar sem resposta tenta de novo ao reabrir a fila.
  - Homônimos continuam sem origem, como antes.
- **Shake, Aleatório e Descoberta sobre a seleção inteira:**
  - Na página de playlist, álbum ou curtidas, os modos carregam todas as páginas antes de valer (até 10.000 músicas), com progresso em porcentagem.
  - Tocar uma música durante o carregamento espera o fim e toca a escolhida.
  - Com Aleatório numa coleção maior que a fila, as 500 músicas da fila são a escolhida e 499 sorteadas da coleção inteira, não só das primeiras páginas. Núcleo C++ compartilhado, `tonal::mix::window`.
- **Nova ordenação Posição 1 → fim / fim → 1:** na playlist, é a ordem dela ou o inverso; na fila, a ordem anterior à ordenação ou o inverso dela.
- Windows e Android em 0.22.1 (versionCode 64). Detalhes e limites: [docs/TITLE_ORIGINS_FULL_MODES_0221.md](docs/TITLE_ORIGINS_FULL_MODES_0221.md).

## 0.22.0 — 04/12/2026 (Pesquisa na fila e ordenação da playlist inteira)

- **Ordenar vê a playlist inteira:** antes, a ordenação usava só as páginas carregadas (no Android, páginas de 50 e parada em 500; no Windows, até 500). Agora a tela carrega todas as páginas antes de ordenar, com progresso, até 10.000 músicas. Gêneros, seguidores e plays também vêm para as últimas páginas. Tocar e enfileirar continuam no limite da fila (500, a partir da música escolhida). A playlist salva no Spotify não muda.
- **Pesquisa na fila:** campo **Pesquisar na fila** com resultado enquanto digita (sem Enter), por música, artista, álbum, gênero, cidade e país de origem. Exemplos: "Nirvana", "Nevermind", "Los Angeles", "Japão" (também "Japan", "EUA", "Tóquio"). Acentos e caixa não importam.
  - **Tocar** toca o resultado agora; ele sai da fila e as demais músicas ficam como estavam.
  - **Fila só com esta busca** deixa nas próximas só os resultados; a música atual continua.
- **Origem dos artistas:** cidade, país e gênero vêm do MusicBrainz (link do Spotify ou nome único, sem adivinhar homônimos), um artista por vez no limite de 1,25 s. Ficam num cache privado e descartável de até 5.000 artistas, fora do backup.
- O índice da pesquisa é C++ compartilhado (`src/queue/QueueSearch`), usado no Windows e no Android (JNI). Nada roda no áudio.
- **Teste da fila longa no Android:** o fixture simulava a falha do catálogo com um temporizador fixo de 3,5 s, que corria contra a primeira leitura numa AVD lenta. A simulação agora começa só depois da última página entregue.
- Windows e Android em 0.22.0 (versionCode 63). Detalhes e limites: [docs/QUEUE_SEARCH_FULL_SORT_0220.md](docs/QUEUE_SEARCH_FULL_SORT_0220.md).

## 0.21.2 — 04/12/2026 (Natal vermelho e dourado, ícone com gorro e perfil das playlists)

- **Text to Tonalify — playlists que apareciam públicas:** a API do Spotify só decide se a playlist aparece no seu perfil e pode ignorar o pedido na criação. O app agora confere depois de enviar, corrige uma vez se o Spotify não seguiu a escolha e diz o que ficou valendo. A opção virou **Fora do meu perfil / No meu perfil**. Para ninguém abrir pelo link, use **Tornar privada** no app do Spotify: o novo botão **Abrir no Spotify** leva até a playlist. Playlists já criadas precisam ser ajustadas no app do Spotify.
- **Tema Natal vermelho e dourado:** fundo, painéis, cartões e barra de progresso no vermelho do Papai Noel, com o destaque dourado. O preset Natal legível das letras ganha contorno vermelho-escuro.
- **Ícone do Natal com gorro:** círculo vermelho com o gorro do Papai Noel, no lançador Android e na janela do Tonalify no Windows.
- **Fila:** sai o aviso de layout do QueueEditor no Windows.
- Windows e Android em 0.21.2 (versionCode 62). Detalhes: [docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md](docs/NATAL_ICON_PLAYLIST_PROFILE_0212.md).
- **Correção da 0.21.2 no Windows (mesma versão, instalador e portátil substituídos na release):** a barra de tarefas, o Menu Iniciar e a Área de Trabalho continuavam com a bolinha azul, porque os atalhos usam o ícone fixo do `.exe`. Agora o tema escolhido atualiza esses atalhos (Tonalify e Tonal Hub seguem o tema do Tonalify; IndieTonal segue o dele), e as janelas do Tonal Hub e do IndieTonal também mostram o ícone do tema. O Android não mudou.

## 0.21.1 — 04/12/2026 (Janela no estilo do app e menu Backup)

- **Barra de título do app:** minimizar, maximizar/restaurar e fechar nas cores de cada app (Tonalify, IndieTonal e Tonal Hub). Arrastar, duplo clique, encaixe nas bordas, Win+setas e redimensionar continuam como no Windows. Maximizado, o app ocupa a área de trabalho sem cobrir a barra de tarefas.
- **Abre como foi fechado:** mesmo lugar e tamanho, maximizado ou restaurado. Se aquela área não existir mais (monitor removido), abre centralizado. Abrir o app de novo com ele já aberto não desmaximiza mais a janela.
- **Backup só no menu principal:** submenu **Backup** com sincronizar agora, configurar o Google Drive, exportar e restaurar arquivo. As ações abrem só as janelas de backup, sem o painel Sua música; sai o ícone de backup do cabeçalho.
- **Menus legíveis:** o item sob o mouse não fica mais com texto claro sobre fundo claro.
- Android passa a 0.21.1 (versionCode 61) só para manter a mesma versão; sem mudança de comportamento.
- Detalhes e limites: [docs/WINDOW_CHROME_BACKUP_MENU_0211.md](docs/WINDOW_CHROME_BACKUP_MENU_0211.md).

## 0.20.0 — 03/12/2026 (Exportar playlists, ações de playlist e limite da fila)

- **Exportar playlists salvas em TXT ou CSV:** no Text to Tonalify (e no menu de cada playlist) escolha playlists da biblioteca pessoal e da conta Spotify. TXT tem uma linha `Artista - Música` e pode ser colado de volta; CSV traz álbum, lançamento, duração, data de inclusão, link e as demais colunas, com `;` para o Excel em português. Mesmo formato no Windows e no Android (núcleo C++ compartilhado). Nada muda na conta.
- **Ações das playlists:** editar nome e descrição, tornar pública ou privada (o app relê o Spotify e diz o que ele confirmou), excluir com confirmação, compartilhar link e cartão com frase opcional e adicionar a playlist inteira à fila. Playlists pessoais ganham cartão e exportação.
- **Álbuns na fila:** "Adicionar álbum à fila" na página do álbum, nos álbuns do artista (Windows: botão ao passar o mouse e clique direito; Android: ícone em cada linha).
- **Limite da fila de 500 músicas:** o teto que o motor já usava passa a valer para tudo o que é adicionado. Se não couber, entram as músicas até o limite e o aviso diz quantas entraram e pede para remover músicas ou limpar a fila.
- Detalhes e limites: [docs/PLAYLIST_EXPORT_QUEUE_0200.md](docs/PLAYLIST_EXPORT_QUEUE_0200.md).

## 0.19.2 — 01/12/2026 (Animações que se mexem e Configurações gráficas)

- **Animações de volta:** partículas atravessam a cena em segundos (antes ~0,02 da tela por segundo), ficam maiores, com núcleo visível, cintilam, acendem com a batida e têm um plano por cima da capa. No Android o laço de quadros religa ao aparecer na tela e a cena nativa é recriada quando a página volta.
- **Papai Noel interativo:** segue play, pausa e troca de faixa (pulo manual gira, fim natural rege a passagem), dança com a música, acena ao passar o mouse e toca o sino com um clique ou toque.
- **Configurações gráficas no menu principal:** Animações ligadas, Qualidade (Automática, Máxima, Equilibrada, Econômica, Parada), Partículas e quantidade, Decorações do tema, Papai Noel, Reagir à música, Reagir ao mouse/toque, tamanho da capa e do Papai Noel. Tudo vale na hora. Removidas as 11 opções que não tinham efeito.
- **Escolher fontes das letras das músicas** também no menu principal, separado dos gráficos.
- Detalhes, causas e limites: [docs/GRAPHICS_SETTINGS_0192.md](docs/GRAPHICS_SETTINGS_0192.md).

## 0.19.1 — 01/12/2026 (Quotas Spotify estabilizadas e Papai Noel 3D Multi-Clipes)

- **Fim do bloqueio constante de 6 h → 11 h na Web API do Spotify:** eliminação do polling de `me/player` a cada 3 s em pausa no Android (substituído por eventos nativos + polling apenas quando tocando) e ajuste para 30 s/60 s/120 s no Windows; remoção das consultas `/artists/{id}` redundantes e chamadas duplicadas no catálogo; detecção real de reinicialização/suspensão no relógio monotônico do cooldown; limpeza automática do cooldown ao trocar de `Client ID`; cache de sessão com fallback `stale-while-429` para manter listas já carregadas e motor Spotify Connect utilizáveis durante bloqueios temporários; banner com horário previsto de liberação e atalho para troca de `Client ID`.
- **7 novos clipes 3D animados dedicados do Papai Noel (`resources/seasonal/santa_*.webp` + `santa-clips.json`):** além do clipe original de 81 quadros (`dance-a`), o Tema Natal passa a alternar suavemente entre `idle` (caneca de chocolate quente), `sway` (balanço estalando dedos), `dance-b` (palmas e passo animado), `accent` (sino dourado), `handoff` (maestro entre faixas), `skip-turn` (giro rápido) e `farewell` (aceno de despedida) conforme `LivingSceneEngine::SantaPose`, com histerese de 2,5 s, trocas imediatas em eventos e economia automática no perfil eco/estático.
- Detalhes, diagnóstico e limites: [docs/SPOTIFY_QUOTA_SANTA_0191.md](docs/SPOTIFY_QUOTA_SANTA_0191.md).

## 0.19.0 — 01/12/2026 (Living Sound 3D, Repertório V2 e 5+ fontes alternativas de letras)

- **Living Sound 3D em todos os 8 temas e 18 cenários das letras:** fundos 3D cinematográficos dedicados em WebP (`resources/living/` espelhados no Android), motor C++20 de partículas em 3 planos de profundidade com vento passivo ao mover o cursor/toque, 6 perfis de qualidade (`Auto`, `Ultra`, `Alta`, `Equilibrada`, `Econômica`, `Estática`) com proteção adaptativa de áudio, reatividade musical fora da thread de áudio (com compensação Bluetooth ±500 ms e fallback ambiente honesto) e tema Natal refinado com escala ajustável do Papai Noel e botão "Restaurar preset Natal legível".
- **Fontes alternativas de letras (além do LRCLIB):** busca em cascata com arquivo local `.lrc`/`.txt` + tag embutida e 5 fontes HTTPS alternativas (`NetEase`, `KuGou`, `QQ Music`, `Migu` sincronizadas e `lyrics.ovh` em texto simples), configuráveis individualmente com aviso explícito de privacidade.
- **Normalização de gêneros, Repertório V2 e Bastidores do artista:** rejeição de IDs numéricos (`5646873`) e tags não musicais preservando gêneros com dígitos (`2 tone`, `8-bit`, `R&B`); agregação integral do período sem teto de 8 faixas, divisão fracionária `ms / k` sem dupla contagem pai+filho, separação entre clima sonoro (DSP local autorizado) e temas das letras; bandas encerradas e integrantes falecidos nunca marcados como "atual".
- **Linha do tempo e transições:** máquina de estados do seek com desligamento imediato dos LEDs Natal ao voltar, curvas de crossfade (`equal-power`, `linear`, `adaptive` por correlação), intensidade ajustável e micro-rampa de de-click.
- Detalhes, evidências e limites: [docs/REDESIGN_REPERTOIRE_VALIDATION.md](docs/REDESIGN_REPERTOIRE_VALIDATION.md).

## 0.18.4 — 28/11/2026

- Biblioteca pessoal SQLite com escrita incremental, leitura paginada e busca local no Tonalify e IndieTonal. Removidos os tetos de 3.000 músicas e 7 MiB na importação.
- Backup em fluxo com contagens, SHA-256, progresso e restauração transacional entre plataformas para o mesmo player. Mantida a leitura do JSON v1.
- Text to Tonalify confirma a gravação local antes de concluir o rascunho. Repetir a gravação depois de uma interrupção reutiliza a mesma playlist.
- **Resumir repertório** mostra progresso e exibe o resumo ou o motivo de não haver resultado no período escolhido.

## 0.18.3 — 28/11/2026 (Text to Tonalify: discografia completa, rascunhos e mais músicas)

- A busca na discografia lê todas as páginas de lançamentos (álbuns, singles, coletâneas e participações) e as faixas de cada um. "Discografia conferida" só aparece quando a varredura foi completa; corte ou erro viram "busca incompleta".
- "Part II" e "Pt. 2" são o mesmo título. Dois cadastros do Spotify com o mesmo nome e músicas em comum contam como o mesmo artista (caso Scrawl); sem evidência, a escolha fica com você, que pode fixar o cadastro para a lista inteira.
- Rascunhos: ao sair com mudanças, Salvar rascunho e sair / Sair sem salvar / Continuar editando. Continuar, renomear e excluir rascunhos na entrada; recuperação automática se o app fechar.
- Adicionar mais músicas à mesma playlist em revisão (Adicionar ou Substituir pendentes), com prévia de duplicadas, desfazer e busca só das novas.
- Detalhes, antes/depois Ohio e limites: docs/TEXT_DRAFTS_DISCOGRAPHY_0183.md.

## 0.18.2 — 27/11/2026 (Text to Tonalify por artista e estilo das letras)

- Text to Tonalify confirma o artista antes do título: homônimos de outros artistas nunca contam como encontrados nem ficam pré-escolhidos. Cada referência recebe uma classe (encontrada, equivalente, versão alternativa, artista errado, não encontrada, indisponível na região, erro) com o motivo visível.
- Busca progressiva centrada no artista: busca dirigida, ID do artista, variantes do título e discografia do artista antes de desistir. Falhas de rede/5xx são repetidas com espera e nunca viram "não encontrada".
- Singular/plural, créditos e remasters equivalentes são selecionados; versões ao vivo/remix ficam para revisão. Seções, "Só pendências", Ignorar, Tentar de novo e escolhas manuais preservadas; auditoria da escolha salva com a playlist.
- Fontes e cores das letras: 12 fontes e 12 efeitos, cada um mostrado no menu do jeito que fica; cores num trilho arco-íris do branco ao preto, ajuste de 0 a 1000 com − e + nas pontas.
- Detalhes, matriz antes/depois e limites: docs/TEXT_MATCHING_LYRIC_STYLE_0182.md.

## 0.18.1 — 26/11/2026 (plays, ordenação da fila e bastidores)

- Plays abreviados (2,2K, 200,5K, 4,5M) nas páginas de artista, álbum e playlist e na fila. Os números de álbuns e playlists vêm da consulta pública de álbum pela sessão nativa, de 8 em 8 álbuns e fora do canal do Jam.
- A ordenação virou um botão **Ordenar** com lista de critérios, também na fila. Ordenar a coleção que está tocando reordena as próximas. "Mais tocadas" espera os plays e deixa as faixas sem dado no fim.
- Corrige o "#0 no mundo": a posição só aparece quando o artista está entre os 500 com mais ouvintes mensais.
- Bastidores do artista identifica a banda pelo link do Spotify no MusicBrainz e mostra origem, início, integrantes com instrumentos, período e idade (quando as datas estão registradas), além das cidades com mais ouvintes. A busca sobrecarregada do MusicBrainz agora mostra um aviso com **Tentar novamente**.
- Botão **+ Seguir / ✓ Seguindo** estilizado, com mudança de cor ao seguir.
- Detalhes e limites: docs/PLAYS_SORT_ARTIST_0181.md.

## 0.18.0 — 26/11/2026 (biblioteca, estatísticas e silêncio)

- Seguir artistas e favoritar álbuns/playlists no Spotify; coleções locais no IndieTonal incluídas no backup.
- Seguidores, ouvintes mensais, plays e ouvintes por cidade quando disponíveis; contadores reais do Audius.
- Nove ordenações temporárias de playlists, com direção invertível e sem escrita na ordem salva.
- Resumo local de gêneros/clima sem LLM; pesos Qwen, helper, serviço e dependências de inferência removidos.
- Botão para remover zeros digitais no fim da atual e começo da próxima, com ou sem crossfade.
- Detalhes e limites: docs/LIBRARY_POPULARITY_SILENCE_0180.md.

## 0.17.8 — 23/11/2026 (auditoria TH-006/TH-009)

- **Android:** corrige as transições sem efeito. Desde a 0.17.5 a fila entregava ao mixer só um pacote por bloco tocado. Com os pacotes reais do Spotify, a leitura adiantada não passava do tempo real e a mescla ficava vazia. A partir da segunda transição, armar descartava segundos da música atual. O atraso mostrado na tela (posição e letra) agora inclui o áudio guardado na fila.
- **Windows:** o seek e o pulo não perdem mais o começo da nova posição (cerca de 0,4 s).
- **Windows e Android:** no fim natural da fila, o fim já lido da última música (e de uma transição) toca até o fim, em vez de ser descartado como um stop do usuário.
- Testes adversariais que falham na versão anterior: AVD com pacotes reais, motor Windows, mixer, vigia e fila Java. CTest 12/12 e Spotify real no Windows 3/3 (saída nula). Sem Spotify real no Android, aparelho físico ou teste acústico. Relatório em docs/audit/TH006_TH009_AUDIT.md.

## 0.17.7 — 23/11/2026

- **Transições:** amplia em 6 s a antecedência da captura da música atual, dando mais tempo para o Spotify carregar a próxima antes da mescla. A janela anterior podia terminar em `next-not-prepared` e trocar sem efeito.
- A pré-rolagem continua em 2,5 s, sem aumentar o atraso depois da mescla e sem permitir efeito sobre silêncio. Seeks, pulos e seleções continuam cancelando a transição.
- Regressão com carga lenta de B, CTest 12/12, Java 20.080 checks e AVD sem underruns/fallbacks. Spotify real no Windows: 3/3 mesclas com A+B na repetição aprovada; a primeira tentativa registrou um underrun isolado. Sem Spotify real no Android, aparelho físico ou teste acústico.

## 0.17.6 — 23/11/2026

- **Android:** corrige a regressão da 0.17.5 em que avançar pela seekbar podia deixar o áudio mudo e impedir novas transições. O app não descarta mais PCM indefinidamente enquanto espera um marcador de transporte que pode não chegar.
- O evento tipado continua fazendo o flush da saída quando efetivamente aplicado pelo motor, sem bloquear a reprodução. A fila SPSC e a serialização do AudioTrack permanecem.
- Testado na AVD: PCM continua com marcador atrasado, nova transição concluída após seek, zero underruns e regressão do SongPager aprovada. Sem Spotify real no Android ou teste físico nesta correção.

## 0.17.5 — 22/11/2026

- **Android:** corrige o fechamento da página da música quando um gesto era cancelado pela reconstrução do painel e chamava um `SongPager` já substituído.
- **Transições:** fila SPSC limitada para PCM e marcadores, cancelamento por epoch e saída sem esperas temporizadas no monitor do mixer. As operações nativas do AudioTrack são serializadas entre escrita, pausa, flush e fechamento.
- **Windows e Android:** cargas naturais, retomadas, pulos, seeks e paradas têm eventos tipados no fluxo do motor. A limpeza de buffers não depende mais de interpretar linhas `command=Load`/`Seek` no Windows, e PCM antigo não atravessa uma troca de transporte no Android.
- O Windows zera a compensação temporária de volume ao cancelar, trocar de geração ou encerrar uma transição, evitando reutilizar ganho antigo na mescla seguinte.
- **Playlists na fila:** playlists do Spotify e pessoais podem ser adicionadas à fila atual, preservando ordem, ocorrências repetidas, a faixa atual e o limite de 500 entradas.
- **Text to Tonalify:** melhor correspondência de artistas com artigos/colaborações, títulos remasterizados e versões ao vivo/remix; tentativas adicionais quando uma busca só encontra candidatas fracas. Permite acrescentar as músicas revisadas a uma playlist Spotify existente, sempre com POST, sem substituir o conteúdo e com verificação antes de retomar lotes cuja resposta se perdeu.
- Validação sintética Windows/Android e AudioTrack real na AVD; Spotify real no Windows em três transições naturais com A+B e zero underruns. Sem teste físico, acústico ou Spotify real no Android. Detalhes em docs/TRANSITIONS_0170.md, docs/QUEUE_EDITOR_01514.md e docs/TEXT_TO_TONALIFY_090.md.

## 0.17.4 — 21/11/2026

- **Android:** as transições voltam a mesclar a música atual com a próxima. Causa: lido em rajada durante a transição, o fim da música atual era tratado pelo motor como falta de dados. O motor pausava e recarregava o fim da própria música, que entrava na mescla no lugar da próxima. Por isso a atual baixava ou oscilava e a próxima começava depois, sem efeito. Agora o fim chega com a posição exata e segue direto para a próxima.
- A mescla só começa quando o começo da próxima música já chegou. Se ela atrasar, a atual segue sem efeito e a mescla encurta. Sem o mínimo de 1,5 s, a troca é normal, sem efeito, nunca a atual com efeito sobre silêncio.
- "Última transição" só aparece depois que as duas músicas tocaram juntas. A mesma música duas vezes seguidas também tem transição.
- Android: menos trabalho por bloco de áudio na transição, sem alocação de memória por bloco; o mixer acompanha a troca de taxa de amostragem.
- Testado com o Spotify real no Windows: três transições naturais (fade, eco, freio) com as duas músicas na mescla e sem falhas de áudio. Detalhes e limites em docs/TRANSITIONS_0170.md.

## 0.17.3 — 21/11/2026

- Transições de verdade: a música atual e a próxima se misturam no fim, com o efeito. Antes o app estimava errado onde a música atual acabava. O volume dela só baixava ou oscilava, e a próxima entrava depois, sem efeito.
- O motor do Spotify agora marca no próprio áudio onde cada música começa, e a mescla termina exatamente no último instante da música atual.
- Novo controle **Começo da próxima na mescla**, de 3 a 10 s: quanto da próxima música toca por baixo da atual. O antigo tempo de mesclagem virou **Fim da música atual com o efeito**.
- Windows e Android. Detalhes e limites em docs/TRANSITIONS_0170.md.

## 0.17.2 Windows — 20/11/2026

- Se o DirectX do Windows derrubar o app ao abrir a janela, a abertura seguinte usa OpenGL (ou renderização por software, se o OpenGL também cair) e mostra um aviso com o motivo, a placa de vídeo e o renderizador em uso.
- Em Sobre aparece com o que a tela está sendo desenhada e o botão "Tentar DirectX de novo". Depois de reiniciar o Windows o DirectX é tentado de novo sozinho.
- Caso real de 20/11: o `dxgi.dll` estava alterado na memória e derrubava qualquer app Direct3D; reiniciar resolveu. O Warsaw foi descartado como causa. Detalhes em docs/WINDOWS_GRAPHICS_0172.md.
- Android continua na 0.17.1.

## 0.17.1 — 20/11/2026

- Transições sem travar nem pausar: o fim da música atual e o começo da próxima ficam guardados antes da mescla, a saída toca do buffer enquanto o Spotify carrega a próxima, e a mescla começa no ponto certo com as duas prontas.
- Um limitador com antecipação substitui a saturação suave: fora dos picos da soma, as músicas mantêm volume e qualidade originais.
- No Windows a leitura antecipada não deixa mais a saída sem áudio; o volume continua respondendo na hora durante o buffer.
- Detalhes em docs/TRANSITIONS_0170.md.

## 0.17.0 — 20/11/2026

- Transições entre as músicas da fila no Windows e no Android: Fade cruzado, Eco de despedida, Troca de graves, Freio de vinil, Banho de reverb e Loop acelerado, ou Aleatório. Mesclagem de 3 a 10 segundos, com as duas músicas tocando juntas.
- **Colocar como próxima da fila** sempre fica logo após a música atual; **Adicionar à fila** entra depois das próximas escolhidas.
- Letra: atualizar, tradução automática, fontes, tela cheia, sincronia e baixar o ajuste viraram ícones no cabeçalho. Tradução e sincronia ficam azuis quando ligadas e brancas quando desligadas.
- Inclui a correção do atualizador Windows da 0.16.4.
- Detalhes e limites em docs/TRANSITIONS_0170.md.

## 0.15.13 — 07/11/2026

- Descoberta 2+1 volta a encontrar músicas quando o Spotify não informa o gênero do artista, o que hoje acontece com todos os artistas testados. Usa os estilos das outras faixas da seleção e, se preciso, consulta o MusicBrainz sem adivinhar homônimos, guardando o resultado no aparelho.
- A mensagem passa a explicar quando faltam estilos ou quando o Spotify limitou as buscas, em vez de sempre dizer que não há sugestões.
- Android e Windows; no Windows, um limite na consulta do artista não encerra mais a busca.
- Detalhes em docs/DESCOBERTA_2_MAIS_1.md e docs/release-01513-tests.json.

## 0.15.10 — 04/11/2026

- Android: as animações do Natal não param mais ao trocar de música. A proteção de áudio confundia o atraso da música nova na rede com um problema causado pela tela.
- Windows: a seekbar do Natal cabe na barra inferior e na página da música, sem passar da janela.
- Windows: fios e Papai Noel também na capa de **Tocando agora**. Início, álbuns e listas seguem sem animação.
- Detalhes e limites em docs/NATAL_PLAYER_0159.md.

## 0.15.9 — 04/11/2026

- Tema Natal refeito: fios com lâmpadas C9 que passam pela frente e por trás da capa, com sombras coerentes; 65 lâmpadas em quatro padrões de pisca-pisca.
- Seek do Natal: as lâmpadas acendem conforme a estrela passa, com clarão, e apagam ao voltar; estrela maior, facetada e com raios.
- Papai Noel dançando e bebendo cerveja no canto da capa, em loop de 3,38 s, com renas, brinquedos e árvore piscando. Só na página da música e só com a música tocando; início e listas não têm animação.
- Android: corrige sobra de 74 ms da música anterior no início da faixa seguinte, possível causa do apito relatado no carro. Não confirmado no carro; ver limites.
- Relógio único para as decorações e proteção que as interrompe por 30 s se houver falha de buffer de áudio.
- Detalhes, custo medido e limites em docs/NATAL_PLAYER_0159.md e docs/release-0159-tests.json.

## 0.15.8 — 01/11/2026

- Text to Tonalify: o filtro **Só não encontradas** passa a listar todas as referências não selecionadas, incluindo **Revisar versão** e faixas desmarcadas; antes uma playlist de 100 músicas com 89 correspondências mostrava zero.
- Cartões de revisão e o diálogo **Versão** agora mostram música, artista, álbum e miniatura da capa no Windows e no Android.
- Detalhes e limites em docs/TEXT_REVIEW_0158.md e docs/release-0158-tests.json.

## 0.15.7 — 31/10/2026

- Novo tema Natal no Windows/Android: luzes sobre capas, fio de luzinhas no seek, estrela e grinalda; transição play/pause nos dois sentidos.
- Halloween: mesma transição de transporte, teias detalhadas com aranha animada, sangue mais vívido e correção do play invisível nas coleções.
- Cenários Halloween/Bruxas/Monstros/Vampiros redesenhados; novos cenários Natal, Neve e Lareira.
- Coração junto das músicas em álbuns/playlists e layout paisagem com player e letra lado a lado no Android.
- Text to Tonalify: filtro de referências não encontradas e marcação sem mover a rolagem.
- Detalhes e limites em docs/NATAL_PLAYER_0157.md e docs/release-0157-tests.json.

## 0.15.4 — 29/10/2026

- Tema Halloween no Windows/Android: roxo escuro, laranja, teias nas capas e controles em brasa.
- Barra musical com sete escorrimentos, gotas que se desprendem e thumb com gradação/reflexos; até 15 fps, somente visível e tocando. Volume e prévias estáticos.
- Cenários de letras Halloween, Bruxas, Monstros e Vampiros; seletor de tema também no IndieTonal Windows.
- Correção de ícones Canvas após layout tardio e do posicionamento das linhas clicáveis da letra no Windows.
- APKs com a mesma assinatura da 0.15.3, versionCode 24. Execução visual/atualização instalada Android pendentes pela inicialização do emulador; detalhes em docs/release-0154-tests.json.

## 0.15.3 — 27/10/2026

- Interrompe a cascata de músicas puladas quando o Spotify deixa de entregar chaves de áudio (PC e Android): reconecta e retoma pela primeira faixa pulada.
- Volume do PC: o volume inicial do motor após reinício não substitui mais o escolhido; mudo restaura o volume anterior.
- Android: o Tonalify passa a ser o destino dos botões de mídia, para fones/carro não acordarem o app Spotify em segundo plano.
- Jam: avisos leves de entrada, saída, encerramento e mudanças da fila; convite compartilhado ao iniciar; detecção automática de Jam ativo.
- Detalhes e limites em docs/SKIP_VOLUME_JAM_0153.md e docs/release-0153-tests.json.

## 0.15.2 — 26/10/2026

- Retomada privada de preparação, geração e conferência do leitor, inclusive antes da primeira leitura aceita.
- Uma faixa pendente por ação; progresso explícito e continuação, sem repetir leituras já concluídas.
- Backend Android ARM64 DotProd/I8MM/FP16 condicionado às capacidades da CPU, preservando a alternativa genérica.
- Mesmo modelo opcional e limites de áudio/CPU/tempo; interpretação ainda experimental, sem validação no POCO físico.
- Evidências e limites em docs/READER_RESUME_0152.md e docs/release-0152-tests.json.

## 0.15.1 — 25/10/2026

- Atualizar letra nos controles de tela cheia Windows e Android, ignorando o cache corrente.
- Página inicial baseada nas escutas locais, álbuns mais ouvidos e sugestões de discografia.
- Navegação da música simplificada; ações de colocar a faixa como próxima ou última da fila.
- Equalizador ativado ao mover bandas e opção experimental de HRTF para caixas/carro.
- Leitor local v4 por faixa, cobertura explícita e continuação; modelo opcional Qwen3.5 2B.
- Jam experimental com avisos e integração nativa; participação real entre contas ainda pendente.
- Correções de relatórios anteriores: testes sintéticos não comprovam qualidade semântica das letras.

## 0.14.1 Windows — 24/10/2026

- Corrige volume que só mudava após parar de arrastar e saltava com polls antigos.
- Serializa comandos e guarda só o último valor; cancela retries de valores superados.
- Corrige intensidade/eixo da roda do mouse, extremos 0/100 e mostra percentual.
- Android permanece 0.14.0, sem recompilação.

## 0.14.0 — 23/10/2026

- Música, letra e artista em seções verticais completas no PC e no Android.
- Compartilhamento de link Spotify com cartões personalizados; seletor nativo
  Android e exportação PNG/cópia do link no Windows.
- Fatos do MusicBrainz com identificação por nome/álbum, cache limitado,
  fonte explícita e sugestões editoriais relacionadas ao repertório.
- Criar com setlist.fm no Android, com chave criptografada e revisão pelo
  Text to Tonalify antes de salvar ou publicar opcionalmente.
- Créditos do Tonal original de Matheus Nunes (natheus) preservados.


## Tonal Hub pessoal 0.13.3 — 21/10/2026

- Android: trocar o tema não fecha mais o Tonalify. O ícone continua mudando
  na hora; Tonalify e IndieTonal passaram a ter tarefa própria, então só a
  tarefa do Hub em segundo plano é recriada. Voltar no Tonalify ainda leva ao Hub.
- [Detalhes](docs/NOTIFICACAO_ICONE_0132.md#0133-trocar-o-tema-sem-fechar-o-app).

## Tonal Hub pessoal 0.13.2 — 21/10/2026

- Android: notificação e player do sistema com capa do álbum, música, banda,
  álbum, duração e posição real (seek pela barra no Spotify); capa também no
  IndieTonal.
- Ícone seguindo o tema: inicializador Android (um atalho por tema), ícone da
  notificação e ícone da janela/barra de tarefas no PC.
- [Detalhes e validação](docs/NOTIFICACAO_ICONE_0132.md).

## Tonal Hub pessoal 0.13.1 — 21/10/2026

- PC: todos os controles junto da barra de progresso (Shake, Aleatório,
  anterior, tocar, próxima, Repetir, Descoberta 2+1); os modos aplicam direto
  na fila atual e o painel Fila mostra a ordem aplicada. A janela Fila mantém
  prévia e Aplicar.
- Repetição consertada no PC: reaplicada após cada nova seleção (o librespot
  a zerava), sem ser desfeita por consulta atrasada e com aviso em recusa.
- Android: Repetir a fila e repetir uma faixa na página da música, salvo no
  aparelho e reaplicado após cada seleção ou recuperação.
- [Detalhes e validação](docs/REPETICAO_MODOS_0131.md).

## Tonal Hub pessoal 0.13.0 — 21/10/2026

- Seis temas (Tonal Azul, Aurora, Pôr do sol, Neon, Oceano, Grafite suave) no
  PC e no Android, com barra de progresso e marcador próprios; troca ao vivo,
  sem reiniciar nem interromper a música. Catálogo único `resources/themes.json`.
- Aplicar fila (Descoberta 2+1, Shake, Aleatório) sem recarregar a faixa atual
  no Android (`requeue` com `keep_playing_track` no librespot embarcado); no PC,
  posição atual mais latência medida, sem voltar trecho.
- Seek fluido: no PC, um pedido ao soltar, coalescido, sem esvaziar o buffer
  antes da hora e sem GET atrasado puxando a barra; no Android, relógio ancorado
  na posição pedida e nos eventos do motor.
- [Detalhes, causas e validação](docs/TEMAS_SEEK_FILA_0130.md).

## Benchmark 0.12.0 — 19–20/10/2026

- Nova coleta Windows/Android, dois blocos invertidos por app/estado, com
  amostras CSV, resumo JSON, gráfico e rodadas detalhadas.
- Windows minimizado tocando: 110,30 vs 496,83 MiB USS; sem vantagem consistente
  de CPU. Android com Hub medido sem login, sem streaming oficial equivalente.
- Suplemento Tonalify Android autenticado: 72,73 MiB PSS/4,69% de um núcleo,
  zero novos underruns; teste depurável sem Hub, apresentado separadamente.
- [Método, evidências e limites](docs/BENCHMARK_0120.md). Sem alterar o produto
  ou recompilar instaláveis distribuídos; variante de comparação Android atualizada.

## Tonal Hub pessoal 0.12.0 — 19/10/2026

- Descobertas aceitas preservadas ao reorganizar a fila por Shake/Aleatório;
  estado ao reabrir controles e desativação explícita sem cortar a faixa atual.
- Letras das candidatas em segundo plano, análise local TonalMuse, cache derivado
  limitado, cancelamento, opt-out e limites de rede. Sem extração acústica.
- [Funcionamento e validação](docs/DISCOVERY_ENRICHMENT_0120.md).


## Documentação pessoal — 19/10/2026 (produto 0.11.1)

- Contexto persistente em contexto.md e AGENTS.md; especificação da Descoberta
  2+1 com fórmula, histórico local, filtros, limites e diferenças de plataforma.
- README atualizado para 0.11.1, índice dos benchmarks históricos, guia didático
  com 16 capturas reais/testes e origem/versão de cada imagem.
- Publicação pública autorizada pelo titular, com revisão do histórico e
  adição à seção Projetos em destaque do perfil; backup pessoal continua privado.
- Atualização documental: sem alterar binários ou executar um novo benchmark.

## Tonal Hub pessoal 0.11.1 — 18–19/10/2026

- Correções da fila/Descoberta no Windows, preservação de metadados e prévia
  resistente ao refresh da mesma faixa; proteções contra retomada indevida Android.
- Validação e limitações em [DISCOVERY_PLAYBACK_0111.md](docs/DISCOVERY_PLAYBACK_0111.md).

## Entregas pessoais anteriores

- [0.11: fila, novos sorteios e gestos das letras](docs/MIX_QUEUE_LYRICS_0110.md).
- [0.10: modos de reprodução](docs/LISTENING_MIX_0100.md).
- [0.9: Text to Tonalify nativo](docs/TEXT_TO_TONALIFY_090.md).
- [0.8.1: integridade de PCM e recuperação](docs/AUDIO_PCM_081.md).
- [0.8: catálogo, repertório, letras e benchmark](docs/BENCHMARK_080.md).
- [0.7: classificador local e apresentação](docs/TONAL_MUSE_070.md).
- [0.6: página da música](docs/SONG_PAGE_060.md).
- [0.5: biblioteca pessoal](docs/PERSONAL_LIBRARY_050.md).

As seções seguintes preservam notas históricas do desenvolvimento local e do
upstream; declarações como “sem publicação” descrevem apenas aquela etapa.

## Local working tree — Tonal Hub (unreleased)

- Android 0.4.0-local: hub and independent-source player, relevance-ranked public
  catalog and live shows; shared DSP and bounded progressive disk buffer;
  bounded Spotify recovery preserving queue/position, stale-generation guards,
  hard HTTP deadlines and private redacted diagnostics. Same application ID and
  signing key as Android 0.3.0; ARM64 and universal APKs remain local.

- Local 0.1.2: recover from PCM closure, stalled Spotify playback and child
  crashes without blocking the GUI; preserve/cancel resume intent correctly,
  bound token/API request duration and persist bounded sanitized diagnostics.

- Local 0.1.1: rank discovery by artist/title relevance, expose category/live-show
  filters and coverage, retry transient MusicBrainz errors with bounded backoff
  and Retry-After, cache bounded public metadata, and offer page-specific retry.

- Separate Windows hub and IndieTonal player; Spotify player display name is Tonalify.
- Public-source catalog adapters for Audius, MusicBrainz, Live Music Archive,
  Jamendo and OpenSubsonic; credentials and source availability remain explicit.
- Independent discovery suggestions, query handoff, instance reuse and pause on switching.
- Native HTTPS streaming through the existing DSP, bounded asynchronous read buffer,
  limited network/HTTP reconnect and explicit retry after failure.
- Local build, packaging and catalog/UI/IPC tests. See [TONAL_HUB_LOCAL.md](docs/TONAL_HUB_LOCAL.md).
- No Android hub APK, service account creation or GitHub publication in this delivery.

## Local working tree — advanced audio (unreleased)

- Android 0.3.0-local: FFmpeg DSP/decoders, OpenAL Soft HRTF, raw IAMF/OAR binaural,
  ReplayGain/R128, desktop presets, per-output profiles and adaptive MEDIA buffers.
- Android Spotify: unity digital volume, constant track normalization, bounded
  encrypted disk cache, progressive read-ahead and playback-preserving reconnection.

- FFmpeg decoding/DSP, 10-band EQ, bass, optional compression, track normalization and exact bypass.
- Shared OpenAL Soft output, stereo/multichannel HRTF, and a pinned optional IAMF/OAR binaural adapter.
- Smooth pause/resume and source transitions; Spotify pause keeps draining the PCM pipe without flushing queued audio.
- Local-file playback using the existing playback controls; Ctrl+E audio panel and persisted settings.
- Synthetic integration tests, offscreen UI smoke test, dependency lock and local setup/build scripts.
- Scope and validation limits: [AUDIO_LOCAL.md](docs/AUDIO_LOCAL.md). No release or GitHub publication.

## 0.3.0 (October 2026)

- **English interface:** Tonal is now available in English and Brazilian Portuguese. It follows the Windows
  language on first run, and you can switch it in the account menu (Tonal restarts to apply it). Dates and
  durations follow the chosen language too.
- **Setlists:** a new page (button next to Home) that searches a band's shows on setlist.fm and turns the checked
  shows into a private playlist. Shows stay checked when you search another band, so one playlist can mix bands,
  and songs repeated across shows go in once. It needs your own free setlist.fm API key, stored in Windows
  Credential Manager.

## 0.2.0 (October 2026)

- **Synced lyrics:** a microphone button in the player bar. The current line is highlighted, the lyrics follow
  the song and clicking a line seeks to it. Lyrics come from [LRCLIB](https://lrclib.net), and Tonal only sends
  it the track title while the lyrics view is open.
- **Playlists:** create one with the **+** in Your Library, rename it and edit its description (click the
  title), delete it, add tracks to a playlist and remove them from any track's menu, and drag tracks to reorder
  them. On your first edit, Tonal asks you to authorize it again in Spotify, now with access to your private
  playlists.
- **Media keys and the Windows media flyout:** play, pause, next and previous from the keyboard, even with Tonal
  minimized, and the current track with its cover in the Windows media flyout.
- **Better protected login:** the Spotify tokens move from the registry to Windows Credential Manager. This
  happens automatically the first time the new version opens.

If you pinned Tonal to the taskbar, pin it again after updating: the old pin may open as a separate button.

## 0.1.0 (October 2026)

First release: home screen, search, Your Library, playlist, album, Liked Songs and artist pages, a player with
queue, Now Playing and device switching, and an audio engine (librespot) that recovers by itself when the
connection drops.
