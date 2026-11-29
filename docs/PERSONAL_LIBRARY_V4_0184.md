# Biblioteca pessoal V4 — Tonal Hub 0.18.4

Windows 0.18.4 e Android 0.18.4, versionCode 54. Abrange Tonalify e IndieTonal.
O plano partiu de `7726c5a`. A implementação partiu de `90e0313`, que inclui o
registro da entrega 0.18.3.

## Causa e comportamento

A 0.18.3 barrava a importação quando o objeto de metadados passava de 3.000
faixas, barrava a serialização da biblioteca acima de 7 MiB e deixava parte do
catálogo persistido fora da janela normal de leitura. Favoritas, playlists e
histórico podiam então depender daquilo que estava residente na memória.

A V4 grava somente as faixas alteradas no SQLite. A chave já usada pelo app
identifica provedor, servidor, conta e faixa. Metadados esparsos de um novo
registro complementam a gravação existente. As posições em `playlist_items`
preservam a ordem e as repetições intencionais. A confirmação local do Text to
Tonalify inclui a playlist, as ocorrências, as faixas e o destino opcional da
cópia no Spotify. O ID do rascunho identifica a gravação local para que uma
interrupção depois do commit permita retomar a mesma playlist.

Em **Sua música → Biblioteca**, abra **Todas as músicas** para ver a contagem de
faixas únicas salvas no aparelho e buscar por título ou artista. A busca aceita
substrings, com caixa ASCII ignorada pelo SQLite. O índice de busca contém
identidade, título e artista e a consulta carrega metadados completos só
para as faixas escolhidas da página. Todas as músicas, favoritas
e playlists usam páginas de 100. Para reproduzir a partir de uma favorita ou
playlist, o app prepara até 500 ocorrências a partir da faixa escolhida.
Consultas obsoletas perdem prioridade quando a tela muda. Metadados consultados
individualmente têm cache de 512 entradas. O catálogo completo permanece no
SQLite. As estatísticas usam o histórico do aparelho e os metadados vinculados.

## Resumir repertório

O botão **Resumir repertório** consulta as escutas do período em uma operação
própria no worker. A seleção usa até oito faixas por tempo ouvido e apresenta
progresso, resultado, período sem escutas ou falha de leitura. O Android
atualiza apenas o cartão ao receber o resultado, preservando a rolagem da
análise. Fechar a tela invalida resultados atrasados. O cálculo usa os gêneros e
as pistas de clima já registrados e pode rodar durante a reprodução.

## Migração e volta à versão anterior

O esquema 3 acrescenta índices por faixa da playlist e por posição de favorita,
além de tabelas de capas endereçadas por SHA-256. A criação de índices e tabelas
é transacional. As linhas antigas são preservadas. Uma capa embutida no esquema
1 continua legível e passa para o armazenamento compartilhado quando a playlist
é atualizada ou restaurada. Capas idênticas compartilhadas ocupam uma linha de
imagem no SQLite. Cópias temporárias de consulta e cache são descartáveis.

Antes de instalar, exporte um backup pela versão instalada. Se precisar voltar,
feche o player e preserve também a base atual com um backup da V4. Restaure a
cópia feita com a versão anterior no player correspondente. Uma versão anterior
a 0.18.4 só lê o seu formato de backup legado. No Android, a atualização normal
mantém pacote e assinatura. A política de downgrade do Android e os dados
privados do pacote exigem o backup anterior para uma volta segura.

## Backup e restauração

O formato novo é `.tonal-backup`. É UTF-8, com um objeto JSON por linha,
cabeçalho de versão 2 e módulo do player, linhas de preferências, faixas,
escutas, favoritas e playlists em ordem por tabela, e rodapé com as contagens e
SHA-256 dos bytes das linhas anteriores. Exportação e restauração processam uma
linha por vez. O checksum detecta corrupção e truncamento. O lado receptor
confere protocolo, módulo, tipos, identidades, contagens e checksum antes de
confirmar a transação. Os arquivos do formato JSON v1 continuam aceitos.

No Windows o destino é publicado com QSaveFile. No Android, o app termina uma
cópia temporária privada antes de transferir o backup ao provedor escolhido pelo
usuário. A etapa de transferência depende do provedor de documentos, e arquivos
incompletos são rejeitados pela restauração. O app mostra bytes processados e
permite cancelar durante o processamento. A restauração substitui a biblioteca
e o histórico do mesmo player em uma transação. Ela preserva a biblioteca
anterior se encontrar corrupção ou se for cancelada antes do commit.

Restaure um backup Tonalify no Tonalify, ou IndieTonal no IndieTonal, em Windows
ou Android. Credenciais continuam nos armazenamentos protegidos de cada sistema.
Disponibilize separadamente arquivos de áudio e fotos referenciados por caminho
ou URI. O backup exportado pelo app e o backup de desenvolvimento no Drive são
operações independentes.

## Limites por recurso

| Recurso | Limite |
|---|---|
| Faixas únicas persistidas | Capacidade física do dispositivo |
| Importação Text to Tonalify | 500 selecionadas por lote |
| Playlists pessoais | 100, com até 1.000 ocorrências em cada |
| Fila de reprodução preparada | 500 entradas |
| Capa personalizada | 262.200 caracteres |
| Sessões recentes em memória | 10.000, com o histórico completo no SQLite |
| Backup em fluxo v2 | 8 MiB por registro e espaço de armazenamento disponível |
| Leitura do JSON legado v1 | 64 MiB, 100.000 metadados e 250.000 escutas |

Os limites de APIs, filas remotas e sincronização com Spotify seguem o
contrato da integração. O histórico de desempenho do Spotify permanece em
[BENCHMARKS.md](BENCHMARKS.md). Os testes de escala desta mudança usam dados
sintéticos e têm escopo próprio.
