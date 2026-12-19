# A3 pessoal v3 · Resultado de 19/12/2026

**A3 pessoal concluída com a [avaliação mista aceita pelo titular](pareceres-a3.md).** Large v3 Q8_0 para fidelidade cotidiana e Turbo FP16 para menor espera, ambos integrais com VAD em CUDA. A indicação inicial apenas do Turbo considerava a precisão lexical e a velocidade antes da classificação semântica. A meta do produto inclui revisão e continua sem teste.

[Protocolo e versões](a3.md) · [Tabelas completas](tabelas-a3.md) · [Rubrica](rubrica.md)

## Escolha e custo

Todos integrais. WER/CER em % sobre oito falas. Tempos em ms da pausa ao texto. P95 cotidiano frio e quente no fundo normal, quente sob carga e quente longo normal. Última coluna em MiB do processo.

| Perfil | WER/CER | FP por controle na validação | Frio | Quente | Com carga | Longo | Pico dedicado |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Turbo FP16 com VAD | 9,74/4,92 | 0/16 | 571 | 558 | 577 | 1803 | 1917 |
| Turbo FP16 sem VAD | 10,60/5,14 | 16/16 | 573 | 559 | 536 | 1576 | 1917 |
| Large v3 Q8 com VAD | 10,89/6,61 | 0/16 | 897 | 865 | 896 | 4542 | 2215 |
| Large v3 Q8 sem VAD | 8,88/4,69 | 16/16 | 871 | 840 | 849 | 4223 | 2215 |
| Small Q8 CPU com VAD | 21,78/11,25 | 0/16 | 2355 | 2478 | 2531 | 11495 | indisponível |
| Small Q8 CPU sem VAD | 23,21/12,72 | 16/16 | 2374 | 2467 | 2447 | 12010 | indisponível |

- **Silêncio e ruído decidem.** Sem Silero, cada perfil escreveu nos dois controles em toda repetição. Com ele, nenhum. Por controle, 10/10 contra 0/10 na triagem e 48/48 contra 0/48 na validação. Também houve prévias falsas nos dois controles dos cinco progressivos sem VAD. Dois exemplos não bastam para garantir segurança.
- **Large sem VAD** minimizou WER, mas falhou nos controles. Com VAD empatou com Turbo nos cotidianos em WER e perdeu em CER, longo, tempo e VRAM. No longo com VAD, ambos tiveram 12 exclusões, mas Large teve ainda três inserções contra zero do Turbo. A avaliação semântica posterior favoreceu o Large nos cotidianos. Small CPU deixa pouca folga para revisão e perde uma ocorrência de negação no longo. Small CUDA também teve essa divergência no integral. Nenhum justifica segunda vaga agora.
- **Desempate frágil.** Recalculando a chave de menor WER, FP, CER, nome e modo por perfil, passam Large integral sem VAD e Turbo integral com VAD, além do controle Small CPU integral com VAD (CER desempatou o modo). Validaram-se ambos os estados do VAD. Turbo FP16 e Q8 integrais empataram em todas as taxas correspondentes. Com VAD os dez textos foram idênticos. Sem VAD diferiram em um cotidiano e no silêncio. O identificador turbo16 precede turbo8. A regra trata precisões como modelos separados e poderia selecionar duas da mesma família. O desempate não demonstra superioridade de FP16.
- **Complemento dispensado por ora.** Se a memória exigir comparar precisões, usar o desenho a seguir. Turbo Q8 integral com VAD atingiu 1189 MiB na triagem, 728 a menos que FP16. Validar só esse perfil nos dez ajustes, 3 frias e 5 quentes por caso em cada fundo, com os mesmos controles e auditoria (160 medidas, 10 aquecimentos). Usar série separada e comparar com FP16 já medido, registrando diferença de sessão. Não atribuir a Q8 os tempos do FP16. Sem necessidade de repetir a matriz para conferir fidelidade ou sustentar a seleção da A3.

## Fidelidade e fronteiras

Sete cotidianos somam 136 palavras, o único longo 213 das 349 (61%). WER de 9,74% significa 34 edições em 349 palavras, não uma probabilidade de errar o sentido. Nos oito casos com fala do Turbo FP16 integral com VAD, a primeira palavra coincidiu sempre, quatro sequências de pontuação divergiram, três sequências numéricas mudaram e duas falas passaram a conter algarismos. Duas falas perderam a correspondência literal de pelo menos um termo iniciado por maiúscula após a primeira palavra. Isso pode incluir grafia e início de frase. A contagem de negações coincidiu e o fragmento da retificação permaneceu. Esses testes não atestam a polaridade final, valores equivalentes ou preservação de nomes.

