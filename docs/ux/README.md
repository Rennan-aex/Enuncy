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
| Modo pequeno | 380 por 56. Com erro, 424. Com nota, 430. Sem o motor, ou em um computador que não o carrega, a janela já abre grande, com o motivo escrito, desde [H5](../plans/h0.md#resultado-de-h5) |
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
| Nota do dicionário | Desce de trás do aviso da entrega enquanto surge, com opacidade e posição | 0,5 s, meio segundo depois do aviso |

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
| Inserido | A já aprovada, com **Desfazer**. No modo pequeno, o botão de confirmar vira **Desfazer**, com a seta para trás, ou **Reabrir**, se não deu para conferir. Ideia de Rennan, desde [G7](../plans/g0.md#resultado-de-g7) |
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

## Painéis, bandeja e aprendizado (F1)

**Aprovado por Rennan em 26/12/2026**, na primeira rodada, sem ajuste no visual. O [protótipo](paineis.html) mostra as 12 páginas, o menu e o ícone da bandeja, os avisos de aprendizado, a estrela com três modos e três sons. Vale a mesma regra de mudança. Abre com dois cliques e sem internet. Nada é guardado, o nível do microfone é simulado, e os nomes, textos e números são inventados. No programa já existem o menu, o ícone, os avisos e as 12 páginas. Onze vieram de [F4](../plans/f0.md#resultado-de-f4) a [F12](../plans/f0.md#resultado-de-f12), e **Estatísticas** veio em [G4](../plans/g0.md#resultado-de-g4).

**Organização escolhida: 1. Lista**, com as páginas à esquerda e o conteúdo à direita. Foi a recomendação aceita. O arquivo guarda também a segunda, **Início com busca**, só como registro. Ela não será programada.

A janela do ditado que aparece no arquivo é uma cópia do editor aprovado, só para mostrar as novidades. Para o editor, vale [fio.html](fio.html), e para os destinos, [fio-destinos.html](fio-destinos.html).

**Cores novas.** As outras são as já aprovadas.

| Uso | Claro | Escuro |
| --- | --- | --- |
| Fundo da página, sem transparência | `#ffffff` | `#141517` |
| Barra de título e lista de páginas | `#f5f6f8` | `#1a1c1f` |
| Contorno de controles e traços da lista | `#868d97` | `#767c85` |

Azul marca o que está ligado ou escolhido. Preto, ou branco no escuro, marca o botão principal. Vermelho fica só para a página atual, o que acabou de ser guardado e a gravação. Laranja é atenção.

**Medidas**, em pixels a 100%

| Item | Valor |
| --- | --- |
| Janela | 960 × 680, cantos de 10. Conferida também com 700 e 480 de largura |
| Barra de título | 40 de altura |
| Lista de páginas | 236 de largura, itens de 38, texto de 15, quatro grupos separados por 12 |
| Marca da página atual | Traço vermelho de 22 × 3. Os demais têm 12 × 3 |
| Título da página | 24, com o fio de 2 embaixo |
| Margem do conteúdo | 32 dos lados. Com menos de 720 de largura, 20 |
| Linha de ajuste | Nome de 15, explicação de 13, 13 acima e abaixo e uma linha de separação |
| Botão e lista de opções | 36 de altura, cantos de 9, texto de 14 |
| Chave | 44 × 24 |
| Menu da bandeja | 318 de largura, itens de 36, ou 30 quando falta altura |

Com menos de 720 de largura, a lista some e o título vira um campo que troca de página. Com até 560, o controle desce para baixo do nome.

**Movimentos**

| Momento | O que acontece | Duração |
| --- | --- | --- |
| Trocar de página | O traço vermelho desliza até a nova, e o conteúdo sobe 10 e aparece | 0,45 s e 0,32 s |
| Guardar um ajuste | Um vermelho passa no fio sob o título, e **Guardado** aparece ao lado | 0,9 s |
| Ligar uma chave | A bolinha desliza | 0,3 s |
| Conferir a pasta | O fio se enche de vermelho | Até terminar |

Com animações desligadas no Windows, tudo aparece no estado final.

### As 12 páginas

Os quatro grupos da lista são Geral a Desempenho, Comandos de voz a Destinos, Histórico e Estatísticas, e Privacidade e Importar e exportar. Os textos completos estão no protótipo, e valem como estão lá.

| Página | O que tem | Estados e textos que importam |
| --- | --- | --- |
| Geral | Pasta do motor de fala, **Iniciar com o Windows** e **Suspender atalhos** | Primeira abertura: **Falta o motor de fala**. Conferindo, com porcentagem e **Cancelar**. Ausente: **Pasta não encontrada**. Alterada: **Um arquivo mudou desde a última conferência**. Nos três últimos o microfone não abre |
| Transcrição e revisão | Três modos, exemplo do que cada um muda, pasta do revisor, estrela, prévia, exigir pausa e modelo em uso | **Regras e modelo** leva **Experimental**. Revisor sem pasta: valem as regras locais. Sem memória: o texto direto continua. Em uso. O modelo aparece sem escolha |
| Áudio e atalhos | Aparelho, teste de nível, quatro teclas, três formas de iniciar e **Restaurar teclas padrão** | Aparelho ausente: **O Enuncy não troca sozinho**, com **Usar o padrão do Windows**. Teste: **Microfone aberto**, até 10 s. Troca: **Aperte a nova tecla**. Conflito, tecla ocupada e tecla perigosa dizem o motivo, e a anterior continua. Toque duplo fica desligado quando a tecla é do mouse |
| Aparência e sons | Exemplo ao vivo, tema, opacidade de 80% a 100% (de 50% desde [F6](../plans/f0.md#resultado-de-f6)), largura, posição, animações, avisos de sucesso e sons | Larguras de 380, 660 e 900. Uma chave geral de sons e uma por grupo, com o desenho da onda e um botão para ouvir cada som, desde [F6B](../plans/f0.md#resultado-de-f6b) |
| Desempenho | Quatro perfis, dos quais o [Desempenho saiu em F6](../plans/f0.md#resultado-de-f6), o que cada perfil define, memória de RAM e vídeo e **Liberar agora** | Mudar um item passa para **Personalizado**. Sem modelo na memória, o botão vira **Carregar modelos** |
| Comandos de voz | Chave, frases de oito ações, **Restaurar frases padrão** e a explicação de **literalmente** | **A frase está vazia**. **“nova linha” já é de Nova linha**. **Só letras, números e espaços**. Uma ação sem frase não age. No programa desde [F7](../plans/f0.md#resultado-de-f7), que também recusa uma frase começada por **literalmente** |
| Dicionário | Busca, ordem, termos com variantes e uso, edição, regra por programa, pausa e **Limpar tudo** | Vazio: **Nenhum termo ainda**. Busca sem resultado. No limite: **5.000 de 5.000 termos**. Remover e limpar tudo valem com um clique e mostram **Desfazer** por 7 segundos. Pausado fica riscado. No programa desde [F9](../plans/f0.md#resultado-de-f9), com **Aprender com as correções** desde [F10](../plans/f0.md#resultado-de-f10) |
| Destinos | Programas e sites, a ação de cada um e as teclas do envio | Vazio: **Tudo usa Inserir**. Quando o texto não pode ser conferido, o envio fica desligado e a linha diz por quê. No programa desde [F7](../plans/f0.md#resultado-de-f7) |
| Histórico | Ditados por dia, busca, copiar, reabrir, apagar um ou o dia e **Salvar como texto** | Desligado, com **Ligar o histórico**. Ligado e vazio. Busca sem resultado. Apagar um ditado vale com um clique, e o aviso traz **Desfazer** por 7 segundos. **Apagar o dia** dá lugar a ✓ e ×, e também tem **Desfazer**. No programa desde [F8](../plans/f0.md#resultado-de-f8), com **Salvar como texto** desde [F12](../plans/f0.md#resultado-de-f12), que pergunta antes, porque o arquivo fica legível |
| Estatísticas | Hoje, semana e total, tempo, velocidade, tempo poupado, recordes e marcos | **No programa** desde [G4](../plans/g0.md#resultado-de-g4), com o [visual de G1](#estatísticas-e-conquistas-g1). O teste de digitação e o tempo poupado vieram em [G5](../plans/g0.md#resultado-de-g5). Comparações aparecem como aproximadas. Vazio: **Ainda sem números** |
| Privacidade | Histórico, rascunhos, recuperação e aprendizado, cada um com chave, espaço, pasta e apagar. **Apagar tudo**, no alto desde [F13](../plans/f0.md#resultado-de-f13), o que nunca é gravado e a lista de arquivos | Tudo começa desligado. Desligar com dados pergunta entre **Apagar agora** e **Manter guardado**. Apagar tudo pede confirmação. Arquivo em uso: **Um arquivo não foi apagado**. No programa desde [F8](../plans/f0.md#resultado-de-f8), com a linha do aprendizado desde [F10](../plans/f0.md#resultado-de-f10) |
| Importar e exportar | O que levar, **Salvar arquivo**, prévia do que muda, **Juntar** ou **Substituir** | Avisa que o arquivo **não é cifrado**. **Arquivo recusado**, sem mudar nada. **Importado** lembra o que ficou desligado. No programa desde [F12](../plans/f0.md#resultado-de-f12), que cita também os **rascunhos** entre o que um arquivo nunca liga e tem o botão **Ver Histórico** |

**Em qualquer página**

- **Arquivo que não se entende:** **O Enuncy não entendeu settings.json**, ou o arquivo daquela página. Mostra os padrões, bloqueia só ali e oferece **Abrir a pasta** e **Ler de novo**.
- **Falha ao guardar:** **Não deu para guardar**. A mudança vale até o Enuncy fechar, com **Tentar de novo**.
- **Ditado em curso:** a mudança vale a partir da próxima fala.
- **Item desligado:** sempre com o motivo ao lado.
- **Foco do teclado:** contorno azul de 2. Tab passa pelos controles, e setas mudam opções e páginas. Espaço e Enter acionam, e Esc fecha ou desiste.

### Bandeja

O ícone muda de forma junto com a cor: **fio** quando parado, **círculo vermelho cheio com o fio** quando grava e **fio cortado** quando suspenso. Foi desenhado para 16, 20, 24 e 32 pixels, em barra clara e escura.

**Fora da bandeja**, o programa e o instalador têm um ícone só: o fio parado, branco, sobre um quadro escuro. O fio sozinho sumiria em fundo claro ou escuro. Rennan pediu em 01/01/2027, antes de publicar. Ele está em [enuncy.ico](../../src/enuncy.ico), com nove tamanhos, e sai de [icone.py](../../scripts/icone.py).

O menu começa pelo estado e segue esta ordem. Cada item aparece só quando vale.

1. **Iniciar ditado**, com a tecla, **Abrir editor vazio** e **Abrir rascunhos**.
2. **Transcrever sem detector de fala** e **Descartar trecho sem texto**, só depois de um trecho sem texto.
3. **Reabrir último ditado**, **Apagar último ditado da memória** e **Desfazer última inserção**.
4. **Suspender atalhos** ou **Retomar atalhos**, e **Liberar modelos** ou **Carregar modelos**.
5. **Painéis** e **Sair**.

Os estados são **Pronto**, com ou sem rascunhos, **Gravando**, **Atalhos suspensos**, **Motor não encontrado** e **Trecho sem texto**. Os dois últimos ficam em laranja, com triângulo.

### Novidades na janela do ditado

| Situação | O que aparece |
| --- | --- |
| Palavra aprendida | Nota com um livro, **Rennan adicionado ao dicionário** e **Desfazer**. Aparece logo abaixo do aviso da entrega, com ele ainda à vista, e nunca durante a gravação. No modo pequeno, **Rennan no dicionário**, na mesma nota, abaixo da janela |
| Dúvida | **Sempre trocar “cloud” por “Claude”?**, com **Trocar sempre** e **Não** |
| Troca pausada | **Renan não será mais trocado**, com **Voltar a trocar**, depois de restaurar duas vezes |
| Mais de uma palavra | **3 palavras adicionadas ao dicionário**, com os nomes embaixo e um **Desfazer** só |
| Palavra trocada pelo dicionário | Sublinhado azul reto, como as regras locais. A consulta diz **Dicionário** e oferece **Restaurar o original** |

As notas chegam ao programa em [F10](../plans/f0.md#resultado-de-f10). O que elas oferecem também fica no menu da bandeja, para quem usa o teclado: **Tirar Rennan do dicionário**, **Sempre trocar**, **Não trocar** e **Voltar a trocar**.

**Estrela.** Azul em contorno, regras locais. Azul com uma segunda estrela pequena, regras e modelo. Riscada, suspensa ou em **Direto**. O clique suspende e religa o modo escolhido no painel. Em **Direto** não há o que religar, e a nota **A revisão está em Direto** oferece **Escolher modo**.

### Sons

Todos começam ligados desde 31/12/2026, por decisão de Rennan depois de usar o programa instalado. Antes, começavam desligados, como no protótipo. O timbre é de corda dedilhada, feito por cálculo dentro do próprio arquivo. Rennan aprovou os três primeiros em F1 e pediu sons no programa inteiro. Em 27/12/2026, em [F6B](../plans/f0.md#resultado-de-f6b), ele ouviu duas versões de cada som novo, escolheu uma e trocou o **pode falar**, que era uma nota só, de 880 Hz.

| Grupo | Som | Notas | Duração |
| --- | --- | --- | --- |
| Ditado | Pode falar | Três agudas e rápidas: 988, 831 e 1.319 Hz | 0,26 s |
| Ditado | Pausar | Duas abafadas que descem, 440 e 294 Hz | 0,26 s |
| Ditado | Revisão terminada | Duas leves que descem, 1.319 e 1.047 Hz | 0,46 s |
| Ditado | Texto entregue | Duas que sobem, 659 e 988 Hz | 0,42 s |
| Ditado | Desfazer | As de **texto entregue**, ao contrário | 0,42 s |
| Janela | Abrir a janela | Duas que sobem, 440 e 587 Hz | 0,32 s |
| Janela | Fechar a janela | As mesmas, descendo | 0,32 s |
| Janela | Modo pequeno | Duas curtas que descem, 784 e 523 Hz | 0,20 s |
| Janela | Modo grande | As mesmas, subindo | 0,20 s |
| Avisos | Precisa de atenção | Três graves que descem, 370, 311 e 247 Hz | 0,68 s |
| Painéis | Abrir os painéis | Uma abafada, 523 Hz | 0,12 s |
| Painéis | Fechar os painéis | Uma abafada, 415 Hz | 0,12 s |
| Painéis | Ligar uma chave | Um toque, 1.047 Hz | 0,12 s |
| Painéis | Desligar uma chave | Um toque, 698 Hz | 0,12 s |
| Avisos | Palavra aprendida | Duas bem agudas que sobem, 1.319 e 1.760 Hz | 0,24 s |
| Espera G | Conquista | Três que sobem e um acorde | 1,20 s |

Todos têm o mesmo volume para o ouvido, que ouve menos os graves e os muito curtos. O de palavra aprendida toca desde [F10](../plans/f0.md#resultado-de-f10). O de conquista toca desde [G6](../plans/g0.md#resultado-de-g6), junto com a nota, e tem o botão dele em [estatisticas.html](estatisticas.html).

## Estatísticas e conquistas (G1)

**Aprovado por Rennan em 29/12/2026**, na segunda rodada. O [complemento](estatisticas.html) mostra só o que faltava: a página **Estatísticas** em todos os estados, o teste de digitação, a linha em **Privacidade**, a conquista em **Aparência e sons**, os avisos na janela e as comparações. Vale a mesma regra de mudança. Abre com dois cliques e sem internet, com números inventados. **No programa já existem** a linha em **Privacidade** e os textos de **Importar e exportar**, desde [G3](../plans/g0.md#resultado-de-g3), e a página, desde [G4](../plans/g0.md#resultado-de-g4). O teste e o tempo poupado vieram em [G5](../plans/g0.md#resultado-de-g5). Os avisos, a chave deles e o botão do som vieram em [G6](../plans/g0.md#resultado-de-g6).

Onde este arquivo e [paineis.html](paineis.html) divergirem sobre estatísticas, vale este. Não há cor nova.

### A página

| Estado | Textos que importam |
| --- | --- |
| Desligada, sem números | **As estatísticas estão desligadas**, **Ligar estatísticas**, **Ver Privacidade** e a tabela **O que fica guardado**. Diz que `statistics.json` pode ser lido e não é cifrado |
| Desligada, com números guardados | **Nada novo é contado**. Os números voltam a aparecer ao ligar |
| Ligada, sem números | **Ainda sem números. A contagem começa no primeiro ditado confirmado** |
| Com estimativa | **19 h poupados, em estimativa**, com a explicação da conta embaixo |
| Sem o teste | Nenhum tempo poupado. Só o convite **Faça o teste para estimar o tempo poupado** |
| Sem ganho | **Ainda sem tempo poupado** |
| Arquivo que não se entende | **O Enuncy não entendeu statistics.json**, com **Abrir a pasta**, **Ler de novo** e **Apagar e recomeçar**, que pede confirmação. A contagem para |
| Falha ao guardar | **Não deu para guardar**, com **Tentar de novo**. Os números valem até o Enuncy fechar |

No fim da página ficam a chave **Avisar conquistas**, **Como a conta é feita** e o caminho para **Privacidade**. Com **Avisos de sucesso** desligado, a chave explica por que a nota não aparece. Não há atalho de **Apagar tudo** aqui.

**Tempo poupado, arredondado:** minutos inteiros até 10, de 5 em 5 minutos até 10 horas e horas inteiras depois.

**Gráfico do Total.** Uma barra por mês deixava o desenho vazio, e Rennan pediu mais detalhe.

| Tempo de uso | Cada barra | Marcas embaixo |
| --- | --- | --- |
| Até 8 semanas | Um dia | Os domingos, como **13 dez** |
| De 9 a 53 semanas | Uma semana, de domingo a sábado | Os meses, com um traço vertical fino onde cada um começa. Janeiro mostra o ano |
| Mais de 53 semanas | Duas semanas, depois três, sem passar de 53 barras | Os meses. Com mais de 12, um nome sim e outro não |

Uma linha embaixo diz o que cada barra soma. Barras de até 8 de largura, com 100 de altura na maior. Com o mouse ou as setas aparecem o período e o número, como **De 20 a 26 de dezembro, 4.870**, sem sair da página. O nome do primeiro mês some quando ficaria colado no segundo. **Hoje** e **Semana** não mudam.

**Completado no programa, em [G4](../plans/g0.md#resultado-de-g4).** **Hoje** vai das 7h às 20h e alarga quando há palavras fora disso. Com mais de 24 meses, ficam só os anos. Depois de um milhão não há barra de progresso. Sem tempo de fala, **palavras por minuto** não aparece.

**Mudado por Rennan em 29/12/2026, ao usar a página.** As duas mudanças foram desenhadas no protótipo e aprovadas em imagens antes do código. Valem no lugar do que G1 dizia sobre os marcos.

| Parte | Como ficou |
| --- | --- |
| Um ano em detalhe | Com semanas de mais de um ano, uma fileira entre o número e o desenho: **Todos os anos** e cada ano. O escolhido fica com fundo e um traço azul embaixo. O nome do ano sob o desenho faz o mesmo. O ano aberto vai de janeiro a dezembro, uma barra por semana |
| Marcos na página | Duas fichas lado a lado, ou uma sobre a outra na janela estreita. A do último marco tem selo cheio e data. A do próximo tem selo tracejado, quanto falta e o progresso |
| **Ver conquistas, 15 de 18** | Abre a tela **Conquistas**, com **Voltar**. A página marcada na lista continua sendo **Estatísticas** |
| Conquista alcançada | Ficha com fundo, selo cheio, o que ela é e a data |
| A próxima | Só contorno, com o progresso em vermelho em volta do selo e quanto falta |
| As outras | Só contorno, selo tracejado e **Ainda não**, ou a conta, como **16 de 100** |

São 13 marcos de palavras, com o desenho da comparação de cada um, e cinco **primeiras vezes**: ditado, mil palavras em um dia, sete dias seguidos, primeira hora poupada e cem termos aprendidos. A da hora tem um relógio, aprovado por Rennan em 29/12/2026, em [G5](../plans/g0.md#resultado-de-g5). Com data, diz **Em estimativa**. Sem o teste, **Precisa do teste de digitação**.

### Teste de digitação

| Momento | O que aparece |
| --- | --- |
| Antes | O texto para copiar, o campo e **O tempo ainda não começou**. O minuto começa na primeira tecla |
| Durante | **Tempo restante** e um fio vermelho que enche. A palavra atual fica em azul, e as erradas, com ondulado laranja. Nos dez segundos finais o tempo fica laranja, e o leitor de tela avisa uma vez |
| Resultado | Palavras certas por minuto, quantas ficaram fora da conta e o tempo poupado em estimativa |
| Curto demais | **Poucas palavras para medir**. Precisa de dez certas. Nada é guardado, e o resultado anterior continua |
| Cancelado | **Teste cancelado. Nada foi guardado**, ou **Um ditado começou, e o teste foi cancelado** |

- São três textos inventados: a feira, o trem e a oficina. Refazer troca o texto.
- Acento conta, e ponto e vírgula também, desde o pedido de Rennan ao [usar o teste](../plans/g0.md#resultado-de-g5). Maiúscula não. Uma palavra pulada ou repetida não estraga as seguintes.
- Colar ou arrastar não vale, e a página diz por quê. Esc cancela.
- Quem termina o texto antes do minuto é medido pelo tempo que usou.
- Texto de 18, entrelinha de 1,7. Campo de três linhas, com 106 de altura.

**No programa, em [G5](../plans/g0.md#resultado-de-g5).** As cenas do teste e do tempo poupado são comparadas com o protótipo em 960 de largura, e as principais também em 560, nos dois temas. No protótipo mudou só o ícone de **Ainda sem tempo poupado**, que encolhia na janela estreita.

### Privacidade, sons e importação

- **Linha Estatísticas:** chave, prazo **12 meses** ou **Até eu apagar**, palavras somadas, tamanho, **Abrir pasta** e **Apagar**. O prazo vale para o resumo de cada semana. O total e os recordes ficam até apagar.
- **Desligar com números** pergunta entre **Apagar agora** e **Manter guardado**. **Apagar tudo** continua só no alto e cita também as estatísticas.
- **Aparência e sons:** o grupo **Avisos** ganha o botão **Conquista**, e o texto dele e o de **Avisos de sucesso** citam a conquista.
- **Importar e exportar:** dois textos mudam. Os números nunca vão no arquivo, e um arquivo nunca liga as estatísticas.

**No programa, em G3.** A linha, as perguntas, o aviso de falha e os textos de importação são comparados com o protótipo em 960 e 560 de largura, nos dois temas. Uma frase não estava no protótipo: em **Apagar tudo**, quando o arquivo não se entende, a lista diz **o arquivo das estatísticas, que o Enuncy não entendeu**, porque não há palavras a contar.

### Avisos na janela

A nota de conquista é igual às outras: escura, embaixo da janela, com fio vermelho. Vem meio segundo depois do resultado. Com uma palavra aprendida, a do dicionário vem primeiro, e a da conquista, 0,25 s depois dela. Nos dois tamanhos da janela as notas ficam embaixo. No pequeno, o resultado ocupa o lugar do fio.

| Tipo | Ícone | Exemplo |
| --- | --- | --- |
| Primeira vez | Medalha | **Seu primeiro ditado**, **Primeiro dia com mil palavras**, **Primeira hora poupada**, com **Em estimativa, pelo seu teste de digitação**, **Cem termos aprendidos** e **Um milhão de palavras** |
| Sequência | Calendário | **Sete dias seguidos. Você ditou em todos eles** |
| Marco do total ou do dia | Bandeira | **750 palavras hoje. Cerca de um artigo de jornal** |
| Recorde | Estrela | **Novo recorde do dia. 1.240 palavras. O anterior era 1.105** |

**Desfazer** a inserção mostra **Inserção desfeita. As palavras e a conquista saíram da conta**, se a nota da conquista tiver aparecido.

**No programa, em [G6](../plans/g0.md#resultado-de-g6).** A chave ligada e o aviso de **Avisos de sucesso** desligado são comparados com o protótipo em 960 e 560 de largura, nos dois temas. No protótipo mudou só a primeira frase desse aviso, que saía quebrada em duas linhas.

### Comparações

Sempre com **Cerca de**, porque são estimativas.

| Palavras | O que aparece | Palavras | O que aparece |
| --- | --- | --- | --- |
| 50 | um bilhete | 5.000 | um conto curto |
| 100 | um e-mail curto | 10.000 | quarenta páginas de livro |
| 250 | uma página de livro | 25.000 | um livro fino |
| 500 | duas páginas de livro | 50.000 | um romance curto |
| 750 | um artigo de jornal | 100.000 | um romance |
| 1.000 | quatro páginas de livro | 1.000.000 | dez romances |
| 2.500 | dez páginas de livro | | |

**Entre dois marcos.** Até 20% de distância, vale a frase da lista. Mais longe, a conta é em páginas de 250 palavras ou em romances de 100.000. Com menos de 40 palavras, e de cerca de 121 a 199, nada aparece. De 200 em diante, a frase fica no máximo 25% longe do número.

## Movimento e janela pequena (G6B)

**Aprovado por Rennan em 29/12/2026**, na terceira rodada. O [complemento](movimento.html) mostra só o que muda: a janela que abre pequena, a troca de tamanho, a troca de ano, uma amostra dos movimentos dos painéis, os avisos de tempo e os sons novos. Abre com dois cliques e sem internet, com textos e números inventados. **Lenta, 4 vezes** ajuda a ver os detalhes, e **Como é hoje** imita os cortes atuais. Está no programa desde G6B, em 30/12/2026. As regras e a lista completa estão no [plano de G6B](../plans/g6b.md#regras-do-movimento).

| Movimento | Como é | Tempo |
| --- | --- | --- |
| Pequena para grande, e a volta | A moldura cresce. O fio e os três botões vão até o lugar deles | 0,5 s |
| Topo, texto e dica ao abrir | Surgem no lugar final, com cor, desfoque, posição e opacidade | 0,4 s, depois de 0,1 s |
| Os mesmos ao encolher | Somem antes de a moldura chegar | 0,13 s |
| Fechar | Recolhe um pouco e some | 0,18 s |
| Ano nas estatísticas | O trecho do ano se abre até a largura toda, e cada barra se divide nas semanas dela | 0,5 s |
| Números e frases que trocam | O velho some e o novo chega com o padrão do texto. **Gravando** não espera | 0,24 a 0,34 s |
| Itens de uma lista | O apagado some e os de baixo sobem | 0,32 s |
| Marcadores e fundos de opção | Deslizam até a escolha nova | 0,35 s |
| Tema | As cores passam de um para o outro | 0,25 s |

Tudo usa a curva de sempre ou um simples desaparecer. Nada passa do ponto. A única exceção é o campo que balança ao tentar colar no teste de digitação.

### Avisos de tempo

| Quando | Janela pequena | Janela grande | Som |
| --- | --- | --- | --- |
| Nove minutos | Nota **Falta 1 minuto** embaixo da janela, com a mesma largura dela | Cartão embaixo do texto, sem botão | Falta 1 minuto |
| Dez minutos | Abre a grande | Cartão **A gravação parou**, com **Entendi** | Precisa de atenção |

A nota fica presa ao canto inferior esquerdo da janela. Se o tamanho muda, ela acompanha esse canto enquanto some.

### Sons novos

| Som | Como é | Duração |
| --- | --- | --- |
| Falta 1 minuto | A mesma nota, duas vezes | 0,50 s |
| Apagar um item | Duas, abafadas, descendo | 0,20 s |
| Desfazer nos painéis | As de apagar, ao contrário | 0,20 s |
| Ação que não é possível | Duas graves, quase iguais | 0,24 s |
| Teste de digitação terminou | Duas iguais e uma mais alta | 0,52 s |
| Algo demorado terminou | Três que sobem | 0,50 s |

As notas exatas estão no protótipo. O volume é o dos outros, −35 dB na curva A.

## Boas-vindas (H6)

**Aprovado por Rennan em 31/12/2026**, na segunda rodada, com as animações. O [protótipo](boas-vindas.html) abre com dois cliques e sem internet. Depois da aprovação entrou uma frase, em **Aprender com as correções**: "O arquivo não é cifrado."

A janela aparece uma vez, na primeira abertura do programa, com 720 por 704. Em uma tela baixa, o conteúdo rola. Em uma estreita, as teclas ficam em cima das explicações.

| Passo | O que mostra |
| --- | --- |
| Bem-vindo ao Enuncy | Os quatro atalhos, o que fazer sem os botões laterais e que o microfone só abre ao ditar |
| O que você quer guardar? | O aviso de que tudo fica no computador e cinco opções desligadas. **Avisar conquistas** depende de **Estatísticas** |
| O Enuncy fica perto do relógio | Um desenho da bandeja com o ícone marcado, como abrir os painéis e **Iniciar com o Windows**, desligado |

| Movimento | Como é | Tempo |
| --- | --- | --- |
| Abertura | Só **Bem-vindo ao Enuncy**, em 440 por 128. Qualquer tecla ou clique pula | 1,25 s |
| Crescer | A moldura vai ao tamanho final e o conteúdo assenta | 0,55 s |
| Trocar de passo | O velho some, o novo chega com cor, desfoque, posição e opacidade, e a linha vermelha avança | 0,13 s para sair |
| Concluir | A janela encolhe até o ícone na bandeja | 0,55 s |
| Fechar ou abrir os painéis | Recolhe um pouco e some | 0,18 s |

Sem animações no Windows, tudo troca na hora. No alto contraste valem as cores do sistema.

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
3. O tema inicial segue o do Windows. A pessoa também pode fixar claro ou escuro, sem mudar o tema do computador. Era pelo ícone da bandeja, e desde [F6](../plans/f0.md#resultado-de-f6) é na página **Aparência e sons**. Não há botão para isso na janela.
4. Os cantos, a sombra e o desfoque são os do Windows.
5. O fundo continua 93% opaco no claro e 92% no escuro, e desde F6 dá para mudar de 50% a 100%.
6. No modo pequeno, o tempo acabando aparece em laranja à esquerda do fio.

A [D4](../plans/d0.md#resultado-de-d4) comparou a janela real com o protótipo nos temas [claro](janela-claro.png) e [escuro](janela-escuro.png). A [D6](../plans/d0.md#resultado-de-d6) fez o mesmo com os [rascunhos e o aviso Reabrir](rascunhos.png).

**Acessibilidade**

- A [D5](../plans/d0.md#resultado-de-d5) testou o teclado e os nomes para leitores de tela por programa. A [D10](../plans/d0.md#resultado-de-d10) conferiu o Narrador e o uso só por teclado com uma pessoa na janela real.

**Painéis de F1.** Conferidos no Edge sem janela em 26/12/2026, com **7.408 verificações e nenhuma falha**, em 18 s: uso, teclado em todas as páginas, captura e recusa de teclas, confirmações, busca, menu, avisos, estrela, nomes para o leitor de tela, encaixe e contraste. Inclui as duas organizações, os dois temas e os tamanhos 1366 × 768 a 100% e 150%, 1920 × 1080 a 100% e 200% e janelas de 700 e 480 de largura. Nenhum erro, nenhuma requisição de rede e nenhum pedido de microfone. Quatro animações filmadas quadro a quadro também passaram. O volume e a duração dos sons foram calculados, não ouvidos pelo roteiro.

**Sons de F6B.** O mesmo roteiro foi repetido em 27/12/2026, com a seção de sons nova, com **7.498 verificações e nenhuma falha**, em 20 s.

| Menor contraste medido | Claro | Escuro |
| --- | --- | --- |
| Texto | 4,75 | 5,71 |
| Contorno de controle | 3,1 | 3,8 |
| Traço vermelho da página atual | 4,1 | 6,0 |

**Estatísticas de G1.** Conferidas no Edge sem janela em 29/12/2026, com **8.923 verificações e nenhuma falha**, em 22 s: uso, teclado e foco em todos os estados, teste de digitação, notas nos dois tamanhos da janela, encaixe com 960, 700 e 480 de largura, em 1366 × 768 a 100% e 1920 × 1080 a 150% e 200%, e contraste nos dois temas. O encaixe foi medido só no tema claro. Nenhum erro, nenhuma requisição de rede e nenhum pedido de microfone. As notas chegaram em 0, 0,50 e 0,76 s. O som não foi ouvido.

| Menor contraste medido em G1 | Claro | Escuro |
| --- | --- | --- |
| Texto | 4,75 | 6,07 |
| Contorno de controle | 3,1 | 3,84 |

O fio vermelho sobre a nota tem 2,5 no tema escuro. É enfeite já aprovado, e nenhuma informação depende dele.
