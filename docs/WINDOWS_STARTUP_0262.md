# Abertura do Windows e limites do Spotify · 0.26.2

## Por que a espera voltava

O arquivo local de política v1 guardava a hora da resposta HTTP 429, o prazo e uma leitura do tempo desde que o Windows iniciou. Faltava o identificador da inicialização. Quando o tempo ligado do PC voltava a ultrapassar a leitura antiga, a comparação entre inicializações diferentes podia transformar uma espera vencida em horas de bloqueio local. Abrir o app bastava para mostrar o aviso. Isso podia ocorrer sem novas respostas do Spotify e sem afetar o celular.

O Tonalify agora combina tempo monotônico e horário civil só quando tem evidência de que as duas leituras pertencem à mesma inicialização. Se faltar a identificação ou houver reinício, calcula o tempo transcorrido desde a resposta original e registra a nova referência. A migração para v2 e a expiração removem os prazos vencidos do disco. O prazo ativo de Retry-After continua valendo e um 429 sem prazo continua exigindo uma tentativa manual após o intervalo de segurança. Não é preciso trocar credenciais, apagar dados, mudar o relógio ou fazer login novamente para migrar.

## Inicialização gráfica

O Tonalify, o IndieTonal e o Hub escolhem o renderizador antes de iniciar o Qt. Antes, a mesma etapa gravava uma tentativa pendente. Ao abrir o programa novamente com a janela já em execução, o segundo processo ativava a janela e saía sem desenhar. Uma abertura posterior interpretava isso como falha. A confirmação atrasada também podia substituir a escolha de testar o DirectX.

Agora só a instância principal grava uma tentativa ao carregar a janela. O primeiro quadro ou a saída normal confirma a abertura. O pedido para testar o DirectX prevalece até a próxima abertura. Marcadores da versão anterior são reavaliados uma vez. Se uma tentativa realmente ficar pendente, a abertura seguinte passa a OpenGL e, em seguida, a software. O aviso indica a troca preventiva. O marcador sozinho não identifica falhas do driver. Configurações externas de renderização continuam tendo prioridade.

## Regressão

Os testes locais de spotify_recovery cobrem arquivos antigos, reinício, salto no relógio, prazo desconhecido e migração sem rede. graphics_safety usa um diretório temporário para simular a segunda abertura, a saída normal, interrupções, preferências externas e a nova tentativa manual. O Android recebe a mesma versão, com versionCode 75 e comportamento preservado.
