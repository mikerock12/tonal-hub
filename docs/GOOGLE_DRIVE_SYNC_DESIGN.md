# Backup e sincronização no Google Drive — 0.21.0

Data: **03/12/2026**. Estado: **implementado no Windows (Tonalify e IndieTonal) e no Android**,
com testes automáticos contra um Drive simulado. O login real depende de a pessoa confirmar o
consentimento do Google na tela dele; os testes automáticos não usam a conta de ninguém.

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
| Conta | conta Google do aparelho | e-mail Google digitado; o Google confirma a conta na tela dele (Windows: `login_hint`; Android: conta indicada ao `AuthorizationClient`) |
| Onde fica | área oculta do app no Drive | pasta oculta `appDataFolder` (escopo `drive.appdata`, não sensível): só o Tonal lê, não ocupa a árvore do usuário |
| Frequência | diária/semanal/mensal/manual | ao abrir o app, diária, semanal ou manual |
| Substituição | um backup por conta | **um arquivo por aparelho**; nenhum aparelho sobrescreve o de outro |
| Restauração | só na instalação | ao conectar a conta (inclusive depois de reinstalar ou apagar os dados) **e** como mescla a cada sincronização |
| Duas plataformas | não (iOS usa iCloud) | Windows e Android com a mesma conta Google ficam com os mesmos dados |

Onde fica no app: no Windows, só no menu principal, submenu **Backup** (Tonalify: menu da conta;
IndieTonal: **Configurações ▾**), com Fazer backup e sincronizar agora, Configurar backup no Google
Drive, Exportar backup para arquivo e Restaurar backup de arquivo. Essas ações abrem só as janelas
de backup (`qml/companion/BackupActions.qml`), sem o painel Sua música; não há ícone de backup
separado no cabeçalho. No Android: menu de backup → **Google Drive**.

## Formato

Segue a ideia do `.tonal-backup` v2 (uma linha JSON por registro, cabeçalho e rodapé com a
contagem), num codec próprio e portátil (`src/sync/SyncCodec.{hpp,cpp}`):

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

No Drive o texto vai comprimido (`.z`): 4 bytes big-endian com o tamanho descomprimido seguidos
do fluxo zlib — o mesmo formato do `qCompress` do Qt, lido também pelo Android. O leitor recusa
o arquivo inteiro se o tamanho declarado não bater, se o zlib falhar na conferência, se o texto
estiver truncado, se a contagem não bater, se houver tipo desconhecido ou se passar dos limites
(64 MiB, 500.000 registros, 20.000 itens por playlist): um arquivo parcial nunca entra na
mescla. Campos de versões futuras são ignorados.

Arquivos em `appDataFolder` (a pasta oculta não tem subpastas; o nome carrega o módulo e o
aparelho):

```
tonal-sync-v1-<modulo>-device-<origin>.z   (um por aparelho; no máximo 32 lidos por módulo)
```

`<modulo>` separa Tonalify e IndieTonal, como no backup local. O envio é *resumable*
(POST para arquivo novo, PATCH para o existente) e é pulado quando o SHA-256 do conteúdo é
igual ao do último envio.

### De onde vêm os carimbos

O banco atual não guarda data de alteração por registro, e enganchar cada caminho de escrita
(favoritas, playlists, preferências, rascunhos) nas duas plataformas seria frágil. Em vez disso,
cada aparelho guarda, num arquivo privado (`base.z`), a **cópia do último estado sincronizado**.
Na hora de sincronizar ele compara a base atual com essa cópia:

- registro novo ou com conteúdo diferente → recebe um carimbo novo do relógio híbrido;
- registro igual → mantém o carimbo antigo;
- registro que existia e sumiu → vira lápide (exclusão feita pelo usuário neste aparelho).

O grão da resolução de conflitos passa a ser o intervalo entre sincronizações (abrir o app,
diário ou semanal), o que basta para dados pessoais de música. Uma base vazia por reinstalação
não gera lápides: sem a cópia do último estado, o aparelho só recebe. Uma restauração manual de
`.tonal-backup` descarta a base, para que o arquivo restaurado não vire uma série de exclusões.

O núcleo `src/sync/SyncMerge.{hpp,cpp}` (C++ portátil) implementa o relógio, as regras da
tabela abaixo e as cópias de conflito; `SyncBackup` converte o `.tonal-backup` v2 de e para o
formato de sincronização. O mesmo código roda no Windows e no Android (JNI `SyncJni.cpp`).

## Ciclo de uma sincronização

