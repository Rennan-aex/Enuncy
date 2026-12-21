# A6 · Descarga do Turbo com fala sintética

Complemento da [decisão técnica](../../decisions/a6.md) em 21/12/2026. A [A5](../a5/README.md) encontrou cerca de 454 MiB de RAM residente acima da base com o processo de fala ocioso. Para separar o efeito da saída desse processo, retiramos o Qwen e o corpus pessoal do ensaio. O limite continua em 256 MiB por processo em RAM e VRAM após 30 s.

**Recomendação de bancada** — encerrar o auxiliar depois de transferir o rascunho ao host e concluir tarefas pendentes. Manter o processo ocioso após liberar o modelo excedeu o limite de RAM nos três controles. A saída normal removeu o processo nos três pares sem crescimento relevante do host. O resultado não libera a reserva.

## Comparação

O host mantém o rascunho em memória. Cada ciclo cria um auxiliar novo com o [adaptador da A3](../a3.cpp), Turbo FP16 integral, Silero VAD e CUDA na RTX 4060 de 8 GB. O auxiliar recebe o mesmo PCM sintético, retorna o texto por pipe e aguarda a confirmação do host antes de chamar `whisper_free`. O passo seguinte varia.

- **Manter** — medir o próprio processo após 30 s de repouso e só então sair.
- **Sair** — concluir o processo imediatamente, verificar o código de saída e observar o host por 30 s. Não atribuir uma amostra zero ao PID extinto.

Ordem dos pares AB, BA, AB. O [executor](descarga.py) usa GetProcessMemoryInfo antes de receber o PCM, após preparar DLLs e backend, após inferir, logo após liberar e, se vivo, após 30 s. Para o host, compara antes da criação com o fim de cada ciclo. Os pares de valores no console representam deltas em MiB de conjunto residente e bytes privados, nessa ordem. A coluna de DLLs inclui o PCM, o registro dos backends e a inicialização CUDA. Não isola uma biblioteca.

## Medidas

Deltas de RAM residente em MiB sobre a base de cada processo. O tempo de saída começa no pedido de liberação e inclui a descarga. No modo manter inclui também os 30 s obrigatórios de repouso.

| Ciclo | DLLs | Após inferência | Após liberar | Auxiliar aos 30 s | Host no fim | Até sair (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 manter | 169,70 | 489,27 | 449,33 | 449,38 | +0,74 | 30128 |
| 1 sair | 169,79 | 489,28 | 446,84 | encerrado | −0,06 | 105 |
| 2 sair | 169,66 | 489,12 | 447,90 | encerrado | 0,00 | 115 |
| 2 manter | 169,78 | 489,49 | 447,79 | 447,95 | 0,00 | 30114 |
| 3 manter | 169,69 | 489,34 | 448,87 | 448,90 | 0,00 | 30106 |
| 3 sair | 169,65 | 489,10 | 447,93 | encerrado | 0,00 | 135 |

- **Retenção reproduzida sem revisor.** A mediana de 448,90 MiB excede o limite em 192,90 MiB. Cerca de 170 MiB já aparecem antes de abrir os pesos. Após liberar, os bytes privados caíram de 2925–2927 MiB após inferência para 768–773 MiB e depois para 537–540 MiB em repouso. O conjunto residente mudou menos de 0,2 MiB durante a espera. São métricas distintas. Não há atribuição a um alocador específico nem prova de vazamento cumulativo.
- **Saída e recarga.** Mediana de 115 ms para liberar e sair sem espera programada. O host preservou a mesma transcrição não vazia em seis execuções. Processos novos levaram 316–334 ms até a primeira resposta de controle, mais 117–136 ms para preparar o motor e 1601–1837 ms para carregar o modelo. A pausa artificial de 1 s para a amostra de base fica fora desses tempos. Não houve comparação com recarga no mesmo PID.
- **Sistema.** Mínimo de 8968 MiB de RAM disponível e máximo de 3174 MiB de VRAM dedicada em uso. Nos três ciclos de saída imediata, as variações entre primeira e última amostra de RAM livre foram −8,74, +6,52 e +33,24 MiB. As de VRAM usada foram +0,13, +2,63 e −20,95 MiB. Memória compartilhada entre processos e variação de fundo impedem interpretar o conjunto residente como RAM livre recuperada na mesma proporção.
- **VRAM por processo.** Pico amostrado de 1915 MiB para a fala. Leitura avulsa de 94,8 MiB cerca de 28 s após o pedido no segundo controle mantido. Faltam deltas por PID aos 30 s, inclusive do host. Não declarar aprovação integral de VRAM com base na saída do processo ou nos totais do sistema.

O executor rodou em ambiente com rede restrita e o auxiliar teve zero tentativas detectadas pelo gancho Python. Sem auditoria WFP por PID neste diagnóstico. O observador PDH rodou separadamente por indisponibilidade dos contadores no ambiente restrito. O PCM foi entregue em bloco com hash conferido. Não foram medidos microfone, reprodução em tempo real, qualidade da primeira palavra, temporizador real de cinco minutos, carga concorrente controlada, Large ou operação com Qwen. O próximo teste deve medir o custo da recarga sob carga e registrar a VRAM antes da saída, mantendo a proteção do rascunho.

## Reprodução

Windows x64 com Python 3.14, voz local Microsoft Maria Desktop e [ambiente da A3](../a3.md) previamente provisionado. Executar na raiz, sem outra sessão desta bancada. Exigir o inventário protegido, pelo menos 4 GiB de RAM e 5 GiB de VRAM livres antes do ensaio. Usar um ambiente sem saída de rede para o executor e o auxiliar. Não apontar para diretórios da coleta pessoal.

~~~powershell
python -B docs/benchmarks/a6/test_descarga.py -v
powershell.exe -NoProfile -File docs/benchmarks/preparar-a3.ps1 -Verificar
powershell.exe -NoProfile -File docs/benchmarks/a6/voz.ps1
~~~

Parar em qualquer erro. O [gerador](voz.ps1) cria exclusivamente `controle.tmp` com PCM mono de 16 kHz e 16 bits. Nesta máquina foram 413 quadros de 20 ms, 8,26 s. Comparar o SHA-256 impresso pelo gerador com o do executor após eventual preenchimento do último quadro. O hash do PCM preenchido deve ser idêntico entre todos os processos.

Em um terminal com acesso ao PDH, iniciar `python -B -S docs/benchmarks/a6/observar.py`. Logo depois, em outro terminal com a rede bloqueada, executar `python -B -S docs/benchmarks/a6/descarga.py`. Conferir seis linhas de cada lado e saída zero. O [observador](observar.py) consulta o PDH com pausa de 100 ms e publica primeiro valor, mínimo, máximo e último valor em MiB. A troca de ciclo é indicada por `fase.tmp`. O último valor pode ocorrer após a saída do auxiliar, inclusive no controle mantido. Campo ausente ou nulo significa indisponível.

Após os dois comandos, remover somente os temporários da sessão antes de repetir. O gerador recusa sobrescrita. Se a execução parar, interromper também o observador, que tem limite de nove minutos.

~~~powershell
Remove-Item -LiteralPath docs/benchmarks/a6/controle.tmp,docs/benchmarks/a6/fase.tmp
~~~
