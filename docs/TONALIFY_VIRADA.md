# Virada no Guaíba · Tonalify

Tonal Hub 0.26.1 para Android (versionCode 74) e Windows.

## Testar agora

Em **Configurações gráficas → Festas**, escolha **teste da virada** ou **teste do Natal**. Cada teste mostra dez segundos de contagem e quinze de comemoração. Pode usar qualquer tema. Ative as animações e as decorações e escolha um perfil diferente de Parada. No Android, confira também as animações do sistema e a economia de bateria.

Para ouvir os fogos ou a voz com sinos, reproduza uma música no aparelho. O teste nunca dá play, altera a fila ou ajusta o volume da faixa. Se a música estiver pausada, a prévia é visual. **Encerrar teste**, Esc no Windows ou Voltar no Android interrompem a apresentação. Perder o foco encerra a prévia. Não é necessário mudar a data. O cronômetro usa QElapsedTimer no Windows e elapsedRealtime no Android.

## Natal

Para o evento automático, use o tema **Natal** e deixe a página da música aberta em primeiro plano. A contagem começa em 24 de dezembro às 23h59min50s. À meia-noite de 25 de dezembro aparecem **Feliz Natal**, neve e um trenó com duas renas. O Papai Noel faz três passagens e lança presentes. Uma voz sintética em inglês diz “Marry Christmas”, acompanhada de sinos leves. O arquivo natal.wav tem pico de −15,5 dBFS antes do ajuste de volume. A percepção varia com a gravação e o aparelho.

A arte do voo foi gerada com referência ao Papai Noel dançante do app. O WebP transparente contém o trenó, uma rena e uma caixa. A dança original não muda. ChristmasFlight.hpp calcula trajetórias, sentidos, impulsos, gravidade e rotações. O Android e o Windows desenham os mesmos objetos, usando o mesmo atlas e WAV local. A fala foi sintetizada com Microsoft Zira, com ajuste de timbre e sinos sintetizados. A reprodução não exige TTS, rede ou microfone.

## Ano-Novo

 O tema é opcional. Os cinco novos efeitos ficam disponíveis o ano inteiro, em qualquer tema.

## Como experimentar

1. Entre em **Conta → Temas** e selecione **Virada no Guaíba**. Abra uma música. A capa do álbum continua no centro. A moldura tem pontos de luz, o play vira um relógio e o marcador da barra vira um cometa.
2. Na tela de letras, escolha **Virada no Guaíba** na lista de fundos ou **Reflexos de ouro** para luzes douradas nas laterais, sem salvas animadas. O céu fica escuro no centro e os fogos aparecem nas laterais. Use **Fontes e cores das letras → Cores da Virada** se quiser o original em dourado, a tradução em azul-claro e uma sombra escura sob ambos. O botão altera as cores, a sombra e o negrito salvos. Trocar o tema por si só preserva a personalização da letra.
3. Na tela da música, abra **Transições**, ative a mescla e selecione um efeito. Comece com quatro segundos para a saída e quatro para a entrada. Ouça o fim natural de uma faixa da fila com a próxima já disponível. Experimente Órbita em fones estéreo e Jato de guitarra em uma faixa com guitarras sustentadas.

## À meia-noite local

Deixe o tema ativo na página da música em primeiro plano, com as animações decorativas ligadas. Às 23h59min50s de 31 de dezembro começa a contagem de 10 até 1. Os algarismos dourados se transformam no centro da página. À meia-noite o 1 se abre nos quatro algarismos de **2027** (o ano acompanha o calendário), com **HAPPY NEW YEAR** e salvas multicoloridas por 15 segundos. A camada deixa passar os toques. Reduzir movimento, pausar decorações ou escolher o perfil estático desativa a festa.

Com a música tocando no próprio Tonalify, os fogos têm uma faixa original sintetizada por `packaging/generate-virada-sound.py`. O mesmo WAV mono de 15 s é usado nas duas plataformas. O pico digital é −16,8 dBFS antes do ganho. Uma voz XAudio2 no Windows acompanha a curva do volume Spotify e no Android um MediaPlayer usa o volume de mídia. A música não perde foco por solicitação do efeito. Pausar ou sair interrompe o som dos fogos. Ao voltar dentro da janela, a posição segue o horário local. Nenhuma mudança de volume da música, fila, relógio do sistema ou callback PCM. Saída física e sincronismo percebido dependem do dispositivo.

