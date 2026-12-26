# Escolha do convidado na Jam — 0.26.4 (26/12/2026)

Windows e Android em 0.26.4 (versionCode 77). Continuação de [JAM_GUEST_SELECTION_0263.md](JAM_GUEST_SELECTION_0263.md).

## Problema relatado

Com o anfitrião no Tonalify Android 0.26.3, o convidado escolhe uma música para tocar na hora e ainda toca outra.

## O que faltava na 0.26.3

A 0.26.3 corrigiu os comandos `play` e `skip_next`. Relatos públicos com duas contas numa Jam real ([go-librespot #397](https://github.com/devgianlu/go-librespot/pull/397)) mostram que o serviço da Jam também manda a escolha como **transferência da sessão inteira** (`transfer` com `retain_session: retain_original`). Os testes da 0.26.3 cobriam só a forma mais simples dela.

Os testes novos reproduziram estas falhas no motor da 0.26.3:

| Situação | O que acontecia |
| --- | --- |
| A Jam numera a fila dela como `q0`, `q1`… O motor do Tonal usa os mesmos números. | O número valia mais que o endereço: a escolha virava a música do anfitrião com o mesmo número. |
| A transferência indica que toca da fila, mas nomeia outra música. | Tocava a primeira da fila. |
| Ordem aleatória ligada no anfitrião. | A escolha era trocada pela faixa em que o contexto continuaria. |
| A transferência só traz o `uid`. | A escolha era ignorada. |
| O relógio da Jam ainda conta desde a música anterior. | A escolha começava adiantada ou depois do fim, e a seguinte entrava. |
| O pedido traz só a posição na lista. | A posição era contada na lista do anfitrião, que pode ter outra ordem. Na página do artista, era outra música da mesma banda. |
| O carregamento falha uma vez (por exemplo, a chave de áudio não chega em 1,5 s). | Tocava a próxima, sem nova tentativa. |
| A música anterior termina enquanto a escolhida carrega. | O fim atrasado pulava a escolhida. |
| Outra pessoa acrescenta uma música no mesmo instante de um "tocar agora" feito pela fila. | O pulo caía na música da outra pessoa. |

Não há registro do pedido recebido na Jam relatada. Por isso não está confirmado qual destas situações ocorreu nela.

## Correção

- Um `uid` que contradiz o endereço pertence a outra música e é ignorado. O endereço decide.
- Na transferência vale a música nomeada em `current_track`. A primeira da fila só conta quando é a mesma música ou quando nenhuma foi nomeada.
- Só com `uid`, a música é procurada na fila e nas faixas da transferência e depois na fila do anfitrião. Desconhecida, o pedido falha e a música atual continua.
- A ordem aleatória reorganiza as próximas e não troca a escolhida. Depois dela, o contexto continua onde a Jam indicou.
- A escolha de um convidado começa do início. `restore_paused: resume` toca mesmo com a Jam pausada.
- Uma posição é contada na lista que veio no pedido, incluindo a página (`page_index`). Com `uid` desconhecido, a posição só é aceita em álbuns, que têm a mesma ordem em todos os aparelhos.
- Uma música que não carrega é tentada mais duas vezes antes de outra tocar. Uma falha ao preparar a próxima não a tira da fila.
- Os avisos da música anterior são descartados assim que uma nova começa a carregar.
- Falhas seguidas de chave de áudio reiniciam a sessão na terceira carga perdida, e não na segunda. A retomada continua sendo pela primeira faixa que falhou.
- Números novos da fila nunca repetem os que estão em uso.

## Registro da Jam

O motor anota cada pedido de tocar, pular, pôr na fila e transferir: a forma do pedido, a música pedida, a que ficou tocando e se deu certo. Não há nomes, contas ou identificação dos aparelhos.

- **Android:** Jam com amigos → **Compartilhar registro da Jam**. São as últimas 200 linhas. Nada é enviado sem o usuário escolher o destino.
- **Windows:** as mesmas linhas ficam em `diagnostics/playback.log`, na pasta de dados do Tonalify.

Se ainda tocar outra música, compartilhe o registro logo depois. Ele mostra o que o Spotify pediu.

## Testes

- `cargo test --manifest-path android/native/Cargo.toml -p librespot-connect --lib`: 39 aprovados.
- Os 13 testes novos foram executados antes no motor da 0.26.3 e os 13 falharam.
- Os demais resultados estão em [release-0264-tests.json](release-0264-tests.json).

## Limites

- Sem Jam real entre duas contas, Spotify autenticado, aparelho físico ou teste acústico nesta entrega.
- Quando o convidado escolhe a mesma música que já está tocando, ela continua de onde está.
- Uma música realmente indisponível na conta ou na região do anfitrião é pulada depois das três tentativas.
- O anfitrião precisa atualizar o Tonalify. A versão do convidado não importa.
