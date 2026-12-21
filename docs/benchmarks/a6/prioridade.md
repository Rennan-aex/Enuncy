# A6 · Prioridade da transcrição sob carga

**Decisão de bancada em 21/12/2026.** Entregar o bruto ao host, encerrar imediatamente o auxiliar de fala e só então iniciar a revisão opcional que estiver na fila. Nos três pares medidos, essa ordem antecipou o texto bruto em 389, 147 e 205 ms. A fila opcional terminou 304, 329 e 207 ms mais tarde, respectivamente. Usar essa política quando a prioridade for o primeiro texto editável.

## Comparação

Mesmo PCM sintético de 8,26 s em todos os ciclos. O host reproduziu 413 quadros de 20 ms em memória enquanto um processo novo carregava o Turbo FP16 integral com Silero VAD. Na pausa, enviou o áudio inteiro pelo pipe. A carga começou na ativação e terminou durante a fala em todos os casos.

Uma thread de CPU ocupada e a página Canvas sintética do [ensaio de recarga](recarga.md) permaneceram ativas. O Qwen 4B Q4_K_M já estava residente com 37 camadas em CUDA. A fila representa quatro revisões opcionais de outro rascunho sintético. A bancada conferiu a mesma contagem de tokens por tarefa e executou todas as revisões nos dois modos.

- **Paralelo** — despachar a fila na pausa. Exigir sobreposição da geração com a inferência de fala.
- **Prioridade** — manter a fila pendente até o host conferir o hash do PCM, guardar o texto e confirmar a saída normal do auxiliar de fala. Aguardar a revisão sem bloquear a disponibilidade do bruto. A prioridade é a ordem de despacho dentro da bancada. Não altera a prioridade de processos do Windows nem interrompe uma IA externa.

Nos dois modos o host pede a liberação assim que recebe e confere o texto. O auxiliar chama `whisper_free` e termina sem espera programada. O host conserva o rascunho independentemente do fim da fila.

## Resultados

Milissegundos arredondados. Carga inclui criação do processo até o motor pronto. Bruto, início e fim da fila usam a pausa como origem. Saída mede do recebimento do bruto até o fim do processo de fala.

| Ciclo | Modo | Carga | Bruto | Saída | Início da fila | Fim da fila |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | Paralelo | 3995 | 922 | 160 | 0 | 1538 |
| 2 | Prioridade | 2247 | 533 | 117 | 650 | 1842 |
| 3 | Prioridade | 2282 | 564 | 113 | 677 | 1861 |
| 4 | Paralelo | 2223 | 711 | 141 | 0 | 1532 |
| 5 | Paralelo | 2239 | 857 | 142 | 0 | 1740 |
| 6 | Prioridade | 2580 | 652 | 116 | 768 | 1947 |

**Medianas.** O tempo até o bruto passou de 857 para 564 ms, redução de 293 ms (34%). O fim da fila passou de 1538 para 1861 ms, acréscimo de 323 ms. Essas diferenças entre medianas são distintas dos ganhos individuais por par. O máximo do bruto passou de 922 para 652 ms. Não extrapolar para um p95 populacional.

**Integridade.** Seis saídas normais e seis rascunhos preservados. Mesma transcrição não vazia com a primeira palavra esperada em todos os casos. Conferidos 2478 quadros por igualdade do PCM e hash no auxiliar. Atraso máximo de reprodução de 0,96 ms. Não houve microfone nem avaliação acústica da primeira sílaba.

**Memória.** RTX 4060 de 8188 MiB e 16 GB de RAM. O PDH observou 97–102 amostras por ciclo, da ativação até a conclusão de ambas as tarefas. Mínimo de 5805 MiB de RAM livre (arredondado para baixo) e pico de 6384,70 MiB de VRAM dedicada do sistema, deixando cerca de 1803 MiB. Os pisos de 2048 e 1024 MiB passaram na amostra. Picos dedicados de 1914,81 MiB para fala, 3130,84 para Qwen e 40,46 para o grupo Chrome. Até 76 MiB compartilhados pela fala. O Chrome concluiu 546.540 iterações em 100 s.

O conjunto residente do host cresceu no máximo 0,68 MiB por ciclo. Sua VRAM ficou indisponível. Os processos de fala já haviam terminado aos 30 s e não receberam leituras fictícias de zero. A bancada não testou o temporizador de cinco minutos. A saída imediata vale para este ensaio. O [ensaio de retomada](retomada.md) mediu ditados consecutivos. Continuam em aberto a política padrão do produto e a validação completa da descarga.

## Reprodução

1. Seguir os pré-requisitos da [recarga](recarga.md) e a [preparação da voz](README.md). Não executar outra série em paralelo. O [executor](prioridade.py) exige o hash fixo da frase sintética. Conferir pelo menos 6144 MiB de RAM e 6080 MiB de VRAM livres antes do par e 4096/3072 MiB antes de cada recarga do Turbo com Qwen residente.
2. Executar `python -B docs/benchmarks/a6/test_prioridade.py -v`. Em um terminal com PDH, iniciar `python -B -S docs/benchmarks/a6/monitor_recarga.py`. Em outro com saída de rede bloqueada, executar `python -B -S docs/benchmarks/a6/prioridade.py`.
3. Exigir seis ciclos na ordem acima, três pares completos, primeira palavra reconhecida, rascunhos preservados, sobreposição apenas no modo paralelo e saída zero de ambos os comandos. Esperar o Chrome terminar. Remover apenas os temporários desta execução com `Remove-Item -LiteralPath docs/benchmarks/a6/controle.tmp,docs/benchmarks/a6/recarga.tmp,docs/benchmarks/a6/chrome.tmp`.

Os motores rodaram com rede restrita e sem tentativas detectadas pelo gancho Python. Observador e Chrome ficaram fora desse isolamento, sem auditoria WFP por PID. Um único áudio, ordem fixa e carga sintética limitam a conclusão. O fim da fila não mede a revisão do ditado atual. A meta de revisão quente, a qualidade semântica e a convivência com outra IA independente não foram validadas. Reserva fechada.
