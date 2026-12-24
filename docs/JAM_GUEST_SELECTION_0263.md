# Escolha e fila dos convidados da Jam — 0.26.3 (24/12/2026)

Windows e Android em 0.26.3 (versionCode 76).

## Problema relatado

- O convidado escolhe uma música para tocar na hora e ela não toca. Muitas vezes toca outra da mesma banda.
- O convidado põe uma música na fila e ela às vezes não toca ou some.

## Causas

Numa Jam, os convidados comandam o aparelho do anfitrião pelo protocolo Connect. As falhas estavam no motor (librespot-connect 0.8.0) usado nas duas plataformas.

### Tocava outra música

- Os apps atuais do Spotify enviam `"track_uri": ""` junto do `track_uid` da música. O motor procurava a faixa de endereço vazio, não achava e tocava a **primeira do contexto**. Na página de um artista, era outra música da mesma banda ([librespot #1795](https://github.com/librespot-org/librespot/pull/1795), [#1841](https://github.com/librespot-org/librespot/issues/1841)).
- Se a música não estava na primeira página carregada, também tocava a primeira.
- A lista da Jam (`spotify:list:jam-list:…`) não pode ser consultada: o Spotify responde 403. O contexto ficava vazio e a escolha falhava. Alguns apps ainda mandam o `uid` codificado em hexadecimal mais uma vez ([#1849](https://github.com/librespot-org/librespot/issues/1849)).
- Um contexto que falhou uma vez, por exemplo numa queda de rede, ficava indisponível até reiniciar a sessão.

### A música sumia da fila

- Os celulares enviam a fila inteira (`set_queue`) ao acrescentar uma música. Quando duas pessoas mexiam juntas, a segunda lista apagava a adição da primeira.
- Tocar numa música adiante na fila descartava as de outras pessoas que vinham antes.
- Uma edição da fila no Tonalify, enviada logo depois da adição de um convidado, apagava a música nova.
- Quando o contexto da Jam não era resolvido, a fila transferida não era montada.
- `retain_session: retain_original`, usado nas atualizações da Jam, não era reconhecido. O motor recarregava a música atual. O Windows não tinha tratamento para nenhuma atualização desse tipo.
- Um campo inesperado (número ou booleano nos metadados, `null`, falta de um campo acessório) descartava a música ou o comando sem aviso.
- Com mais de 80 próximas, as músicas excedentes eram perdidas.

## Correção

Regra: **um pedido que identifica a música toca essa música ou informa falha**. Nunca é trocado pela primeira do contexto.

- A escolha usa `uid`, endereço e posição juntos (`RequestedTrack`). O endereço vem das faixas do próprio comando ou da fila do anfitrião, antes de qualquer troca de contexto.
- Se a música não está no contexto carregado, ela toca mesmo assim. O contexto continua depois dela, e a posição é corrigida quando a página certa chega.
- Se só há um `uid` desconhecido, até seis páginas seguintes são consultadas, com 4 s de limite cada. Sem resultado, a música atual e a fila ficam como estavam.
- A lista da Jam é a fila do anfitrião. A escolha se move dentro dela sem consultar a rede.
- Ao pular para uma música, as outras da fila adicionadas por pessoas permanecem.
- `set_queue` traz a revisão em que se baseia. O motor guarda as 16 últimas e preserva o que entrou depois. Com revisão desconhecida, preserva o que entrou nos últimos 8 s. Quem viu a música continua podendo removê-la.
- A edição da fila no Tonalify preserva adições externas dos últimos 8 s que não estão na lista editada. Uma remoção feita dentro desses 8 s pode precisar ser repetida.
- As ocorrências mantêm o `uid` ao editar a fila. Um convidado que ainda vê a lista anterior escolhe a música certa.
- Atualizações da Jam mantêm a música audível, a posição e a pausa. A que chega quando alguém sai não inicia um player parado.
- Transferência com contexto irresolvível usa as faixas da própria transferência.
- Campos acessórios ausentes ou de outro tipo não descartam mais o comando.
- Android: se o motor reinicia durante uma música de convidado que não está na lista do anfitrião, ela é retomada, e não a primeira da lista.

## Onde está

- `android/native/vendor/librespot-connect/src/selection.rs`: play, pular para e transferência.
- `android/native/vendor/librespot-connect/src/state/locate.rs`: localização da faixa e fila com várias pessoas.
- `android/native/vendor/librespot-core/src/deserialize_with.rs` e `dealer/protocol/request.rs`: leitura tolerante dos comandos.
- `packaging/prepare-librespot-windows.py` copia esses arquivos para o motor do Windows. As duas plataformas usam as mesmas regras.

librespot é MIT. A regra do endereço vazio segue a proposta do #1795; o restante é do Tonal.

## Testes

- `cargo test --manifest-path android/native/Cargo.toml -p librespot-connect --lib`: 26 aprovados. Os comandos JSON passam pelo motor real, sem rede.
- 19 dos testes de Jam foram executados também no motor da 0.26.2, com os campos acessórios preenchidos: 18 falharam. Entre eles, a escolha de "C" que tocava "A" e a adição de um convidado apagada pela de outro. O teste de pular para uma música não foi executado no motor antigo, por causa do laço sem fim que ele tinha com uma faixa desconhecida.
- CTest Windows: 27 de 27 aprovados.
- O CI executa esses testes e confere se o motor do Windows ainda aceita as mesmas fontes.

## Limites

- Sem Jam real entre duas contas, Spotify autenticado (Windows ou Android), aparelho físico ou teste acústico nesta entrega. O teste com Spotify real do Windows não rodou porque não havia sessão salva no PC. Os formatos dos comandos vêm dos relatos públicos do librespot e do protocolo já implementado.
- O anfitrião precisa atualizar o Tonalify. A versão do convidado não importa.
- Uma música indisponível na região ou na conta do anfitrião continua sendo pulada.
