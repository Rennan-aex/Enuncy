# Enuncy

A fully offline, native Windows voice dictation app with real-time transcription, AI-powered text correction, and an adaptive personal dictionary.

**Em desenvolvimento · Windows x64 · Português brasileiro**

![C++ 20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge)
![Win32](https://img.shields.io/badge/Win32-0078D4?style=for-the-badge)
![Direct2D](https://img.shields.io/badge/Direct2D-0078D4?style=for-the-badge)
![WASAPI](https://img.shields.io/badge/WASAPI-0078D4?style=for-the-badge)
![UI Automation](https://img.shields.io/badge/UI%20Automation-0078D4?style=for-the-badge)
![whisper.cpp b5907](https://img.shields.io/badge/whisper.cpp-b5907-2E7D32?style=for-the-badge)
![Whisper Large V3 Turbo](https://img.shields.io/badge/Whisper-Large%20V3%20Turbo-412991?style=for-the-badge)
![Silero VAD v6.2.0](https://img.shields.io/badge/Silero%20VAD-v6.2.0-455A64?style=for-the-badge)
![llama.cpp b13519](https://img.shields.io/badge/llama.cpp-b13519-2E7D32?style=for-the-badge)
![Qwen3 4B, opcional](https://img.shields.io/badge/Qwen3-4B%2C%20opcional-615CED?style=for-the-badge)
![CUDA 12.4](https://img.shields.io/badge/CUDA-12.4-76B900?style=for-the-badge)
![CMake 3.25+](https://img.shields.io/badge/CMake-3.25%2B-064F8C?style=for-the-badge)
![Ninja](https://img.shields.io/badge/Ninja-424242?style=for-the-badge)
![MSVC x64](https://img.shields.io/badge/MSVC-x64-5C2D91?style=for-the-badge)
![Inno Setup 7.1.1](https://img.shields.io/badge/Inno%20Setup-7.1.1-264B99?style=for-the-badge)
![Python 3, testes](https://img.shields.io/badge/Python-3%2C%20testes-3776AB?style=for-the-badge)

O Enuncy transforma fala em texto editável no programa que você já usa. Você aperta um botão, fala, confere e o texto entra onde estava o cursor. Sem conta, internet, telemetria ou serviços externos.

**Estado em 01/01/2027.** O programa dita, edita, insere, aprende nomes e já tem instalador. **Ainda não há versão publicada:** até lá, só dá para usar [compilando](#compilar). Foi aceito com uma voz e um computador. O [roadmap](ROADMAP.md) diz o que está pronto e o que falta.

[Usar](#usar) · [Compilar](#compilar) · [O produto](docs/produto.md) · [O que cada etapa entregou](docs/etapas.md) · [Roadmap](ROADMAP.md) · [Licença MIT](LICENSE) · [Avisos de terceiros](AVISOS.txt)

## Usar

O Enuncy precisa de duas coisas: o **programa**, que é pequeno, e o **motor de fala**, o Whisper, que você monta uma vez com arquivos de origem oficial. O projeto não distribui o motor. Há também um revisor de texto, o Qwen, [opcional](#o-qwen-opcional).

### Do que o computador precisa

Só uma máquina foi testada. A segunda coluna vem dos arquivos usados e da memória medida nela. **Ninguém testou o que está ali.**

| | Testado | Deve funcionar, sem teste |
| --- | --- | --- |
| Windows | 11, de 64 bits | 10, de 64 bits, sem o fundo translúcido |
| Processador | AMD Ryzen 5 5600G | Outro com AVX2, que quase todos têm desde 2015. ARM não serve |
| Placa de vídeo | NVIDIA RTX 4060 de 8 GB | Outra NVIDIA de 6 GB ou mais. Com 4 GB, fica no limite. AMD e Intel não servem |
| Driver da NVIDIA | 610.88 | [528.33](https://docs.nvidia.com/deploy/cuda-compatibility/latest/minor-version-compatibility.html) ou mais novo, que aceita CUDA 12 |
| Memória | 16 GB | 8 GB, com pouca coisa aberta |
| Disco | SSD, com 2,9 GB para o Whisper | Disco comum, com espera maior ao abrir |

Para ditar, o Whisper precisa de perto de **2,7 GB livres** na memória e **2,9 GB livres** na placa, já com a folga que o programa deixa para o resto.

Se faltar algo, o Enuncy abre assim mesmo, diz o motivo e não liga o microfone.

### 1. Montar o motor de fala

Um script baixa três arquivos das origens oficiais, confere cada um e monta a pasta `motores`. São 2,4 GB para baixar e 2,9 GB depois de pronto. Deixe uns 6 GB livres.

1. Baixe [o código do Enuncy](https://github.com/Rennan-aex/Enuncy/archive/refs/heads/main.zip) e extraia tudo: clique no arquivo com o botão direito e escolha **Extrair Tudo**.
2. Na pasta extraída, entre em `scripts` e depois em `motores`. Aqui só há o script. Os motores vão para outra pasta, em Downloads.
3. Clique na barra de endereço da janela, digite `powershell` e aperte **Enter**. Abre uma janela de texto.
4. Cole a linha abaixo e aperte **Enter**. Ela cria a pasta `Enuncy` dentro de Downloads.

~~~powershell
powershell -ExecutionPolicy Bypass -File .\montar.ps1 -Destino "$HOME\Downloads\Enuncy\motores" -Baixar "$HOME\Downloads\Enuncy\baixados"
~~~

Espere a linha que começa com **Pronto. 10 arquivos conferidos em fala**. **Acabou:** os motores estão em `Downloads\Enuncy\motores`. Não mova nem apague nada ainda.

Se quiser também o [Qwen, opcional](#o-qwen-opcional), junte agora, na mesma janela. Senão, vá para [2. Instalar](#2-instalar).

Se a internet cair, cole a mesma linha de novo: ela continua de onde parou. Se não conseguir baixar por aqui, há [outro jeito, pelo navegador](#baixar-pelo-navegador).

**O que o script confere.** O tamanho e o SHA-256 de cada arquivo, que é uma impressão digital do conteúdo. Um arquivo cortado, trocado ou a mais é recusado, com o nome dele. O programa confere de novo antes de usar.

### 2. Instalar

1. Baixe o `Enuncy-1.0.0-instalador.exe` na [página de versões](https://github.com/Rennan-aex/Enuncy/releases). Não é preciso compilar nada. **A versão ainda não foi publicada**, então por enquanto a página está vazia.
2. Mova o instalador para `Downloads\Enuncy`, a pasta que o passo anterior criou. Ele fica **ao lado** da pasta `motores`, e não dentro dela:

~~~text
Downloads\Enuncy
├── Enuncy-1.0.0-instalador.exe
└── motores
    ├── fala
    └── licencas
~~~

3. Abra o instalador. O projeto não paga uma assinatura digital, então o Windows avisa que o autor é desconhecido. No aviso azul, use **Mais informações** e **Executar assim mesmo**. Depois ele pede permissão de administrador.
4. Siga até o fim. Os motores são copiados e conferidos junto. Se faltar algum, a última página diz.
5. Deixe marcada a opção de abrir o Enuncy. Na primeira vez, uma tela de **boas-vindas** mostra como ditar, pergunta o que você quer guardar e diz onde o programa fica. Tudo começa desligado, e o que você ligar fica só no seu computador. Se desmarcar a opção, a tela aparece quando você abrir o Enuncy pelo menu Iniciar.

Só agora, com o Enuncy instalado, você pode apagar a pasta `Downloads\Enuncy` e a do código.

- **Já instalou sem o motor?** Abra o instalador de novo, com a pasta `motores` ao lado. Ou abra **Painéis**, página **Geral**, e escolha a pasta `fala`.
- **Atualizar.** Abra o instalador novo por cima. Os seus dados ficam como estão.
- **Remover.** Pela lista de aplicativos do Windows. Ele pergunta o que fazer com os seus dados.

### 3. Ditar

O Enuncy fica na bandeja, perto do relógio, sem janela aberta. Os botões 4 e 5 do mouse são os laterais.

1. Clique onde o texto deve entrar e aperte **Ctrl + Mouse 4**. Espere aparecer **Gravando** antes de falar.
2. **Mouse 4** pausa. O texto aparece, e você pode corrigir à vontade ou apertar de novo para continuar.
3. **Mouse 5** confirma, e o texto entra no programa. **Esc** cancela.

Sem esses botões no mouse, troque os atalhos em **Painéis**, página **Áudio e atalhos**. Para abrir os painéis, clique no ícone da bandeja com o botão direito, ou abra o Enuncy de novo pelo menu Iniciar.

O programa toca sons curtos ao começar, pausar e entregar o texto. Para desligar, use **Painéis**, página **Aparência e sons**. Com caixa de som, o som de começar pode entrar na gravação, então prefira fone.

**Confira o texto antes de usar.** O reconhecimento erra, e às vezes troca o sentido. O áudio nunca é gravado em disco, e o texto só é guardado se você ligar isso em **Privacidade**.

### O Qwen, opcional

**A recomendação é usar só o Whisper**, que é mais leve e basta para ditar. O Qwen sugere correções de português depois que o texto aparece. Antes de montar, saiba:

- É **experimental e pode errar**, inclusive mudar o sentido. Confira cada destaque.
- Só foi testado em **uma RTX 4060 de 8 GB**. O Whisper também só foi testado nela.
- Pede perto de **4,2 GB livres na placa, além do que o Whisper usa**. Na prática, uma placa de 8 GB sem jogo aberto. Sem essa folga, o programa segue com as regras locais e avisa.
- São mais 3,3 GB para baixar e 3,9 GB depois de pronto.

Para incluir, cole esta linha na mesma janela do [passo 4 da montagem](#1-montar-o-motor-de-fala), a que foi aberta na pasta `scripts\motores`. Com a pasta `motores` ainda lá, só o Qwen é baixado:

~~~powershell
powershell -ExecutionPolicy Bypass -File .\montar.ps1 -Destino "$HOME\Downloads\Enuncy\motores" -Baixar "$HOME\Downloads\Enuncy\baixados" -Revisor
~~~

Os três arquivos a mais são o [llama.cpp](https://github.com/ggml-org/llama.cpp/releases/download/b13519/llama-b13519-bin-win-cuda-12.4-x64.zip), as [bibliotecas da NVIDIA para ele](https://github.com/ggml-org/llama.cpp/releases/download/b13519/cudart-llama-bin-win-cuda-12.4-x64.zip) e o [modelo Qwen3-4B](https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/a06e946bb6b655725eafa393f4a9745d460374c9/Qwen3-4B-Instruct-2507-Q4_K_M.gguf).

Abra o instalador de novo, com a pasta ao lado, e ligue em **Painéis**, página **Transcrição e revisão**, opção **Regras e modelo**.

### Baixar pelo navegador

Só para quem não conseguiu baixar pelo passo 4 da [montagem](#1-montar-o-motor-de-fala). Se ele terminou com **Pronto**, pule esta parte.

1. Crie a pasta `Enuncy` dentro de Downloads e, dentro dela, a pasta `baixados`.
2. Baixe os três arquivos e ponha em `Downloads\Enuncy\baixados`, sem extrair nem mudar o nome:

| Arquivo | Origem | Tamanho |
| --- | --- | --- |
| [whisper-bin-win-cuda-12.4.0-x64.zip](https://github.com/ggml-org/whisper.cpp/releases/download/b5907/whisper-bin-win-cuda-12.4.0-x64.zip) | whisper.cpp, no GitHub | 736 MB |
| [ggml-large-v3-turbo.bin](https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo.bin) | Modelo Whisper Turbo, no Hugging Face | 1,6 GB |
| [ggml-silero-v6.2.0.bin](https://huggingface.co/ggml-org/whisper-vad/resolve/9ffd54a1e1ee413ddf265af9913beaf518d1639b/ggml-silero-v6.2.0.bin) | Detector de voz Silero, no Hugging Face | 0,9 MB |

3. Faça os passos 1 a 3 da [montagem](#1-montar-o-motor-de-fala). No passo 4, no lugar da linha de lá, cole esta. Se usou as pastas acima, não mude nada nela:

~~~powershell
powershell -ExecutionPolicy Bypass -File .\montar.ps1 -Destino "$HOME\Downloads\Enuncy\motores" -Origem "$HOME\Downloads\Enuncy\baixados"
~~~

Quando aparecer **Pronto**, siga em [2. Instalar](#2-instalar).

### Se não funcionar

| O Enuncy diz | O que fazer |
| --- | --- |
| Falta uma placa NVIDIA, ou Processador sem AVX2 | O motor não funciona neste computador |
| Driver da NVIDIA antigo | Instale o [driver atual](https://www.nvidia.com/Download/index.aspx) e abra o Enuncy de novo |
| Pouca memória livre, ou na placa de vídeo | Feche jogos e outros programas e tente de novo |
| Falta o motor de fala | Refaça [a montagem](#1-montar-o-motor-de-fala) e abra o instalador com a pasta `motores` ao lado |

## Compilar

Para quem vai mexer no código ou montar o instalador. Nada aqui precisa dos motores nem de placa de vídeo.

### O que instalar antes

- **[Git](https://git-scm.com/downloads/win)** e **[Python](https://www.python.org/downloads/windows/) 3**, com a opção de pôr no PATH marcada. O Python é usado pelos testes, sem nenhum pacote a mais.
- **[Build Tools do Visual Studio](https://visualstudio.microsoft.com/downloads/)**, com a carga **Desenvolvimento para desktop com C++**. Ela já traz o compilador, o SDK do Windows, o CMake e o Ninja. Se o CMake ou o Ninja faltar no terminal, marque na instalação as **ferramentas do CMake em C++ para Windows**, ou ponha no PATH o [CMake](https://cmake.org/download/) e o [Ninja](https://ninja-build.org/).

Testado com o Visual Studio 2022 (MSVC 14.44, SDK 10.0.26100), no computador do autor, e com o 2026, no GitHub. O CMake precisa ser 3.25 ou mais novo.

### Passo a passo

Abra no menu Iniciar o **x64 Native Tools Command Prompt**. No terminal comum, a configuração recusa ou não acha o compilador. Escolha uma pasta sua e rode, parando na primeira falha:

~~~bat
git clone https://github.com/Rennan-aex/Enuncy.git
cd Enuncy
cmake --preset win-x64-release
cmake --build --preset win-x64-release
ctest --preset win-x64-release --parallel 4 -LE "^janela$"
~~~

A configuração e a compilação não baixam nada. O programa fica em `out\build\win-x64-release\enuncy.exe`. Para Debug, troque `release` por `debug`.

Os testes acima são os que não dependem da velocidade da máquina. Os outros abrem janelas e contam tempo, e podem falhar em um computador ocupado:

~~~bat
ctest --preset win-x64-release --parallel 4 -L "^janela$"
~~~

### O pacote e o instalador

Só para quem quer montar o instalador por conta própria. Faça antes o [passo a passo](#passo-a-passo) inteiro, porque o pacote usa o programa já compilado.

O pacote é a pasta com os dez arquivos do programa. Na mesma janela do passo a passo:

~~~bat
cmake --build --preset win-x64-release --target pacote
~~~

O instalador precisa do [Inno Setup](https://jrsoftware.org/isinfo.php). O script o baixa da publicação do autor, confere e o deixa em uma pasta à parte, sem administrador:

~~~bat
powershell -ExecutionPolicy Bypass -File scripts\instalador\inno.ps1 -Destino "%USERPROFILE%\inno-enuncy" -Baixar
set "ENUNCY_INNO=%USERPROFILE%\inno-enuncy"
cmake --preset win-x64-release
cmake --build --preset win-x64-release --target instalador
~~~

O resultado é `out\build\win-x64-release\instalador\Enuncy-1.0.0-instalador.exe`, com o SHA-256 ao lado. Sem `ENUNCY_INNO`, 17 testes do instalador ficam de fora.

### Para saber mais

- [O que cada etapa entregou](docs/etapas.md): como cada parte funciona, os limites, os testes e o [CI](docs/etapas.md#ci-nativo-no-windows).
- [O produto](docs/produto.md): requisitos, o que ainda é plano e a arquitetura.
- [Visual aprovado](docs/ux/README.md), [medições](docs/benchmarks/README.md) e [origem de cada arquivo](docs/benchmarks/licencas.md#h1--uma-linha-por-arquivo).
- [Guia dos agentes](AGENTS.md), para quem altera o projeto com ajuda de IA.
