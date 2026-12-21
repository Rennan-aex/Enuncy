# A5 pessoal · Integração

Triagem exploratória no ajuste v2. A [A4](../a4.md) terminou sem ganho seguro, portanto não há candidato à validação longa da revisão automática. Conservar os resultados históricos de qualidade e do modo direto da [A3](../resultados-a3.md). Medir novamente o instante de disponibilidade do bruto com o revisor residente, sem repetir os testes isolados. Reserva fechada.

Em Windows PowerShell 5.1 comum com o ambiente da [A3](../a3.md) e da A4 provisionado, rode `python -B docs/benchmarks/a5/test_a5.py`. Para instalar e iniciar uma vez, rode `powershell.exe -NoProfile -File docs/benchmarks/a5/instalar.ps1`. O executável depende deste checkout. Aceite o UAC do monitor WFP. P pausa depois do lote, R retoma, S sai da pausa. Reabra pelo mesmo executável com as mesmas fontes. Aguarde a restauração antes de fechar. Em interrupção inesperada, confira o diário e preserve todos os arquivos antes de retomar. Não executar em paralelo.

Para conferir recibos e listar apenas as exclusões por memória, use `powershell.exe -NoProfile -File docs/benchmarks/a5/painel.ps1 -Excluidos -Conferir`. Retire `-Conferir` para tentar esses lotes em outra sessão. O painel usa o SHA-256 do ambiente da A3, inclusive onde Get-FileHash não está disponível. A nova sessão conserva o histórico de exclusões. Após a restauração, rode `python -B docs/benchmarks/a5/resumo.py` seguido da raiz absoluta privada da v2. Exigir os dez lotes efetivamente medidos e conferir cortes. O resumo verifica o selo, recibos, PID de cada motor, eventos, ordem e contagens sem exibir textos.

## Matriz e cortes

- Turbo FP16 e Large v3 Q8_0 integrais CUDA com VAD, cada um com 4B Q4_K_M v5.1 integral. Uma passagem quente pelos dez ajustes por par após p01 descartado, ordem 4060 + 5. Repetir sobreviventes com uma thread ocupada como na A3. A carga artificial não representa outra IA na GPU.
- Small Q8_0 + 1.7B Q4 em CPU com prompt CPU da A4 e Turbo + 4B com 24 camadas na GPU, p01 descartado, silêncio e duas falas. Controle serial frio em p01 com Turbo liberado antes da carga do 4B. Três ciclos frios independentes Turbo + 4B em p01, descarga explícita e observação por 30 s. No segundo e terceiro, editar e cancelar antes de consumir a resposta. Limite ocioso de 300 s simulado em teste.
- Exigir 6144 MiB de RAM livre antes de cada lote. Para GPU, estimar pelos picos isolados mais 1024 MiB de folga, 6080 para Turbo e 6378 para Large. Controles serial e parcial com 5006 e 5500 MiB. Cortar ao fim do caso por menos de 2048/1024 MiB livres, texto em controle ou falha de saída. Pular a repetição sob carga do perfil cortado. Falha de execução interrompe a sessão.
- Cada lote usa um Python dedicado por motor para isolar as versões de GGML. Pipe local, auditoria dos dois PIDs na mesma janela, dados privados em Tecnica. Capturar quadros numerados a cada 20 ms durante a carga, conferir bytes e ordem, medir até o bruto, regra determinística e revisão protegida. Sem prévia no integral. PDH a cada 100 ms. Não somar máximos de instantes diferentes.
- Não interpretar a passagem única como as três frias e cinco quentes por caso da validação. Sem aprovação automática, teste de microfone, distribuição ou inferência sobre outras vozes.

## Resultado pessoal de 21/12/2026

**Resultado misto.** Na RTX 4060 de 8 GB e 16 GB de RAM, o Turbo integral foi o mais rápido nos cotidianos. Para trabalhar com navegador e outras ferramentas, priorizar Turbo com VAD e texto direto, mantendo regras locais e revisão experimental opcionais. Conservar o Large pela [avaliação de fidelidade](../pareceres-a3.md). Não prometer residência simultânea com outra IA. Medir a folga antes de carregar e manter o bruto acessível durante a espera. Esta é uma recomendação de bancada.

### Espera após a pausa

Milissegundos arredondados. Cada linha quente dos finalistas tem sete cotidianos, um longo e dois controles. Com sete observações o p95 por posto superior é o máximo. As colunas de tempo cotidiano mostram mediana e p95. O texto direto ficou disponível com o revisor residente. A regra simples de espaço antes da vírgula acrescentou menos de 1 ms às medianas. A aplicação de regras adicionais no resumo é simulação.

