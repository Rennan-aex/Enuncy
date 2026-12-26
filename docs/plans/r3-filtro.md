# R3 · Regras do filtro que julga cada mudança

> **Quem escreve ou mede a prova não abre este arquivo.** Ele descreve o que o filtro aceita e recusa. Os números públicos estão em [r0.md](r0.md#resultado-da-segunda-versão-de-r3).

Segunda versão, de 26/12/2026. O código está em [changes.cpp](../../src/changes.cpp), e os exemplos, em [tests/changes.cpp](../../tests/changes.cpp).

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

A pausa precisa vir seguida de um aviso: "não", "digo", "quer dizer", "ou melhor", "aliás", "corrigindo", "desculpa", "perdão", "opa", "pera", "minto" e parecidos, sozinhos ou em sequência. "Não" sem vírgula depois é contraste e fica como está.

O pedaço novo substitui o antigo quando os dois são do mesmo tipo:

- começam com a mesma palavra ou com outra do mesmo lugar, como "no" e "na";
- são dia e dia, mês e mês, número e número, nome e nome ou cor e cor;
- com aviso claro, são duas palavras de mesmo final.

O que a pessoa não repetiu continua: "às três da tarde, não, às quatro" vira "às quatro da tarde", e "vinte reais, digo, trinta" vira "trinta reais". "No sábado, não, sexta" vira "na sexta".

**Não mexe** quando há negação, "ou" ou condição antes de um "não"; "não" ou "sim" no pedaço novo; pergunta; o pedaço novo é uma oração inteira; dia contra lugar ou outros tipos misturados; artigo que não combina com o nome novo; ou a frase fala de palavras, como "quando eu disser".

## Proteções que continuam

- Número, data, negação, pronome e nome não são acrescentados, trocados nem movidos fora da correção falada. A exceção é "mais" que devia ser "mas", só com vírgula antes e com o modelo de acordo.
- Aspas, endereços e pedidos ao pé da letra deixam o trecho inteiro de fora.
- Pergunta não recebe concordância montada pelo filtro.
- Se mais de um terço das palavras da frase mudaria, ela fica como está. Concordância e correção falada não contam, porque têm conferência própria.
- Duas mudanças nunca tocam a mesma letra. Na dúvida, vale a correção falada, e depois a primeira.
- Toda mudança tem destaque e pode ser desfeita sozinha.

## Como foi conferido fora do ajuste

Estas medidas guiaram as regras e **não são prova**. O Qwen não rodou, então a resposta do modelo foi imitada.

- **Frases próprias.** De 60 escritas antes do último ajuste grande, 54 saíram certas com uma resposta perfeita do modelo e 35 com o modelo calado. O desempenho real deve ficar entre os dois.
- **Texto já certo.** Nos documentos do repositório, com 96 mil palavras, restaram quatro mudanças, em títulos soltos, tabelas e uma correção falada citada.
- **Resposta estragada.** Nos 120 ditados certos e em outras frases certas, 60 respostas estragadas para cada um. Sobraram poucas mudanças, quase todas vírgulas em lugares que o modelo teria de errar.

## Limites conhecidos

- "Começou as obras", "o grupo de alunos chegaram" e "ela e o marido viaja" ficam como estão.
- "A segunda à direita, não, a terceira" fica como está.
- Em "os menino da rua", se o nome não tem plural seguro e o modelo não ajuda, só o verbo pode mudar.
- "Quatro pães, digo, cinco" depende de um aviso. Correção sem aviso, só com a pausa, não é tratada.
