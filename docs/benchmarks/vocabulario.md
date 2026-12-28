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

Ainda não rodou.
