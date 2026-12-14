# Quota do Spotify, navegação no player e fontes recolhidas — 0.25.2

Windows e Android 0.25.2, Android `versionCode` 72. Correções pedidas em 14/12/2026.

## Quota no desktop

### Diagnóstico

O Android já interrompia o polling periódico de `GET /me/player` quando a reprodução estava pausada. O Windows continuava consultando a cada 60 s com a janela ativa e a cada 120 s inativa. Em reprodução, consultava o aparelho local a cada 30 s e Connect remoto a cada 15 s.

`Player::scheduleNextPoll` agora segue esta política:

| Estado | Intervalo de reconciliação periódica |
|---|---:|
| Pausado | nenhum |
| Tocando no aparelho local | 60 s |
| Tocando em Connect remoto | 30 s |
| Cooldown local da API | verificação local a cada 60 s, sem chamada de rede enquanto bloqueado |

Comandos do usuário, eventos do librespot, seeks e o fim da faixa continuam provocando reconciliação explícita. A mudança não encurta `Retry-After`, não limpa um HTTP 429 e não altera o motor de áudio ou a fila.

O teste `SpotifyRecoveryTests::pollPolicy` cobre pausa sem novo timer, intervalos de reprodução e reconciliação explícita. Na primeira execução da suíte completa, uma checagem anterior de formatação do tempo de quota falhou; a repetição integral passou. A tentativa inicial fica registrada em `docs/release-0252-tests.json`.

## Artista e álbum clicáveis

- No Windows, a página da música (`MusicPanel`) e o cabeçalho da letra (`LyricsPage`) emitem navegação para `artist` e `album` em `Main.qml`.
- No Android, `MusicPanel` chama `MainActivity.openArtist/openAlbum`, que usam as rotas existentes de `CatalogScreen`.
- Só IDs Spotify válidos de 22 caracteres são navegáveis. Os metadados já estão na faixa atual; o clique não faz uma consulta adicional para descobrir IDs e não toca no motor ou na fila.
- Faixas locais, episódios ou metadados sem ID continuam com o texto não clicável.

## Fontes e privacidade com um clique

O seletor de modos da letra ganha **Fontes e privacidade**. O estado inicial é recolhido. Um clique mostra a fonte da letra/tradução, o crédito/link exigido pelo Unison e a explicação de quais dados são enviados; outro clique recolhe.

O comportamento vale no painel da música, na página Letras e na tela cheia no Windows, e no painel da música no Android. O status da tradução e os avisos de troca MyMemory → Google continuam visíveis. Trocar esse painel não busca letra, não refaz tradução e não envia comandos de áudio.

## Validação

Os resultados versionados estão em `docs/release-0252-tests.json`; os pacotes e hashes ficam em `docs/artifacts-0252.json` após a publicação. Nesta correção não há validação com Spotify autenticado ao vivo nem aparelho físico. Dados de interface são sintéticos. Nenhum aplicativo ou ferramenta adicional foi instalado ou baixado no PC.