A tabela de qualidade vale também para cada fundo e regime validado dos seis perfis. **Todas as hipóteses finais por perfil e caso foram invariantes**, inclusive em relação à triagem. Nenhuma repetição foi removida. Conferir manualmente invenção, omissão factual, polaridade, nome, termo, quantidade, retificação e resposta a ordem, com atenção a pontuação, primeira palavra e valor antes de normalizar. As contagens mistas por classe estão nos [pareceres](pareceres-a3.md).

O progressivo gerou parciais nas oito falas por perfil. Nos cotidianos de até 10 s, a última janela substitui as anteriores. No longo de 84,56 s há 38 cortes por perfil. Turbo FP16 com VAD passou de 8,45% para 20,19% de WER longo, com quatro sinais de duplicação e cinco de lacuna nas emendas. Small CUDA com VAD melhorou WER longo de 19,25% para 17,84%, mas piorou CER e produziu nove inserções. As tabelas distinguem erros finais de sinais nas janelas. A utilidade das prévias permanece em aberto. Não usar tempos exploratórios para classificar eliminados.

Os **18 intervalos invertidos** ficaram em dez janelas do longo progressivo sem VAD. Foram 2 no Turbo Q8, 5 no FP16, 5 no Large e 3 em cada Small. Em janelas intermediárias a faixa retida vai de 4 a 6 s locais. Três estimativas atravessam 4 s (uma por Small e uma no Large), duas começam em 6 s (Small). O corte decide pelo centro da palavra agrupada. Os registros guardam texto e reparos, mas faltam tempos de todos os tokens e vínculos com palavras. Não é possível atribuir cada perda à interpolação. As variantes com VAD também repetiram palavras sem reparos. Nenhum intervalo estimado entrou na validação.

## Confiança nas medições

| Série | Medidas | Alta | Insuficiente | Demais | CPU global ausente/amostras | Maior passo PDH |
| --- | --- | --- | --- | --- | --- | --- |
| Triagem | 200 | 51 | 19 | 130 | 2045/33276 | 116,2 ms |
| Normal | 480 | 135 | 90 | 255 | 6720/81232 | 124,3 ms |
| Uma thread CPU | 480 | 152 | 0 | 328 | 2121/83235 | 170,0 ms |

A carga planejada elevou a mediana da CPU externa estimada de 3,38% para 10,91%. As condições rodaram em sequência, com o mesmo plano. Horário e processos concorrentes confundem comparações causais. As 338 altas atingiram o critério só com GPU externa. Nas 287 altas de validação, apenas 36 de 5563 amostras de GPU externa ≥45% ocorreram desde a pausa, contando também amostras sem CPU. A maior parte precedeu a inferência integral. O contador mede o motor gráfico mais ocupado de outros PIDs, sem identificar o aplicativo ou demonstrar disputa por CUDA.

As 109 coberturas abaixo de 90% (mínimo 83,95%) decorrem da CPU global ausente. CPU do processo e GPU externa estavam presentes. A precedência do rótulo incompleto oculta 29 que também atingiriam o limiar gráfico nas amostras válidas. O problema afeta a classificação, sem apagar o cronômetro. Nenhum longo foi marcado alto, mas 17 tiveram cobertura insuficiente.

Sensibilidade nos cotidianos quentes com VAD, ambos os fundos apenas para diagnóstico. Medianas em ms (n) para alta, insuficiente e demais foram 485 (42), 510 (12) e 518 (16) no Turbo FP16, contra 732 (49), 750 (7) e 727 (14) no Large. A ordenação se mantém. Há somente quatro observações sem alerta por modelo no fundo normal. Não inferir p95 em máquina ociosa. O p95 principal conserva todas as 35 tentativas por perfil e fundo (34ª ordenada). No longo quente é o máximo de cinco.

O gargalo depois da pausa é a inferência. A fila integral é mínima e carregar os pesos em paralelo esconde boa parte da partida fria (mediana de 1556 ms no Turbo com VAD nos cotidianos normais). DLLs já abertas, sem medição marcada como primeira após reinício. Atraso máximo de quadro de 26,8 ms ou menos. Os 871392 quadros medidos chegaram completos. Isso testa reprodução, sem comprovar captura física da primeira sílaba.

Mínimos globais observados de RAM e VRAM livres, truncados em MiB, foram 8763/4925 na triagem, 8955/4913 na validação e 8841/4916 nos aquecimentos. Ambas as margens passaram simultaneamente nas amostras. GPU chegou a 100%, compartilhada do processo a 76 MiB na validação e paginação global a cerca de 1251 MiB/s. Não há evidência suficiente para atribuir paginação ao motor ou excluir migração transitória. PDH a cada 100 ms pode perder picos. Sem pico do alocador, contadores gráficos de processo ausentes em CPU e fase de liberação também marcada entre itens residentes. Não comprova descarregamento.

