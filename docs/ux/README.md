# Fio · Visual aprovado do editor

**Aprovado por Rennan em 23/12/2026**, após duas rodadas locais. Rennan comparou três direções, escolheu o Fio e pediu ajustes. O [protótipo](fio.html) é a referência para a [D4](../plans/d0.md#d4--janela-do-editor) e as etapas seguintes. Não é código do produto.

Baixe o arquivo e abra com dois cliques. Funciona sem internet, com voz simulada e textos inventados. A barra preta embaixo só serve para trocar estado, tema, fundo e escala.

**Regra de mudança.** O que está aqui foi aprovado. Diferença de aparência, cor ou animação na janela real precisa ser mostrada a Rennan antes. Quando este documento e o protótipo divergirem, vale o protótipo.

## A ideia

A voz é um fio. Durante a gravação ele vibra como uma corda. Na pausa, assenta e vira a linha do tempo da fala. Passar o mouse na linha acende a palavra correspondente, e passar na palavra acende o trecho da linha. Clicar na linha põe o cursor naquela palavra. No protótipo essa ligação é uma estimativa pela posição no texto.

## Cores

| Uso | Claro | Escuro |
| --- | --- | --- |
| Fundo da janela | `#ffffff`, 93% opaco | `#141517`, 92% opaco |
| Texto | `#15171b` | `#f3f3f1` |
| Texto secundário | `#5c636e` | `#a8acb3` |
| Linha em repouso | `#dfe2e7` | `#34373c` |
| Botão e aviso | `#f0f2f5` | `#2a2d31` |
| Voz, gravação e chegada do texto | `#e0361f` | `#ff6a52` |
| Só a palavra **Gravando** | `#c2182b` | `#ff6a52` |
| Reformulação, foco e revisão ligada | `#0b63d8` | `#78b0ff` |
| **Atenção, em laranja** | `#be4100` | `#ff9d52` |
| Seleção e trecho consultado | `#cfe1fb` | `#1f447a` |
| Palavra ligada à linha do tempo | `#ffd9d2` | `#6a2a20` |
| Confirmar, consulta e notas | `#15171b` com texto branco | `#f3f3f1` com texto `#15171b` |

O laranja substitui o âmbar previsto antes, inclusive nos erros, na espera do microfone e no tempo acabando. Foi a cor escolhida por Rennan entre seis opções.

## Medidas

Em pixels a 100% de escala.

| Item | Valor |
| --- | --- |
| Janela | 660 de largura, cantos, sombra e desfoque do Windows. O protótipo usa 18 e 28 |
| Redimensionar | De 380 a 900 de largura. O texto cresce até 250 de altura e depois rola |
| Texto | Segoe UI Variable, 20, entrelinha de 1,6 |
| Topo e dicas | 14 e 13 |
| Faixa do fio | 74 de altura |
| Botões principais | 44 de altura, cantos de 12, com o atalho escrito |
| Modo pequeno | 380 por 56. Com erro, 424. Com nota, 430 |
| Sublinhado | Reto, 2, na reformulação. Ondulado, 1,5, na atenção, sem falha nas letras |

Reservar 10 abaixo da última linha do texto, para o ondulado não ser cortado.

## Animações

| Momento | O que acontece | Duração |
| --- | --- | --- |
| Palavra ditada | Chega da direita para a esquerda, com as letras juntando, opacidade subindo, desfoque e vermelho sumindo. As letras mais distantes começam mais borradas. Uma linha vermelha passa por baixo | 0,5 s, linha em 1,1 s |
| Gravando | A corda vibra com o volume da voz | Contínua |
| Pausa | A corda assenta e vira linha do tempo | Cerca de 0,5 s |
| Transcrevendo | Um brilho vermelho percorre a **linha do tempo**, porque o trabalho é no áudio | Até terminar |
| Revisando | Um brilho vermelho percorre o **texto**, porque o trabalho é no texto | 1,7 s por volta |
| Correção | Surge borrada e vermelha e assenta no lugar, sem seleção azul | 0,9 s |
| Restaurar e desfazer | Troca com um desfoque curto | 0,28 s |
| Abrir, mudar de tamanho | Movimento rápido que desacelera, curva `(0.2, 1, 0.3, 1)` | 0,5 a 0,6 s |

Com as animações desligadas no Windows, tudo aparece direto no estado final.

## Estados e avisos

| Situação | Janela grande | Modo pequeno |
| --- | --- | --- |
| Abrindo | **Abrindo microfone** em laranja e a dica de esperar **Gravando** | Fio quase parado |
| Gravando | Estado em vermelho, tempo, palavras e corda | Corda, pausar e confirmar |
| Pausado | Texto editável, linha do tempo, destino e atalhos | Linha do tempo |
| Correções | Contador que leva à próxima. Consulta com o original e restauração | Só ao abrir |
| Erro | Cartão com o que houve, o que fazer e um botão. O texto continua visível | Cresce e mostra o triângulo à esquerda. Clicar abre o aviso. O cartão nunca aparece aqui |
| Rascunhos | Traços na lateral esquerda, que se abrem em lista | Só ao abrir |
| Tempo acabando | **restam 30 s** no lugar da contagem de palavras | **30 s** em laranja, à esquerda do fio |
| Conquista, texto inserido e palavra aprendida | Nota escura embaixo da janela, com um fio vermelho | O texto ocupa o lugar do fio por alguns segundos |
| Comando de voz | Nota curta embaixo da janela, também durante a gravação | Não interrompe o fio |

- **Conquistas nunca aparecem durante a gravação.** Elas vêm depois de confirmar.
- **Revisão.** O botão de estrela no topo liga e desliga. Desligado, fica riscado, cancela a revisão em andamento e vale só o texto do Whisper. A escolha permanece até a pessoa mudar.
- **Nada depende só de cor.** Atenção tem ondulado, ícone e texto. Erro tem triângulo e título.
- Se não houver espaço embaixo da janela, a nota deve aparecer acima. O protótipo não mostra esse caso.

Destino, inserção e comando de voz pertencem a E. Palavra aprendida pertence a F e conquistas a G. Aqui está só a aparência.

## Destinos e envio (E3)

**Aprovado por Rennan em 24/12/2026**, após três rodadas. O [complemento](fio-destinos.html) mostra só o que faltava para inserir, copiar e enviar. Vale a mesma regra de mudança, e ele também abre sem internet. Nada é inserido ou enviado de verdade. O botão **Copiar** usa a área de transferência. O programa já tem a inserção, a cópia quando não dá para inserir e os avisos delas, desde [E5](../plans/e0.md#resultado-de-e5), e **Desfazer** no aviso, desde [E6](../plans/e0.md#resultado-de-e6). A escolha entre inserir e copiar existe desde [E7](../plans/e0.md#resultado-de-e7), e a de enviar, com o site e as teclas, desde [E8](../plans/e0.md#resultado-de-e8).

**Antes de confirmar**

O botão do Mouse 5 deixa de se chamar **Confirmar** e passa a dizer o que vai fazer.

| Ação | Botão | Dica | Modo pequeno |
| --- | --- | --- | --- |
| Inserir | **Inserir**, com o sinal de certo | A de sempre | Sinal de certo |
| Copiar | **Copiar**, com duas folhas | **Só copia. Não insere** | Duas folhas |
| Inserir e enviar | **Inserir e enviar**, com um avião em bloco laranja de 36 × 34 | **Insere e aperta Enter**, ou a tecla escolhida | Avião em bloco laranja e a palavra **Enviar** |

- **Já se sabe que não dá para inserir.** O botão vira **Copiar** e a dica explica em laranja, como **Campo não reconhecido. Vai copiar**. No modo pequeno aparece o triângulo. Depois de copiar, a nota diz **Copiado, não inserido** e oferece **Reabrir**.
- **Texto longo** em um destino que cria anexos: **Longo. Pode virar anexo**. Se a ação for enviar, **Texto longo. Pode não enviar**.
- **Ditado reaberto:** **Já inserido antes** ou **Pode já estar no destino**, e o botão diz **Inserir de novo**.

**Escolher a ação.** **Destino** vira um botão, também em Alt + D. Ele abre uma lista de 372 de largura com as três ações e, no envio, as teclas Enter, Ctrl + Enter e Alt + Enter. A escolha vale para o programa ou site mostrado no título. Quando o envio não é seguro, a opção fica desligada e diz o motivo. Setas, Enter e Esc funcionam.

**Animações da entrega**

| Ação | O que acontece | Duração |
| --- | --- | --- |
| Inserir | O vermelho anda da esquerda para a direita, e as ondas somem atrás dele | 0,65 s. No pequeno, 0,9 s |
| Inserir e enviar | O vermelho anda igual, mas as ondas **ficam**, todas vermelhas. Só depois elas descem e viram uma linha vermelha, que sai pela direita. As ondas nunca voltam ao cinza no meio | 0,65 s, 0,34 s e 0,56 s. No pequeno, a saída leva 0,72 s |
| Copiar | O vermelho anda **da direita para a esquerda** e vai até o fim. A cópia vale desde o começo, e o aviso só chega depois da animação | 0,65 s. No pequeno, 0,9 s |

No modo pequeno, **Inserindo**, **Enviando** e **Copiando** chegam letra por letra, com a animação das palavras ditadas. Cada letra espera a onda ou a linha sair daquele ponto. **Copiando** fica à direita, porque é por ali que a onda começa a sumir. As durações são da aparência: a escrita no destino não espera por elas.

**Resultados**

| Resultado | Nota |
| --- | --- |
| Inserido | A já aprovada, com **Desfazer** |
| Copiado | **Copiado**, com a contagem e **Cole com Ctrl + V** |
| Enviado | **Inserido e Enter enviado**, com o pedido de conferir se a mensagem saiu. Sem **Desfazer** |
| Não conferido | **Não conferido no OpenCode**, com olho laranja, fio **ondulado** e **Reabrir** |
| Possível anexo | **Pode ter virado anexo no Claude Code**, na mesma forma |
| Inserido sem enviar | **Inserido, mas não enviado**, com triângulo e o motivo |
| Envio incerto | **Enter sem confirmação**, com olho e o pedido de olhar antes de enviar de novo |

Notas com olho ou triângulo somem em 10 s. As outras, em 7 s. Até E9, as primeiras ficavam até a próxima ação. Rennan pediu a mudança na sessão guiada de E10.

**Recusas.** Usam o cartão de erro, com **Não inserido** no lugar de **Atenção**, e o texto continua visível. São oito: campo não reconhecido, senha, programa de administrador, quebra de linha no terminal, programa sem resposta, área de transferência que não pode ser devolvida, tecla presa e destino que mudou. No modo pequeno, só o triângulo.

**Comandos de voz.** A chave fica no topo, ao lado da revisão, e começa desligada e riscada. Ligada, fica azul. Existe desde [E9](../plans/e0.md#resultado-de-e9). Uma fala com vários comandos mostra uma nota só, com até três nomes e **e mais 2**, e a contagem embaixo. Até 520 de largura, os botões do topo ficam mais juntos.

**Janela estreita.** Até 600 de largura, saem os nomes das teclas. Até 520, a dica ganha uma linha própria, e saem do topo o tempo, a contagem e os botões Desfazer e Refazer, que continuam no teclado.

**Cores novas.** Laranja sobre o preto dos botões e notas: `#ff9d52` no tema claro e `#be4100` no escuro. As demais são as já aprovadas.

## Conferência

Feita no Edge, com um roteiro automático e leitura das telas. São 60 verificações de uso, todas aprovadas: gravar, pausar, revisar, restaurar, desfazer, ditar no cursor, confirmar uma vez, cancelar, reabrir, rascunhos, erros nos dois tamanhos, notas e revisão desligada. A janela coube em 1366 × 768 a 100% e 150% e em 1920 × 1080 a 100% e 200%. Nenhum erro e nenhuma requisição de rede.

| Contraste no pior fundo | Claro | Escuro |
| --- | --- | --- |
| Texto | 15,3 | 12,4 |
| Texto secundário | 5,2 | 6,1 |
| Azul | 4,7 | 6,2 |
| Laranja | 4,5 | 6,7 |
| Vermelho | **3,8** no fio e no cursor, 5,2 na palavra **Gravando** | 4,9 |

**Complemento de E3.** Conferido no Edge em 24/12/2026, com 335 verificações sem falha: uso, teclado, sentido e fim das animações e encaixe de cada cena em 1366 × 768 a 100% e 150%, em 1920 × 1080 a 100% e 200% e com 500 e 380 de largura. Nenhum erro e nenhuma requisição de rede. Contraste calculado pelas cores, no pior fundo:

| Contraste | Claro | Escuro |
| --- | --- | --- |
| Dica e destino | 5,2 | 6,5 |
| Aviso em laranja | 4,6 | 7,2 |
| Apoio da lista de ações | 5,4 | 6,1 |
| Avião no bloco laranja, e ícone das notas | 8,7 | 4,8 |
| Chave de voz ligada | 4,7 | 6,7 |

Botões desligados ficam a 40% e não entram nessa conta. Leitor de tela, alto contraste e escala real só podem ser conferidos na janela do programa.

**Decisões de 23/12/2026, antes da D4**

Rennan aprovou os seis pontos em aberto. Onde divergem do protótipo, valem estes.

1. No tema claro, só a palavra **Gravando** escurece para `#c2182b`. O fio, o cursor e o resto não mudam.
2. O laranja da atenção continua o mesmo.
3. O tema inicial segue o do Windows. A pessoa também pode fixar claro ou escuro pelo botão direito no ícone da bandeja, sem mudar o tema do computador. Não há botão para isso na janela.
4. Os cantos, a sombra e o desfoque são os do Windows.
5. O fundo continua 93% opaco no claro e 92% no escuro.
6. No modo pequeno, o tempo acabando aparece em laranja à esquerda do fio.

A [D4](../plans/d0.md#resultado-de-d4) comparou a janela real com o protótipo nos temas [claro](janela-claro.png) e [escuro](janela-escuro.png). A [D6](../plans/d0.md#resultado-de-d6) fez o mesmo com os [rascunhos e o aviso Reabrir](rascunhos.png).

**Acessibilidade**

- A [D5](../plans/d0.md#resultado-de-d5) testou o teclado e os nomes para leitores de tela por programa. A [D10](../plans/d0.md#resultado-de-d10) conferiu o Narrador e o uso só por teclado com uma pessoa na janela real.
