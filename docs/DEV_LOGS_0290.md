# Logs dev e retomada da reprodução — Tonal Hub 0.29.0

Windows e Android 0.29.0 (`versionCode 80`).

## Logs dev

O Tonalify e o IndieTonal registram sozinhos o que acontece neles: falhas, erros, quedas, travamentos, avisos e também quando está tudo bem.

- **Windows, Tonalify:** menu da conta → **Logs dev…**
- **Windows, IndieTonal:** menu principal → **Logs dev…**
- **Android:** ícone da conta (Tonalify) ou Configurações (IndieTonal) → **Logs dev**

A tela mostra um resumo e os eventos mais novos primeiro, com o filtro **Só falhas e avisos**. **Exportar log…** salva um TXT pelo seletor de arquivos. No Windows também dá para copiar; no Android, compartilhar pelo sistema. O app nunca envia o log sozinho.

### O que é registrado

| Área | Eventos |
| --- | --- |
| Sessão | Abertura e fechamento, versão e sistema. No Android 11 ou mais novo, o motivo que o sistema deu para encerrar a abertura anterior: queda, falta de resposta ou falta de memória |
| Quedas | Classe do erro e primeiras linhas da pilha no Android; código e módulo no Windows |
| Travamentos | A interface parou de responder por 5 s, e quando voltou |
| Saúde | Um resumo por minuto: áudio contínuo ou cortes na saída |
| Motor e áudio | Estado e recuperação do motor, música carregada (só o endereço Spotify), retomada, saída conectada |
| Spotify | Consultas recusadas (rota sem identificadores, código HTTP e espera), limite de consultas |
| Telas | Avisos que o app mostrou |

O arquivo exportado traz o resumo, as falhas e os avisos agrupados com a quantidade de vezes e, depois, todos os eventos em ordem.

### Privacidade

Não entram conta, senha, token, e-mail, nome de pessoa ou aparelho Bluetooth, nem endereço de internet. O texto passa por `sanitize` antes de ser gravado e de novo ao ser lido. O log fica no aparelho, fora do backup do app e do Google Drive. Um log exportado pode conter nomes de músicas em avisos: revise antes de publicar.

### Sem interferir no áudio

- O núcleo é C++ compartilhado (`src/diagnostics/DevLog`): Windows direto, Android por JNI.
- Quem registra só entrega um texto curto a uma fila de 256 itens. Uma thread de baixa prioridade grava em disco. Com a fila cheia, eventos são descartados e contados; ninguém espera.
- Nada é chamado no callback de áudio. Os cortes vêm do contador que a saída já mantinha.
- Mensagens iguais seguidas são agrupadas. Cada app guarda no máximo dois arquivos de 512 KiB.
- No Android, a vigilância de travamento só funciona com a tela visível.

## Retomada da reprodução

### O que acontecia

O app relia a memória certa, mas a perdia no caminho:

1. A tela reaberta conhecia só a música atual e gravava isso **por cima da fila salva**.
2. A restauração era dada como concluída ao enviar o comando. Se o motor caísse, demorasse ou recusasse o contexto, não havia mais fila nem posição para tentar de novo.
3. Com o motor vazio, o Windows pedia a sessão guardada no servidor do Spotify, que pode ter só a música atual.
4. Depois de uma falha de chave de áudio, a recuperação voltava ao zero da mesma música.

### Regras

- `mergePlaybackMemory` (C++ compartilhado): a fila salva só é trocada por outra fila conhecida. Uma gravação que só conhece a música atual move o cursor e a posição, e a fila continua.
- A retomada só termina quando o motor confirma que está tocando. Sem confirmação, há uma nova tentativa pela fila explícita; se falhar, o app fica pausado com a fila e a posição guardadas.
- Uma queda do motor antes da confirmação recomeça a mesma retomada, do mesmo ponto.
- No Android, o serviço grava faixa e posição a cada 10 s, na pausa e ao fechar, também com a tela fechada. A tela reaberta com o motor vivo combina a fila salva com a faixa e a posição do motor.
- A recuperação da chave de áudio continua da última posição conhecida da mesma música.
- No IndieTonal, a posição guardada só é descartada depois que o áudio abre.

Abrir o app continua pausado: o som só começa por ação da pessoa.

## Testes e limites

Ver [release-0290-tests.json](release-0290-tests.json). Os testes usam respostas e contas simuladas. Não houve reprodução com Spotify real, aparelho físico nem medição de bateria ou CPU nesta entrega.
