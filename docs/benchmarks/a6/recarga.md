# A6 · Recarga do Turbo sob carga concorrente

**Resultado de 21/12/2026.** O Turbo FP16 com VAD entregou o mesmo texto nas três repetições de cada cenário. Com Chrome e Qwen 4B gerando continuamente na GPU, o tempo mediano desde a criação do auxiliar até o texto bruto chegou a **3,54 s**, cerca de 1,08 s acima da base. A geração contínua concorreu com a inferência do Turbo. Para a bancada, priorizar a fala e adiar a revisão opcional quando outra IA estiver ativa. Falta medir essa política.

## Tempo de partida

Windows x64, RTX 4060 de 8188 MiB, 16 GB de RAM, Python 3.14, mesmo [controle sintético de 8,26 s](README.md). Cada recarga usa processo novo e PCM em bloco. O host confere hash, texto não vazio e rascunho após a saída. As três repetições usam a mesma frase. Não houve leitura de gravações ou da reserva.

Milissegundos. As colunas de etapas trazem medianas independentes. O total vai de antes de criar o processo de fala ao recebimento do bruto no host, incluindo transporte. Não somar medianas.

| Fundo na ordem de execução | Processo | DLLs e backend | Carga Turbo | Inferência | Total por ciclo | Mediana total |
| --- | ---: | ---: | ---: | ---: | --- | ---: |
| Sem carga adicionada | 335 | 120 | 1662 | 340 | 4260, 2457, 2359 | 2457 |
| Uma thread de CPU ocupada | 327 | 122 | 1631 | 333 | 2407, 2435, 2410 | 2410 |
| Chrome | 353 | 126 | 1740 | 362 | 2733, 2562, 2518 | 2562 |
| Chrome e Qwen ativo | 417 | 137 | 2301 | 686 | 3665, 3541, 3489 | 3541 |
| Série independente com Chrome, thread ocupada e partida simultânea do Qwen | 354 | 161 | 2017 | 382 | 2978, 2895, 2899 | 2899 |

- O primeiro ciclo da base levou 642 ms nas DLLs e 2708 ms na carga do Turbo. Foi mantido. Ordem fixa, cache de disco e fundo variável limitam a atribuição causal. Não houve reinício controlado.
- O Chrome sem interface desenhou linhas de texto em Canvas 1280 × 720 com leitura de pixel em laço por 100 s. Foram 563.887 e 581.366 iterações nas duas sessões. É uma página local intensa em CPU, com pouca VRAM. Não simula vídeo, muitas abas ou navegação real.
- A outra IA foi o Qwen3-4B-Instruct-2507 Q4_K_M da [A4](../a4.md), em processo independente com todas as 37 camadas em CUDA. Recebeu apenas uma frase artificial própria. Na série contínua, após aquecimento, 12 chamadas cruzaram a janela de cada recarga. A inferência mediana do Turbo passou de 362 para 686 ms em relação ao Chrome sozinho.
- Na segunda série o processo Qwen já estava criado e os arquivos verificados. A abertura do motor começou em paralelo com a preparação do Turbo. O Qwen carregou em 1950, 1847 e 1891 ms e gerou uma resposta por ciclo. A thread ocupada era um laço em processo Python separado. Não se reproduziram os 30,54 s da [A5](../a5/README.md), que usou outra carga, reprodução em tempo real e revisão do ditado. A causa daquela espera continua em aberto. Estes tempos frios não avaliam o corte quente de 3 s após a pausa.

## Memória amostrada

MiB, PDH com alvo de 100 ms, entre a criação do processo de fala e o fim da descarga. São 24 a 42 amostras por ciclo. A VRAM livre estimada usa 8188 menos o pico dedicado do sistema. Picos por processo podem ocorrer em instantes diferentes.

| Fundo | RAM livre mínima | VRAM livre mínima | Pico Turbo | Pico Qwen | Pico grupo Chrome |
| --- | ---: | ---: | ---: | ---: | ---: |
| Base | 9054 | 5031 | 1915 | — | — |
| CPU | 9112 | 5032 | 1915 | — | — |
| Chrome | 8718 | 4992 | 1915 | — | indisponível |
| Chrome e Qwen ativo | 5818 | 1864 | 1915 | 3131 | indisponível |
| Partida simultânea | 5787 | 1862 | 1915 | 3131 | 39 |

Os mínimos observados passaram os pisos de 2048 MiB de RAM e 1024 MiB de VRAM. Na pior amostra sobraram cerca de 838 MiB sobre o piso de VRAM. Isso não garante espaço para outro modelo ou navegador mais pesado. Houve até 76 MiB de memória compartilhada do Turbo. A amostragem não descarta migração transitória.

O contador do host ficou indisponível. A associação pelo nome de processo do Chrome falhou na primeira série. Para a segunda, o observador passou a identificar apenas a árvore da instância criada pelo ensaio. Seus picos foram 27,80, 15,67 e 38,86 MiB. Não preencher lacunas da primeira série com esses valores.

No último ciclo de geração contínua, o processo de fala permaneceu vivo por 31 s após liberar o modelo. Nas dez amostras entre 30 e 31 s, o máximo foi **94,80 MiB** de VRAM dedicada para fala e 3130,84 MiB para o Qwen ainda ativo. A RAM residente da fala ficou **447,29 MiB acima da base**. A leitura de VRAM é absoluta. Sem base por PID antes de CUDA e sem três ciclos de repouso, permanece pendente a validação completa. Manter a recomendação de encerrar o auxiliar após transferir o rascunho.

## Reprodução sem corpus

1. Seguir a [preparação sintética](README.md) até gerar a voz. Usar os artefatos locais da A3 e A4 e Chrome instalado. O [executor](recarga.py) exige a versão exata do PCM sintético e confere as DLLs do Qwen e o hash do peso. Não substituir por áudio pessoal. A primeira série exige 4096/3072 MiB livres de RAM/VRAM antes do Turbo e 6144/6080 antes do par ou da carga de fundo artificial em CPU. A partida simultânea exige 6144/6080 por ciclo.
2. Em terminal com PDH, iniciar `python -B -S docs/benchmarks/a6/monitor_recarga.py`. Em outro, com saída de rede bloqueada, executar `python -B -S docs/benchmarks/a6/recarga.py`. O [observador](monitor_recarga.py) abre o Chrome em perfil temporário com página embutida, resolução de nomes bloqueada e serviços de rede em segundo plano desabilitados. Aguardar ambos terminarem. Exigir 12 ciclos, sobreposição com o Qwen, conclusão da página e códigos zero.
3. Remover apenas os marcadores da sessão com `Remove-Item -LiteralPath docs/benchmarks/a6/recarga.tmp,docs/benchmarks/a6/chrome.tmp`. Reiniciar o observador e usar `python -B -S docs/benchmarks/a6/recarga.py --simultanea` no segundo terminal. Exigir três ciclos dentro da janela de carga do Chrome e sobreposição das cargas. Remover os dois marcadores e o PCM sintético da sessão. Não executar séries em paralelo.
4. Para os controles sem GPU, usar `python -B docs/benchmarks/a6/test_recarga.py -v`. Cobrem árvore do navegador, amostras de repouso, leituras ausentes, sobreposição, margens e relógios.

Os motores rodaram com rede restrita e sem tentativas detectadas pelo gancho Python. O Chrome e o observador ficaram fora desse isolamento. Não houve auditoria WFP por PID. Este diagnóstico não testa outras IAs além do Qwen, captura ao vivo, cinco minutos reais de inatividade ou primeira sílaba.