## Rastreabilidade e conferência privada

Windows 11 Pro 26300, Ryzen 5 5600G de seis núcleos, 16 GiB DDR4 3200, NVMe SNV3S1000G, Equilibrado, RTX 4060 e Python 3.14.6. Inventários por lote constantes exceto fundo. Versões e parâmetros no protocolo. O campo CUDA do ambiente descreve capacidade do driver. Nos logs de 296 lotes CUDA consta uso de CUDA0 e nos 144 CPU não. Buffers presentes, camadas áudio/texto 32/4 Turbo, 32/32 Large e 12/12 Small. Sem avisos explícitos de fallback nos lotes. Não há rastreamento por operação.

Antes da sessão final, uma prova falhou por CUDA indisponível e duas execuções do lote Turbo Q8 progressivo sem VAD falharam no longo por tempo de token. Cada lote interrompido registrou aquecimento, oito medidas completas e o erro. Preservados como falhas históricas, sem aproveitar fragmentos nem misturar versões. Nos quatro diários A3 houve um bloqueio positivo por sessão, zero eventos nos demais processos monitorados e restauração. Na última sessão, 450 verificações sem eventos além do controle positivo. Sem falhas finais ou timeout.

Em leitura local, conferir os quatro hashes por recibo, a sequência PID, saída zero, eventos 0/0 e OK no diário de origem. Os 440 conferiram. Duas triagens Small CUDA de 3105b5b (integral sem VAD e progressiva com VAD) coincidiram byte a byte com os arquivos de dados recuperados. Restantes em f4dee51. Conferir selo via ajuste, ordem por semente, classes, quadros, janelas e texto final. Recalcular medir por literal e hipótese, RTF pelas tarefas, selecionar e reunir contra plano e resumo. Os 1240 registros, incluindo 80 aquecimentos fora das taxas, passaram. Reserva fora da análise.

## Revisão com áudio no Windows

Abra **Enuncy – Revisão A3** se o atalho estiver instalado. O atalho **Enuncy A3** inicia a bancada e não é necessário para revisar. Para executar a [interface local](revisao_a3.py) pelo checkout, defina `$sessao` com a pasta absoluta da auditoria final que contém o resumo.

~~~powershell
python -E -s -B -S docs/benchmarks/revisao_a3.py "$sessao"
~~~

1. Aguarde a conferência dos registros. Use **Ouvir** para tocar ou pausar e arraste a barra para procurar um trecho. A referência fica à esquerda e a hipótese à direita. Os destaques mostram diferenças literais, inclusive de grafia. Role o quadro de fatos para ver textos extensos.
2. Escolha um parecer. Para erros, marque as classes e registre os trechos, quantidades e justificativas nas notas. **Confirmar e avançar** conta o item uma vez. Uma edição posterior reabre o parecer. **Dúvida** e **Próximo** permitem deixar pendências. Volte pela lista ou por **Ir à pendência**.
3. Nas dez junções, ouça a janela e compare com o fim do acumulado. Role o quadro superior para consultar a referência completa. Registre indícios de perdas ou duplicações separadamente dos erros da hipótese final.
4. Use **Salvar e sair**. A interface grava posição, rascunhos e pareceres em `Revisao-A3/pareceres.sqlite` na raiz privada da v2. Não envie esse arquivo. O indicador de conclusão não altera o aceite da A3. Teste artificial no Windows com `python -B docs/benchmarks/test_revisao_a3.py`.

Quando houver análise textual autorizada, a interface lê também `assistida.json` na pasta dos pareceres. O arquivo é privado e vinculado à sessão. Os itens marcados IA têm contagem própria. **Ir à pendência** prioriza dúvidas e itens sem avaliação. Navegar não confirma sugestões. Ao editar ou confirmar, o parecer pessoal ganha prioridade. Separar as duas origens no relatório e aplicar a [emenda v3.1](a3.md) para resolver dúvidas e registrar o aceite.

Como alternativa de consulta sem salvamento, use o [conferidor de terminal](conferir_a3.py) em terminal privado sem gravação. Não redirecione ou compartilhe a saída.

~~~powershell
python -E -s -B -S docs/benchmarks/conferir_a3.py "$sessao"
~~~

São 55 combinações distintas de caso e texto (48 com fala), depois dez janelas reparadas. Anotar fora do repositório as classes críticas, os trechos e o parecer por hipótese, aplicando-o a todos os perfis correspondentes. Publicar somente totais. A indicação foi reavaliada com os pareceres mistos. Nenhuma etapa posterior iniciada.
