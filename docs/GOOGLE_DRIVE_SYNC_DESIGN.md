# Backup e sincronização no Google Drive — desenho (proposta para a 0.21.0)

Data: **03/12/2026**. Estado: **desenho com o núcleo de mescla e o formato do arquivo
implementados e testados**; ainda sem login Google, rede, telas ou integração com os bancos
(nada disso está nos apps publicados). O login depende de um projeto Google
Cloud e de IDs de cliente OAuth que só o dono do projeto pode criar.

## Como o WhatsApp faz (Android)

- A conta Google é escolhida no próprio aparelho; o app pede acesso ao Drive uma vez.
- Frequência escolhida pelo usuário: diária, semanal, mensal, só quando tocar em "Fazer backup"
  ou nunca. Opção de usar só Wi-Fi.
- O backup fica numa área do Drive que o usuário não navega como arquivos comuns (aparece só
  em Drive → Backups) e só o app lê.
- Cada backup novo substitui o anterior. Backups sem atualização por muito tempo podem ser
  apagados pelo Google.
- A restauração é oferecida na configuração inicial, depois de reinstalar o app ou apagar os
  dados.

## O que o Tonal Hub faz igual e o que muda

| Ponto | WhatsApp | Tonal Hub |
| --- | --- | --- |
| Conta | conta Google do aparelho | e-mail Google digitado como dica (`login_hint`); o Google confirma a conta na tela dele |
| Onde fica | área oculta do app no Drive | pasta oculta `appDataFolder` (escopo `drive.appdata`, não sensível): só o Tonal lê, não ocupa a árvore do usuário |
| Frequência | diária/semanal/mensal/manual | ao abrir o app, diária, semanal ou manual; opção "só Wi-Fi" no Android |
| Substituição | um backup por conta | **um arquivo por aparelho**, mais um índice; nenhum aparelho sobrescreve o de outro |
| Restauração | só na instalação | na instalação **e** como mescla a qualquer momento |
| Duas plataformas | não (iOS usa iCloud) | Windows e Android com a mesma conta Google ficam com os mesmos dados |

## Formato

Segue a ideia do `.tonal-backup` v2 (uma linha JSON por registro, cabeçalho e rodapé com a
contagem), num codec próprio e portátil (`src/sync/SyncCodec.{hpp,cpp}`), comprimido com gzip
pela plataforma:

```
{"format":"tonal-sync","version":1,"origin":"<aparelho>","records":N}
{"k":"listen","id":"...","ms":0,"c":0,"o":"...","d":false,"f":{...},"i":[...],"b":"..."}
{"end":true,"records":N}
```

Cada registro leva:

- `o`: ID aleatório do aparelho que fez a mudança (gerado na instalação, não é dado pessoal);
- `ms` + `c`: relógio lógico híbrido (milissegundos + contador; o aparelho desempata), para
  ordenar mudanças mesmo com relógios desacertados;
- `d`: lápide para exclusões explícitas (não some por idade);
- `f`: campos como JSON já serializado pela plataforma (compacto); `i`/`b`: itens da playlist
  e a base da mescla em três vias.

O leitor recusa o arquivo inteiro se estiver truncado, se a contagem não bater, se houver tipo
desconhecido ou se passar dos limites (64 MiB, 500.000 registros, 20.000 itens por playlist):
um arquivo parcial nunca entra na mescla. Campos de versões futuras são ignorados. O SHA-256 do
arquivo comprimido fica no `index.json` e é conferido pela plataforma antes de abrir.

Layout em `appDataFolder`:

```
tonal-sync/v1/<modulo>/device-<origin>.tonal-sync.gz   (um por aparelho)
tonal-sync/v1/<modulo>/index.json                       (aparelhos, datas, tamanhos, SHA-256)
```

`<modulo>` separa Tonalify e IndieTonal, como no backup local.

### De onde vêm os carimbos

O banco atual não guarda data de alteração por registro, e enganchar cada caminho de escrita
(favoritas, playlists, preferências, rascunhos) nas duas plataformas seria frágil. Em vez disso,
cada aparelho guarda, num arquivo privado, a **cópia do último estado sincronizado**
(o mesmo `.tonal-backup`). Na hora de sincronizar ele compara a base atual com essa cópia:

- registro novo ou com conteúdo diferente → recebe um carimbo novo do relógio híbrido;
- registro igual → mantém o carimbo antigo;
- registro que existia e sumiu → vira lápide (exclusão feita pelo usuário neste aparelho).

O grão da resolução de conflitos passa a ser o intervalo entre sincronizações (abrir o app,
diário ou semanal), o que basta para dados pessoais de música. Uma base vazia por reinstalação
não gera lápides: sem a cópia do último estado, o aparelho só recebe.

