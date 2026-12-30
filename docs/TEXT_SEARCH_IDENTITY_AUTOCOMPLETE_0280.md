# Text to Tonalify: perfil certo, sugestões e limite só ao salvar — 0.28.0 (30/12/2026)

Windows e Android em 0.28.0 (versionCode 79).

## O que muda para quem usa

- **Artista com outro nome no Spotify.** Quando os resultados de uma lista apontam para o mesmo perfil (HANABIE. e 花冷え。), a revisão pergunta se é o mesmo artista. **Sim, fixar nesta lista** relê as gravações já carregadas, sem consultar o Spotify.
- **Corrigir busca com sugestões.** Em **Editar busca**, o app sugere gravações enquanto a pessoa digita. Tocar numa sugestão resolve a música na hora.
- **Playlist cheia aceita trocas.** O limite de 500 músicas vale só ao salvar. A revisão guarda até 1.000 e, se passar de 500 selecionadas, mostra quantas desmarcar.
- **Escolhas duvidosas pedem confirmação.** Marcar uma versão ao vivo, um remix ou uma gravação ambígua mostra o que será incluído e pergunta antes.
- **O log explica melhor.** Ele separa as escolhas manuais das automáticas e diz o que fazer em cada caso.

## Regras da busca

### Identidade do artista

- O perfil fixado decide pelo ID do Spotify, não pelo nome escrito. Ele vale para todas as linhas desse artista na lista e fica no rascunho.
- `?` separado por espaços equivale a "Question Mark" (`? & The Mysterians`). O ponto final não distingue nomes (`花冷え` e `花冷え。`). Não há transliteração: nomes em alfabetos diferentes só se juntam quando a pessoa confirma.
- Título em outro alfabeto no perfil fixado fica como **Ambígua**, com o título oficial no motivo. Nunca entra sozinho.
- Crédito com dois artistas num só nome (`BAND-MAID,The Warning`) é refeito quando há dois IDs. Com um ID só, a música espera confirmação e o motivo explica.
- Participação não substitui o intérprete. A música espera confirmação.

### Versão pelo álbum

Pedido de estúdio não aceita sozinho uma faixa de álbum ao vivo ou acústico (`Live At El Sol`, `It's Alive` dos Ramones, `Titãs Trio Acústico`, `Acústico MTV`). `Live Through This`, `Alive` e nomes parecidos continuam como estúdio. É uma regra de texto e pode errar em nomes fora do padrão.

### Ordem das consultas

| Passagem | O que faz | Teto por música sem perfil conhecido |
|---|---|---:|
| Busca rápida | Uma busca. Sem resultado, aguarda investigação | 1 |
| Investigar pendências | Busca do artista e buscas por texto antes da discografia | 4 |
| Busca profunda | A mesma ordem e depois a discografia do perfil confirmado | 6 |

- Uma discografia já lida para outra linha é conferida antes de novas buscas.
- Páginas em memória não gastam o orçamento da discografia.
- Álbuns de estúdio são lidos antes de ao vivo, coletâneas e remixes. Pedido ao vivo inverte a ordem.
- Sem perfil confirmado, o motivo diz isso. O log não fala mais em "discografia completa" de um artista vazio.

## Sugestões ao digitar

1. Abrir a janela não consulta o Spotify. As sugestões começam pelas gravações que a lista já carregou.
2. A partir de 3 letras (2 em japonês, chinês e coreano) o texto filtra essas gravações, sem diferenciar acentos, maiúsculas ou ordem das palavras.
3. Com menos de três sugestões e 400 ms sem digitar, sai uma consulta. **Buscar no Spotify** pede na hora.
4. São no máximo 4 consultas por janela e 40 por lista. Durante um bloqueio do Spotify (HTTP 429), nenhuma.
5. Respostas valem 10 minutos (1 minuto quando vazias) e somem ao trocar de conta. Uma resposta atrasada não substitui um texto mais novo.
6. Escolher uma sugestão é uma escolha manual: usa exatamente aquela gravação, sem nova consulta, e buscas posteriores não a desfazem.

No Windows, as setas, Enter e Esc funcionam na lista.

## Limite de 500

| Momento | Limite |
|---|---:|
| Playlist salva | 500 selecionadas |
| Lista em revisão | 1.000 linhas ativas |
| Linhas guardadas no rascunho, contando as substituídas | 2.000 |

**Problema relatado.** Num rascunho de 500 músicas com 17 pendentes, as 17 novas nunca entravam. No Android, a conta incluía as linhas que seriam substituídas, recusava cada música nova e o aviso era apagado em seguida. O Windows somava também as linhas já substituídas antes. Além disso, colar só músicas repetidas iniciava uma busca de todas as pendências.

**Correção.** As duas plataformas usam `addProblem` e `overLimit`, no C++ compartilhado. **Substituir pendentes** mantém o total. Repetidas não iniciam busca.

## Consultas medidas com respostas sintéticas

| Caso | Consultas |
|---|---:|
| Título latino de HANABIE. com o perfil fixado | 1 |
| Fixar o perfil e reler a lista | 0 |
| `Rattlesnake` (King Gizzard) na investigação | 3, sem discografia |
| `People-Vultures` e `Roots Radicals` na investigação | até 4, sem discografia |
| Escolher uma sugestão | 0 |
| Busca rápida sem resultado | 1, igual à 0.27.0 |

O custo da busca rápida de uma lista cheia não mudou.

## Implementação

- `src/playlist/TextPlaylistCore`: identidade, versão, ordem das consultas e limites.
- `src/playlist/SearchSuggest`: sugestões, tetos e validade. Não tem rede nem relógio próprio.
- `src/playlist/SearchLog`: texto do log.
- Windows: `TextPlaylistImport` e `TextPlaylistDialog.qml`. Android: `TextPlaylistJni.cpp`, `TextPlaylistNative` e `TextPlaylistWizard`.
- Não duplicar regras em QML ou Java. As telas só desenham, marcam o tempo e fazem a consulta.

## Limites

- Os testes usam respostas sintéticas. **Não validado com Spotify ao vivo nem em aparelho físico.**
- O perfil certo depende da confirmação da pessoa. O app não prova que dois nomes são o mesmo artista.
- Títulos em outro idioma não são traduzidos; o app mostra o título oficial e pergunta.
- Resultados dos testes: [release-0280-tests.json](release-0280-tests.json).
