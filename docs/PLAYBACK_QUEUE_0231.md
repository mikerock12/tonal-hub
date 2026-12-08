# Fila restaurada — Tonal Hub 0.23.1

**Data:** 08/12/2026  
**Versões:** Windows `0.23.1` · Android `0.23.1` (`versionCode 67`)

## O que travava

Depois da memória de reprodução (0.23.0), reabrir o Tonalify no Android deixava a fila visível e sem resposta. A folha Fila mostrava «Fila parcial do Spotify. A ordem atual foi preservada.» e Limpar, Editar, modos e Ordenar não alteravam nada. A pausa restaurada continuava na tela.

A restauração em si gravava a fila com `partial = false`. O travamento vinha depois:

- A atividade nova, com o motor ainda pronto e pausado, não reaplicava a memória. A folha pedia a janela curta do Spotify.
- Um poll com `is_playing == true` apagava a sessão restaurada antes de confirmar que o aparelho local era o dispositivo daquela resposta. A tela ficava na fila restaurada, mas os controles já não usavam essa fila.
- A janela seguinte, marcada como parcial desde a 0.16.0, bloqueava edição e troca de faixa mesmo quando a ordem exibida era a fila que o aparelho ia retomar.
- No álbum ou na playlist, a lista salva ia para `contextTracks` e a folha ignorava essa lista.

## Regra

`spotifyWindowBlocksEditing` no núcleo C++ (`PlaybackMemory`): uma fila que este aparelho já aceitou (memória de reprodução ou edição confirmada) não fica bloqueada por uma janela parcial do Spotify. Janela desconhecida continua parcial, como na 0.16.0.

Windows (`Player::publishQueue`) e Android (`MainActivity.queueSnapshot`, JNI `PlaybackMemoryNative.blocksEditing`) usam a mesma função. A fila de contexto restaurada entra na folha. Um evento antigo do motor não apaga a fila restaurada enquanto a sessão ainda espera o Play ou a faixa pedida.

Abrir o app continua pausado. Play, Próxima, Anterior ou escolher uma faixa na fila é que inicia o som. Um poll pausado ou de outro dispositivo não descarta a sessão restaurada.

## O que esta árvore verificou

- `g++ -std=c++20` em `tests/playback/PlaybackMemoryChecks.cpp`: 60 verificações, entre elas a regra da janela parcial.
- `javac`/`java` em `tests/android/PlaybackMemoryChecks.java`: 15 verificações, com o mesmo contrato sem `libtonal_muse.so`.

Não há Qt neste ambiente, então `TonalSpotifyRecoveryTests` (o caso que publica uma janela parcial sobre a fila restaurada) não rodou aqui. Não houve build de APK ou EXE, Spotify autenticado, aparelho físico nem teste acústico.
