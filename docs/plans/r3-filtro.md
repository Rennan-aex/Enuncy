# R3 · Regras do filtro que julga cada mudança

> **Quem escreve ou mede a prova não abre este arquivo.** Ele descreve o que o filtro aceita e recusa. Os números públicos estão em [r0.md](r0.md#resultado-da-terceira-versão-de-r3).

Terceira versão, de 26/12/2026. O código está em [changes.cpp](../../src/changes.cpp), e os exemplos, em [tests/changes.cpp](../../tests/changes.cpp) e nas 528 frases de [tests/changes.txt](../../tests/changes.txt).

## O que mudou de ideia

Na primeira prova, o filtro só aprovava o que o modelo propunha, palavra por palavra. Em 14 ditados o modelo acertou e o filtro recusou, e em outros 27 o modelo nem propôs a correção certa. Agora há dois caminhos:

1. **Confirmado pelo modelo.** A troca tem um tipo reconhecido e o modelo escreveu o mesmo.
2. **Montado pelo filtro.** A frase do ditado basta para saber a correção. O modelo pode ter ficado calado, reescrito a frase ou errado o tempo do verbo.

O texto do modelo continua sem entrar direto. O catálogo da v5.1 não mudou e vale quando os dois tocam o mesmo lugar. Se o catálogo recusa a resposta inteira por mudar palavras demais, a segunda camada ainda confere palavra por palavra. Resposta vazia, com código ou com mais que o dobro do tamanho não confirma nada.

## O que cada tipo aceita

| Tipo | Sem o modelo | Só com o modelo |
| --- | --- | --- |
| Concordância | Sujeito plural claro antes do verbo. Verbo que vem antes, como "chegou as peças" e "vai faltar dois copos". "Foi cancelado todas as aulas". Haver e fazer sem sujeito, com "mais de", "cerca de" e "uns". "A gente vamos". "Os menino" quando há um verbo depois, ou quando o modelo passou o artigo para o singular | O resto dos nomes, adjetivos e verbos. "Eu e o Fábio precisamos". Verbo depois de "que" e da oração que ele abre |
| Repetição | Artigos, preposições e pronomes pequenos. Frase recomeçada com hesitação no meio | Outras palavras. Pronome, "não" e número por extenso repetidos, fora de códigos. Frase recomeçada só com vírgula |
| Hesitação | "Hum", "ahn", "ééé" e parecidos, quando a palavra ao lado mostra que a vírgula não faz falta | Entre duas palavras cheias, em que a vírgula pode ser de lista. "Ah" |
| Vírgula | Antes de "mas" e "porém" em frase longa | Depois da oração que começa com "se", "quando" e parecidas, mesmo ao lado de item protegido. Cumprimento e nome. Nome no começo de um pedido com "por favor". Lista de palavras simples. A primeira das duas vírgulas de "minha irmã, que mora longe, vem" |
| Acento | "Ele esta" e "o avo" | Qualquer palavra de cinco letras ou mais que só existe com acento |
| Palavra parecida, em laranja | "Agente vai", "daqui há", "acerca" sem "de", "concertar", "sessão de roupas", "vou por o casaco", "porque" no começo de pergunta e junções como "derrepente" | "Mais" e "mas", "sei por que", "há dois anos", "à" e pares como "tráfego" e "tráfico" |
| Correção falada, em laranja | Sempre. O modelo não decide nada aqui | — |

## Correção falada

A correção tem três partes: o pedaço antigo, o aviso e o pedaço novo.

**O aviso** pode ser "não", "digo", "quer dizer", "ou melhor", "aliás", "corrigindo", "desculpa", "perdão", "opa", "pera", "errei", "me confundi", "na verdade" e parecidos, sozinhos ou em sequência, e com "ah" ou "é" na frente.

**A pausa** antes dele pode ser vírgula, ponto, ponto e vírgula, travessão ou reticências, porque o Turbo escreve todas. Quando falta uma pausa, a regra fica mais dura:

| O que o Turbo escreveu | O que o filtro faz |
| --- | --- |
| "Na quarta. Não. Na quinta de manhã." | Corrige. A maiúscula que só abria a frase vira minúscula, e a de nome fica |
| "Na quarta Não, na quinta" | Corrige, porque o "Não" com maiúscula mostra que a pessoa parou |
| "Dois pacotes de arroz quer dizer, três pacotes" | Corrige se os dois lados são do mesmo tipo e contam a mesma coisa |
| "Na quarta, não na quinta" e "na quarta não, na quinta" | **Não mexe.** Pode ser negação de verdade |
| "Na sexta, não. No sábado." | **Não mexe.** Já é a frase toda |

**O pedaço novo** substitui o antigo quando os dois são do mesmo tipo: a mesma palavra de ligação ou outra do mesmo lugar, dia e dia, mês e mês, número e número, nome e nome ou cor e cor. Com aviso claro, também duas palavras de mesmo final. Se há mais de um candidato, vem primeiro o que tem o mesmo tipo de valor.

**O que a pessoa não repetiu continua.** Cada pedaço tem um lugar na frase, como dia, hora, parte do dia, "de", "para" ou "em", e só sai o que ocupa o mesmo lugar do novo:

- "dois pacotes de arroz, quer dizer, três pacotes" vira "três pacotes de arroz", e "um pacote, digo, dois" vira "dois pacotes";
- "às três da tarde, não, às quatro" vira "às quatro da tarde", mas "não, às 16h" tira "da tarde";
- "vinte reais por mês, digo, trinta" vira "trinta reais por mês", e o mesmo vale para "%";
- "no sábado, não, sexta" vira "na sexta".

**Fica como está quando não dá para saber:**

- negação, "ou" ou condição antes de um "não", e "não", "sim", "também", "ainda", "já" ou "só" no pedaço novo;
- pergunta, menos quando só termina em ", tá?" ou parecido;
- pedaço novo que é uma oração inteira;
- dia contra lugar e outros tipos misturados;
- artigo que não combina com o nome novo;
- coisa contada diferente, como "três caixas de leite, digo, quatro garrafas";
- dono que pode ter mudado, como "a Cláudia do RH, digo, a Cleide";
- "quer dizer" que explica, como "essa placa quer dizer";
- frase sobre palavras, como "quando eu disser" e "escreve assim".

## Som igual e repetição, terceira versão

- **Pares que dependem do assunto.** "Concerto" e "conserto", "acento" e "assento", "sessão", "seção" e "cessão", "comprimento" e "cumprimento", "dispensa" e "despensa" e outros só trocam quando a frase tem uma palavra que mostra o assunto e nenhuma que aponte para o outro. Sem essa palavra, ficam. "Concerto de piano" não muda.
- **Pela gramática da frase.** "Ela trás", "viajem longa", "nada haver", "não da para", "lobo mal" e "aonde" com verbo parado.
- **Repetição de duas a quatro palavras** sem pausa, como "a carteira a carteira". Se o trecho tem "muito", "não" e parecidos, fica.
- **Recomeço** com "né", "tipo", "assim", "sabe" ou "então" entre as duas vezes, e "uh" e "ã" sozinhos.

## Proteções que continuam

- Número, data, negação, pronome e nome não são acrescentados, trocados nem movidos fora da correção falada. A exceção é "mais" que devia ser "mas", só com vírgula antes e com o modelo de acordo.
- Aspas, endereços e pedidos ao pé da letra deixam o trecho inteiro de fora.
- Pergunta não recebe concordância montada pelo filtro. "Quantos estados tem a região" fica igual, porque quem tem pode vir depois.
- Se mais de um terço das palavras da frase mudaria, ela fica como está. Concordância e correção falada não contam, porque têm conferência própria.
- Duas mudanças nunca tocam a mesma letra. Na dúvida, vale a correção falada, e depois a primeira.
- Toda mudança tem destaque e pode ser desfeita sozinha.

## Como foi conferido fora do ajuste

Estas medidas guiaram as regras e **não são prova**. O Qwen não rodou, então a resposta do modelo foi imitada.

- **Frases próprias.** De 145 escritas depois das regras principais e julgadas com o modelo calado, 136 saíram certas na primeira vez, contra 108 com a segunda versão. As falhas viraram regra, ou a frase ficou como limite.
- **Modelo calado.** Nas 32 correções faladas do ajuste, o resultado é o mesmo sem a resposta do modelo. Entre os casos de som igual, 3 de 18 só saem com ela.
- **Texto já certo.** Nos documentos do repositório, com 98 mil palavras, as mudanças restantes estão em títulos, tabelas e nas frases com erro de R5. Nenhuma é de som igual.
- **Resposta estragada.** Em 22.380 respostas estragadas de propósito, 443 ainda causaram mudança em texto certo, contra 470 com a segunda versão. Quase todas são vírgulas.

## Limites conhecidos

- "Começou as obras", "o grupo de alunos chegaram" e "ela e o marido viaja" ficam como estão.
- "A segunda à direita, não, a terceira" fica como está.
- "Chama o Bruno. Não. Breno." fica como está. Com vírgulas no lugar dos pontos, corrige.
- "Me traz um café sem açúcar, não, um chá" fica como está, porque o filtro não sabe se o chá é sem açúcar.
- Em "os menino da rua", se o nome não tem plural seguro e o modelo não ajuda, só o verbo pode mudar.
- "Quatro pães, digo, cinco" depende de um aviso. Correção sem aviso, só com a pausa, não é tratada.
