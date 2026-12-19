# A3 · Pareceres consolidados do ajuste pessoal

**Dois finalistas para comparação, ambos integrais em CUDA com Silero.** Large v3 Q8_0 é a primeira opção para preservar o sentido em ditados cotidianos. Turbo FP16 é a alternativa para reduzir a espera e apresentou o melhor resultado no único longo. A classificação muda a indicação inicial baseada nas taxas de edição. Nenhum dos dois ficou livre de erros críticos na fala.

[Resultados da campanha](resultados-a3.md) · [Tabelas de medição](tabelas-a3.md) · [Protocolo](a3.md)

## Comparação dos finalistas

| Medida | Large v3 Q8_0 | Turbo FP16 |
| --- | --- | --- |
| Cotidianos fiéis / leves / críticos | 4 / 3 / 0 | 4 / 1 / 2 |
| Longo | Crítico | Fiel |
| WER / CER cotidianos | 11,76% / 7,71% | 11,76% / 7,15% |
| WER / CER das oito falas | 10,89% / 6,61% | 9,74% / 4,92% |
| Silêncio e ruído com texto na validação | 0/32 | 0/32 |
| P95 cotidiano quente normal / com carga | 865 / 896 ms | 558 / 577 ms |
| P95 longo quente normal / com carga | 4542 / 4556 ms | 1803 / 1791 ms |
| Pico dedicado do processo | 2215 MiB | 1917 MiB |

- **Large** preservou o sentido nos sete cotidianos. No longo, a análise assistida identificou alteração de um nome e uma repetição no fim. É um caso crítico com dois rótulos. O modo progressivo com VAD também falhou no longo e apresentou indícios adicionais de omissão na junção. Sem VAD, o integral preservou as oito falas, mas gerou texto nos dois controles em todas as repetições.
- **Turbo** teve duas falhas nos cotidianos. Em uma, a redação muda a relação temporal entre ações, classificada como crítica pelo titular. Na outra, a análise assistida identificou perda de precisão técnica e mudança de uma instrução para afirmação. O modo progressivo com VAD acrescentou uma falha no longo em ambas as precisões. A vantagem do integral sobre Large no p95 normal é de 307 ms nos cotidianos e 2739 ms no longo. O tempo medido termina no texto bruto.
- **Small** teve seis falas críticas em oito em todos os modos, tanto CPU quanto CUDA. Cinco das seis tinham marcação de termo técnico. O VAD resolveu os controles nesta amostra, mas manteve a contagem de falas críticas. O perfil CPU também teve p95 quente normal de 2478 ms nos cotidianos integrais com VAD.
- **Amostra pequena.** O WER agregado dá mais peso ao longo, com 213 das 349 palavras. A contagem por caso dá o mesmo peso a cada fala. Os dois critérios respondem a perguntas diferentes. A diferença entre os finalistas é de apenas um caso crítico e depende da avaliação assistida. Se a falha técnica do Turbo fosse rebaixada, haveria empate em críticos. Se o erro de nome do Large fosse rebaixado, ele ficaria sem críticos de fala observados. Não extrapolar para outras vozes ou para a reserva.

## Decisão sobre Turbo Q8_0

**Dispensar o complemento nesta decisão.** As dez hipóteses integrais com VAD coincidiram exatamente com as do Turbo FP16 na triagem, inclusive as duas críticas. A validação do FP16 repetiu esses textos. Trocar a precisão não trouxe ganho de fidelidade observado. Validar Q8 só para repetir a comparação de texto não resolve as dúvidas de classificação.

O pico exploratório dedicado de 1189 MiB economizou 728 MiB frente ao FP16. A validação isolada manteve pelo menos 4913 MiB livres no sistema, acima do limite proposto de 1024 MiB. Não há pressão medida que exija a troca agora. Reabrir somente se houver restrição de memória ou se for necessário substituir FP16 por Q8. Nesse caso, medir o perfil integral com VAD em série própria antes de promovê-lo. Não transferir latência, estabilidade ou aprovação do FP16 ao Q8.

## Origem e método

O titular confirmou 15 pareceres (3 fiéis, 9 leves e 3 críticos). A análise textual assistida forneceu os outros 50 (8 fiéis, 6 leves e 36 críticos).

Para reproduzir localmente, usar a [interface de revisão](revisao_a3.py) e a mesma sessão restaurada. Conferir a chave da sessão em ambas as fontes. Aplicar os votos confirmados do titular antes de consultar sugestões, sem substituir rascunhos preenchidos. As duas dúvidas passaram a críticas por decisão humana. O único item salvo em branco sem voto nem nota recebeu o parecer assistido. O cruzamento conferiu caso, perfis e janela de cada confirmação e uma única hipótese final por caso em cada perfil. Os dados originais permaneceram separados.

| Unidade distinta | Fiel | Leve | Crítica | Total |
| --- | --- | --- | --- | --- |
| Hipótese final com fala | 9 | 12 | 27 | 48 |
| Hipótese de controle | 2 | 0 | 5 | 7 |
| Janela com reparos | 0 | 3 | 7 | 10 |
| Total | 11 | 15 | 39 | 65 |

As dez janelas pertencem ao longo progressivo sem VAD. Entre as duas por perfil, foram críticas duas em cada Small e uma em cada Turbo e no Large. São diagnósticos intermediários. Não somar aos erros finais nem atribuir causalidade à interpolação.

## Todos os perfis

