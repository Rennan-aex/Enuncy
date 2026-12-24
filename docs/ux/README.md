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

## Conferência

Feita no Edge, com um roteiro automático e leitura das telas. São 60 verificações de uso, todas aprovadas: gravar, pausar, revisar, restaurar, desfazer, ditar no cursor, confirmar uma vez, cancelar, reabrir, rascunhos, erros nos dois tamanhos, notas e revisão desligada. A janela coube em 1366 × 768 a 100% e 150% e em 1920 × 1080 a 100% e 200%. Nenhum erro e nenhuma requisição de rede.

| Contraste no pior fundo | Claro | Escuro |
| --- | --- | --- |
| Texto | 15,3 | 12,4 |
| Texto secundário | 5,2 | 6,1 |
| Azul | 4,7 | 6,2 |
| Laranja | 4,5 | 6,7 |
| Vermelho | **3,8** no fio e no cursor, 5,2 na palavra **Gravando** | 4,9 |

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
