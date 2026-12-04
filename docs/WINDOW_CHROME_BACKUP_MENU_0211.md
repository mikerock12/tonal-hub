# Janela no estilo do app e menu Backup — 0.21.1

Data: **04/12/2026**. Windows e Android passam para **0.21.1** (Android versionCode 61), por
pedido do usuário para manter a mesma versão nas duas plataformas. As mudanças de comportamento
são do Windows. O Android não tem mudança funcional: só recebe o novo número de versão.

## Relatos do usuário (0.21.0, Windows)

1. Ao passar o mouse sobre as opções de backup, o texto ficava ilegível.
2. Depois de exportar o backup para arquivo, as outras opções pareciam sumir. O backup abria o
   painel **Sua música** junto, e havia um ícone de backup separado no cabeçalho.
3. A barra de título com minimizar, maximizar e fechar era a do Windows, fora do estilo do app.
   O app também não abria como tinha sido fechado.

## Causas e correções

### Realce ilegível nos menus

O estilo Basic do Qt pinta o item realçado com `palette.light` (quase branco por padrão) e o
texto com `palette.windowText` (claro nos temas escuros). Resultado: texto claro sobre fundo
claro. `qml/Main.qml`, `qml/indie/IndieMain.qml` e `qml/companion/MusicPanel.qml` agora definem
`palette.light` e `palette.midlight` com as cores de realce do tema.

### Backup só no menu principal

- **Tonalify:** menu da conta → submenu **Backup**. **IndieTonal:** **Configurações ▾** →
  **Backup**.
- As quatro ações são: Fazer backup e sincronizar agora, Configurar backup no Google Drive,
  Exportar backup para arquivo e Restaurar backup de arquivo.
- Elas ficam em `qml/companion/BackupActions.qml` e abrem só as janelas de backup:
  - sincronização;
  - progresso;
  - resultado;
  - salvar ou abrir arquivo;
  - confirmação da restauração.
- O painel **Sua música** não abre mais junto.
- O ícone de backup separado no cabeçalho foi removido.
- **Sincronizar agora** sem conta configurada abre a configuração do Google Drive.

### Barra de título no estilo do app

Tonalify, IndieTonal e Tonal Hub usam uma barra própria, `qml/companion/WindowTitleBar.qml`, nas
cores de cada app:
- título;
- arrastar para mover;
- duplo clique para maximizar ou restaurar;
- botões minimizar, maximizar/restaurar e fechar. O fechar fica vermelho ao passar o mouse.

A janela é criada sem moldura (`Qt.FramelessWindowHint`). Em `src/WindowFrame.h` ela recebe de
volta os estilos nativos de uma janela comum:
- `WM_NCCALCSIZE` faz a área do app ocupar a janela inteira;
- quando maximizada, essa área é limitada à área de trabalho do monitor, sem cobrir a barra de
  tarefas;
- `WM_NCHITTEST` devolve as bordas de redimensionamento (6 px na escala do monitor);
- `DwmExtendFrameIntoClientArea` mantém a sombra.

Com isso o Windows continua tratando a janela como normal: Aero Snap, Win+setas, animações e
minimizar pela barra de tarefas. Em tela cheia (letra em tela cheia) a barra some.

### Abrir como foi fechado

`qml/companion/WindowMemory.qml` grava, na categoria `window` das configurações de cada app:
- posição e tamanho da janela restaurada;
- se ela estava maximizada.

Ao abrir:
- A janela começa oculta, recebe o estado gravado e só então aparece.
- **Fechada maximizada:** abre maximizada. Ao restaurar, volta ao último tamanho normal.
- **Fechada restaurada:** abre no mesmo lugar e tamanho.
- **Fechada minimizada:** abre no estado anterior à minimização.
- **Área gravada fora de qualquer tela** (monitor removido, resolução menor): abre centralizada na
  tela principal. A regra exige 120 px de largura e a barra de título visíveis.
- **Tonalify:** as chaves antigas de posição e tamanho continuam valendo na primeira abertura.

A gravação espera 400 ms após a última mudança, para não confundir a geometria maximizada com a
normal. Ao fechar, grava na hora.

A segunda instância traz a janela existente para a frente com `WindowFrame::bringToFront`. Antes,
ela chamava `showNormal()`, que desmaximizava a janela.

## Validação local

- Os três executáveis foram verificados por Win32 (`GetWindowRect`, `IsZoomed`, `GetClientRect`)
  em um monitor com área de trabalho de 1600×860:
  - maximizar ocupa exatamente a área de trabalho;
  - reabrir depois de fechar maximizada volta maximizada;
  - restaurar volta ao tamanho normal;
  - mover para 140,110 1100×720 e reabrir volta ao mesmo lugar;
  - fechar minimizada reabre normal;
  - a segunda instância com a janela minimizada e antes maximizada a deixa maximizada.
- Capturas: a barra segue as cores de cada app, o fechar fica vermelho no hover e o clique fecha
  o app.
- QML:
  - mix 39/39, com testes novos do menu Backup e das janelas de backup;
  - playlist 7/7;
  - lyrics 9/9.
- Temas: 358 checagens.
- Os três apps iniciam sem aviso QML novo. Um aviso antigo de `QueueEditor.qml:472` (MouseArea
  com `anchors` dentro de layout) continua; ele não vem desta entrega.

## Limites

- Não foram testados:
  - dois monitores físicos;
  - escala de DPI diferente entre monitores;
  - Windows 11 (Snap Layouts no botão maximizar não é oferecido pela barra própria).
- O Android não muda de comportamento nesta versão. Não há teste em aparelho físico.
- Não houve teste com Spotify ao vivo nem com conta Google real.
