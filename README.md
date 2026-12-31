# Enuncy

A fully offline, native Windows voice dictation app with real-time transcription, AI-powered text correction, and an adaptive personal dictionary.

**Em desenvolvimento · Windows x64 · Português brasileiro**

O Enuncy transforma fala em texto editável no aplicativo que você já usa. A prioridade é escrever prompts e notas com naturalidade, sem conta, internet, telemetria ou serviços externos.

**Estado em 30/12/2026.** O programa já dita, edita, insere no programa em uso, aprende nomes e tem as doze páginas de painéis, com a de estatísticas, que só conta e avisa se você ligar. Um comando já [monta a pasta do programa](#montar-o-pacote-do-programa-h1), na versão 1.0.0, outro [monta a dos motores](#montar-os-motores-h2), e um terceiro, [o instalador](#montar-o-instalador-h3). Ainda não há versão publicada. Para usar, é preciso [compilar](#compilar-e-testar-a-base-b1) e ter os arquivos do [motor de fala](#modo-local-com-motor-real-c10), que o repositório não traz. Foi aceito com uma voz e um computador. O [roadmap](ROADMAP.md) diz o que está pronto e o que falta.

As seções com uma sigla no fim, como (D4), descrevem o que existe, na ordem em que foi feito. Depois de [Um ditado do começo ao fim](#um-ditado-do-começo-ao-fim), o texto descreve o produto completo e diz o que ainda é plano.

[Roadmap](ROADMAP.md) · [Guia dos agentes](AGENTS.md) · [Licença MIT](LICENSE) · [Avisos de terceiros](AVISOS.txt)

## Compilar e testar a base B1

O executável abre na bandeja, no [modo local](#modo-local-com-motor-real-c10), que dita com o microfone e insere o texto no programa em uso. As opções ficam nos [painéis](#painéis-e-bandeja-f4). As seções de B a C descrevem também os modos de teste, `--shortcut-test` e `--capture-test`, que usam texto fictício.

Ambiente testado com Visual Studio 2022 Build Tools 17.14.47, MSVC 14.44.35207 (cl 19.44.35230), Windows SDK 10.0.26100.0, CMake e CTest 4.3.1 e Ninja 1.13.2. Provisione antes o desenvolvimento desktop em C++, o SDK, CMake (mínimo 3.25) e Ninja. Deixe CMake, CTest e Ninja no PATH. A configuração não baixa dependências.

Na raiz do checkout, em um novo **cmd.exe**, selecione o compilador e o SDK. Ajuste o caminho se a edição instalada for outra.

~~~bat
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 10.0.26100.0 -vcvars_ver=14.44
cl
echo %WindowsSDKVersion%
~~~

Confira x64 e a versão do SDK. Nesse terminal, execute a sequência abaixo com a rede bloqueada. Pare na primeira falha.

~~~bat
cmake --preset win-x64-debug
cmake --build --preset win-x64-debug
ctest --preset win-x64-debug
out\build\win-x64-debug\enuncy.exe --self-test
cmake --preset win-x64-release
cmake --build --preset win-x64-release
ctest --preset win-x64-release
out\build\win-x64-release\enuncy.exe --self-test
git status --short
~~~

Cada preset gera `enuncy_core.lib`, `enuncy.exe` e `enuncy_tests.exe`. Espere três testes aprovados com rótulo B1, incluindo dois ciclos do núcleo, saída silenciosa com código 0 para `--self-test` e código 2 para `--opcao-invalida`. Os presets falham se não houver testes. Repita em outro checkout limpo com espaço no caminho. Compare alvos, resultados e estado limpo do Git, sem exigir binários idênticos.

Para testar a rejeição de x86, abra outro cmd.exe e repita a chamada de `vcvarsall.bat` trocando x64 por x86. Execute `cmake --preset win-x64-debug -B out/build/negative-x86`. Espere erro de configuração com a mensagem “Enuncy requer MSVC x64”.

### Bandeja do Windows (B3)

Abra `out\build\win-x64-release\enuncy.exe` sem argumentos. Desde F3, ele abre o [modo local](#preferências-e-abertura-sem-argumento-f3). Outra abertura na mesma sessão termina com código 0 e mantém o primeiro processo. Se o registro da janela ou a instalação do ícone falhar, o host termina com código 1 para evitar um processo invisível.

Use **Win+B** e as setas para localizar **Enuncy**. Expanda os ícones ocultos se necessário. Pressione **Enter** ou **Shift+F10** para abrir o menu. O alto do menu diz o estado. Use **S** para suspender, **R** para retomar e **A** para sair, ou as setas e **Enter**. **Esc** fecha o menu. A suspensão persiste entre sessões desde B4. Com `--shortcut-test`, os atalhos controlam uma sessão fictícia e nada captura áudio.

O alvo adicional `host_tests.exe` simula a bandeja e usa a janela e a fila reais. Execute `ctest --preset win-x64-debug -L "^B3$" --no-tests=error --output-on-failure` e repita com `win-x64-release`. Espere cinco testes B3 e 589 na suíte completa. Veja o [roteiro de desktop](docs/plans/b0.md).

### Configurações locais (B4)

Os [painéis](#painéis-e-bandeja-f4) permitem suspender ou retomar atalhos, exigir pausa para confirmar e iniciar com Windows. A página diz **Guardado** ou avisa que não deu. O início automático vem desligado. Só alternar essa opção altera o valor `Enuncy` em `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, com o caminho do executável entre aspas. Desative antes de mover o programa. A chave indica a preferência salva, sem verificar bloqueios do Windows.

A primeira alteração grava `%LOCALAPPDATA%\Enuncy\settings.json`. Estes são os padrões em memória.

~~~json
{"version":3,"start":"Ctrl+Mouse4","pause":"Mouse4","confirm":"Mouse5","cancel":"Esc","suspended":false,"requirePause":false,"idleSeconds":300,"startup":false,"microphone":"","review":"direct","preview":true,"power":"balanced","engine":"","engineSeal":"","reviewer":"","reviewerSeal":""}
~~~

Com o aplicativo fechado, é possível ajustar os quatro atalhos sem repetir valores. A [página Áudio e atalhos](#áudio-e-atalhos-f5) faz isso sem mexer no arquivo e diz quais teclas servem. No arquivo, os nomes são como `Mouse4`, `F9` ou `Ctrl+Shift+M`. Para inatividade, use 0 para liberar imediatamente, 1 a 86400 segundos para temporizar ou -1 para manter carregado. A política de inatividade vale para auxiliares residentes. Os campos novos estão em [Preferências e abertura sem argumento](#preferências-e-abertura-sem-argumento-f3).

Se o menu indicar configuração incompatível, feche o programa e guarde uma cópia do arquivo antes de corrigir ou renomear. Veja o [formato e os testes](docs/plans/b0.md#b4--configurações-locais).

### Sessão simulada (B5)

O núcleo guarda os rascunhos em memória. Nos testes desta etapa, cada confirmação válida produz uma intenção em memória, sem inserir texto em outro aplicativo. No modo local, ela [insere o texto](#inserir-no-programa-e5).

Após compilar, execute `ctest --preset win-x64-debug -L "^B5$" --no-tests=error --output-on-failure` e repita em Release. Espere sete cenários B5 e 570 testes por configuração na suíte completa.

### Atalhos contextuais (B6)

Feche qualquer instância anterior. Execute `out\build\win-x64-release\enuncy.exe --shortcut-test` para usar os padrões em memória com indicador de estado e contador de confirmações simuladas. Esse modo desabilita início automático e dispensa o arquivo de preferências. Sair pela bandeja encerra o teste.

Sem argumentos, o programa abre o [modo local](#preferências-e-abertura-sem-argumento-f3) com as teclas das configurações locais. O menu indica o estado e eventuais conflitos de registro. Troque a tecla nos [painéis](#áudio-e-atalhos-f5). Se escolher Mouse4 ou Mouse5 simples para iniciar, esse botão passa a iniciar em repouso. Mantenha Ctrl+Mouse4 para preservar os dois botões de navegação. No modo de teste, suspender ou mudar a regra de pausa encerra a simulação atual. Em falha de gravação, a alteração de atalhos vale só em memória.

Veja o [roteiro de teste físico](docs/plans/b0.md#b6--atalhos-contextuais). `--shortcut-test` não usa áudio, envio nem modelos.

### Auxiliares simulados (B7)

Mantenha `enuncy_speech.exe` e `enuncy_review.exe` na pasta de `enuncy.exe`. A simulação padrão usa apenas fala. O perfil `--shortcut-test` também exercita a revisão fictícia. Ao pausar, é possível retomar com Mouse 4 durante a transcrição ou a revisão. Para confirmar, use Mouse 5. Se a fala ainda estiver sendo transcrita, aguarde o fim de **Processando**. Uma revisão em andamento não atrasa a confirmação. Esc cancela. Em caso de falha, o host conserva o texto já recebido em memória. Use Mouse 4 para retomar e pause novamente para outra tentativa.

Execute `ctest --preset win-x64-debug -L "^B7$" --no-tests=error --output-on-failure` e repita em Release. Espere 13 testes B7 e 589 na suíte completa. Veja o [protocolo e os cenários](docs/plans/b0.md#b7--auxiliares-e-comunicação-local).

### Prioridade e concorrência (B8)

O ditado adia novas revisões. Retomar invalida a sugestão do trecho anterior e libera a próxima fala para começar mesmo durante o cancelamento. O texto original permanece no rascunho.

Execute `ctest --preset win-x64-debug -L "^B8$" -V` e repita em Release. Espere 11 testes B8 e 589 na suíte completa. Veja as [medidas de fila e execução](docs/plans/b0.md#b8--prioridade-e-concorrência).

### Recursos e recuperação (B9)

No perfil em memória `--shortcut-test`, o auxiliar de fala sai após cada transferência, e o revisor simulado aguarda novas tarefas por cinco minutos. No modo local, quanto tempo cada um fica carregado depende do [perfil de desempenho](#aparência-sons-e-desempenho-f6). Use **Liberar auxiliares** na bandeja para antecipar a saída. Se houver ditado ou trabalho pendente, a liberação aguarda o fim da atividade.

Ao suspender o Windows, o host interrompe a simulação e conserva em memória o texto recebido. Após o retorno, use Mouse 4 para continuar ou Mouse 5 para confirmar explicitamente no destino original. Encerrar o processo descarta o conteúdo, a não ser o que você [escolheu guardar](#privacidade-e-histórico-f8) no modo local.

Execute `ctest --preset win-x64-debug -L "^B9$" --no-tests=error --output-on-failure` e repita em Release. Espere oito testes B9 e 570 no total por configuração. Veja os [ciclos de inatividade e as limitações das medições](docs/plans/b0.md#b9--recursos-inatividade-e-recuperação).

### Aceite integrado (B10)

O [ensaio final de B10](docs/plans/b0.md#sessões-de-entrada-e-processos-do-job) encerrou a base nativa com ressalvas. No desktop Windows com saída bloqueada, a auditoria não detectou conexões dos oito processos do Enuncy nem novas sessões de áudio desses processos nos dois dispositivos de entrada monitorados. O perfil de teste usa texto fictício e conta confirmações em memória. A edição é exercitada nos testes do núcleo. A VRAM por processo continua inconclusiva.

### Fila de áudio em memória (C1)

A [fila do núcleo](src/audio_queue.hpp) recebe apenas dados sintéticos nos testes. O host continua simulado. Execute `ctest --preset win-x64-debug -L "^C1$" --no-tests=error --output-on-failure` e repita em Release. Espere oito [cenários de C1](docs/plans/c0.md#c1--fila-de-áudio-em-memória) e 570 testes na suíte completa.

### Conversão e continuidade (C2)

O [conversor](src/audio_converter.hpp) adapta pacotes sintéticos de 44,1 ou 48 kHz, mono ou estéreo, PCM16 ou float, aos quadros de 16 kHz da fila. O programa o usa sempre que abre o microfone. Execute `ctest --preset win-x64-debug -L "^C2$" --no-tests=error --output-on-failure` e repita em Release. Espere 12 [cenários de C2](docs/plans/c0.md#resultado-de-c2) e 570 testes na suíte completa.

### Fonte de áudio e privacidade (C3)

A [captura](src/capture.hpp) liga uma fonte substituível à fila e ao conversor. Os testes usam apenas uma fonte falsa. Execute `ctest --preset win-x64-debug -L "^C3$" --no-tests=error --output-on-failure` e repita em Release. Espere 19 [cenários de C3](docs/plans/c0.md#resultado-de-c3) e 570 testes na suíte completa.

O microfone real só pode ser aberto com `enuncy.exe --capture-test`, de texto fictício, ou no [modo local](#modo-local-com-motor-real-c10), por um ditado ou pelo [teste de nível](#áudio-e-atalhos-f5). Abrir o programa ou o menu não liga a entrada. Ao abrir, nos dois modos com microfone, o Enuncy consulta só o formato da saída de som, para [a primeira abertura não demorar](docs/plans/e0.md#demora-com-o-processador-cheio). Ctrl+Mouse 4 abre o dispositivo padrão do Windows, ou o escolhido nos painéis, Mouse 4 pausa ou retoma e Esc descarta. No modo local, o que Esc cancela [pode ser reaberto](#rascunhos-confirmar-e-reabrir-d6). O indicador mostra estado, tempo, nível e a espera até a primeira amostra. O áudio fica só em memória e segue as regras de C4 abaixo. Em `--capture-test`, o texto é fictício. Com o [microfone real](docs/plans/c0.md#resultado-de-c105), passaram a desconexão, o acesso negado e a suspensão. Trocar o microfone padrão durante a fala e usar um aparelho com outra taxa só foram testados com fonte falsa.

Se o Visual Studio estiver em português, uma compilação incremental pode reaproveitar objetos antigos depois de mudar um cabeçalho. Acrescente `--clean-first` a `cmake --build` antes de validar. Veja a [causa](docs/plans/c0.md#resultado-de-c3).

### Transporte e recuperação (C4)

Ao pausar, o host envia o trecho ao auxiliar por pipes privados, em blocos numerados. O auxiliar confere os totais e devolve o texto em partes. Nos modos de teste, o texto é fictício. O host guarda o áudio em memória até o texto entrar no rascunho.

Se o auxiliar falhar ou o Windows suspender durante a transcrição, o trecho fica retido. Mouse 4 repete o envio sem reabrir o microfone. **Descartar trecho sem texto**, na bandeja, mantém o restante do rascunho. Esc cancela tudo. Mouse 5 aguarda essa decisão para não omitir o trecho. Sair apaga o áudio.

Cada trecho vai até dez minutos. No limite, o Enuncy fecha o microfone, transcreve o que recebeu e avisa no indicador. O que for falado depois disso não é gravado.

Execute `ctest --preset win-x64-debug -L "^C4$" --no-tests=error --output-on-failure` e repita em Release. Espere 17 [cenários de C4](docs/plans/c0.md#resultado-de-c4) e 570 testes na suíte completa. Todos usam dados sintéticos.

### Detecção de fala (C5)

Depois de receber o trecho inteiro, o auxiliar de fala separa voz de silêncio e só então chama o motor. O [módulo de detecção](src/detection.hpp) não depende da captura. O modo local usa o Silero. O detector dos modos de teste é fictício e considera voz em todo o áudio.

Se não houver voz, o indicador mostra **Nenhuma fala detectada**. O trecho é encerrado sem texto e seu áudio fica em memória até a próxima decisão, como descrito em C6. O texto anterior continua no rascunho e só uma nova ação confirma. Se o detector falhar, o indicador mostra **Falha na detecção de fala** e o áudio fica retido para repetir com Mouse 4 ou descartar na bandeja. Silêncio durante a gravação não pausa nem confirma.

Execute `ctest --preset win-x64-debug -L "^C5$" --no-tests=error --output-on-failure` e repita em Release. Espere dez [cenários de C5](docs/plans/c0.md#resultado-de-c5) e 570 testes na suíte completa. O Silero real foi usado nas [medições de C9](docs/plans/c0.md#resultado-de-c92).

### Transcrição integral (C6)

No modo com microfone, o auxiliar de fala é criado logo após o pedido de abertura da fonte e carrega o motor enquanto você fala. Na pausa, o host espera a drenagem e envia o trecho inteiro. O texto conferido fica no host antes de o motor ser liberado. No modo local, o [motor](src/engine.hpp) é o Whisper Turbo, na placa de vídeo. O dos modos de teste é fictício e roda em CPU.

Se o motor estiver ausente, sem memória ou fora da placa de vídeo pedida, o indicador mostra o motivo. Resultado inválido ou queda aparece como transcrição interrompida. Em todos esses casos, o texto e a edição não mudam e o áudio fica retido para repetir ou descartar. O Enuncy não troca GPU por CPU por conta própria.

O detector pode errar. Depois de **Nenhuma fala detectada** ou de uma falha dele, use **Transcrever trecho sem detector de fala**, na bandeja, para enviar o mesmo áudio inteiro ao motor. Confira o texto, porque um motor real pode inventar palavras no silêncio. O áudio sem voz detectada é apagado ao retomar, confirmar, descartar, cancelar ou sair.

Execute `ctest --preset win-x64-debug -L "^C6$" --no-tests=error --output-on-failure` e repita em Release. Espere dez [cenários de C6](docs/plans/c0.md#resultado-de-c6) e 570 testes na suíte completa. O whisper.cpp e os modelos reais foram usados nas [medições de C9](docs/plans/c0.md#resultado-de-c92).

### Prévia progressiva (C7)

No modo com microfone, o indicador mostra uma **Prévia** a cada dois segundos de fala, feita com os últimos seis segundos. Cada prévia substitui a anterior. Ela serve só para acompanhar, some ao pausar e nunca entra no rascunho. O texto vem sempre da transcrição do trecho inteiro na pausa.

Desligue **Mostrar prévia**, em **Painéis**, **Transcrição e revisão**, para usar o modo direto. A troca vale no próximo trecho e, no modo local, continua depois de fechar. Se a prévia falhar, o indicador avisa e o trecho segue sem ela. O motor fictício dos modos de teste mostra sempre o mesmo texto.

Execute `ctest --preset win-x64-debug -L "^C7$" --no-tests=error --output-on-failure` e repita em Release. Espere 12 [cenários de C7](docs/plans/c0.md#resultado-de-c7) e 570 testes na suíte completa. A prévia com motor real foi medida em [C9](docs/plans/c0.md#resultado-de-c93).

### Pausa, retomada e confirmação (C8)

Mouse 4 retoma sem esperar o trecho anterior, mesmo que ele ainda esteja fechando o microfone ou transcrevendo. O texto entra na ordem em que você falou. Até três trechos podem aguardar transcrição. Depois disso, o indicador pede para esperar.

Mouse 5 encerra o ditado, espera todos os trechos e confirma uma única vez, mesmo se você repetir o botão. Com **Exigir pausa para confirmar**, ele não faz nada durante a gravação. Enquanto a confirmação espera, Mouse 4 não reabre o microfone. Esc cancela tudo.

Trecho sem fala, erro ou saída da janela de destino desfaz a confirmação e conserva o texto. Confira o aviso e pressione Mouse 5 de novo quando os outros trechos terminarem. Se um trecho falhar durante a gravação do seguinte, o indicador mostra **Gravando — confira o trecho anterior**. Depois da pausa, Mouse 4 repete todos os trechos que falharam, cada um na sua posição.

O núcleo também aceita edições durante a espera, como descrito em [D3](#modelo-de-edição-d3). Na tela, elas são feitas na [janela do editor](#editar-retomar-e-copiar-d5).

Execute `ctest --preset win-x64-debug -L "^C8$" --no-tests=error --output-on-failure` e repita em Release. Espere 13 [cenários de C8](docs/plans/c0.md#resultado-de-c8) e 570 testes na suíte completa. A retomada com o motor real passou em [C10](docs/plans/c0.md#resultado-de-c102).

### Recursos e desempenho (C9)

Antes de carregar um auxiliar, o Enuncy compara a memória livre com o pico previsto no [perfil de memória](src/resources.hpp) do motor. Devem sobrar 2 GiB de RAM e 1 GiB de VRAM. O perfil é definido no código, junto com o motor. Há um perfil para os auxiliares fictícios, um para cada modelo de fala e um para o revisor opcional.

Se faltar memória, sai primeiro o que é opcional.

- **Revisor carregado.** É encerrado para a fala caber.
- **Prévia.** O indicador mostra **Prévia indisponível** e a gravação continua.
- **Revisão.** O indicador mostra **Pausa — sem memória para a revisão**. O texto direto fica pronto e pode ser confirmado.
- **Fala.** Se nem ela couber, o indicador mostra **Sem margem de memória**. O áudio de cada trecho fica retido para repetir com Mouse 4 ou descartar.

Execute `ctest --preset win-x64-debug -L "^C9$" --no-tests=error --output-on-failure` e repita em Release. Espere 19 [cenários de C9](docs/plans/c0.md#resultado-parcial-de-c9) e 570 testes na suíte completa. As [medições com motor e modelos reais](docs/plans/c0.md#resultado-de-c95) aprovaram os recursos da fala em uma máquina com RTX 4060 de 8 GB e 16 GB de RAM. Isso não define requisitos mínimos.

A compilação também gera `enuncy_whisper.exe`, um [adaptador do whisper.cpp](docs/plans/c0.md#resultado-de-c91) usado em bancada e no [modo local](#modo-local-com-motor-real-c10). O motor fictício fica só nos modos de teste. O repositório traz apenas os [cabeçalhos](third_party/whisper.cpp/README.md) do motor, sem DLLs ou modelos.

### Modo local com motor real (C10)

`enuncy.exe --local <pasta do motor>` une o microfone ao Whisper Turbo na placa NVIDIA. Quatro [sessões com microfone real](docs/plans/c0.md#resultado-de-c105) funcionaram, inclusive ao desconectar o microfone e suspender o computador, mas uma de vinte e cinco leituras curtas saiu com o sentido trocado. Espere aparecer **Gravando** antes de falar: o que for dito [no instante do botão](docs/plans/c0.md#resultado-de-c106) perde de 50 a 72 ms do começo. **Confira o texto antes de usá-lo.** A retomada passou com o [Turbo real e voz sintética](docs/plans/c0.md#resultado-de-c102), e o texto não mudou com a [placa disputada](docs/plans/c0.md#resultado-de-c103), só demorou mais. As auditorias [sem microfone](docs/plans/c0.md#resultado-de-c104) e [com ele aberto](docs/plans/c0.md#resultado-de-c105) não encontraram conexão nem escrita em arquivo pelo programa e pelo motor. A pasta deve ter caminho absoluto e os arquivos do [conjunto fixado](src/whisper_files.cpp), que o repositório não traz. Confira os hashes antes de cada sessão. A [matriz de C10](docs/plans/c0.md#resultado-de-c107) resume o que foi aprovado, reprovado ou ficou inconclusivo.

~~~powershell
python scripts/check_engine.py "$env:LOCALAPPDATA\Enuncy-A3"
out\build\win-x64-release\enuncy.exe --local "$env:LOCALAPPDATA\Enuncy-A3"
~~~

- **Como ligar.** Por esse argumento, que vale só naquela execução, ou sem argumento, com a [pasta guardada nas preferências](#preferências-e-abertura-sem-argumento-f3). Pelo argumento, o programa confere só nomes e tamanhos. Feche antes qualquer outra instância, porque a segunda termina sem aviso. Argumento inválido termina com código 2.
- **Uso.** O microfone abre só com Ctrl+Mouse 4. Mouse 4 pausa ou retoma, Mouse 5 confirma e Esc cancela. A [janela do editor](#janela-do-editor-d4) mostra o estado e o texto inteiro.
- **Limites.** Confirmar [insere o texto](#inserir-no-programa-e5) onde o ditado começou, sem apertar Enter. O [revisor](#revisor-real-opcional-d8) é outro pedido, à parte. Dá para [editar e copiar](#editar-retomar-e-copiar-d5) o texto antes de confirmar. O áudio nunca é gravado em disco. O texto só é gravado se você ligar algo em [Privacidade](#privacidade-e-histórico-f8).
- **Falhas.** Se faltar um arquivo ou o tamanho for outro, a janela mostra um aviso e o microfone não abre. O modo nunca troca o Turbo por outro modelo, pela CPU ou pelo motor fictício.

Execute `ctest --preset win-x64-debug -L "^C10$" --no-tests=error --output-on-failure` e repita em Release. Espere 11 [cenários de C10](docs/plans/c0.md#resultado-de-c101) e 570 testes na suíte completa.

### Janela do editor (D4)

No modo local, a janela com o [visual Fio](docs/ux/README.md) substitui o indicador. Ela abre com o ditado, mostra a prévia enquanto você fala e o texto depois da pausa, e some quando não há ditado aberto. Não toma o foco do programa em uso até você clicar no texto. A estrela no topo suspende e religa a [revisão](#painéis-e-bandeja-f4) escolhida nos painéis.

- **Tema.** Nos painéis, em [Aparência e sons](#aparência-sons-e-desempenho-f6): seguir o Windows, claro ou escuro. A escolha não muda o tema do computador.
- **Posição e tamanho.** Arraste pelo topo ou pela parte de baixo e redimensione pelas bordas, inclusive gravando. Se o monitor sumir ou a escala mudar, a janela volta inteira para uma área visível.
- **Modo pequeno.** Todo ditado novo abre assim, só com o fio e os botões, e a janela [se abre quando você pausa](#movimento-e-janela-pequena-g6b). O botão no canto direito do topo troca o tamanho na hora que você quiser. Nos últimos 30 segundos de um trecho, a contagem aparece à esquerda do fio.
- **O que fica gravado.** Tema, opacidade, posição, largura e altura, o último modo escolhido à mão, a escolha de como a janela abre, animações, avisos, sons e a estrela ficam em `editor.json`, na pasta de [configurações locais](docs/plans/b0.md#b4--configurações-locais). O arquivo só é criado quando você muda algo e nunca guarda texto. Um arquivo que o programa não entende não é substituído. A escolha entre inserir e copiar fica em [outro arquivo](#inserir-ou-copiar-por-programa-e7).
- **Falha.** Se a janela não puder aparecer, o microfone fecha.

Execute `ctest --preset win-x64-debug -L "^D4$" --no-tests=error --output-on-failure` e repita em Release. Espere 15 [cenários de D4](docs/plans/d0.md#resultado-de-d4) e 570 testes na suíte completa.

### Editar, retomar e copiar (D5)

Com o ditado pausado, clique no texto ou pressione **Ctrl+F2** e edite à vontade. O destino memorizado no início não muda. Ao confirmar ou cancelar, o foco volta ao programa de antes, se a janela dele ainda existir.

- **Ditar no meio.** Mouse 4 dita onde está o cursor ou substitui a seleção. Os espaços em volta se ajustam. A fala continua no ponto em que começou, mesmo que o cursor ande.
- **Digitar enquanto fala.** O texto aceita edição durante a gravação e enquanto a transcrição chega. O que você digitou no mesmo ponto fica depois da fala. Se editar o trecho selecionado que a fala trocaria, os dois ficam.
- **Linha do tempo.** Só as palavras que vieram da fala ocupam a linha. A posição continua sendo uma estimativa. O que foi só digitado ou colado não acende.
- **Desfazer e refazer.** Ctrl+Z, Ctrl+Y ou os botões. Letras digitadas em sequência voltam palavra por palavra.
- **Copiar.** O botão copia o texto inteiro, e Ctrl+C copia a seleção. Só acontece a pedido. O conteúdo pede ao Windows para ficar fora do histórico e da nuvem, mas qualquer programa aberto ainda pode ler a área de transferência. Se a cópia falhar, a janela avisa.
- **Só pelo teclado.** Tab percorre os botões e o texto. Ctrl+Espaço pausa ou retoma, Ctrl+Enter confirma, e Ctrl+F2 entra no editor e sai dele. Ctrl+F2 só é reservado com um ditado aberto. Se outro programa já usar essa combinação, o ditado segue sem ela.
- **Esc.** Fecha primeiro a consulta de uma [correção](#regras-locais-e-destaques-d7). Depois, a lista de rascunhos. Sem nada aberto, cancela o ditado, que ainda [pode ser reaberto](#rascunhos-confirmar-e-reabrir-d6).

Execute `ctest --preset win-x64-debug -L "^D5$" --no-tests=error --output-on-failure` e repita em Release. Espere 15 [cenários de D5](docs/plans/d0.md#resultado-de-d5) e 570 testes na suíte completa.

### Rascunhos, confirmar e reabrir (D6)

No modo local, dá para manter até cinco rascunhos ao mesmo tempo. Cada um guarda o próprio destino, texto, cursor, histórico de desfazer e trechos por transcrever.

- **Criar e trocar.** Pause e use **Novo rascunho** ou **Rascunhos**, no topo da janela. Os traços na lateral esquerda também trocam. Durante a gravação, a janela pede para pausar antes.
- **Destino.** Cada rascunho pertence à janela em que começou. Mouse 4 e Mouse 5 só valem nela ou no editor. Um rascunho ainda vazio passa a valer onde você começar a falar.
- **Confirmar.** Mouse 5 confirma só o rascunho à vista, com o texto que está na tela, uma única vez. Os outros continuam guardados. O que acontece com o texto está em [inserir no programa](#inserir-no-programa-e5).
- **Reabrir.** Depois de confirmar ou cancelar com Esc, um aviso com **Reabrir** fica seis segundos na tela. Depois disso, use **Reabrir último ditado**, na bandeja. O texto volta com o destino, o histórico e a fala que faltava transcrever. Vale só para o último ditado encerrado. Um toque sem texto e com menos de um segundo de fala não toma o lugar dele.
- **Descartar.** O × na lista apaga o rascunho na hora, sem volta. **Apagar último ditado da memória**, na bandeja, faz o mesmo com o que poderia ser reaberto.
- **Depois de confirmar.** Os rascunhos que sobraram ficam guardados. **Abrir rascunhos**, na bandeja, mostra a lista sem ligar o microfone.
- **Só em memória, a menos que você escolha.** Sair do programa apaga tudo, se [Privacidade](#privacidade-e-histórico-f8) continuar desligada, como vem. Suspender os atalhos ou o computador conserva.

Execute `ctest --preset win-x64-debug -L "^D6$" --no-tests=error --output-on-failure` e repita em Release. Espere 11 [cenários de D6](docs/plans/d0.md#resultado-de-d6) e 570 testes na suíte completa.

### Regras locais e destaques (D7)

O modo **Regras locais**, em **Painéis**, **Transcrição e revisão**, faz três ajustes pequenos, no próprio programa e sem modelo de IA. A estrela no topo da janela suspende e religa. O modo inicial é **Direto**, e assim o texto é exatamente o que o motor devolveu. Vale para as próximas falas, nunca para o que já está escrito ou digitado.

| Ajuste | Exemplo | Na tela |
| --- | --- | --- |
| Troca de dia dita em voz alta | “na terça, não, na quinta” vira “na quinta” | Sublinhado ondulado laranja, com **Atenção: troca de dia** |
| Concordância de “houveram” | “Houveram problemas” vira “Houve problemas” | Sublinhado azul |
| Espaço antes da vírgula | “erros , sim” vira “erros, sim” | Sem destaque |

Na dúvida, as regras não mexem. Perguntas, citações, condições, outra negação na frase, números, nomes e ordens ditadas ficam como foram ditos.

- **Consultar.** Passe o mouse sobre o trecho ou use **Alt+↓** e **Alt+↑**. O contador **correções** leva à próxima.
- **Restaurar.** Clique em **Restaurar o original** ou pressione **Enter** depois de chegar pelo teclado ou pelo contador. Só aquele trecho volta, com um sublinhado pontilhado. Consultar de novo oferece **Usar a sugestão**. O contador só soma as correções em uso.
- **Desfazer.** Ctrl+Z ou o botão desfaz a restauração. Mais uma vez, traz de volta o texto direto inteiro daquela fala.
- **Nada confirma sozinho.** Passar o mouse, esperar ou perder o foco não aceita, não restaura e não confirma.
- **Confirmar antes do texto chegar.** Vale o texto direto, porque você não teria visto a mudança.

Execute `ctest --preset win-x64-debug -L "^D7$" --no-tests=error --output-on-failure` e repita em Release. Espere nove [cenários de D7](docs/plans/d0.md#resultado-de-d7) e 570 testes na suíte completa.

### Revisor real opcional (D8)

`--review <pasta do revisor>` acrescenta um modelo de linguagem local, o Qwen3-4B, que sugere ajustes no trecho recém-ditado. É **experimental** e vem desligado. Liga por esse argumento, a cada execução, ou pelo modo **Regras e modelo** dos [painéis](#painéis-e-bandeja-f4), com a estrela ligada. O auxiliar `enuncy_llama.exe`, gerado na compilação, fica na pasta do programa. O repositório não traz o motor nem o modelo, e o programa não baixa nada.

~~~powershell
python scripts/check_engine.py --revisor <pasta do revisor>
out\build\win-x64-release\enuncy.exe --local "$env:LOCALAPPDATA\Enuncy-A3" --review <pasta do revisor>
~~~

- **O texto direto vem primeiro.** Ele aparece assim que a fala é transcrita, e o revisor trabalha depois. Editar, retomar ou confirmar interrompe a revisão na hora.
- **Só mudanças reconhecidas.** O texto do modelo nunca substitui o seu. Um filtro compara os dois, julga cada mudança sozinha e aceita apenas ajustes conhecidos, como concordância, repetição, hesitação, vírgula que falta ou correção falada. O resto é descartado, mesmo ao lado de um ajuste aceito.
- **Na tela.** Cada ajuste vira um destaque com motivo, igual ao das [regras locais](#regras-locais-e-destaques-d7): azul ou laranja com **Atenção**. Dá para consultar, restaurar e desfazer.
- **Mouse 5 não espera.** Confirma na hora o texto que está na tela, mesmo com a revisão em andamento.
- **Quando não dá.** Sem arquivo, sem memória, com trecho longo demais ou com falha do modelo, a janela avisa e vale o texto direto. O limite é de 512 tokens do modelo por trecho, perto de 1.800 letras.
- **Tempo.** No PC de Rennan, com o Turbo na mesma placa, a sugestão chegou em 0,8 s na mediana e em 1,0 s no pior de 39 ditados curtos fictícios, contados desde a pausa. Quando o modelo precisa carregar, são 2,3 s. O texto direto não ficou mais lento.
- **Memória.** O revisor precisa de perto de 4,2 GB livres na placa de vídeo, já com a folga do programa, e usa até 2,9 GB de RAM. Para continuar carregado enquanto você dita de novo, são perto de 6 GB livres antes de abrir os dois. Com menos, ele sai para dar lugar à fala e recarrega depois, ou é dispensado. Sem uso, sai em cinco minutos.
- **O que esperar.** Na [terceira prova, com 120 ditados fictícios novos](docs/plans/r0.md#resultado-da-terceira-prova), 60 tinham algo a corrigir. O filtro acertou 50, deixou 9 como estavam e errou um com gravidade: "um bolo de cenoura para a festa da escola, digo de laranja" virou "um bolo de cenoura para a festa de laranja". Por causa dele, a prova **não passou** no limite de zero erro grave. Os 60 que já estavam certos ficaram iguais. Antes dessa versão, com [voz real](docs/plans/r0.md#resultado-da-sessão), o Whisper já entregou certa a maior parte das falas curtas, e o revisor ajudou menos: em doze frases, acertou duas e errou duas, ambas de correção falada. "Compre dois pacotes de arroz, quer dizer, três pacotes" virou "Compre três pacotes". A versão atual acerta casos assim na prova escrita, mas ainda não foi testada com voz. Confira os destaques laranja. O revisor continua experimental e desligado por padrão, por decisão do titular.

Um trecho sem destaque também pode ter erro. **Confira o texto antes de usá-lo.**

Execute `ctest --preset win-x64-debug -L "^D8$" --no-tests=error --output-on-failure` e repita em Release. Espere 14 [cenários de D8](docs/plans/d0.md#resultado-de-d8) e 570 testes na suíte completa.

Para ver quanto o revisor acerta e erra nos 388 ditados de ajuste, execute `python -B docs/benchmarks/triagem/medida_rodada3.py`. Ele compara o filtro atual com o da segunda prova sobre as mesmas respostas do modelo, já gravadas, e não carrega nada. Para ver as três provas, execute `medida_r4.py`, `medida_r4b.py` e `medida_r4c.py`, da mesma pasta e do mesmo jeito.

O [filtro que julga cada mudança](src/changes.cpp) é a [terceira versão](docs/plans/r0.md#resultado-da-terceira-versão-de-r3), voltada para correção falada. Na [prova com casos novos](docs/plans/r0.md#resultado-da-terceira-prova), acertou 50 de 60, contra 34 da versão anterior, e teve um erro grave, contra cinco. A versão anterior foi [aprovada](docs/plans/r0.md#resultado-da-segunda-prova) e errou duas correções faladas na [sessão de voz](docs/plans/r0.md#resultado-da-sessão). Qualquer mudança no filtro pede outra prova.

Depois de mudá-lo, grave de novo a saída com `review_tests apply`, de `respostas_r1.tsv` para `rodada3_r1.tsv` e do mesmo jeito para `r4`, `r4b` e `r5`, usando o `review_tests.exe` da pasta compilada. Os testes R1 e R3 e o [teste da medida](docs/benchmarks/triagem/test_rodada3.py) conferem o resultado. `ajuste_*.tsv`, `mudancas_*.tsv` e `base_*.tsv` são o registro de filtros já medidos e não mudam.

Execute `ctest --preset win-x64-debug -L "^R3$" --no-tests=error --output-on-failure` e repita em Release. Espere 13 [cenários de R3](docs/plans/r0.md#resultado-da-terceira-versão-de-r3) e 570 testes na suíte completa.

### Modelo de edição (D3)

O [modelo do núcleo](src/document.hpp) guarda o texto, o cursor, a seleção e o histórico de cada rascunho. A [janela](#editar-retomar-e-copiar-d5) usa só este histórico.

- **Ditado no cursor.** O texto entra onde a fala começou, mesmo que você edite antes ou depois enquanto espera. Sobre uma seleção, só a substitui quando houver texto.
- **Edição.** O que foi digitado prevalece. Mudar uma sugestão por dentro remove o destaque.
- **Desfazer.** Vale para edições, ditados, sugestões e restaurações, na ordem em que aconteceram.

Execute `ctest --preset win-x64-debug -L "^D3$" --no-tests=error --output-on-failure` e repita em Release. Espere 13 [cenários de D3](docs/plans/d0.md#resultado-de-d3) e 570 testes na suíte completa.

### Destino do ditado (E4)

No modo local, a janela mostra em que programa o ditado começou, como **Destino: Google Chrome**. Só aparece o nome do programa, nunca o título da janela, o site ou o endereço.

- **O que é guardado.** A janela, o programa, a hora em que ele abriu e a identidade do campo. Tudo só em memória, e esquecido com o ditado. Aqui, o que está escrito no campo não é lido.
- **Cursor que demora a voltar.** Ao fechar o menu da bandeja, a primeira consulta espera até 0,3 s o cursor voltar ao campo. O teste disso tem o rótulo `F13`.
- **O que é percebido.** Janela fechada, outro campo, outra aba, campo de senha, programa de administrador e programa travado. Mover o cursor no mesmo campo não conta. Quando já se sabe que não dá para inserir, a janela avisa e o botão vira **Copiar**.
- **Quando.** Ao começar a falar e, com o ditado aberto, uma vez por segundo. O microfone não espera essa consulta.
- **Firefox recém-aberto.** Ele só informa o campo depois que o cursor sai e volta. A janela pede **Clique fora e volte ao campo**, e isso vale no mesmo ditado.
- **Sugestões abertas.** Em uma pesquisa como a do YouTube, passar o mouse ou a seta sobre as sugestões não muda o destino. O campo continua sendo o que abriu a lista, quando a página diz qual é.

Execute `ctest --preset win-x64-debug -L "^E4$" --no-tests=error --output-on-failure` e repita em Release. Espere nove [cenários de E4](docs/plans/e0.md#resultado-de-e4) e 570 testes na suíte completa.

### Inserir no programa (E5)

No modo local, Mouse 5 coloca o texto no campo em que o ditado começou, no cursor ou sobre a seleção, e diz o que aconteceu. Só aperta Enter se você escolher [inserir e enviar](#sites-e-envio-e8).

| Resultado | O que quer dizer | O texto |
| --- | --- | --- |
| **Inserido** | O campo foi lido depois, e o texto está lá uma vez | Pode ser [desfeito](#desfazer-e-trocar-de-destino-e6) ou reaberto pela bandeja |
| **Não conferido** | O texto pode ter entrado, mas não deu para ler. Olhe antes de repetir | **Reabrir** no aviso |
| **Não inserido** | Nada foi escrito. Um cartão diz o motivo e a saída | Continua na janela |

- **Antes de escrever.** Janela, programa e campo são conferidos de novo. Se algo mudou, nada é escrito. Com o editor na frente, o foco volta antes ao programa.
- **Teclas presas.** O Enuncy espera você soltar Ctrl, Shift, Alt e Windows. Depois de um segundo, desiste.
- **Quando só dá para copiar.** Senha, programa de administrador, campo não reconhecido, destino que mudou e quebra de linha em um terminal. O botão mostra **Copiar** e a dica explica.
- **Área de transferência.** Campos comuns do Windows e o Bloco de Notas não precisam dela. Nos outros programas, o Enuncy cola e devolve o que você tinha copiado, sem criar entradas no histórico nem na nuvem. Se algo não puder voltar igual, ele não cola e pergunta. O que você copiar no meio do caminho prevalece.
- **O que é lido.** O campo é lido antes e depois só para conferir, em memória. Senhas nunca são lidas.
- **Esc.** Cancela enquanto nada foi escrito.
- **Textos longos.** Alguns programas trocam o texto por um anexo. A janela avisa antes, e o resultado é **não conferido**.

Execute `ctest --preset win-x64-debug -L "^E5$" --no-tests=error --output-on-failure` e repita em Release. Espere 22 [cenários de E5](docs/plans/e0.md#resultado-de-e5) e 570 testes na suíte completa. Eles usam janelas e área de transferência próprias.

### Desfazer e trocar de destino (E6)

- **Desfazer.** O botão do aviso **Inserido** tira o texto do programa e devolve o ditado como rascunho. A bandeja tem a mesma opção.
- **Só se nada mudou.** O trecho precisa estar igual e no mesmo lugar. Se não estiver, nada é apagado e um cartão explica.
- **Quando o botão não aparece.** O texto foi copiado, não foi conferido, entrou no lugar de uma seleção ou o campo não informa posições.
- **Usar este campo.** Aparece no rodapé quando o destino mudou ou outra janela está em uso. Leva o rascunho para o campo atual e não escreve nada até você confirmar.
- **O que é guardado.** Só o trecho inserido e a posição dele, em memória, até o próximo ditado.
- **Se o Enuncy for encerrado à força enquanto insere,** ele não repete nada ao abrir de novo. O que você tinha copiado antes pode se perder.

Execute `ctest --preset win-x64-debug -L "^E6$" --no-tests=error --output-on-failure` e repita em Release. Espere 11 [cenários de E6](docs/plans/e0.md#resultado-de-e6) e 570 testes na suíte completa. Eles usam janelas e área de transferência próprias.

### Inserir ou copiar por programa (E7)

O nome do programa, no rodapé da janela, é um botão. Ele abre a escolha do que o Mouse 5 faz naquele programa.

- **Inserir.** É o padrão de todo programa, com as [proteções de sempre](#inserir-no-programa-e5).
- **Copiar.** O texto vai só para a área de transferência, e você cola onde quiser. O botão, a dica e o aviso dizem **Copiar** antes e **Copiado** depois.
- **Inserir e enviar.** Veja [sites e envio](#sites-e-envio-e8).
- **Teclado.** Alt+D com o editor em uso. As setas ou Tab andam, Enter escolhe e Esc fecha. O leitor de tela lê as opções e qual está em uso.
- **Quando vale.** Na hora, e nos próximos ditados daquele programa. Depois de confirmar, a mudança só vale na próxima vez.
- **Trocar de destino.** **Usar este campo** passa a valer a escolha do novo programa.
- **O que fica gravado.** Só o nome do programa ou do site e a ação, em `profiles.json`, na mesma pasta de `editor.json`. Sem texto, título, pasta ou endereço da página. O arquivo só é criado quando você escolhe algo.
- **Arquivo com erro.** Se o Enuncy não entender o arquivo, ele não o substitui, e todos os programas ficam em **Inserir**. A escolha feita nesse estado vale até fechar, e a janela avisa.
- **Aplicativos da Microsoft Store.** Os que usam a moldura comum do Windows, como a Calculadora, dividem uma escolha só.

Execute `ctest --preset win-x64-debug -L "^E7$" --no-tests=error --output-on-failure` e repita em Release. Espere seis [cenários de E7](docs/plans/e0.md#resultado-de-e7) e 570 testes na suíte completa. Eles usam janelas e área de transferência próprias.

### Sites e envio (E8)

Em um navegador, a mesma escolha do rodapé vale para o **site** da página, com o nome exato. A terceira opção, **Inserir e enviar**, coloca o texto e aperta Enter, sozinho ou com qualquer junção de Ctrl, Alt e Shift. Ela nunca vem ligada. O rodapé oferece Enter, Ctrl+Enter e Alt+Enter, e as outras junções ficam em [Destinos](#comandos-de-voz-e-destinos-nos-painéis-f7).

- **Quando a tecla sai.** Só com cinco condições juntas: você escolheu enviar naquele programa ou site, a ação estava na janela antes de confirmar, o texto foi conferido no destino, o campo é o mesmo e nenhuma tecla está presa. Uma tecla ou um clique logo depois de confirmar também impede o envio, porque pode ter trocado a aba. Se faltar uma condição, o texto fica no campo, e a janela diz por que não enviou.
- **Site.** `exemplo.com.outro.com` não vale como `exemplo.com`. Endereço local com porta, como `localhost:8080`, é um site próprio. Se a página não diz o endereço, ou tem um quadro de outro site em volta do campo, a opção fica desligada.
- **Site sem escolha.** Vale a escolha do navegador, se houver uma. Sem nenhuma, é inserir.
- **Terminal.** Nunca envia, porque não dá para conferir o texto.
- **Lista de sugestões aberta,** como a de menções. Enter escolheria um item, então o Enuncy não envia. Uma lista que a página não identifica para leitores de tela não é reconhecida.
- **O que já estava no campo** vai junto, como iria se você apertasse a tecla.
- **O que o aviso garante.** Que a tecla foi enviada, não que a mensagem chegou. Confira no programa. Depois de enviar não há **Desfazer**, e um rascunho reaberto só oferece **Inserir de novo**.
- **Arquivo de escolhas.** A primeira escolha nova grava `profiles.json` na versão 2, com as anteriores. Uma versão antiga do Enuncy não entende esse arquivo, não o altera e usa **Inserir** em tudo.

Execute `ctest --preset win-x64-debug -L "^E8$" --no-tests=error --output-on-failure` e repita em Release. Espere 15 [cenários de E8](docs/plans/e0.md#resultado-de-e8) e 570 testes na suíte completa. Eles usam janelas, teclado simulado e área de transferência próprios.

### Comandos de voz (E9)

O botão com ondas no topo da janela, ao lado da estrela, liga oito comandos falados. Começa desligado, e assim o texto é exatamente o de antes. São **experimentais**. Tudo acontece no próprio programa, sem modelo e sem internet, no texto final de cada fala.

| Diga | Acontece |
| --- | --- |
| **nova linha**, **novo parágrafo** | Uma ou duas quebras de linha |
| **abre aspas**, **fecha aspas** | Aspas encostadas nas palavras certas |
| **novo item** | Uma linha que começa com `- ` |
| **apagar frase** | Sai a frase antes do cursor, ou o que estiver selecionado |
| **desfazer** | Volta o último passo |
| **selecionar tudo** | Seleciona o texto, e a próxima fala o substitui |

- **Faça uma pausa antes e depois.** O comando só vale separado do resto por ponto, ponto e vírgula, reticências ou quebra de linha na transcrição. "Comprei uma nova linha de produtos" continua texto. Entre vírgulas também continua, menos nas aspas: **abre** e **fecha** no mesmo ditado valem mesmo assim.
- **Pode errar.** Com voz sintética, 81% dos comandos foram reconhecidos, e 4% das falas comuns executaram algo, porque o motor pôs um ponto onde havia pergunta ou lista. A nota mostra o que aconteceu, e Ctrl+Z desfaz.
- **Os três últimos valem só sozinhos na fala.** "Quero desfazer" é texto. Se você editou o texto enquanto a fala era transcrita, eles também viram texto.
- **Para escrever a frase,** diga "literalmente" antes, como em "O nome do capítulo é literalmente nova linha". Basta uma pausa depois. A palavra sai, a frase fica escrita, e Desfazer devolve a palavra. Se a fala continua, como em "foi literalmente nova linha de produtos", nada muda. **Limite:** "ele literalmente abre aspas", dito como comentário e seguido de pausa, também perde a palavra, mas não executa nada.
- **Desfazer.** Cada comando é um passo. Ctrl+Z devolve as palavras ditas. A exceção é o **desfazer** falado: a volta dele é Ctrl+Y.
- **O aviso** mostra o que foi reconhecido e some em 7 segundos. No modo pequeno, ele sai logo embaixo da janela.
- **Nenhum comando confirma, insere ou envia.** Se você confirmar antes de o texto chegar e a fala apagar, desfizer ou selecionar algo, a confirmação cai, e você confere e confirma de novo.
- **Em terminal,** uma quebra de linha muda a ação para **Copiar**.

**Trocar as frases.** Use a página [Comandos de voz](#comandos-de-voz-e-destinos-nos-painéis-f7) dos painéis. Também dá para escrever `commands.json` em `%LOCALAPPDATA%\Enuncy` à mão e ligar os comandos de novo. O arquivo substitui a lista inteira, e uma ação pode ter várias frases:

~~~json
{"version":1,"commands":{"nova linha":"line","pula linha":"line","novo parágrafo":"paragraph","abre aspas":"open","fecha aspas":"close","novo item":"item","apagar frase":"erase","desfazer":"undo","selecionar tudo":"all"}}
~~~

Maiúscula, acento e espaço repetido não fazem diferença. Com uma frase vazia, repetida ou com pontuação, os comandos não ligam, e a janela diz o motivo. O Enuncy só escreve nesse arquivo quando você muda uma frase no painel, e nunca altera um que não entende.

Execute `ctest --preset win-x64-debug -L "^E9$" --no-tests=error --output-on-failure` e repita em Release. Espere nove [cenários de E9](docs/plans/e0.md#resultado-de-e9) e 570 testes na suíte completa.

### Entrega no núcleo (E1)

O [módulo de entrega](src/delivery.hpp) conduz uma [inserção](#inserir-no-programa-e5) do começo ao fim. Estes testes usam um destino falso.

- **Ordem fixa.** Validar o destino, escrever, conferir e, só se for pedido, validar de novo e enviar.
- **Três resultados.** Inserido, não conferido ou não inserido. Nada é tentado de novo sozinho.
- **Texto guardado.** Uma recusa devolve o rascunho como estava. Nos outros casos, ele pode ser reaberto e informa como terminou.

Execute `ctest --preset win-x64-debug -L "^E1$" --no-tests=error --output-on-failure` e repita em Release. Espere 11 [cenários de E1](docs/plans/e0.md#resultado-de-e1) e 570 testes na suíte completa.

### Prova nos programas reais (E2)

Uma [prova fora do produto](docs/plans/e0.md#resultado-de-e2) escreveu texto fictício nos programas que Rennan usa e conferiu se ele chegou. Ela definiu os caminhos usados na [inserção](#inserir-no-programa-e5). Em seis dos sete destinos deu para conferir. No OpenCode, o resultado será sempre **não conferido**.

Execute `ctest --preset win-x64-debug -L "^E2$" --no-tests=error --output-on-failure` e repita em Release. Espere seis cenários de E2 e 570 testes na suíte completa. Eles usam janelas e área de transferência próprias.

### Prova da janela dos painéis (F2)

Uma [prova fora do produto](docs/plans/f0.md#resultado-de-f2) desenhou a página mais difícil dos painéis, com 5.000 termos inventados, e mediu leitor de tela, teclado, tempo, escalas, custo e convivência com um ditado falso. A [janela do programa](#painéis-e-bandeja-f4) nasceu dela.

Execute `ctest --preset win-x64-debug -L "^F2$" --no-tests=error --output-on-failure` e repita em Release. Espere cinco cenários de F2 e 570 testes na suíte completa. Eles usam uma área de trabalho própria. Os tempos e o custo saem de `panel_tests.exe measure` e `panel_tests.exe cost shared`, fora do CTest.

### Preferências e abertura sem argumento (F3)

Sem argumento, o Enuncy abre o modo local com o que está em `%LOCALAPPDATA%\Enuncy\settings.json`. Atalhos, pausa obrigatória, tempo ocioso, suspensão e prévia continuam depois de fechar e abrir. A pasta do motor é escolhida nos [painéis](#painéis-e-bandeja-f4). Sem uma pasta escolhida, vale a que estiver em `motores`, ao lado do programa. O programa confere o hash de cada arquivo em segundo plano. Fora de Arquivos de Programas, isso [se repete a cada abertura](#montar-os-motores-h2).

Também dá para escrever no arquivo à mão, com o programa fechado. Use o caminho completo e barras normais, como `"engine":"D:/Motores/fala"`, e deixe `engineSeal` vazio. Para o revisor, faça o mesmo com `reviewer`.

- **Sem pasta aceita.** O programa abre, mostra um aviso do Windows e não liga o microfone. Ele não usa o motor fictício no lugar. Pasta de rede ou caminho relativo é recusado.
- **Revisão.** `review` aceita `"direct"`, `"rules"` ou `"model"`. A estrela da janela suspende e religa a escolha. Com `"direct"`, ela não tem o que ligar e leva aos painéis. Quem já usava a estrela antes de F4 continua com as **regras locais**, nunca com o modelo. Desligar no meio de uma revisão mantém o texto direto e libera o revisor.
- **Microfone.** `microphone` vazio usa o padrão do Windows. O valor é o identificador do Windows, escolhido nos [painéis](#áudio-e-atalhos-f5). `starting` só existe quando o jeito de iniciar não é **Um toque**, com `"hold"` ou `"double"`.
- **Desempenho.** `power` guarda o nome do [perfil](#aparência-sons-e-desempenho-f6), e `idleSeconds`, `preview`, `preload` e `keepReviewer` guardam os valores. Se eles não forem os do perfil, vale **Personalizado**. Os dois últimos só aparecem no arquivo fora do padrão.
- **Versões anteriores.** Arquivos das versões 1 e 2 são lidos sem perder valor. Na primeira mudança, o anterior fica em `settings.v2.json`. Um arquivo que o programa não entende não é alterado, e o que você mudar vale até fechar.
- **Argumentos.** `--local` e `--review` vencem as pastas guardadas só naquela execução.

Execute `ctest --preset win-x64-debug -L "^F3$" --no-tests=error --output-on-failure` e repita em Release. Espere nove [cenários de F3](docs/plans/f0.md#resultado-de-f3) e 570 testes na suíte completa. Eles usam pasta e chave do registro próprias, motor e microfone falsos.

### Painéis e bandeja (F4)

Abra o menu do ícone da bandeja e escolha **Painéis**. As doze páginas do [visual aprovado](docs/ux/README.md#painéis-bandeja-e-aprendizado-f1) já funcionam. Abrir os painéis não liga o microfone nem carrega modelo. Cada mudança é guardada na hora, sem botão de salvar.

- **Geral.** Pasta do motor de fala, com andamento e cancelamento da conferência, início com Windows e suspensão dos atalhos. Sem pasta aceita, o microfone não abre.
- **Transcrição e revisão.** O modo de revisão, a pasta do revisor, a prévia e a pausa obrigatória. O que mudar vale na próxima fala.
- **Três modos.** **Direto** deixa o texto como o motor devolveu. **Regras locais** faz três ajustes sem modelo. **Regras e modelo** acrescenta o Qwen3-4B, é **Experimental** e exige uma pasta aceita. Sem ela, ou sem memória livre, valem as regras locais, e a página diz por quê.
- **Estrela.** Suspende e religa o modo escolhido, sem trocá-lo. Os painéis mostram a mesma coisa. Em **Direto**, um clique explica e leva à página.
- **Menu da bandeja.** Mostra o estado e só o que vale agora. **Iniciar ditado** usa a janela em que você estava antes do menu. **Abrir editor vazio** não liga o microfone. **Carregar modelos** deixa a fala pronta, também sem microfone, e **Liberar modelos** devolve a memória sem interromper um ditado.
- **Ícone.** Fio parado, círculo vermelho gravando e traço cortado com os atalhos suspensos. O texto do ícone diz o mesmo.
- **Teclado.** **Tab** passa pelos controles, as setas trocam de página e de modo, **Espaço** muda uma chave e **Esc** fecha os painéis, sem cancelar um ditado aberto.

Execute `ctest --preset win-x64-debug -L "^F4$" --no-tests=error --output-on-failure` e repita em Release. Espere nove [cenários de F4](docs/plans/f0.md#resultado-de-f4) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Áudio e atalhos (F5)

A terceira página dos [painéis](#painéis-e-bandeja-f4) escolhe o microfone, as teclas e o jeito de iniciar um ditado.

- **Microfone.** A lista mostra os aparelhos ligados, sem abrir nenhum. A escolha vale a partir da próxima gravação.
- **Aparelho ausente.** Se o escolhido sumir, o microfone não abre. A janela do ditado e a página avisam, e a página oferece **Usar o padrão do Windows**. O Enuncy nunca troca sozinho.
- **Teste de nível.** Abre o microfone só no botão, por até 10 segundos, e guarda apenas o nível do momento. Fecha antes ao sair da página, fechar os painéis, bloquear a tela, suspender o computador ou iniciar um ditado.
- **Teclas.** Clique em uma tecla e aperte a nova. Valem os botões laterais do mouse, F1 a F24, e letra ou número com Ctrl + Shift ou Alt + Shift. **Esc** desiste. Uma tecla repetida, perigosa ou de outro programa é recusada com o motivo, e a anterior continua valendo. Com um ditado aberto, a troca vale no próximo.
- **Segurar para falar.** Grava enquanto a tecla de iniciar estiver presa. Um toque de menos de 0,3 s não deixa trecho. Com um ditado aberto, segurar a tecla de pausar faz o mesmo, e um toque nela continua só pausando ou retomando. Bloquear a tela, suspender ou perder o momento em que a tecla subiu também encerra a gravação.
- **Toque duplo.** Dois toques em até meio segundo iniciam. Só com tecla do teclado, porque no botão do mouse o primeiro toque já faria o navegador voltar de página.
- **Restaurar teclas padrão.** Volta as quatro teclas e o jeito de iniciar, com **Desfazer** por sete segundos. Funciona só com o teclado, mesmo com os atalhos desligados por conflito.

O Enuncy não instala gancho de teclado. As teclas são registradas no Windows, e fora de um ditado só a de iniciar está registrada.

Execute `ctest --preset win-x64-debug -L "^F5$" --no-tests=error --output-on-failure` e repita em Release. Espere nove [cenários de F5](docs/plans/f0.md#resultado-de-f5) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Aparência, sons e desempenho (F6)

Mais duas páginas dos [painéis](#painéis-e-bandeja-f4). Tudo vale na hora, sem mexer no texto do ditado aberto.

- **Janela.** Tema, opacidade de 50% a 100% com exemplo ao vivo e texto sempre legível, três larguras, animações e avisos de sucesso. Com o alto contraste do Windows, a janela fica sempre opaca. Animações desligadas no Windows continuam desligadas aqui.
- **Posição.** **Fixa** é onde você a deixou. **Perto do campo** pergunta ao programa em uso onde você vai escrever, ao abrir o ditado. **Perto do mouse** abre junto do ponteiro. A janela não cobre o campo quando há espaço ao lado, não sai da tela e não anda sozinha durante o ditado. Se o programa não responder logo, ou o campo for de senha, **Perto do campo** usa a posição fixa, no monitor desse programa. Só a posição do campo é perguntada, nunca o conteúdo.
- **Sons.** Todos desligados no começo. **Tocar sons** é a chave geral, e cada grupo tem a sua: Ditado, Janela, Avisos e Painéis. Cada som tem um botão para ouvir. **Pode falar** toca depois que o microfone já está recebendo, e, com ele aberto, só toca também o **Falta 1 minuto**. Quando dois acontecimentos caem juntos, toca só o mais importante. Tudo o que um som diz também está escrito na janela. Sem saída de som, o ditado segue igual.
- **Desempenho.** Cada perfil muda só quatro valores: carregar ao abrir, tempo parado até liberar, prévia e manter o revisor carregado. Mudar um deles passa para **Personalizado**. A página mostra a memória em uso e tem **Carregar modelos** e **Liberar agora**. A proteção de memória vale em todos os perfis.
- **Auxiliar pronto.** Fora do **Econômico**, o programa deixa a fala carregada para o próximo ditado até o tempo escolhido acabar.

Execute `ctest --preset win-x64-debug -L "^F6$" --no-tests=error --output-on-failure` e repita em Release. Espere 12 [cenários de F6](docs/plans/f0.md#resultado-de-f6) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos, e não tocam nada. Os 12 cenários dos [sons no programa inteiro](docs/plans/f0.md#resultado-de-f6b) têm o rótulo `F6B`.

### Comandos de voz e destinos nos painéis (F7)

Mais duas páginas dos [painéis](#painéis-e-bandeja-f4), para o que antes pedia mexer em arquivo ou passar por cada programa.

- **Comandos de voz.** Liga e desliga os [comandos](#comandos-de-voz-e9) e mostra as frases das oito ações. Cada ação pode ter várias. **+** cria uma, **×** remove, e **Restaurar frases padrão** devolve as do programa. As duas últimas têm **Desfazer** por sete segundos.
- **Recusas.** Uma frase vazia, repetida ou com pontuação não é gravada. O motivo aparece ao lado, e o que você escreveu continua no campo. Uma ação sem frase não age.
- **`commands.json`.** Só é criado ou alterado por uma mudança sua nessa página. Abrir, ligar, ditar e fechar não mexem nele. Se o Enuncy não entende o arquivo, a página diz isso, não o altera e fica sem edição até ele ser corrigido.
- **Destinos.** Lista os programas e sites com ação escolhida, e troca entre **Inserir**, **Copiar** e **Inserir e enviar**. No envio, Ctrl, Alt e Shift acompanham o Enter em qualquer junção. Remover volta a **Inserir**. Um site sem escolha volta a seguir a do navegador.
- **Enviar continua com as [cinco condições](#sites-e-envio-e8).** Escolher no painel não vale como ter visto a ação na janela do ditado. Para um navegador inteiro, ou onde o texto não pode ser conferido, o envio fica desligado e a linha diz por quê.
- **O que fica gravado.** As frases, e o nome e a ação de cada lugar. Nenhum texto, título ou endereço de página.

Execute `ctest --preset win-x64-debug -L "^F7$" --no-tests=error --output-on-failure` e repita em Release. Espere sete [cenários de F7](docs/plans/f0.md#resultado-de-f7) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Privacidade e histórico (F8)

As duas páginas que decidem o que fica no disco. **Tudo começa desligado**, e só um clique seu liga.

| Chave | O que grava | Até quando |
| --- | --- | --- |
| Histórico | O texto de cada ditado confirmado, a hora e o nome do programa | 7, 30 ou 90 dias, ou até você apagar. Começa em 30 |
| Rascunhos | O texto dos rascunhos abertos, para continuar depois de sair | Confirmar, descartar ou 7 dias sem mudar |
| Recuperação | O texto do ditado em curso, para voltar após uma queda | O ditado terminar |
| Estatísticas, desde [G3](#guardar-as-estatísticas-g3) | Só números e datas, em um arquivo legível | Você apagar. O resumo por semana pode sair em 12 meses |

- **Nunca gravados.** Áudio, texto original do motor, título de janela, endereço de página, conteúdo de outros programas e qualquer ditado feito em campo de senha. Se o Enuncy não consegue saber que campo é, também não grava. É o caso de um programa aberto como administrador ou que não responde.
- **Cifra.** Os arquivos são cifrados pela sua conta do Windows. Ela protege contra outra conta e contra o disco copiado, não contra um programa aberto na sua conta. Não há senha para lembrar nem como recuperar os arquivos fora dessa conta.
- **Histórico.** Busca no texto e no nome do programa, sem diferenciar maiúsculas e acentos. **Copiar**, **Reabrir** e **Apagar** em cada ditado. Reabrir cria um rascunho novo e não insere nem envia nada.
- **Ao abrir o programa.** Os rascunhos e o ditado interrompido voltam à lista de rascunhos. Nada é confirmado, inserido ou enviado sozinho, e o microfone não abre.
- **Desligar.** Se já existe algo guardado, a página pergunta entre **Apagar agora** e **Manter guardado**. Um prazo menor, que deixaria ditados de fora, também pergunta antes.
- **Apagar.** Um ditado sai com um clique. **Apagar o dia** pede ✓ ou ×. Nos dois, **Desfazer** vale por 7 segundos, e só depois o texto sai do disco. Sair da página, fechar a janela, apagar outro ou sair do programa encerra esse prazo. Se o programa cair antes, o ditado volta para a lista. **Privacidade** apaga um tipo na linha dele, ou tudo na primeira linha da página, na hora, com as cópias temporárias. Um arquivo em uso por outro programa é dito na página, com **Tentar de novo**. Apagar não garante a remoção física em um SSD nem em cópias de segurança.
- **Arquivos.** Ficam em `historico`, `rascunhos` e `recuperacao`, na pasta de `settings.json`. `prazos` conta os dias, sem texto. Um arquivo que não abre nesta conta continua como está, até você pedir para apagar. A página lista todos os arquivos do Enuncy, com função e tamanho.

Execute `ctest --preset win-x64-debug -L "^F8$" --no-tests=error --output-on-failure` e repita em Release. Espere 15 [cenários de F8](docs/plans/f0.md#resultado-de-f8) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Dicionário (F9)

Ensina ao Enuncy os nomes e as siglas que o motor de fala costuma errar. A página **Dicionário** fica nos [painéis](#painéis-e-bandeja-f4).

- **Termos e variantes.** Cada termo tem a grafia certa e até 10 variantes, que são o que o motor escreve no lugar. Com o termo **Kauê** e a variante "Cauê", "falei com o Cauê" sai como "falei com o Kauê". Acento e maiúscula saem como você escrever. Cabem 5.000 termos, de até 64 letras.
- **O que nunca muda.** Só palavras inteiras são trocadas, e só na fala que acabou de chegar. Ficam como estão: o que você digitou, parte de outra palavra, endereços, caminhos, o que está entre aspas e o que você mandou escrever com "literalmente". Se você confirmou antes de o texto chegar, nada é trocado, porque você não viu a troca.
- **Sempre marcado e com volta.** A palavra trocada recebe o sublinhado azul das regras locais. Um clique mostra a original e oferece a volta. O revisor não mexe em termo do dicionário.
- **Um programa só.** **Vale em** limita um termo a um programa. A lista traz os programas dos seus destinos, os que outros termos usam e os que receberam um ditado desde que o Enuncy abriu. A mesma variante não pode ser de dois termos que valem no mesmo lugar.
- **Pausar e remover.** Um termo pausado fica riscado e não troca nada. **Remover** e **Limpar tudo** valem com um clique e têm **Desfazer** por sete segundos.
- **`dictionary.json`.** Fica na pasta de `settings.json`, com os termos, as variantes, o programa e quantas vezes cada termo foi usado. Você pode ler e escrever à mão, e **ele não é cifrado**. O Enuncy lê o arquivo de novo antes de cada mudança e, se não o entende, não o altera nem troca palavras. **Apagar tudo**, em Privacidade, também limpa o dicionário.

Ele também pode [aprender com as suas correções](#aprender-com-as-correções-f10).

Execute `ctest --preset win-x64-debug -L "^F9$" --no-tests=error --output-on-failure` e repita em Release. Espere 12 [cenários de F9](docs/plans/f0.md#resultado-de-f9) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Aprender com as correções (F10)

Começa **desligado**. A chave **Aprendizado** fica em **Privacidade**, e a página **Dicionário** diz se está ligada. Desligado, nada é observado, contado ou gravado.

- **Nomes entram na primeira vez.** Se o motor escreveu "Cauê" e você corrigiu para "Kauê" antes de confirmar, o termo entra no dicionário. Uma nota aparece logo abaixo do aviso da entrega, com **Desfazer**, e a página diz **Aprendido em** e a data.
- **Palavras comuns nunca entram sozinhas.** Depois da segunda correção igual, o Enuncy pergunta uma vez: **Sempre trocar "mas" por "mais"?**
- **O que não ensina.** O que você ditou de novo, colou inteiro ou escreveu do zero, números, datas, valores e negações, um ditado cancelado e um campo de senha.
- **Desfazer.** Vale na nota e no menu da bandeja. O mesmo par não volta sozinho.
- **Restaurar duas vezes** a mesma troca do dicionário pausa aquela variante, com **Voltar a trocar**.
- **`correcoes`.** Guarda só os pares de palavras, sem a frase, cifrados pela sua conta do Windows. O que foi contado some em 30 dias. O que você recusou fica, para o Enuncy não perguntar de novo. **Apagar**, em **Aprendizado**, tira os nomes aprendidos e esse arquivo, e deixa os termos que você escreveu.

Execute `ctest --preset win-x64-debug -L "^F10$" --no-tests=error --output-on-failure` e repita em Release. Espere 18 [cenários de F10](docs/plans/f0.md#resultado-de-f10) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Importar e exportar (F12)

Leva as suas escolhas para outro computador em um arquivo só. A página fica no fim da lista dos [painéis](#painéis-e-bandeja-f4).

- **O que vai.** Preferências, comandos de voz, destinos e dicionário, cada um com a sua chave. O arquivo **não é cifrado**: quem o abrir lê os termos e os nomes de programas e sites.
- **O que nunca vai.** Pastas dos motores, microfone, posição da janela, prazo do histórico, ditados, rascunhos e a contagem de correções.
- **Prévia.** Ao escolher um arquivo, a página mostra o que entra, o que muda e o que conflita. Nada muda até você confirmar. **Juntar** soma o que falta e, em um conflito, mantém o que é seu. **Substituir** põe os itens do arquivo no lugar dos seus.
- **O que um arquivo nunca liga.** Envio automático, revisor, comandos de voz, histórico, rascunhos, recuperação, aprendizado e início com o Windows. Um destino que enviava entra com **Inserir**. A página diz o que ficou desligado.
- **Tudo ou nada.** Um arquivo incompleto, alterado, de versão mais nova ou com mais de 5 MB é recusado inteiro. Se o disco recusar uma gravação, todos os arquivos voltam. Se o programa cair no meio, a próxima abertura devolve todos, com a cópia `importacao`, que só existe enquanto a importação não termina.
- **Quando vale.** Na próxima fala. O texto de um ditado aberto não muda.
- **Histórico em texto.** **Ver Histórico** abre a página dele. Lá, **Salvar como texto** grava os ditados guardados em um arquivo legível, depois de uma pergunta. O histórico cifrado continua no lugar.

Execute `ctest --preset win-x64-debug -L "^F12$" --no-tests=error --output-on-failure` e repita em Release. Espere 13 [cenários de F12](docs/plans/f0.md#resultado-de-f12) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Guardar as estatísticas (G3)

A chave **Estatísticas** fica em **Privacidade** e começa **desligada**. Desligada, nada é medido, contado ou gravado, e o arquivo não existe. Os números aparecem na [página Estatísticas](#página-estatísticas-g4).

- **O que conta.** Só o que veio da fala e ficou no texto que você confirmou, mesmo corrigido. Digitar não conta, e desfazer a inserção tira. Ligada no meio de um ditado, vale a partir do próximo. Um ditado em campo de senha não soma.
- **O que fica no disco.** `statistics.json`, na pasta de `settings.json`, só com números e datas. **Ele não é cifrado**, e quem usa a sua conta pode ver quanto e em que horas você ditou. As horas ficam até o dia virar, os dias por oito semanas, e o resumo de cada semana até você apagar ou por 12 meses. O total e os recordes ficam até você apagar.
- **Apagar.** Na linha dela ou em **Apagar tudo**. A chave continua como estava, e a conta recomeça no próximo ditado.
- **Arquivo que não se entende.** Não é alterado, a contagem para, e a página diz. Corrigido à mão, ele volta a valer quando você abre os painéis.
- **Se o disco recusar.** A entrega do texto não espera. O número vale na tela, a página avisa, e o Enuncy tenta de novo.
- **Outro computador.** Importar e exportar não leva os números e nunca liga a chave.

Execute `ctest --preset win-x64-debug -L "^G3$" --no-tests=error --output-on-failure` e repita em Release. Espere 12 [cenários de G3](docs/plans/g0.md#resultado-de-g3) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, motor e microfone falsos.

### Página Estatísticas (G4)

Abra **Painéis** e escolha **Estatísticas**, logo depois de **Histórico**. Desligada, a página explica o que ficaria guardado e tem **Ligar estatísticas** e **Ver Privacidade**. Ligada, ela muda a cada ditado confirmado, sem sair do lugar onde você está.

- **Hoje, Semana e Total.** Palavras, tempo falando, palavras por minuto, ditados e termos aprendidos. Passe o mouse em uma barra, ou use as setas, para ver o período e o número.
- **O desenho do Total.** Uma barra por dia até oito semanas, por semana até 53, e por grupos de semanas depois. A soma das barras pode ser menor que o total, porque os dias e as semanas saem no prazo, e o total fica.
- **Um ano em detalhe.** Com mais de um ano de uso, **Total** mostra a lista de anos. Escolha um nela, ou clique no nome dele embaixo do desenho, para ver só aquele ano, com uma barra por semana. **Todos os anos** volta.
- **Recordes.** Com a data de cada um.
- **Marcos e conquistas.** A página mostra o último marco e quanto falta para o próximo. **Ver conquistas** abre as 18, com ícone e data das que já vieram. **Voltar** ou Esc retorna.
- **Arquivo que não se entende.** **Abrir a pasta**, **Ler de novo** e **Apagar e recomeçar**, que pergunta antes. **Apagar tudo** fica só em **Privacidade**.
- **Se o disco recusar.** **Tentar de novo**. Os números valem até o Enuncy fechar.

A página só lê o que já foi contado. Abrir não liga o microfone, e fechada ela não deixa nada rodando.

Execute `ctest --preset win-x64-debug -L "^G4$" --no-tests=error --output-on-failure` e repita em Release. Espere dez [cenários de G4](docs/plans/g0.md#resultado-de-g4) e 570 testes na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, números inventados, motor e microfone falsos.

### Teste de digitação e tempo poupado (G5)

Em **Estatísticas**, **Fazer o teste** mostra um texto curto para copiar por um minuto. O tempo começa na primeira tecla. É opcional, e sem ele a página não fala em tempo poupado.

- **A conta.** Palavras certas por minuto. Acento, ponto e vírgula contam. Maiúscula, não. Uma palavra pulada ou repetida não estraga as seguintes. Quem termina antes é medido pelo tempo que usou.
- **O que não vale.** Colar, e menos de dez palavras certas. Nesse caso nada é guardado, e o resultado anterior continua.
- **O que fica no disco.** Só a última velocidade e a data, em `statistics.json`. **O que você digitar não é guardado** e some no fim. O teste usa só o campo da página, não vigia o teclado e não abre o microfone.
- **Cancelar.** Esc, **Cancelar**, trocar de página, fechar a janela ou começar um ditado.
- **Tempo poupado.** O tempo que levaria para digitar as mesmas palavras, menos o tempo dos seus ditados, do início até confirmar. **É uma estimativa.** Sem ganho, a página diz **Ainda sem tempo poupado**.
- **Refazer.** Troca o texto. Vale o último teste, e a estimativa inteira muda com ele.

Execute `ctest --preset win-x64-debug -L "^G5$" --no-tests=error --output-on-failure` e repita em Release. Espere 16 testes, sete deles [novos em G5](docs/plans/g0.md#resultado-de-g5), e 589 na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, textos e números inventados, motor e microfone falsos.

### Avisos e som de conquista (G6)

Com as estatísticas ligadas, uma nota embaixo da janela de ditado conta quando você alcança um marco, um recorde do dia ou uma primeira vez. Ela vem meio segundo depois do resultado e some sozinha.

- **Quantos.** Um por ditado e três por dia, também depois de fechar e abrir. Os outros só aparecem na página.
- **Quando não vem.** Nunca abre uma janela parada, nem aparece com o microfone aberto ou com os painéis abertos. Se você começar outro ditado antes, ela não volta.
- **Com uma palavra aprendida** no mesmo ditado, são duas notas, a do dicionário com **Desfazer** e a da conquista, e um som só.
- **Desfazer a inserção** tira o marco da conta. Alcançar de novo não repete a nota enquanto o Enuncy estiver aberto.
- **Desligar.** **Avisar conquistas**, no fim da página **Estatísticas**. Com **Avisos de sucesso** desligado em **Aparência e sons**, a nota também não aparece, e só o leitor de tela a diz.
- **O som** faz parte do grupo **Avisos** e começa desligado, como os outros. O botão **Conquista**, em **Aparência e sons**, toca o exemplo.

Execute `ctest --preset win-x64-debug -L "^G6$" --no-tests=error --output-on-failure` e repita em Release. Espere 21 testes, sete deles [novos em G6](docs/plans/g0.md#resultado-de-g6), e 589 na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, números inventados, motor, microfone e saída de som falsos.

### Movimento e janela pequena (G6B)

A janela do ditado começa pequena e se abre quando você pausa. Quem insere direto com o Mouse 5 só vê a pequena.

- **Desfazer nela.** Depois de inserir, o botão de confirmar vira **Desfazer**, com uma seta para trás. Se não deu para conferir a entrega, o mesmo botão é **Reabrir**. Nos dois, o texto volta em uma janela aberta. Um segundo clique logo depois de confirmar ou de desfazer não vale.
- **Abrir.** Pausar mostra o texto, e a janela fica grande até aquele ditado terminar, também se você voltar a falar. Se você a encolher à mão, ela não se abre de novo sozinha naquele ditado, a não ser no limite de dez minutos.
- **Escolher.** Em **Painéis**, **Aparência e sons**, **Ao começar a ditar**: **Pequena, e abre ao pausar**, que é o padrão, ou **Do jeito que ficou**, que abre no último tamanho escolhido à mão. Quando a janela se abre sozinha, esse tamanho não muda.
- **Nove minutos.** Cada trecho gravado vai até dez minutos. Aos nove, aparece **Falta 1 minuto**, embaixo da janela pequena ou do texto. Pausar e retomar recomeça a conta.
- **Dez minutos.** A gravação para, e a janela se abre com o que você falou e o cartão **A gravação parou**, que sai com **Entendi**.
- **Movimentos.** A troca de tamanho, o ano nas estatísticas, as listas, as chaves e o tema mudam com transições de até 0,6 segundo. Nada espera por elas: cliques e teclas valem desde o início. Com as animações desligadas, no Windows ou em **Aparência e sons**, tudo vai direto ao fim.
- **Sons novos.** Falta 1 minuto, apagar um item, desfazer nos painéis, ação que não é possível, fim do teste de digitação e fim de algo demorado, como conferir a pasta de um motor. Eles seguem as chaves dos grupos e começam desligados.

Execute `ctest --preset win-x64-debug -L "^G6B$" --no-tests=error --output-on-failure` e repita em Release. Espere 23 testes, 13 deles [novos em G6B](docs/plans/g6b.md#etapa), e 589 na suíte completa. Eles usam área de trabalho, pasta e chave do registro próprias, números inventados, motor, microfone e saída de som falsos.

### Montar o pacote do programa (H1)

No terminal x64, depois de `cmake --preset win-x64-release`:

~~~bat
cmake --build --preset win-x64-release --target pacote
~~~

O comando compila o que faltar, monta `out\build\win-x64-release\pacote\Enuncy` do zero e confere o resultado. São dez arquivos: `enuncy.exe`, `enuncy_whisper.exe`, `enuncy_llama.exe`, cinco bibliotecas do Visual C++, a licença e os [avisos de terceiros](AVISOS.txt). Ao lado da pasta fica `SHA256.txt`. Em Debug o comando recusa, porque as bibliotecas de Debug não podem ser distribuídas.

Os motores e os modelos não vão na pasta. A origem, a licença e o SHA-256 de cada arquivo estão no [inventário](docs/benchmarks/licencas.md#h1--uma-linha-por-arquivo). A versão fica na linha `project` do [CMakeLists.txt](CMakeLists.txt) e aparece nas propriedades dos três executáveis.

Execute `ctest --preset win-x64-debug -L "^H1$" --no-tests=error --output-on-failure` e repita em Release. Espere sete testes H1 e 589 na suíte completa. Para conferir também os motores deste computador, sem carregar nenhum, use `package_tests.exe engines <pasta da fala> <pasta do revisor>`. Veja o [resultado de H1](docs/plans/h0.md#resultado-de-h1).

### Montar os motores (H2)

O [script](scripts/motores/montar.ps1) monta a pasta `motores`, com `fala` e, se você pedir, `revisor`, e confere o SHA-256 de cada arquivo. Ele aceita os arquivos soltos ou nos pacotes oficiais, de uma ou mais pastas, e nunca muda a origem. Para montar os dois motores:

~~~powershell
powershell -ExecutionPolicy Bypass -File scripts\motores\montar.ps1 -Destino D:\motores -Origem "D:\baixados\fala;D:\baixados\revisor" -Revisor
~~~

- **Sem `-Revisor`**, monta só o Whisper. O Qwen é opcional.
- **Baixar é um pedido explícito.** Com `-Baixar <pasta>`, o script busca o que faltar nas [origens oficiais](scripts/motores/arquivos.json). O programa nunca chama o script nem acessa a internet.
- **`-Conferir`** só confere uma pasta pronta. Arquivo cortado, trocado, a mais ou atalho para outro lugar é recusado, com o nome dele.
- **Licenças.** Os textos ficam em `motores\licencas`, fora das duas pastas, que somam 20 arquivos.
- **Espaço.** Os dois motores ocupam 6,8 GB. Só o Whisper, 2,9 GB.

Com a pasta `motores` ao lado de `enuncy.exe`, o programa acha os motores sozinho. Uma pasta que você já escolheu nos painéis continua valendo.

**Proteção contra troca.** Em uma pasta que a sua conta pode mudar, o programa confere tudo a cada abertura, em segundo plano, e segura os arquivos até fechar. Enquanto isso, o Windows recusa mudar, renomear ou apagar qualquer um deles. Em Arquivos de Programas, onde só um administrador escreve, bastam a primeira conferência e, depois, tamanho e data. Com os argumentos `--local` e `--review`, usados em bancada, o programa olha só nomes e tamanhos. A proteção não vale contra quem já é administrador do computador.

Execute `ctest --preset win-x64-debug -L "^H2$" --no-tests=error --output-on-failure` e repita em Release. Espere 19 testes H2 e 589 na suíte completa. Eles usam arquivos falsos e não baixam nada. Para medir a conferência com os seus arquivos, use `motors_tests.exe time <pasta da fala> <pasta do revisor>`. Veja o [resultado de H2](docs/plans/h0.md#resultado-de-h2).

### Montar o instalador (H3)

O instalador é um arquivo só, em português, feito com o [Inno Setup](https://jrsoftware.org/isinfo.php) 7.1.1. Quem instala o Enuncy não precisa dele, só quem monta. Prepare uma vez, em uma pasta só dele, sem administrador:

~~~powershell
powershell -ExecutionPolicy Bypass -File scripts\instalador\inno.ps1 -Destino D:\inno -Baixar
~~~

O [script](scripts/instalador/inno.ps1) confere o tamanho, o SHA-256 e a assinatura do arquivo oficial. Depois, no terminal x64:

~~~bat
set ENUNCY_INNO=D:\inno
cmake --preset win-x64-release
cmake --build --preset win-x64-release --target instalador
~~~

O resultado é `out\build\win-x64-release\instalador\Enuncy-1.0.0-instalador.exe`, com o SHA-256 ao lado. Ele instala em Arquivos de Programas, com uma permissão de administrador, e nem ele nem o programa acessam a internet.

- **Motores.** Com a pasta `motores` ao lado do instalador, os que estiverem nela vão junto, conferidos enquanto são copiados. Sem o motor de fala, o fim da instalação diz o que falta.
- **Atualizar.** Abra o instalador novo por cima. Os seus dados não são tocados, uma versão mais velha é recusada, e motores que já estão certos não são copiados de novo.
- **Programa aberto.** Sem texto nem página aberta, o Enuncy fecha sozinho. Com um texto, a atualização espera você terminar.
- **Interrupção.** Se faltar energia ou espaço, abra o instalador de novo.
- **Remover.** Pela lista de aplicativos do Windows. Ele pergunta o que fazer com os seus dados, com **Manter** já marcado. **Apagar** tira só os arquivos que o Enuncy conhece, da conta que está usando o computador.

Execute `ctest --preset win-x64-debug -L "^H3$" --no-tests=error --output-on-failure` e repita em Release. Espere 18 testes H3 e 589 na suíte completa. Eles usam o instalador com programa e motores inventados, em pastas próprias e sem administrador. Sem `ENUNCY_INNO`, 17 deles ficam de fora. Veja o [resultado de H3](docs/plans/h0.md#resultado-de-h3).

### Narrador com outro programa na frente (H4)

Com outro programa na frente, o Narrador diz o resultado do ditado, inclusive **Não conferido**, e o que impede ditar ou inserir. O aviso começa com a palavra **Alerta**, sai uma vez, não lê o texto ditado e não tira o foco. Com o microfone aberto, nenhum alerta sai, para a voz não entrar no ditado. Com o Enuncy na frente, os avisos são os de antes. Só o Narrador foi testado.

Execute `ctest --preset win-x64-debug -L "^H4$" --no-tests=error --output-on-failure` e repita em Release. Espere 1 teste H4 e 589 na suíte completa. Veja o [resultado de H4](docs/plans/h0.md#resultado-de-h4).

### CI nativo no Windows

Os testes são divididos em dois grupos, cada um com jobs de Debug e Release. Por decisão de Rennan de 27/12/2026, só o primeiro barra a PR:

- **Compilação e lógica:** o [workflow nativo](.github/workflows/native.yml) compila tudo e roda os testes que não dependem da máquina. Roda na PR. Não repete na `main`, porque a proteção exige a PR atualizada, e o código que entra é o mesmo que foi testado.
- **Janelas e prazos:** o [outro workflow](.github/workflows/windows.yml) roda os testes que abrem janelas, iniciam auxiliares ou esperam por tempo real. Roda na PR e depois na `main`. Uma falha aparece em vermelho e precisa ser investigada, mas não segura a entrega.

O segundo grupo tem o rótulo `janela`, posto pelo nome do teste no fim do [CMakeLists.txt](CMakeLists.txt). Um teste novo barra a PR, a não ser que entre nessa lista. No computador, a suíte completa continua com os dois grupos. Cada job registra a imagem e as versões das ferramentas do runner.

O limite de cada job é de 25 minutos, porque a mesma compilação já levou de três a dez minutos nos computadores do GitHub. Um teste travado cai antes, pelo prazo próprio dele no [CMakeLists.txt](CMakeLists.txt). Os arquivos usados por vários executáveis são compilados uma vez só, e o CTest começa pelos testes demorados e pelos que dividem a área de transferência.

Quando a janela dos painéis não responde, o teste imprime onde a thread dela está parada.

Um teste que só passa em um computador rápido falha no CI de vez em quando. Para achar esses casos antes da PR, execute `python scripts/slow_tests.py` na raiz, no terminal x64. Ele [copia o código](scripts/slow_tests.py) para `out/build/slow`, põe paradas curtas ao abrir e fechar o microfone falso, ao iniciar, contar e encerrar auxiliares, ao mudar o título, ao abrir os painéis, ao gravar as preferências e os números das estatísticas e ao importar, e roda os testes uma vez com cada parada. Aceita argumentos do CTest, como `-L "^F5$"`.

A `main` exige três verificações: `Docs and skills` e as duas de **Compilação e lógica**, em Debug e Release. Na [validação de B2](https://github.com/Rennan-aex/Enuncy/actions/runs/50892672100), os dois presets aprovaram os três testes daquela época e reprovaram separadamente erro de compilação, teste com falha e suíte vazia.

## Um ditado do começo ao fim

1. Posicione o cursor no destino e pressione **Ctrl + Mouse 4**. O Enuncy memoriza a janela e o campo, abre o editor e começa a capturar imediatamente, inclusive enquanto carrega os modelos.
2. Espere **Gravando** e fale normalmente. Uma prévia aparece aos poucos, só para acompanhar.
3. **Mouse 4** pausa a captura, e o trecho inteiro é transcrito. Se a revisão estiver ligada, ela vem depois, sem prender a edição. Edite sem limite de tempo. Pressione novamente para ditar onde estiver o cursor ou substituir a seleção.
4. **Mouse 5** confirma a versão editada. Durante a gravação, também permite terminar e confirmar de uma vez. Durante a revisão, vale o texto que está na tela, e uma sugestão que chegar depois é descartada. É possível exigir pausa antes da confirmação.
5. O Enuncy valida o destino, aplica o perfil e volta à bandeja. **Esc** cancela a operação, inclusive uma confirmação pendente, e o último ditado pode ser reaberto. Se o destino mudou ou a inserção falhou, o texto continua recuperável e o programa não envia nada automaticamente.

Com o editor fechado, os botões laterais mantêm a navegação normal. Somente os eventos dos atalhos ativos são interceptados. Abrir o painel pela bandeja não liga o microfone.

### O que a revisão pode mudar

O padrão é a transcrição direta. As [regras locais](#regras-locais-e-destaques-d7) e o [revisor com o Qwen](#revisor-real-opcional-d8), experimental, são escolhas da pessoa. A [avaliação da A4](docs/benchmarks/a4.md) não mostrou ganho consistente. Depois, o [filtro foi refeito](docs/plans/r0.md) e acertou 50 de 60 ditados com erro na última prova, com um erro grave. O exemplo abaixo é o objetivo, não uma garantia.

> **Falado** — Eu tava pensando, é... marca uma reunião pra terça às três, não, pera, quarta às quatro da tarde.
>
> **Corrigido** — Eu estava pensando em marcar uma reunião para quarta às 16h.

O objetivo da revisão é corrigir português, pontuação e parágrafos, remover hesitações e reconhecer retificações. Deve preservar tom, negações, números, nomes e termos técnicos. Uma instrução ditada é conteúdo para transcrever. O revisor nunca deve executá-la, respondê-la, resumir ou acrescentar fatos.

Mantenha separadas a transcrição original, a revisão e a versão editável. Uma revisão atrasada não pode sobrescrever uma edição manual. Comparação, copiar, selecionar tudo, desfazer e refazer já existem. Revisar de novo a pedido e organizar em formato de prompt são ideias, sem etapa.

### Conferir e restaurar uma correção

No editor, uma reformulação importante fica sublinhada em azul. Uma mudança que mereça atenção especial, como uma retificação de horário, recebe um sublinhado ondulado laranja e uma indicação textual de risco. Mesmo uma palavra curta pode inverter o sentido. Ajustes simples de espaço e pontuação ficam sem destaque.

Passe o mouse sobre o trecho ou use o teclado para consultar o original e restaurar só aquele trecho. As [regras locais](#regras-locais-e-destaques-d7) já funcionam assim. É possível desfazer a restauração. Se você editar um trecho, sua versão prevalece. Ao confirmar o envio, o editor mantém as demais sugestões sem pedir aprovação uma a uma. Passar o mouse, perder o foco ou esperar não envia nada.

O destaque complementa as proteções contra alterações de fatos e respostas a instruções ditadas. O envio sem conferir um trecho é apenas um sinal fraco de preferência. Por si só, não ensina uma correção permanente. O [aprendizado](#aprender-com-as-correções-f10) existe desde F10 e só olha o que você corrige.

## Editor e destinos

Tudo desta lista já existe no programa: a [janela](#janela-do-editor-d4), a [edição e a cópia](#editar-retomar-e-copiar-d5), os [rascunhos](#rascunhos-confirmar-e-reabrir-d6), a [inserção](#inserir-no-programa-e5), o [desfazer](#desfazer-e-trocar-de-destino-e6), a [escolha por programa](#inserir-ou-copiar-por-programa-e7) e os [sites e o envio](#sites-e-envio-e8). O envio automático ainda não foi usado em uma conversa real.

- Janela compacta, clara ou escura, translúcida, com desfoque e crescimento limitado. Arrastável e redimensionável mesmo gravando, sem tomar o foco até a edição. Lembrar tamanho e posição entre sessões, ajustando para monitores disponíveis e escala de tela.
- Mostrar estado, duração, nível do áudio, texto, destino e ação antes de confirmar. Permitir somente indicador, prévia progressiva ou correção ao pausar. Nenhuma barra permanente.
- Vários rascunhos independentes com destino próprio, recuperação do último ditado e histórico local opcional. Desfazer a última inserção externa apenas se for possível confirmar que o texto ainda é o mesmo.
- Perfis por aplicativo e site. Por padrão, apenas inserir. Permitir copiar, inserir e enviar com Enter ou usar uma combinação personalizada. Por exemplo, configurar envio no Codex e somente inserção no Keep. Sem identificação confiável da aba, evitar envio. Nunca simular Enter se a inserção não foi verificada. Preservar a área de transferência.
- Tratar silêncio, cancelamentos e confirmações repetidas sem inserir texto inventado, enviar mensagens vazias ou duplicar conteúdo.

## Personalização sem editar código

As [doze páginas e o menu da bandeja](#painéis-e-bandeja-f4) já existem, com o [visual aprovado](docs/ux/README.md#painéis-bandeja-e-aprendizado-f1). A tabela abaixo é a lista completa que se queria. A [matriz de F13](docs/plans/f0.md#resultado-de-f13) diz, linha por linha, o que existe e o que ficou de fora: teclas por programa, idioma automático, escolha de modelo, intensidade, instruções, gírias, números, estilo por destino e uso sem placa de vídeo.

| Painel | Controles previstos |
| --- | --- |
| Geral e bandeja | Iniciar com Windows, abrir editor vazio, iniciar ditado, acessar rascunhos e painéis, suspender atalhos, carregar ou liberar modelos, sair |
| Áudio e atalhos | Microfone, nível, tecla única, combinações, botões do mouse, segurar, alternar, duplo toque, atalhos por perfil e conflitos |
| Transcrição e revisão | Idioma fixo ou automático, modelos, modos direto, seletivo e completo, intensidade, instruções, gírias, números, termos técnicos, estilo por destino |
| Comandos de voz | Frases configuráveis para linha, parágrafo, aspas, listas, apagar frase, desfazer e selecionar tudo. Permitir ditar as mesmas frases literalmente |
| Aparência | Tema, opacidade, tamanho, posição fixa ou próxima ao mouse ou campo, animações, sons, prévia e notificações |
| Desempenho | CPU ou GPU, perfis econômico, equilibrado e personalizado, limites, consumo, pré-carregamento e tempo ocioso |
| Privacidade | Controles separados de histórico, rascunhos, recuperação, aprendizado e estatísticas. Exclusão local e retenção configurável |

### Dicionário adaptativo

Já existe, com o [dicionário](#dicionário-f9) e o [aprendizado](#aprender-com-as-correções-f10). Aprender com o texto já inserido em outro programa ficou de fora.

Ao corrigir “Renan” para “Rennan”, o editor pode aprender a grafia e mostrar **Rennan adicionado ao dicionário · Desfazer**. Não transformar “amanhã” em “segunda-feira” só porque o usuário mudou de ideia. Exigir repetição ou confirmação quando houver ambiguidade. Usar o vocabulário no texto transcrito e na revisão, sem retreinar modelos. Mandá-lo também ao motor de fala foi [medido e reprovado](docs/plans/f0.md#resultado-de-f11).

Aprendizado externo opcional, limitado ao trecho recém-inserido, por tempo curto e apenas em campos compatíveis. Excluir campos sensíveis e nunca registrar digitação geral. Permitir busca, frequência, edição, remoção, pausa, confirmação, variantes de pronúncia, maiúsculas, regras por aplicativo, importação, exportação e limpeza.

### Estatísticas e conquistas

O programa [conta e guarda](#guardar-as-estatísticas-g3) os números, com a chave desligada no começo, e a [página](#página-estatísticas-g4) os mostra. O [teste de digitação](#teste-de-digitação-e-tempo-poupado-g5) estima o tempo poupado, e os [avisos](#avisos-e-som-de-conquista-g6) contam cada conquista. A [contagem](docs/plans/g0.md#resultado-de-g2) fica no núcleo. Execute `ctest --preset win-x64-debug -L "^G2$" --no-tests=error --output-on-failure` e repita em Release. Espere sete testes de G2 e 589 na suíte completa. O [visual](docs/ux/README.md#estatísticas-e-conquistas-g1) e o som de conquista já foram aprovados. O plano diz [o que conta](docs/plans/g0.md#o-que-conta), [o que fica no disco](docs/plans/g0.md#o-que-fica-no-disco) e [quando um aviso aparece](docs/plans/g0.md#marcos-recordes-e-avisos).

Contar palavras confirmadas uma vez, sem contar prévias nem reenvios. Mostrar dia, semana, total, atividade, tempo falando, palavras por minuto, ditados, termos aprendidos e recordes. Manter agregados mesmo com o histórico textual desligado, se autorizado.

O teste opcional de digitação estima o tempo poupado pela diferença entre o tempo de digitação manual das palavras ditadas e o tempo real de fala, espera e edição. Identificar estimativas e equivalências como aproximadas.

- Marcos de 50, 100, 250, 500, 750, 1.000, 2.500, 5.000, 10.000, 25.000, 50.000, 100.000 e 1 milhão de palavras. Exemplo discreto no editor aberto — “750 palavras hoje · cerca de um artigo de jornal”.
- Primeiro ditado, primeiro dia com mil palavras, maior ditado, maior velocidade, recorde diário, sete dias seguidos, primeira hora economizada, cem palavras aprendidas e primeiro milhão. Notificações opcionais, sem abrir janelas em repouso.

## Desempenho e arquitetura proposta

A [decisão da A6](docs/decisions/a6.md) definiu a arquitetura, que é a do programa de hoje. A transcrição direta é entregue para a pessoa conferir. O aplicativo principal guarda o rascunho e prioriza a fala. A fala e a revisão opcional rodam em processos separados. Depois de uma fala, o próximo processo de fala já fica carregado até o tempo ocioso acabar, menos no perfil **Econômico**. Se uma revisão já invalidada ainda estiver em andamento na próxima pausa, interromper a geração entre tokens e descartar o texto parcial.

Na bandeja, manter apenas controles essenciais e atalhos. Sem captura em repouso. Para modelos que continuarem carregados, liberar RAM e VRAM após **5 minutos de inatividade** por padrão, preservando rascunhos. Não interromper gravações nem tarefas válidas pendentes. Permitir liberação imediata, tempo personalizado ou manter carregado.

| Camada | O que o programa usa |
| --- | --- |
| Aplicativo e compilação | C++20, CMake e Ninja, sem biblioteca de interface. O WinUI 3 foi [descartado em F2](docs/plans/f0.md#resultado-de-f2) |
| Editor, entrada e áudio | Win32, Direct2D, WASAPI, Silero VAD e UI Automation |
| Transcrição | whisper.cpp com Whisper Large V3 Turbo, só em português. O Large V3 Q8_0 foi medido e não é oferecido |
| Revisão | Regras locais, e opção experimental com llama.cpp e Qwen3-4B-Instruct-2507 Q4_K_M |
| Recursos e dados | CUDA em placa NVIDIA. Modelos em uma pasta local. Preferências em JSON, e histórico e rascunhos em arquivos cifrados pela conta do Windows |

Separar captura, inferência, edição e inserção para trocar modelos sem reescrever a interface. Validar instalação e execução sem rede com dependências e pesos disponíveis localmente. Conferir licenças antes de redistribuir componentes.

**Meta** — texto revisado em 2 a 3 segundos após a pausa em ditados cotidianos com modelos carregados. Medir separadamente partida a frio, ditados longos, perda da primeira sílaba, qualidade em PT-BR, uso de CPU, RAM e VRAM. Referência inicial de 16 GB de RAM e RTX 4060 de 8 GB. Na [triagem pessoal da A5](docs/benchmarks/a5/README.md), o p95 quente até a revisão variou de 1,18 a 2,09 s nos sete ditados cotidianos. A partida sob carga chegou a 30,54 s de espera após a pausa. O processo de fala excedeu a meta de RAM após a descarga. No programa, com voz sintética, o texto direto chegou em [0,36 s](docs/plans/f0.md#resultado-de-f6) depois da pausa em uma frase de 3,8 s. A revisão continua experimental, e os requisitos mínimos ficam para o bloco H.

**Limites da bancada.** O Turbo mantido em repouso reteve cerca de 454 MiB de RAM acima da base após 30 s, com limite de 256 MiB. O Large não teve teste equivalente. Ambos apresentaram erros de sentido no ajuste. A reserva continua fechada. A captura física e a prévia foram conferidas depois, em [C10](docs/plans/c0.md#resultado-de-c107). A fidelidade da revisão automática continua sem aprovação.