1. Lista os arquivos do módulo no Drive e baixa os dos outros aparelhos.
2. Lê a biblioteca local como backup v2 em memória (no worker, fora da UI e do áudio).
3. Mescla (`synchronize`): base anterior + local + arquivos dos outros aparelhos.
4. Se a mescla mudou algo local: grava antes `antes-da-sincronizacao.tonal-backup` na pasta
   privada do app (para desfazer) e restaura o resultado numa transação. A restauração é
   recusada se a biblioteca mudou desde a leitura ou se há música tocando; nesse caso fica
   pendente para a próxima oportunidade, sem perder nada.
5. Guarda a nova base e envia o arquivo deste aparelho.

## Mescla sem perda

| Dado | Identidade | Regra |
| --- | --- | --- |
| Escutas (sessões) | UUID da sessão | união; nunca apagadas por idade. Limpeza explícita do histórico vira lápide de época (`historyEpoch`) com data (`historyClearedAt`) |
| Faixas (metadados) | chave provedor+servidor+conta+id | união; campo vazio é preenchido; conflito → `updatedAt` mais novo |
| Favoritas | chave da faixa/coleção | conjunto com adição/remoção datadas (vence a ação mais recente) |
| Playlists pessoais | UUID | nome/descrição/capa: mais recente vence; **itens**: se os dois lados mudaram desde a última sincronização, a versão mais nova fica e a outra vira "Nome (cópia de <aparelho>)" — nada some |
| Preferências | chave | mais recente vence, por chave; preferências do aparelho (áudio, rota, gráficos, fundo, foto) ficam locais |
| Rascunhos do Text to Tonalify | UUID | união, mais recente vence |

Exclusões só acontecem por ação do usuário e viajam como lápide.

Nunca vão ao Drive: tokens Spotify/Google, Client IDs, credenciais do setlist.fm, letras
completas, pesos de modelos, caminhos de arquivos locais que não existam no outro aparelho
(continuam como referência, sem o arquivo).

## Autenticação

- **Windows:** OAuth 2.0 para apps instalados com PKCE e redirecionamento de loopback
  (`http://127.0.0.1:<porta>`), navegador do sistema. Token de atualização no armazenamento
  protegido (o mesmo `TokenStore` do Spotify, DPAPI), chave `GoogleDrive/<modulo>`. O e-mail
  exibido é o da conta escolhida na tela do Google (`about?fields=user(emailAddress)`); trocar de
  conta descarta a base anterior, para que nada combinado com a outra conta vire exclusão.
- **Android:** `AuthorizationClient` do Google Identity Services (`play-services-auth` 21.3.0)
  com o escopo `drive.appdata`. Exige Google Play Services no aparelho e o cliente OAuth Android
  registrado com o pacote `app.tonal.android` e a impressão SHA-1 do certificado de assinatura.
- Rede, compressão e banco fora da UI; nada no callback de áudio.

## Configuração no Google Cloud (feita em 03/12/2026)

- Projeto `tonal-hub`, Google Drive API ativada.
- Tela de consentimento: público Externo, **em produção**, escopo único `drive.appdata`
  (não confidencial), sem logotipo (evita a verificação de marca). Página inicial
  `https://softwares.smellsliketech.com.br/apps/tonal/`, política
  `https://softwares.smellsliketech.com.br/privacidade/`, domínio autorizado `smellsliketech.com.br`.
- Clientes OAuth: **Tonal Hub Windows** (app para computador) e **Tonal Hub Android**
  (`app.tonal.android` + SHA-1 do certificado de release). IDs e o JSON do cliente de computador
  ficam em `out/google-oauth/` (ignorado pelo Git); o segredo nunca vai ao repositório. O CMake
  lê o JSON por `TONAL_GOOGLE_OAUTH_JSON`; sem ele o build funciona e a opção aparece como
  indisponível.
- A política de privacidade do portal ganhou uma seção sobre o backup do Tonal no Drive (dados
  enviados, pasta oculta do app, como apagar), exigida pela política de dados do usuário das
  APIs do Google.

## Testes

- `sync_merge` e `sync_codec` (CTest, também g++ no CI): dois aparelhos com escutas disjuntas,
  mesma playlist editada nos dois, exclusão contra edição, relógios desacertados, arquivo
  truncado/corrompido, reinstalação (base vazia recebe tudo).
- `drive_sync_cycle` (CTest): Drive simulado por um servidor HTTP local — envio, segundo
  aparelho, mescla nos dois sentidos (favoritas, playlists com músicas, preferências), envio
  pulado quando nada mudou, exclusão que viaja como lápide, falha do Drive com nova tentativa
  sem perder a mudança feita durante a falha, aparelho reinstalado recebendo tudo e `.z`
  truncado/curto/acima do limite recusado.
- Sem teste com conta Google real, aparelho físico ou dois aparelhos reais nesta entrega.