O núcleo `src/sync/SyncMerge.{hpp,cpp}` (C++ portátil) implementa o relógio, as regras da
tabela abaixo e as cópias de conflito. Testes: `tests/sync/SyncMergeChecks.cpp` (CTest
`sync_merge`) e `tests/sync/SyncCodecChecks.cpp` (CTest `sync_codec`), também compilados com
g++ no CI.

## Mescla sem perda

Cada aparelho baixa os arquivos dos outros, mescla na base local numa transação e só então
envia o seu. Regras por tipo:

| Dado | Identidade | Regra |
| --- | --- | --- |
| Escutas (sessões) | UUID da sessão | união; nunca apagadas por idade. Limpeza explícita do histórico vira lápide de época (`historyEpoch`) com data |
| Faixas (metadados) | chave provedor+servidor+conta+id | união; campo vazio é preenchido; conflito → `updatedAt` mais novo |
| Favoritas | chave da faixa/coleção | conjunto com adição/remoção datadas (vence a ação mais recente) |
| Playlists pessoais | UUID | nome/descrição/capa: mais recente vence; **itens**: se os dois lados mudaram desde a última sincronização, a versão mais nova fica e a outra vira "Nome (cópia de <aparelho>)" — nada some |
| Preferências | chave | mais recente vence, por chave; preferências do aparelho (áudio, rota, gráficos) ficam locais |
| Rascunhos do Text to Tonalify | UUID | união, mais recente vence |

Exclusões só acontecem por ação do usuário e viajam como lápide. Antes de aplicar uma
mescla, o app guarda um backup local da base anterior (o mesmo `.tonal-backup`), para desfazer.

Nunca vão ao Drive: tokens Spotify/Google, Client IDs, credenciais do setlist.fm, letras
completas, pesos de modelos, caminhos de arquivos locais que não existam no outro aparelho
(continuam como referência, sem o arquivo).

## Autenticação

- **Windows:** OAuth 2.0 para apps instalados com PKCE e redirecionamento de loopback
  (`http://127.0.0.1:<porta>`), navegador do sistema. Token de atualização no armazenamento
  protegido (o mesmo `TokenStore` do Spotify, DPAPI).
- **Android:** `AuthorizationClient` do Google Identity Services (`play-services-auth`) com o
  escopo `drive.appdata`. Exige Google Play Services no aparelho e um cliente OAuth Android
  registrado com o pacote `app.tonal.android` e a impressão SHA-1 do certificado de assinatura.
- Rede, compressão e banco no worker; nada no callback de áudio. Envio só com Wi-Fi quando
  escolhido; tamanho, SHA-256 e contagens conferidos antes de aceitar um arquivo baixado.

## Configuração no Google Cloud (feita em 03/12/2026)

- Projeto `tonal-hub`, Google Drive API ativada.
- Tela de consentimento: público Externo, **em produção**, escopo único `drive.appdata`
  (não confidencial), sem logotipo (evita a verificação de marca). Página inicial
  `https://softwares.smellsliketech.com.br/apps/tonal/`, política
  `https://softwares.smellsliketech.com.br/privacidade/`, domínio autorizado `smellsliketech.com.br`.
- Clientes OAuth: **Tonal Hub Windows** (app para computador) e **Tonal Hub Android**
  (`app.tonal.android` + SHA-1 do certificado de release). IDs e o JSON do cliente de computador
  ficam em `out/google-oauth/` (ignorado pelo Git); o segredo nunca vai ao repositório.
- Pendente: a política de privacidade do portal ainda descreve só o portal; antes de liberar a
  sincronização ela precisa de uma seção sobre o backup do Tonal no Drive (dados enviados, pasta
  oculta do app, como apagar), exigida pela política de dados do usuário das APIs do Google.

## O que precisa do dono do projeto (referência)

1. Criar um projeto no Google Cloud, ativar a Google Drive API e configurar a tela de
   consentimento OAuth (nome do app, e-mail de suporte, escopo `drive.appdata`). Escopo não
   sensível: dispensa a verificação pesada; em modo "Teste" o limite é de 100 usuários e o
   acesso expira em 7 dias, então publicar em "Produção".
2. Criar um cliente OAuth **App para computador** (Windows) e um **Android**
   (`app.tonal.android` + SHA-1 do certificado de release).
3. Informar os IDs de cliente para o build. O segredo do cliente de computador não é secreto
   para o Google (app público), mas continua fora do Git público: entra por segredo do CI e
   por arquivo local ignorado.

## Testes previstos

- Núcleo de mescla em C++ compartilhado (Windows e JNI), com casos: dois aparelhos com escutas
  disjuntas, mesma playlist editada nos dois, exclusão contra edição, relógios desacertados,
  arquivo truncado/corrompido, reinstalação (base vazia recebe tudo), troca de conta Google.
- Drive simulado em memória nos testes automáticos; teste real só com a conta do usuário.
