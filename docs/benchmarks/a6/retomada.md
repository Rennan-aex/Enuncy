# A6 · Ditados consecutivos e revisão pendente

**Resultado de 21/12/2026.** Manter a saída imediata do auxiliar de fala na bancada. Em seis pares, a segunda captura começou entre 50,07 e 50,30 ms após o encerramento do primeiro auxiliar. O texto da segunda fala ficou disponível de 261 a 299 ms após a pausa, com mediana de 273 ms. O tempo de recarga coube nos 2,74 s do segundo ditado em todos os pares. Na pior recarga sobraram 459 ms antes da pausa.

## O que foi testado

O [executor](retomada.py) usa duas frases diferentes da mesma voz sintética Microsoft Maria Desktop. A primeira tem 413 quadros de 20 ms (8,26 s). A segunda tem 137 (2,74 s), com 128 bytes de preenchimento final. A cada ativação o host inicia a reprodução em memória e cria um processo de fala. O Turbo FP16 com Silero VAD recebe o PCM integral na pausa. Após conferir o hash e incorporar o texto ao rascunho, o host solicita a liberação e aguarda o fim do processo. O intervalo programado de 50 ms começa nessa saída.

Usamos a [carga da A6](prioridade.md) com uma thread ocupada, Chrome em página Canvas local e Qwen 4B Q4_K_M residente nas 37 camadas CUDA. O Chrome completou 543.590 iterações em 100 s. No controle o Qwen fica ocioso. Na variante ativa, após a primeira saída o Qwen recebe a transcrição do primeiro ditado. O host inicia a segunda captura sem aguardar o fim da geração.

Na retomada, o host invalida a versão enviada ao revisor. No cenário de edição, insere uma marca manual antes de continuar. No cancelamento, bloqueia o envio do rascunho anterior e abre outro. Um leitor paralelo recebe a resposta do Qwen. Para testar uma entrega atrasada, o host só tenta aplicá-la depois de anexar o segundo texto e encerrar o novo auxiliar. Os testes unitários também cobrem a entrega antes do segundo resultado.

## Medidas dos pares

Tempos em ms, arredondados. Bruto conta da pausa até o recebimento pelo host. Recarga conta da segunda ativação até o motor pronto, incluindo a criação do processo. Restante é o tempo de geração que coincidiu com a segunda captura.

| Par | Ação | Qwen | Bruto 1 | Recarga 2 | Bruto 2 | Restante |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 1 | Continuar | Ocioso | 798 | 2269 | 284 | — |
| 2 | Continuar | Ativo | 663 | 2281 | 269 | 343 |
| 3 | Editar e continuar | Ativo | 578 | 2255 | 261 | 313 |
| 4 | Editar e continuar | Ocioso | 539 | 2240 | 299 | — |
| 5 | Cancelar e abrir outro | Ocioso | 600 | 2220 | 270 | — |
| 6 | Cancelar e abrir outro | Ativo | 582 | 2276 | 276 | 314 |

- **Latência.** A mediana da primeira fala foi 591 ms. Na segunda, a mediana com revisão ativa foi 269 ms e com Qwen ocioso, 284 ms. Três observações por condição não demonstram vantagem da revisão. A geração terminou durante a captura, antes da inferência seguinte. O ensaio não mede uma geração longa disputando a GPU na segunda pausa.
- **Integridade.** Doze processos encerrados normalmente entre 107 e 141 ms após o recebimento do texto. Do primeiro bruto à segunda ativação passaram cerca de 159 a 186 ms. Os 3300 quadros chegaram com PCM conferido. O maior atraso de reprodução foi 13,73 ms no primeiro ditado do par 5. As transcrições coincidiram por frase e começaram pelas palavras esperadas nos 12 casos. As três respostas obsoletas foram rejeitadas. Nenhuma duplicação, perda da edição ou envio após cancelamento.
- **Memória.** Na RTX 4060 de 8188 MiB e máquina de 16 GB, o PDH amostrou no mínimo 5671 MiB de RAM disponível e cerca de 1781 MiB de VRAM livre (pico de 6406,55 MiB em uso). Os pisos de 2048 e 1024 MiB passaram. A fala atingiu 1914,81 MiB dedicados e 76 MiB compartilhados, o Qwen 3130,84 MiB dedicados. Não há leitura de VRAM do host.
- **Acúmulo.** Em relação à base única do host, os deltas de RAM residente após cada par foram +0,41, +0,39, +0,46, +0,44, +0,54 e +0,38 MiB. Os picos de VRAM dedicada do sistema de 200 a 600 ms após a segunda saída foram 4389, 4492, 4392, 4394, 4397 e 4396 MiB. O Qwen continuou residente. Não apareceu crescimento contínuo nessa série curta. Não é uma prova de estabilidade prolongada nem uma aferição de retorno aos 30 s.

## Reprodução

Seguir os [pré-requisitos de recarga](recarga.md) com artefatos verificados de A3 e A4. Na raiz, em Windows x64 com Python 3.14, executar os comandos abaixo e parar em erro. Gerar cada arquivo uma vez. O executor exige os hashes sintéticos fixos.

~~~powershell
python -B docs/benchmarks/a6/test_retomada.py -v
powershell.exe -NoProfile -File docs/benchmarks/preparar-a3.ps1 -Verificar
powershell.exe -NoProfile -File docs/benchmarks/a6/voz.ps1
powershell.exe -NoProfile -File docs/benchmarks/a6/voz.ps1 -Curta
~~~

Iniciar `python -B -S docs/benchmarks/a6/monitor_recarga.py` com acesso ao PDH. Em outro terminal com rede bloqueada, iniciar `python -B -S docs/benchmarks/a6/retomada.py`. Não executar outras séries simultaneamente. Exigir ambos os códigos zero, seis pares, doze primeiras palavras esperadas, retomadas em menos de 100 ms após a saída e três sobreposições reais. Aguardar o término do Chrome e remover apenas os temporários desta execução.

~~~powershell
Remove-Item -LiteralPath docs/benchmarks/a6/controle.tmp,docs/benchmarks/a6/curta.tmp,docs/benchmarks/a6/recarga.tmp,docs/benchmarks/a6/chrome.tmp
~~~

Os motores rodaram com rede restrita e zero tentativas detectadas pelo gancho Python. Chrome e observador ficaram fora desse isolamento. Sem auditoria WFP por PID, captura física, avaliação semântica ou teste de retomada antes da saída do processo anterior. A reserva permanece fechada.
