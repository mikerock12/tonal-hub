# Log da busca do Text to Tonalify — 0.27.0 (29/12/2026)

Windows e Android em 0.27.0 (versionCode 78).

## Para que serve

Depois da busca, a revisão do Text to Tonalify ganha **Baixar log da busca**. O arquivo TXT diz quais músicas não foram encontradas, por que, e o que foi consultado em cada uma. Ele serve para trocar as que faltam e fechar a playlist, e para apontar onde a busca precisa melhorar.

## Como usar

1. Faça a busca normalmente e vá até a revisão.
2. Toque em **Baixar log da busca**.
3. Escolha a pasta. No Android abre o seletor do sistema, sem nenhuma permissão nova. No Windows a janela sugere a pasta Downloads.
4. Para trocar músicas, use **Adicionar mais músicas > Substituir pendentes** e cole as novas.

O botão fica desligado enquanto uma busca está em andamento. Baixar o log não altera a lista, o rascunho, a playlist ou a reprodução, e não consulta o Spotify.

## O que vem no arquivo

- **Cabeçalho:** nome do rascunho, data, versão do app, totais e número de consultas da sessão.
- **Para trocar ou revisar:** lista simples `Artista - Música`, pronta para copiar.
- **Uma seção por situação**, com o que fazer em cada uma: não encontradas, só com outros artistas, indisponíveis na região, só em outra versão, artista com mais de um cadastro, parecidas, busca rápida não achou, busca incompleta ou com erro, ainda não buscadas, já na playlist, ignoradas, substituídas e selecionadas.
- **Em cada pendência:** a linha colada, o resultado com o código da decisão, o motivo, as consultas feitas e até três resultados próximos com motivo e link do Spotify.

O número de cada música é a posição dela na lista. Falha técnica ou busca incompleta aparece como tal, nunca como "não encontrada".

## Trechos úteis para melhorar a busca

- `Artista X: 5 cadastro(s), 0 com esse nome; mais próximos: …` costuma indicar grafia errada na linha colada ou uma regra de nome a corrigir.
- `Músicas para …: 0 resultado(s)` mostra o texto exato enviado ao Spotify.
- `Faixas conferidas em 12 de 40 lançamento(s)` mostra que a discografia não foi conferida inteira.
- O código entre colchetes (`NOT_FOUND`, `WRONG_ARTIST`, `SEARCH_INCOMPLETE`…) é o mesmo do motor.

## Privacidade

O arquivo contém as músicas da lista, o nome do rascunho e links públicos de faixas. Não contém conta, token, aparelho nem identificador do rascunho. Ele fica onde a pessoa salvar; o app não envia o log a ninguém.

## Implementação

- O texto e o nome do arquivo saem de `src/playlist/SearchLog.{hpp,cpp}`, no núcleo C++ compartilhado. Windows chama direto; Android usa `TextPlaylistJni.cpp`. Não duplicar o formato em QML ou Java.
- `Lookup::trace()` registra as consultas e respostas, até 48 linhas por música. As páginas da discografia viram uma linha por cadastro.
- As consultas ficam no rascunho, no campo `trace` de cada linha. Rascunhos antigos continuam abrindo e o log informa que não há registro.
- No Android, o app só apaga o arquivo criado pelo seletor quando a gravação falha e ele está vazio.

## Limites

- Os títulos próximos e motivos vêm da última busca de cada música. Editar a busca apaga o registro anterior.
- Sem Spotify autenticado ao vivo e sem aparelho físico nesta entrega. Resultados em [release-0270-tests.json](release-0270-tests.json).

Na 0.28.0 o log separa as escolhas manuais das automáticas e dá a orientação de cada causa: [regras da 0.28.0](TEXT_SEARCH_IDENTITY_AUTOCOMPLETE_0280.md).
