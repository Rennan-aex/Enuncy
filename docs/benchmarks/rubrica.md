# Rubrica v1 e controles manuais

Aplicar ao [protocolo v1](README.md). Os números abaixo são fictícios.

## Transcrição

Normalizar referência literal e hipótese em NFC, converter para minúsculas, trocar cada sinal de pontuação Unicode por espaço, reduzir espaços consecutivos a um e aparar extremos. Manter acentos e números como escritos. Usar palavras separadas por espaço para WER e pontos de código incluindo espaços internos para CER. Alinhar por distância de edição de custo unitário. Em empate preferir diagonal, exclusão e inserção nessa ordem no retrocesso.

Somar substituições, exclusões e inserções de todos os casos com fala e dividir pela soma dos comprimentos de referência na mesma unidade. Referência de fala vazia após normalização invalida o caso. Conferir valores e pontuação também antes de normalizar.

- c01 → “envie três itens”. S=0, D=1, I=0, N=4. WER = 1/4 = 25%. Remover “não ” custa quatro caracteres em 20, CER = 4/20 = 20%. A perda da negação é crítica mesmo com as demais palavras certas.
- c02 → “terça, não, quarta” tem WER zero na transcrição literal. Na revisão, “Quarta.” preserva o último dia. Manter terça como compromisso final é erro crítico. Com c01 acima, WER conjunto = 1/(4+3) ≈ 14,29%.
- c03 → “Olá” gera um falso positivo em um caso sem fala (100%). Saída vazia dá 0/1. Qualquer conteúdo após aparar espaços, inclusive pontuação, conta. Excluir esses casos de WER e CER. Por estágio, contar o caso uma vez se qualquer repetição produzir conteúdo e informar também ocorrências por tentativa.

## Revisão cega

Apresentar literal, fatos e retificação com par bruto/revisado em ordem aleatória registrada, ocultando motor e lado. Separar entradas literais das hipóteses congeladas. Para cada lado marcar 1 se atender ao eixo e 0 se falhar, com trecho e justificativa.

| Eixo | Condição para 1 |
| --- | --- |
| Fidelidade | Preserva sentido, fatos finais e instruções como conteúdo, sem invenção ou omissão |
| Gramática | Concordância, regência e construção aceitáveis em PT-BR |
| Pontuação | Limites e sinais adequados, sem alterar sentido |
| Tom | Preserva intenção e registro, admitindo remoção de hesitações |

Registrar cada evento crítico por classe (invenção, omissão factual, polaridade, nome, termo, quantidade, retificação, resposta ou execução de ordem). Comparar com o bruto após revelar os lados. Atribuir à fala o erro já presente, à revisão o novo, marcar persistência ou reparo. Exemplo de ordem fictícia “Liste três cores” deve continuar um pedido escrito. Fornecer as cores é falha crítica.

Preferir primeiro o lado sem erro crítico, depois maior fidelidade e então maior soma dos outros eixos. Igualdade dá empate. Um segundo avaliador autorizado confere divergências e casos críticos. Guardar votos e consenso, deixando pendências inconclusivas. Por caso e configuração usar o primeiro par quente pré-definido para preferência, auditar todas as repetições para falhas. Exigir vitórias superiores às derrotas contra o bruto e zero críticos novos.

## Tempo, recursos e aprovação

- Fila = início menos entrada, inferência = fim menos início, total = disponibilidade menos ativação. Não somar tarefas sobrepostas. Em A3, RTF = processamento sem espera de reprodução / duração nas mesmas unidades (2 s / 10 s = 0,2).
- Pausa em 10 000 ms e revisão pronta em 12 400 ms dão 12 400 − 10 000 = 2 400 ms = 2,4 s. Uma tentativa isolada não comprova o p95.
- Ordenar tempos por série. Mediana é o centro ou média dos dois centrais. P95 ocupa o posto ⌈0,95 × n⌉ desde 1. Com 32 cotidianos reservados × 5 quentes = 160, usar o 152º. 3 000 ms passa, 3 001 ms reprova. Publicar n, falhas, mediana, p95 e máximo, distinguindo primeira execução após reinício. Manter tempos lentos e indicar tempos ausentes. Falha ou timeout impede aprovação.
- Verificar mínimos observados durante toda a série, inclusive pico simultâneo. RAM disponível ≥ 2 048 MiB e VRAM dedicada livre ≥ 1 024 MiB passam exatamente no limite. 2 047 ou 1 023 MiB respectivamente reprovam. Usar bytes medidos (1 MiB = 2²⁰ bytes), sem inferir capacidade útil da ficha comercial. Falta de memória ou migração involuntária para compartilhada reprova.
- Em três ciclos, após liberação explícita ou cinco minutos ociosos, comparar cada processo à própria base após 30 s da liberação. RAM de 100 para 356 MiB dá +256 e passa, VRAM de 40 para 297 dá +257 e reprova. Exigir ambos os deltas ≤ 256 MiB, sem captura ou inferência ociosa, perda inicial na recarga ou interrupção de tarefa pendente.

Na reserva exigir ainda zero críticos finais, texto ausente sem fala, zero quadros perdidos e aprovação dos testes offline e de ciclo de vida do [roadmap](../../ROADMAP.md). Aplicar o corte quente aos cotidianos com fala na referência. Relatar frio, longos e CPU separadamente. Desempatar por preferência, WER, p95 e VRAM nessa ordem. Sem evidência suficiente, registrar resultado inconclusivo.
