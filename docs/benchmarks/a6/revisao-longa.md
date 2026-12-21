# A6 · Revisão longa na segunda pausa

**Decisão de bancada de 21/12/2026.** Quando uma revisão do próprio Enuncy já perdeu a validade e ainda está gerando na próxima pausa, interrompê-la entre tokens antes de transcrever. A mediana da pausa até o texto bruto caiu para **281 ms**, ante 518 ms com geração paralela e 1910 ms aguardando a conclusão. Manter o rascunho no host, conferir a versão antes de aplicar qualquer retorno e encerrar o auxiliar de fala assim que o host guardar o texto.

## Como foi provocada a concorrência

Na [retomada anterior](retomada.md), a revisão terminou durante a segunda fala. Aqui o [executor](revisao_longa.py) transcreve uma vez o primeiro áudio sintético de 8,26 s e acrescenta essa transcrição a um texto fictício maior. A cada tentativa o Qwen revisa uma cópia desse mesmo rascunho. Não há espera artificial dentro da geração. O revisor permanece residente.

O host aguarda 50 ms após despachar a revisão e então retoma, edita ou cancela o primeiro rascunho. Isso invalida a resposta anterior. Em seguida reproduz o segundo ditado sintético de 2,74 s em 137 quadros de 20 ms, enquanto carrega o Turbo FP16 com VAD em processo novo. Para comparar as estratégias, o comando de interrupção só pode ocorrer na segunda pausa. A revisão precisa ter começado antes da retomada e continuar ativa nessa pausa.

| Estratégia na pausa | Comportamento |
| --- | --- |
| Aguardar | Terminar a revisão obsoleta e depois enviar o áudio ao Turbo |
| Interromper | Sinalizar o revisor, confirmar a parada sem saída parcial e enviar o áudio ao Turbo |
| Paralelo | Enviar o áudio sem esperar e exigir que a geração ainda esteja ativa no início da inferência de fala |

O [adaptador experimental](interromper.py) compila em pasta temporária uma cópia em memória do [adaptador A4](../a4.cpp). A fonte original e a DLL instalada permanecem intactas. Um contador atômico registra o progresso. Entre tokens, o laço consulta um sinal de parada, esvazia a saída e retorna um código específico. A próxima geração reinicia o sinal e limpa o contexto. Falha, truncamento, resultado parcial ou interrupção sem progresso invalidam a tentativa. O corte não interrompe uma operação CUDA no meio da execução.

## Resultados

Tempos em ms. A pausa do segundo ditado é a origem para o fim da geração anterior e para o recebimento do novo bruto. A última coluna começa no recebimento do bruto. A contagem inicial é a leitura do revisor ao receber o comando da pausa.

| Ordem | Ação | Estratégia | Tokens na pausa / fim | Fim da geração | Bruto | Saída do auxiliar |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 1 | Continuar | Aguardar | 183 / 299 | 1638,9 | 1910 | 114 |
| 2 | Continuar | Interromper | 184 / 185 | 5,4 | 271 | 119 |
| 3 | Continuar | Paralelo | 184 / 299 | 1794,2 | 518 | 118 |
| 4 | Editar | Interromper | 184 / 185 | 9,1 | 298 | 115 |
| 5 | Editar | Paralelo | 184 / 299 | 1806,5 | 530 | 122 |
| 6 | Editar | Aguardar | 179 / 299 | 1709,7 | 1975 | 110 |
| 7 | Cancelar | Paralelo | 186 / 299 | 1781,3 | 509 | 133 |
| 8 | Cancelar | Aguardar | 186 / 299 | 1581,4 | 1842 | 110 |
| 9 | Cancelar | Interromper | 186 / 187 | 7,5 | 281 | 113 |

- **Interrupção real.** As três gerações interrompidas avançaram só um token após a leitura e devolveram saída vazia. As outras seis completaram 299 tokens. Após cada tentativa, uma revisão curta no mesmo processo reproduziu o texto e a contagem de tokens da sonda anterior à série.
- **Rascunho.** As nove transcrições do segundo áudio coincidiram e começaram pela palavra esperada. O host preservou a continuação e a edição manual. O cancelamento isolou o novo texto e bloqueou o envio do anterior. Nenhuma resposta obsoleta foi aplicada. Atraso máximo na reprodução de 11,8 ms. A carga do Turbo levou 2634–2835 ms desde a ativação e ultrapassou a duração do ditado em duas tentativas.
- **Recursos.** RTX 4060 de 8188 MiB, 16 GB de RAM, Chrome com Canvas local (537.730 iterações), uma thread de CPU ocupada e Qwen 4B Q4_K_M com 37 camadas CUDA. O PDH acompanhou cada retomada até a última entre a saída do auxiliar e a conclusão da revisão, com 31–48 amostras. Mínimo de 5018 MiB de RAM disponível nas nove retomadas, 5007 MiB incluindo o primeiro ditado. O pico de VRAM dedicada do sistema foi 6705,56 MiB, deixando cerca de 1482 MiB livres. Passaram os pisos de 2048 e 1024 MiB. Picos dedicados de 1914,81 MiB para fala e 3140,84 MiB para revisão. O host terminou com +0,49 MiB de RAM residente e sem contador próprio de VRAM.
- **Limites.** Três tentativas por estratégia, um único texto longo, mesma voz artificial e ordem rotativa. O teste não determina a qualidade da revisão, a primeira sílaba no microfone, a latência de revisar o segundo texto nem o resultado de interromper já na retomada. A decisão vale para trabalho comprovadamente obsoleto do próprio revisor. Não cancelar revisões válidas de outros rascunhos nem interferir em outras aplicações. A reserva continua fechada.

## Reprodução

1. Seguir a [preparação da retomada](retomada.md) até gerar as duas frases com a mesma voz sintética. Exigir inventários locais A3 e A4, Windows x64, Python 3.14, g++ do ambiente da A4, Chrome e os pisos de partida da [recarga](recarga.md). Não iniciar outra série em paralelo.
2. Executar `python -B docs/benchmarks/a6/test_revisao_longa.py -v`. Em um terminal com PDH, iniciar `python -B -S docs/benchmarks/a6/monitor_recarga.py`. Em outro com saída de rede bloqueada, executar `python -B -S docs/benchmarks/a6/revisao_longa.py`. O executor verifica o pacote do revisor e compila a DLL temporária com as opções da A4 antes de iniciar a carga.
3. Conferir o primeiro ditado, nove retomadas, geração ativa nas nove pausas, uma sonda válida após cada tentativa e saída zero dos dois comandos. Aguardar o Chrome terminar. Aplicar a limpeza dos quatro temporários descrita na [retomada](retomada.md).

Os motores rodaram com rede restrita e sem tentativas detectadas pelo gancho Python. Observador e Chrome ficaram fora desse isolamento. Sem auditoria WFP por PID ou confirmação integral do ciclo de vida.