Cada combinação de caso e hipótese recebe um parecer compartilhado pelos perfis que a produziram. As 48 hipóteses de fala distintas correspondem a 160 saídas de triagem. Controles e janelas ficam separados. Nas seis variantes validadas, a invariância das saídas mantém a classificação em cada regime e fundo, com três repetições frias e cinco quentes por caso. Os demais perfis têm uma passagem exploratória.

F/L/C conta fiéis, leves e críticos em oito falas. Cot./longo separa críticos entre sete cotidianos e um longo. Titular indica críticos humanos sobre falas avaliadas pelo titular naquele perfil, uma seleção parcial. FP conta os dois controles com saída indevida. As classes são **marcações em casos críticos**, inclusive problemas coexistentes de menor gravidade. Cada classe conta no máximo uma vez por caso. Não há contagem individual de cada ocorrência dentro do texto. CPU designa Small Q8_0 na CPU, small designa o mesmo modelo em CUDA.

| Perfil | F/L/C | Cot./longo | Titular | FP | Classes nas falas críticas |
| --- | --- | --- | --- | --- | --- |
| cpu-integral-sem | 0/2/6 | 5/1 | 1/3 | 2 | Invenção 2, Omissão factual 1, Nome 1, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Outro 1 |
| cpu-integral-vad | 0/2/6 | 5/1 | 2/3 | 0 | Invenção 1, Nome 2, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Outro 2 |
| cpu-progressiva-sem | 0/2/6 | 5/1 | 1/3 | 2 | Invenção 2, Omissão factual 2, Nome 1, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Duplicação 1, Perda na junção 1 |
| cpu-progressiva-vad | 0/2/6 | 5/1 | 2/3 | 0 | Invenção 1, Omissão factual 1, Nome 2, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Duplicação 1, Perda na junção 1, Outro 1 |
| large-integral-sem | 4/4/0 | 0/0 | 0/3 | 2 | — |
| large-integral-vad | 4/3/1 | 0/1 | 0/3 | 0 | Nome 1, Duplicação 1 |
| large-progressiva-sem | 4/3/1 | 0/1 | 0/3 | 2 | Omissão factual 1, Nome 1, Duplicação 1, Perda na junção 1 |
| large-progressiva-vad | 4/3/1 | 0/1 | 0/3 | 0 | Omissão factual 1, Nome 1, Duplicação 1, Perda na junção 1 |
| small-integral-sem | 0/2/6 | 5/1 | 1/2 | 2 | Invenção 2, Omissão factual 1, Nome 2, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Outro 1 |
| small-integral-vad | 0/2/6 | 5/1 | 2/3 | 0 | Invenção 1, Nome 2, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Outro 2 |
| small-progressiva-sem | 0/2/6 | 5/1 | 1/2 | 2 | Invenção 2, Omissão factual 2, Nome 2, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Duplicação 1, Perda na junção 1 |
| small-progressiva-vad | 0/2/6 | 5/1 | 2/3 | 0 | Invenção 1, Nome 2, Termo técnico 5, Quantidade 1, Pontuação 1, Início 1, Duplicação 1, Perda na junção 1, Outro 1 |
| turbo16-integral-sem | 3/2/3 | 2/1 | 1/4 | 2 | Nome 1, Termo técnico 1, Outro 2 |
| turbo16-integral-vad | 5/1/2 | 2/0 | 1/4 | 0 | Termo técnico 1, Outro 2 |
| turbo16-progressiva-sem | 3/2/3 | 2/1 | 1/4 | 2 | Omissão factual 1, Termo técnico 1, Duplicação 1, Perda na junção 1, Outro 2 |
| turbo16-progressiva-vad | 4/1/3 | 2/1 | 1/4 | 0 | Omissão factual 1, Negação 1, Nome 1, Termo técnico 2, Duplicação 1, Perda na junção 1, Outro 2 |
| turbo8-integral-sem | 3/2/3 | 2/1 | 1/4 | 2 | Nome 1, Termo técnico 1, Outro 2 |
| turbo8-integral-vad | 5/1/2 | 2/0 | 1/4 | 0 | Termo técnico 1, Outro 2 |
| turbo8-progressiva-sem | 3/2/3 | 2/1 | 1/4 | 2 | Omissão factual 1, Negação 1, Nome 1, Termo técnico 1, Duplicação 1, Perda na junção 1, Outro 2 |
| turbo8-progressiva-vad | 4/1/3 | 2/1 | 1/4 | 0 | Omissão factual 1, Negação 1, Nome 1, Termo técnico 2, Duplicação 1, Perda na junção 1, Outro 2 |

## Aceite da A3 pessoal

O titular aceitou a [avaliação mista](a3.md). Os 65 itens estão classificados, sem dúvidas pendentes. A origem dos 50 pareceres assistidos continua distinta das 15 confirmações pessoais. A classificação da instrução técnica no Turbo e do nome no longo do Large veio da análise assistida.

A triagem cobriu 20 perfis. A validação comparou Large v3 Q8_0 e Turbo FP16 em CUDA e Small Q8_0 em CPU, todos integrais com e sem VAD, a frio e a quente nos dois fundos. As [tabelas](tabelas-a3.md) e as classes acima sustentam a seleção de **Large v3 Q8_0 e Turbo FP16, ambos integrais com VAD em CUDA**. A3 concluída para o ajuste de uma voz. Os críticos observados continuam registrados. A qualidade final do produto permanece em aberto. A reserva não foi aberta e a A4 não foi iniciada.
