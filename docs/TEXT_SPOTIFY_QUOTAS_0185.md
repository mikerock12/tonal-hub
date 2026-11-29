# Text to Tonalify V4.1

## Busca e revisão

A busca rápida consulta até dez gravações por referência, usa o mercado da
conta e confirma o cadastro Spotify do artista antes de selecionar. Quando há
uma gravação que pode corresponder, a busca de identidade é reaproveitada pelas
outras referências do mesmo artista. Títulos equivalentes, como Part II e Pt. 2,
podem reaproveitar uma resposta. Versões ao vivo e de estúdio têm chaves distintas.
A passagem rápida deixa como pendências os casos que exigem investigação ou revisão.

**Investigar pendências** agrupa referências por artista e reaproveita as
páginas de discografia e faixas. O limite é de 24 consultas novas de
discografia por artista e 80 consultas novas por ação. **Buscar profundamente**
permite escolher a faixa ou os pendentes daquele artista e admite até 120
consultas novas por ação. Inclui participações e preserva a conferência de
cadastros homônimos. A ordem do rascunho segue a lista original. Uma busca
interrompida ou limitada indica o trabalho restante.

As respostas ficam em memória por até dez minutos, com teto de 8 MiB no
importador e expiração de um minuto para páginas vazias. Uma troca de sessão
invalida o cache. Os resultados e as escolhas manuais ficam no rascunho.
Salvar as selecionadas de uma lista parcial cria uma cópia da seleção e
mantém a lista completa em **Continuar rascunho**. O mesmo recorte e destino
reutilizam a cópia local. Para ampliar uma playlist já enviada, revise as novas
faixas e escolha a playlist existente em **Personalizar**.

## Limites do Spotify

O coordenador atende os pedidos Web API por prioridade e limita o importador a
uma consulta em andamento. Consultas em massa cedem espaço a operações em
primeiro plano. O orçamento inicial local é de 24 admissões em 30 s para
trabalho em massa, com capacidade reservada para as demais operações. Esse
valor é um parâmetro do aplicativo. O Spotify administra limites por janela,
endpoint e quota da conta de desenvolvedor. O app observa apenas os pedidos
feitos nesta instalação.

Um HTTP 429 interrompe o lote. **QUOTA_EXCEEDED** é exibido quando o Spotify
informa esse motivo. Quando o serviço identifica um limite de endpoint, a espera
é aplicada àquela família. O bloqueio é amplo quando o serviço deixa o escopo
indeterminado. O app guarda razão, família, segundos originais, recebimento e
prazo fora do catálogo. Os relógios monotônico e civil preservam a espera
durante a execução e na reabertura. Valores extremos são tratados de modo
conservador. Sem um prazo válido, a interface informa que o Spotify não passou
a previsão. Uma ação do usuário pode testar a liberação após uma guarda local
de um minuto, com uma consulta em andamento.

O texto mostra **17 h 36 min 07 s** para 63.367 segundos e usa dias a partir de
24 horas. A descrição acessível diz “17 horas, 36 minutos e 7 segundos”. O
contador atualiza a tela de revisão enquanto está visível e usa o bloqueio já
registrado. Reabrir o rascunho e aguardar o contador são operações locais.

## Compatibilidade e evidências

O cliente segue o contrato de Development Mode, com busca de até dez itens,
operações de playlists em /playlists/{id}/items e consultas individuais.
A ausência de is_playable, linked_from, available_markets ou popularity é
tratada na leitura dos resultados. O mercado from_token indica o catálogo
associado à conta. O modo de quota remoto é definido no painel de
desenvolvedor. Os campos da resposta podem variar.

Os contadores consideram requisições enviadas e reaproveitamentos locais,
com famílias agregadas, seleção segura e causas do 429. O armazenamento de
bloqueio contém somente os metadados operacionais da espera. A validação
de alto volume usa dados sintéticos para poupar a quota do usuário.

- [Limites de requisições](https://developer.spotify.com/documentation/web-api/concepts/rate-limits)
- [Quota compartilhada no Development Mode](https://developer.spotify.com/blog/2026-07-23-web-api-quota-updates)
- [Guia de migração de endpoints](https://developer.spotify.com/documentation/web-api/tutorials/february-2026-migration-guide)
