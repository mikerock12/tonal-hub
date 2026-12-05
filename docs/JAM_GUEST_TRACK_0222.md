# Música de convidado da Jam: nome, transição e barra de tempo — 0.22.2 (05/12/2026)

Windows e Android na mesma versão 0.22.2 (versionCode 65).

## Problema relatado

Às vezes uma música colocada na fila por um amigo numa Jam:

- aparecia com nome estranho ("Faixa Spotify • F0GsiRkE" até a 0.22.0, "Música do Spotify" na 0.22.1);
- entrava sem a transição;
- deixava a barra de tempo parada no fim da música anterior, por um bom tempo.

## Causas

### 1. A música do convidado não era pré-carregada (motor librespot)

- O player pede a próxima música uns 30 s antes do fim da atual (`TimeToPreloadNextTrack`).
  - Esse pedido acontece **uma vez** por faixa.
  - O Spirc atende com a próxima conhecida naquele momento.
- Numa Jam, a adição de um convidado chega depois como atualização da fila:
  - no Android, transferência que mantém a sessão (`retain_session`);
  - em geral, `AddToQueue` e `SetQueue`.
- O que fazia cada caminho:
  - `AddToQueue` e `SetQueue` só mudavam a fila.
  - O caminho da Jam no Android ainda **zerava** a marca de pré-carga sem pedir a nova próxima. Como o player não pede de novo, nada mais era pré-carregado.
- No fim da música atual, o Spirc mandava tocar a música do convidado e o player a buscava do zero.
- A mescla precisa da próxima já guardada (`kTransitionReadyMs`). Por isso o mixer terminava em "Última troca sem efeito: a próxima música não chegou a tempo".

### 2. A tela não acompanhava a faixa desconhecida (Android)

- A faixa do convidado não está na fila conhecida pelo app nem na biblioteca.
- A tela ficava na música anterior até ler `tracks/{id}` na Web API.
  - Com a API limitada (429), a leitura não acontecia.
  - Em segundo plano, a consulta do player também não acontecia.
- Enquanto isso, o relógio da tela continuava na faixa anterior e parava na duração dela.
  - Os eventos de posição do motor eram ignorados, porque pertenciam a outra URI.
  - Resultado: a barra ficava parada no fim.
- O serviço de reprodução gravava a faixa como "Música do Spotify" (0.22.1). Era o nome provisório, não o real.

## Correção

### Pré-carga depois de mudar a fila

- Android: `android/native/vendor/librespot-connect/src/spirc.rs`.
- Windows: o mesmo trecho aplicado por `packaging/prepare-librespot-windows.py` ao librespot-connect 0.8.0 fixado.
- Novo `refresh_preload`:
  - Se o player já pediu a próxima, ele pré-carrega a que é a próxima agora.
  - Isso vale depois de `AddToQueue`, `SetQueue` e de um contexto resolvido. No Android, vale também para a atualização da Jam que mantém a faixa audível.
  - O player mantém uma pré-carga idêntica e troca uma diferente (`handle_command_preload`).
  - Antes do pedido do player nada muda: a pré-carga continua começando na hora de sempre.
- O caminho da Jam no Android não zera mais a marca sem pedir a nova próxima.
- Uma adição muito perto do fim pode não chegar a tempo. A troca então é normal, com o motivo no status das transições, como antes; não há efeito sobre silêncio.

### Nome, artistas e capa vindos do próprio motor (Android)

- O motor já baixa os metadados da faixa para tocá-la (`AudioItem`: nome, artistas, álbum, capas, duração).
- `android/native/src/lib.rs` (`track_metadata`) os envia para `NativeBridge.onTrackMetadata` antes de `onTrackInfo`:
  - em JSON no formato de faixa da Web API;
  - limitados a 8 artistas, 300 caracteres por texto e 3 capas HTTPS;
  - 16 KiB por faixa;
  - sem letras nem credenciais.
- `NativeBridge` guarda as 16 últimas faixas, por geração do motor, e devolve cópias.
- `MainActivity.engineRow` escolhe o que mostrar, nesta ordem:
  1. fila conhecida;
  2. biblioteca;
  3. metadados do motor;
  4. nome neutro "Música do Spotify" com a **duração do motor**.
  - Em todos os casos a tela passa para a nova faixa com o relógio em zero. A barra segue os eventos de posição da nova URI e não fica mais parada no fim da anterior.
- Com o nome vindo do motor, falta o ID do álbum. Uma leitura `tracks/{id}` completa os dados quando a Web API permite; ela não é necessária para mostrar a faixa.
- O serviço de reprodução usa os metadados do motor ao registrar a faixa, também com o app em segundo plano. O nome real é gravado, não o provisório.
- O nome neutro só aparece se o motor ainda não tiver informado os dados. Ele nunca substitui um título real (regra da 0.22.1).
- O Windows mostra a faixa pela consulta ao player e não tinha o nome provisório. Lá a mudança é só a pré-carga.

## Testes

- Android, `DebugTrackChecks` (fixture depurável, `tests/android/queue_editor_smoke.py`):
  - metadados de outra geração do motor ou de outra URI são ignorados;
  - cópia independente;
  - faixa do convidado mostrada e registrada com nome, artista e capa reais e com a duração do motor;
  - faixa sem dados com a duração do motor;
  - fila conhecida e biblioteca têm prioridade.
- Compilação do motor Android (Rust, arm64 e x86_64) e do librespot do Windows com o novo patch.
- Limites:
  - sem Jam real entre duas contas, sem Spotify autenticado no Android e sem aparelho físico;
  - a pré-carga depois da mudança de fila foi conferida por revisão do código do Spirc e do player e pela compilação, não por uma sessão de Jam ao vivo;
  - transição com a música de um convidado ainda precisa ser confirmada no uso real.
