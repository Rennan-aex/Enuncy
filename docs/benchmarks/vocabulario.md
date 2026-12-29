# F11 · Medida do vocabulário no motor

Critérios e método escritos antes de qualquer rodada, em 28/12/2026. As [falas](vocabulario.txt) e este texto até **Resultado** não mudam depois do primeiro resultado. O [plano](../plans/f0.md#f11--vocabulário-no-motor-de-fala) traz os limites de aprovação.

## O que é comparado

- **Sem:** o motor como o produto usa hoje, e depois a troca do dicionário no texto.
- **Com:** o mesmo motor com o vocabulário como texto inicial, e depois a mesma troca.
- O motor é o Turbo na placa de vídeo, com o código do produto e uma única diferença, o campo `initial_prompt`. `carry_initial_prompt` fica desligado, como no padrão, para não tirar do motor o que já foi dito em uma fala longa.
- O vocabulário é a lista das grafias certas, na ordem do arquivo, assim: ` Thayná, Rennan, Kauê.` Entram os termos que cabem inteiros em 200 tokens, contados por `whisper_tokenize`. As variantes não vão ao motor.
- **Dos 40 termos, 17 têm variantes e 23 não.** Vinte são os de F9, sem alteração, e três deles já não tinham. Os outros 20 estão como ficam quando a pessoa digita só o nome. Uma lista só com variantes certas esconderia o ganho, e uma só sem elas o aumentaria.
- Voz sintética do Windows em português, Maria e Daniel alternados a cada duas falas, para cada metade dos termos ter as duas vozes. A fala é lida como se pronuncia. Cada fala roda três vezes de cada jeito, com a ordem alternada, no mesmo processo, depois de um aquecimento descartado.
- O detector de fala vem antes, como no produto. O que ele considera silêncio não chega ao motor.
- **Transcrever mesmo assim**, usado quando o detector não achou voz, não levaria vocabulário. Os ruídos também rodam desse jeito, só para informação.

## O que é contado

| Item | Regra |
| --- | --- |
| Nome certo | O termo da fala aparece no texto final como palavra inteira, com a mesma grafia, acento e maiúscula. Uma vez por fala. Na dúvida entre rodadas, só vale se as três concordarem |
| Ganho | Nomes certos **com** menos nomes certos **sem**, nas 40 falas. Um nome que se perdeu desconta |
| Termo inventado | Qualquer termo do dicionário no texto final **com** de uma das 60 falas comuns ou dos 10 áudios sem fala, em qualquer rodada. Também conta qualquer texto em um áudio sem fala que saía vazio **sem** |
| Erro de sentido novo | Nas 110, uma palavra trocada, perdida ou acrescentada que muda o que foi dito, presente **com** e ausente **sem**. Inclui número, negação, data e um nome trocado por outro, mesmo que seja do dicionário. Um nome comum que ganha a grafia de um termo parecido também conta, como "Rafaela" virar "Raphaela" |
| O que não conta como erro de sentido | Pontuação, maiúscula, número por extenso ou em algarismo e outra grafia do próprio nome dito, que já conta em nome certo |
| Tempo | Para cada uma das 100 falas, a mediana das três rodadas, medida em volta da transcrição. Depois, a mediana das 100. A razão é **com** dividido por **sem** |

As diferenças são julgadas em pares com os lados sorteados, sem saber qual tem vocabulário, e só depois identificadas.

**Aprova** só com ganho de ao menos 8, zero termo inventado, zero erro de sentido novo e no máximo 10% a mais no tempo. Faltando um, reprova, sem nova tentativa com outros ajustes sobre as mesmas falas.

## Resultado

**Reprovado em 28/12/2026.** O vocabulário trouxe 6 nomes a mais, e o mínimo era 8. Os outros três critérios passaram. As falas e os critérios foram registrados antes, e a medida rodou uma vez, com autorização de Rennan, sem tela, som ou microfone.

| Critério | Limite | Medido | |
| --- | --- | --- | --- |
| Nomes a mais em 40 | Ao menos 8 | **6**: de 22 para 28, com 7 ganhos e 1 perdido | Reprova |
| Termo inventado, nas 60 comuns e nos 10 sem fala | 0 | 0 | Passa |
| Erro de sentido novo | 0 | 0 | Passa |
| Tempo, na mediana | Até 10% a mais | 2,9% a mais, de 168 para 173 ms | Passa |

Os 40 termos couberam em 143 tokens. As três rodadas deram sempre o mesmo texto.

| Texto sem vocabulário | Texto com vocabulário | Fala |
| --- | --- | --- |
| raíça | Raíssa | 5 |
| Vitor | Victor | 12 |
| Sofia | Sophia | 22 |
| Luiz | Luís | 28 |
| CloudCode | Claude Code | 31 |
| Cristian | Christian | 34 |
| Eloá | Heloá | 38 |
| Kauê | **Kaue**, perdido | 3 |

- **O motor sozinho melhora mais**, de 15 para 26 nomes. Boa parte disso o dicionário já resolvia no texto.
- **A perda vem da soma dos dois.** Sem vocabulário, o motor escreve "Cauê", que é uma variante conhecida. Com ele, escreve "Kaue", que não é.
- **Onze nomes erraram dos dois jeitos**, como Rennan, Phelipe, Matheus, Theresa e Raphael. O motor ficou com uma grafia mais comum. Uma variante no dicionário resolve cada um deles.
- **Das 14 diferenças julgadas**, duas tinham erro de sentido, "raíça" e "anunciar" no lugar de "enunciar". As duas eram do lado sem vocabulário.
- **Sem fala.** O detector barrou nove dos dez áudios. Na fala ao contrário, os dois lados escreveram sílabas repetidas, sem nenhum termo.
- **Transcrever mesmo assim**, só para informação: com o vocabulário, o ruído alto virou "Thaí, Thaí, Thaí" até o fim. Quem retomar a ideia não deve mandar o vocabulário nesse caso.

**Limites.** Voz sintética, frases curtas e só uma forma de escrever a lista. Isso não diz como seria com a voz de Rennan. Pela regra do plano, não há nova tentativa com outros ajustes sobre as mesmas falas.