`src/visual/Virada.hpp` interpola curvas quadráticas e calcula até 144 rastros. O desenho usa QPainter no Windows e Canvas no Android. O trabalho de animação ocorre só durante a janela da festa. Os fogos ambientes normais do tema seguem o motor Living Sound e o movimento da música.

As artes da orla de Porto Alegre e do Gasômetro são ilustrações originais criadas para a proposta com geração de imagem e distribuídas em WebP. O aplicativo lê os arquivos locais. O ícone usa as cinco barras do Tonalify, um mostrador dourado e uma estrela de fogos. O Android registra o atalho temático e o Windows usa o catálogo de ícones do projeto. O tempo de atualização do atalho depende do sistema.

## As cinco transições

Todos os efeitos novos processam a saída da faixa atual. A próxima entra na ordem normal. A intensidade zero equivale ao Fade cruzado. Os controles de saída e entrada aceitam de 3 a 10 segundos, sujeitos à duração da faixa e à disponibilidade de áudio. O modo Aleatório usa os 11 efeitos sem repetir o anterior na seleção seguinte.

| Efeito | O que ouvir | ID |
|---|---|---|
| Órbita estéreo | A faixa que termina passeia entre os lados esquerdo e direito. | `orbit` |
| Fita ao contrário | A cauda do som passa gradualmente a tocar de trás para a frente. | `reverse` |
| Rádio de bolso | A saída fica em mono, com médios destacados entre 390 e 2.850 Hz e leve saturação. | `radio` |
| Pulso crescente | O volume oscila de 1,5 a 9 vezes por segundo, sem repetir um pedaço da música. | `pulse` |
| Jato de guitarra | Um flanger mistura o som com uma cópia atrasada de 0,35 a 7,15 ms. | `flanger` |

A mescla mantém as regras do player. Pular a música, voltar ou buscar um trecho cancela a transição. A repetição de uma faixa isolada, a saída remota via Connect, os arquivos locais e o IndieTonal ficam fora da mescla de DJ. Se a próxima faixa se atrasar demais, o motor pode concluir a troca sem efeito. No Windows o processamento de áudio do Tonal deve estar ligado.

## Integração

- O catálogo usa o identificador `virada`. O manifesto de fundos, os WebP e os ícones estão incluídos no patch. A cena em C++ usa o orçamento de partículas dos perfis gráficos existentes. O fundo de letras tem sua própria arte e uma região de leitura protegida.
- O mixer compartilhado preserva a ordem dos seis IDs já salvos e acrescenta cinco. Os dois seletores usam a mesma ordem. Nenhuma fonte externa, chamada à API musical, rotina de interface ou leitura de arquivo nova foi adicionada ao processamento de áudio.
- Compile novamente os recursos Qt e as bibliotecas nativas. No Android, a assinatura JNI de configuração da cena mudou. Gere a camada Java e a biblioteca nativa juntas. Bibliotecas de versões anteriores podem ser incompatíveis.

## Limites de validação

Os testes de relógio usam instantes simulados. Testes sintéticos não comprovam reprodução autenticada, Bluetooth, desempenho sustentado, percepção do som ou comportamento em celular físico.

## Repetir verificações

Em um ambiente de desenvolvimento com as dependências do repositório, rode na raiz do projeto os seguintes comandos.

```sh
python3 tests/themes/check_themes.py
python3 packaging/generate-theme-icons.py --check
python3 tests/lyrics/check_style_lists.py
cmake --build build --config Release --target TonalTransitionChecks TonalLivingSceneChecks
ctest --test-dir build -C Release --output-on-failure -R 'transition_mixer|living_scene'
```

Ajuste o diretório de build ao ambiente Qt configurado. Para a interface, use `tests/mix/run_ui.py` no ambiente Qt do projeto. O teste `tests/android/ViradaChecks.java` usa o pacote `app.tonal.android` e precisa das classes Java do aplicativo e das pontes nativas de cena e transições compiladas para a mesma arquitetura da JVM.