| Par quente | Direto | Revisado | Longo direto / revisado | Carga Whisper / Qwen |
| --- | ---: | ---: | ---: | ---: |
| Turbo e 4B | 530 / 560 | 949 / 1182 | 1689 / 5137 | 3723 / 2655 |
| Large e 4B | 814 / 903 | 1288 / 1533 | 4644 / 8138 | 2512 / 2081 |
| Turbo e 4B sob carga | 474 / 678 | 1073 / 1221 | 2271 / 7479 | 34631 / 35883 |
| Large e 4B sob carga | 782 / 1222 | 1364 / 2090 | 6276 / 10605 | 21930 / 23262 |
| Turbo e 4B parcial, duas falas | 545 / 619 | 2464 / 2531 | — | 2259 / 1738 |
| Small e 1.7B CPU, duas falas | 2614 / 2616 | 4334 / 4371 | — | 786 / 1371 |

As cargas em paralelo se sobrepõem à reprodução. Os aquecimentos sob carga levaram 30541 ms no Turbo e 17623 ms no Large da pausa até a revisão, fora dos percentis quentes. No controle serial frio, o Turbo entregou o bruto em 318 ms e a revisão em 2500 ms, com 1570 ms entre o bruto e o início da revisão. Uma observação não sustenta uma previsão de partida. O cronômetro de ativação exclui criação dos processos, preparação de DLLs e leitura do PCM. A primeira execução após reinício não foi isolada.

### Memória e descarga

MiB arredondados. Mínimos livres do sistema ao longo de cada lote e máximos das somas nas mesmas amostras dos dois motores. As leituras de RAM por PID da primeira sessão têm lacunas por instâncias homônimas no PDH. Na segunda, GetProcessMemoryInfo por identificador de processo complementou o PDH. Traço indica medição indisponível.

| Lote | RAM / VRAM livres | RAM residente / comprometida do par | VRAM dedicada do par |
| --- | ---: | ---: | ---: |
| Turbo | 2491 / 1540 | — | 5056 |
| Large | 4142 / 1261 | — | 5354 |
| Turbo sob carga | 4537 / 1125 | — | 5056 |
| Large sob carga | 5690 / 1359 | 3491 / 7003 | 5354 |
| CPU | 5282 / 6618 | — | — |
| Serial | 5903 / 3693 | — | 3234 |
| Parcial | 5230 / 2661 | — | 4112 |
| Três ciclos Turbo, extremos | 6838 / 1960 | 3425 / 6703 | 5054 |

As margens amostradas passaram. No Turbo sob carga sobraram só 101 MiB acima da meta de VRAM livre. A compartilhada do par chegou a 162 MiB. CPU e GPU do sistema chegaram a 100% e a paginação global estimada atingiu 8585 MiB/s na sessão inicial. O PDH pode perder picos e não atribui essa paginação aos motores nem exclui migração transitória para RAM. Não há pico do alocador. A primeira sessão excluiu Large sob carga e os ciclos por haver só 5960 MiB de VRAM livre. A segunda executou apenas esses quatro. Os fundos diferem e não permitem atribuir a variação de carga a um programa específico.

| Ciclo frio | Carga Whisper / Qwen ms | Bruto / resposta ms | Descarga ms | RAM acima da base após 30 s |
| --- | ---: | ---: | ---: | ---: |
| Normal | 3118 / 1970 | 399 / 1181 | 408 | 454 MiB |
| Edição manual | 2138 / 1913 | 506 / 1266 | 394 | 454 MiB |
| Cancelamento | 2140 / 1938 | 359 / 947 | 403 | 454 MiB |

O revisor saiu e o processo de fala permaneceu ocioso, sem novas tarefas de áudio ou inferência. A VRAM dedicada final do processo foi 95 MiB. A RAM residente excedeu o alvo de retorno a até 256 MiB acima da base nos três ciclos. A bancada mantém DLLs, contexto de execução e amostras em memória. Não é possível atribuir o residual exclusivamente aos pesos. Considerar encerrar também o processo de fala ao liberar recursos, preservando o rascunho no host. Essa alternativa ainda precisa de medição. As recargas usaram processos novos. A edição prevaleceu e o cancelamento impediu envio, mesmo com resposta posterior. O cancelamento lógico não interrompeu a geração nativa.

### Conferência e limites

- Duas sessões restauradas, dez lotes distintos, 20 PIDs dos motores com zero eventos de conexão, controles de bloqueio e arquivos ausentes aprovados. As quatro exclusões originais continuam registradas. O erro de disponibilidade de Get-FileHash ocorreu antes da segunda coleta. A retomada usou o SHA-256 local da A3.
- 56 reproduções incluindo seis aquecimentos, 35268 quadros de 20 ms com ordem e bytes conferidos. Primeiro quadro em menos de 1 ms, atraso máximo de 61 ms durante a reprodução. Sem perda de quadros ou falha de saída. Dez controles sem texto. Os brutos CUDA medidos coincidiram com os respectivos controles congelados da A3. Não houve nova avaliação semântica nem aferição física da primeira sílaba.
- A sessão testa confirmação repetida, foco, falha e temporizador com eventos artificiais. O ensaio real de carga ausente usa caminhos de controle separados. Não há envio externo. O ensaio de ajuste não aprova a dupla, não estabelece requisitos mínimos e não autoriza redistribuição. Reserva fechada.
