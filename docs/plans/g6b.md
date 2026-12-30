# G6B · Movimento, sons e janela que abre pequena

**Estado em 30/12/2026.** Plano aprovado por Rennan, com quatro das cinco [decisões](#decisões-de-rennan) como recomendadas. Na quinta, o balanço do campo fica e ganha um som de erro. O [protótipo](../ux/movimento.html) também está aprovado, na terceira rodada, com o [visual e os tempos](../ux/README.md#movimento-e-janela-pequena-g6b) no guia. **Etapa encerrada em 30/12/2026.** Rennan aprovou a janela e depois a etapa inteira no uso. O que ficou no programa e o que foi medido estão no [Resultado](#resultado).

Etapa extra, pedida por Rennan em 29/12/2026. Entra depois de [G6](g0.md#g6--avisos-e-som-de-conquista) e antes de [G7](g0.md#g7--aceite-do-bloco), o aceite do bloco G. Planejada sobre a main da PR #140, `777ad35`, com G6 ainda em andamento.

[Roadmap](../../ROADMAP.md) · [Plano do bloco G](g0.md) · [Visual aprovado](../ux/README.md) · [Sons de F6B](f0.md#resultado-de-f6b)

## Resultado esperado

1. **A janela começa pequena e abre quando a pessoa pausa.** Quem dita e aperta Mouse 5 direto só vê a pequena, do começo ao fim.
2. **Trocar de tamanho vira um movimento só.** A janela cresce, e cada parte vai para o lugar dela.
3. **Nada corta de repente** onde uma transição curta ajuda a entender o que mudou, na janela, nas Estatísticas e nos painéis.
4. **Alguns acontecimentos que hoje são mudos ganham som**, sempre desligado no começo.

**Limites.** Só aparência, som e o tamanho com que a janela abre. Reconhecimento, revisão, entrega, contagem e o que vai para o disco não mudam, fora a escolha nova em `editor.json`. Sem cor nova e sem biblioteca nova.

## A janela pequena

### Como fica

| Situação | O que acontece |
| --- | --- |
| Abrir a janela para ditar | Sempre pequena, mesmo que a última tenha fechado grande ou o programa tenha sido reiniciado |
| Pausar, pela tecla, pelo botão ou soltando a tecla em **segurar para falar** | Expande na hora, sem esperar a transcrição |
| Mouse 5 durante a gravação | Continua pequena até o fim, com a animação de inserir que já existe |
| Mouse 5 depois de pausar | A entrega acontece na janela grande, com a animação dela |
| Voltar a falar depois de pausar | Continua grande até aquele ditado terminar |
| Nove minutos de gravação | Aviso de que **falta 1 minuto**, com som próprio. Embaixo da janela na pequena, com a mesma largura dela, e embaixo do texto na grande. Se o tamanho muda com ele à vista, ele acompanha o canto inferior esquerdo da janela enquanto some, sem pular. A gravação continua e o tamanho não muda. O aviso fica até pausar, inserir ou chegar ao limite, e a contagem dos últimos 30 s continua como hoje |
| Limite de dez minutos | Sempre expande, mesmo encolhida à mão ou com **Do jeito que ficou**. Um cartão embaixo do texto diz que a gravação parou porque o tempo acabou, com **precisa de atenção** |
| Falha do microfone ou do motor | Continua pequena, com o triângulo. Clicar abre o aviso, como hoje |
| Reabrir um ditado, abrir rascunhos ou abrir o editor vazio | Abre direto na grande, porque a pessoa foi atrás do texto |
| Botão de tamanho | Continua valendo a qualquer hora. Quem encolhe à mão não vê a janela expandir de novo naquele ditado, a não ser no limite de dez minutos |
| Novo rascunho com a janela já aberta | Mantém o tamanho que está à vista |

A janela que expande **não toma o foco**. O teclado continua no outro programa até a pessoa clicar no texto, como sempre foi.

**A escolha.** Em **Aparência e sons**, uma linha nova, com nome provisório até o protótipo:

- **Pequena, e abre ao pausar.** É o padrão, também para quem já usa o programa.
- **Do jeito que ficou.** É o comportamento de hoje: vale o último tamanho, e pausar não muda nada.

### O que isso muda no uso

- **A prévia do texto deixa de aparecer durante a fala**, a não ser que a pessoa expanda. Ela continua sendo feita, para o texto já estar lá na hora da pausa.
- **O aviso de comando de voz não aparece no modo pequeno hoje.** Só o leitor de tela o recebe. Com a pequena como padrão, quase ninguém o veria. A proposta é mostrar a mesma nota abaixo da janela pequena, como a de palavra aprendida.

### Onde mexer

| Parte | Hoje | Cuidado |
| --- | --- | --- |
| `Look::compact`, em `src/settings.hpp` | É ao mesmo tempo o tamanho à vista e o que fica gravado | Separar os dois. Expandir sozinha não grava `editor.json` nem muda o último tamanho escolhido à mão |
| `EditorWindow::show` | Com a janela escondida, abre no tamanho gravado | O tamanho inicial é decidido aqui, antes de medir |
| Pausar e confirmar | Confirmar durante a fala também passa por pausa e transcrição | Só a pausa pedida pela pessoa expande. `Shortcuts::confirming` distingue as duas, e nenhum quadro da grande pode aparecer |
| `editor.json` | Um campo desconhecido faz o arquivo não ser entendido | Campo opcional, ausente no padrão. Os arquivos de hoje continuam valendo |
| Importar e exportar | Leva a aparência | A escolha vai junto. Um arquivo antigo, sem ela, vale o padrão |
| Perto do campo ou do mouse | `moor` já reserva o espaço da janela grande | Conferir que expandir não cobre o campo |
| `CueWatch` | Trocar de tamanho toca **modo grande** ou **modo pequeno** | Ao pausar toca só **pausar**, que já tem prioridade. Voltar à pequena com a janela escondida não toca nada |

## Regras do movimento

Valem para tudo nesta etapa. O pedido é movimento limpo e moderno, sem cara de efeito pronto.

1. **Uma curva só**, a já aprovada `(0.2, 1, 0.3, 1)`: sai rápido, desacelera e para. Nada passa do ponto e volta. Sem elástico, salto, tremor ou giro de enfeite. A única exceção é o [campo que balança](#painéis).
2. **Curto.** De 0,15 a 0,2 s para cor e fundo, 0,3 s para uma peça, 0,45 a 0,5 s para a janela e o gráfico. Nada novo passa de 0,6 s.
3. **O que continua existindo se move. O que é novo surge no lugar.** O mesmo botão não some de um lado para aparecer do outro.
4. **Texto usa o padrão da casa:** cor, desfoque, posição e opacidade, como as palavras ditadas. Um trecho longo entra inteiro, e não letra por letra.
5. **Tudo sai quase junto.** Sem fila de itens entrando um por um. A diferença entre o primeiro e o último é de no máximo 0,12 s.
6. **Pode ser interrompido.** Uma mudança no meio parte de onde o desenho está, sem voltar ao começo.
7. **Nada espera a animação.** Clique, tecla, leitor de tela, microfone e entrega valem desde o primeiro instante, com o estado final. O estado do microfone nunca aparece atrasado.
8. **Animações desligadas**, no Windows ou no Enuncy: tudo direto no estado final.
9. **Parado é parado.** Terminado o movimento, nenhum relógio fica ligado.

O que já foi aprovado não muda: chegada das palavras, corda, linha do tempo, inserir, copiar, enviar, revisão e notas.

## Onde falta movimento

Levantado no código em 29/12/2026. **Hoje** é o que o programa faz, e não o que o protótipo mostra.

### Janela do ditado

| Lugar | Hoje | Proposta |
| --- | --- | --- |
| **Pequena para grande** | A moldura cresce em 0,5 s, mas o conteúdo troca inteiro no primeiro quadro | O fio e os três botões deslizam e crescem até o lugar deles. O fio já assenta em linha do tempo no caminho. Topo, texto e dica surgem no lugar, com o padrão do texto. 0,5 s ao todo |
| **Grande para pequena** | O mesmo corte, ao contrário | O caminho inverso. O texto e o topo somem primeiro, e o fio e os botões se juntam na barra |
| Fechar a janela e cancelar | Some de uma vez | A janela se recolhe até a altura do fio e some, em 0,18 s. O texto já saiu da memória da janela, e o que se vê é só a última imagem |
| Estado no topo e nome dos botões, como **Pausar** e **Retomar** | Troca seca | O texto novo entra com o padrão da casa em 0,2 s. **Gravando** continua imediato |
| Resultado na janela pequena, como **Inserido** | A frase troca de uma vez | Entra com o padrão do texto, no lugar da palavra que estava lá |
| Cartão de erro | Aparece pronto | O espaço abre e o cartão surge. O protótipo aprovado já tinha isso, e o programa não |
| Estrela e chave de voz | O risco aparece e some de uma vez | O risco é traçado em 0,3 s, como no protótipo aprovado |
| Fundo dos botões do topo ao passar o mouse | Liga e desliga | Surge em 0,2 s, como no protótipo aprovado |
| Consulta de uma correção e lista de ações do destino | A consulta aparece pronta. A lista surge animada, mas some de uma vez | Surgem e somem em 0,2 s |
| Lista de rascunhos ao descartar um | Os outros pulam para o lugar | Eles deslizam |

### Estatísticas

| Lugar | Hoje | Proposta |
| --- | --- | --- |
| **Total para um ano** | O gráfico corta para o ano | O trecho daquele ano **se abre até ocupar a largura toda**. Os outros anos saem pelos lados. No caminho, cada barra de duas ou três semanas se divide nas semanas dela, e a altura se ajusta. 0,5 s |
| **Um ano para Total** | Corte | O caminho inverso: o ano se fecha até o trecho dele, e os outros voltam pelos lados |
| Um ano para outro | Corte | O gráfico anda para o lado do ano escolhido, à esquerda ou à direita |
| **Hoje**, **Semana** e **Total** | O marcador e o gráfico cortam | O marcador desliza. As barras antigas baixam até a linha enquanto as novas sobem |
| Marcador do ano escolhido | Pula | O traço azul desliza até o novo |
| Número grande e textos ao lado | Trocam de uma vez | Padrão do texto. Sem contagem que gira |
| Abrir a página | O conteúdo sobe junto | As barras crescem a partir da linha, junto com a entrada da página |
| Anel e barra de progresso das conquistas | Prontos | Enchem uma vez, ao abrir |
| Página aberta durante uma confirmação | O número corta | Só o que mudou se anima |

### Painéis

| Lugar | Hoje | Proposta |
| --- | --- | --- |
| Aviso com **Desfazer** | Aparece e some de uma vez | Sobe 14 e surge, e faz o contrário ao sair, como no protótipo aprovado |
| Apagar um item do histórico, do dicionário, das frases ou dos destinos | A lista pula | O item some e os de baixo sobem. **Desfazer** faz o caminho inverso |
| Abrir um termo, ou uma opção que mostra mais linhas | O conteúdo empurra tudo de uma vez | O espaço abre e o conteúdo surge |
| Fechar uma lista de opções ou uma pergunta | Some de uma vez. Abrir já é animado | Some em 0,15 s |
| Escolher uma opção de três ou quatro | A bolinha ou o fundo pula | A bolinha surge na nova, e o fundo desliza |
| Botões ao passar o mouse | Liga e desliga | Surge em 0,15 s |
| Trocar o tema | Corte | As cores passam de um tema para o outro em 0,25 s, nas duas janelas |
| Rolar com as teclas ou ir a um item | Pula | Desliza em 0,25 s. A roda do mouse continua direta |

**Uma exceção à regra 1.** No teste de digitação, tentar colar faz o campo balançar de um lado para o outro. Rennan quis manter, porque é um caso único, e pediu um [som de erro](#onde-falta-som) junto.

**O que fica como está, de propósito**

- **Menu da bandeja.** A animação do Windows ali deixa o menu branco em alguns computadores.
- **Abrir e fechar os painéis.** O Windows já anima, como em qualquer janela.
- **Digitar, rolar com a roda e arrastar.** Movimento ali só atrasa a mão.
- **Tempo e contagem durante a gravação.** Mudam o tempo todo e chamariam atenção.
- **Ícone da bandeja.**

## Onde falta som

Hoje há 16 sons. Propostas para ouvir antes de programar, com duas versões de cada, no mesmo timbre de corda e no mesmo volume.

| Acontecimento | Hoje | Proposta | Grupo |
| --- | --- | --- | --- |
| Teste de digitação terminou | Mudo, e a pessoa está olhando para o texto | Som novo, curto | Painéis |
| Apagar um item nos painéis | Mudo | Som novo, abafado, descendo | Painéis |
| **Desfazer** nos painéis | Mudo | As notas de apagar, ao contrário | Painéis |
| Fim de algo demorado: conferir a pasta do motor, carregar modelos pedidos no painel, importar | Mudo | Um som só para os três. Se der errado, **precisa de atenção** | Painéis |
| Ação que não é possível: colar no teste de digitação | Mudo. O campo balança | Som novo de erro, curto e grave, diferente de **precisa de atenção**. Pedido de Rennan | Painéis |
| Falta 1 minuto para o limite, aos nove minutos | Mudo, e só há a contagem nos últimos 30 s | Som novo, com o microfone aberto. Pedido de Rennan | Avisos |
| Limite de dez minutos | Toca **pausar**, como se a pessoa tivesse pausado | **Precisa de atenção**, que já existe, no lugar do de pausar | Avisos |

**Ficam sem som, de propósito:** expandir ao pausar, porque **pausar** já toca. Trocar de página, de ano ou de opção, passar o mouse e digitar, porque cansam. Comando de voz reconhecido e **restam 30 s**, porque o microfone está aberto.

As [regras de F6B](f0.md#f6b--sons-no-programa-inteiro) continuam: tudo desligado no começo, um som por vez e nenhum som novo com o microfone aberto. **A única exceção é o de falta 1 minuto**, pedido por Rennan: ele só serve durante a fala. Com caixa de som, pode entrar na gravação, como **pode falar**, e a página de sons avisa disso.

**Escolhas de Rennan em 29/12/2026.** Ele ouviu o protótipo e ficou com a versão A dos cinco sons: apagar, desfazer, erro, fim do teste de digitação e fim de algo demorado. O de falta 1 minuto veio depois. Ele aprovou o protótipo sem escolher entre as duas versões, e ficou a A, como nas outras. Todos os novos saem com o mesmo volume dos atuais: −35 dB na curva A, com média de 125 ms.

## Etapa

**Pré-requisitos.** Este plano aprovado e G6 aprovada no uso. Autorizações 1 e 2.

**Entrega, em quatro partes, nesta ordem**

1. **Protótipo em HTML, já aprovado**, em [movimento.html](../ux/movimento.html), sem internet: a janela mudando de tamanho, a troca de ano, uma amostra de cada tipo de movimento dos painéis, a linha nova em **Aparência e sons** e os sons para ouvir. Com velocidade normal e lenta. Ficaram fora dele a lista de rascunhos, a consulta de uma correção, a lista de ações do destino e a rolagem, que seguem as mesmas [regras](#regras-do-movimento).
2. **Janela do ditado:** abrir pequena, expandir ao pausar, a escolha e os movimentos dela. Rennan usa por uns 5 minutos.
3. **Estatísticas e painéis.**
4. **Sons aprovados.** Rennan usa tudo por uns 5 minutos.

Se a parte 3 crescer demais, a ordem de corte é: primeiro tema, rolagem e fundo dos botões. Os dois pedidos dele, a troca de tamanho e a troca de ano, não saem.

**Como fazer**

- A posição de cada peça em um instante é uma conta pura, que recebe o tempo e devolve as caixas. Assim o teste confere o meio do caminho sem depender do relógio nem da tela.
- O texto grande é desenhado uma vez, já na largura final, e revelado pela janela. Ele não quebra linha de novo a cada quadro.
- O desfoque de um trecho longo usa uma imagem pronta, e não um desfoque novo por quadro.
- **Uma medida curta, porque pode mudar o desenho:** a janela expandindo durante a transcrição, nos dois monitores. Se a moldura e o conteúdo saírem do passo, ou se faltarem quadros à vista, o caminho é trocar o relógio de 15 ms pelo ritmo da tela antes de simplificar o movimento.

**Testes**, com a etiqueta `G6B`

| Teste | O que precisa provar |
| --- | --- |
| `small_start` | Um ditado novo abre pequeno depois de fechar grande, de reiniciar e com um `editor.json` antigo |
| `small_pause` | Cada forma de pausar expande uma vez. Mouse 5 durante a fala nunca mostra a grande, nem por um quadro, também com **exigir pausa** desligado e transcrição lenta |
| `small_rules` | Cada linha da tabela [Como fica](#como-fica) |
| `small_limit` | O aviso aparece uma vez, aos nove minutos de cada trecho, nos dois tamanhos, e some ao pausar ou inserir. Retomar recomeça a conta. No limite, a janela pequena abre, e nenhuma fala se perde |
| `small_keep` | **Do jeito que ficou** repete o comportamento de hoje. A escolha sobrevive a fechar, importar e exportar, e expandir sozinha não grava nada |
| `small_mic` | Pausar, expandir, retomar e encolher em sequência não abre, fecha nem atrasa o microfone, e nenhuma fala se perde |
| `small_deliver` | Mouse 5, Esc e digitação no meio do movimento: uma entrega só, com o texto certo, e nenhuma letra perdida |
| `small_focus` | Expandir não tira o foco do outro programa, e o leitor de tela recebe o estado novo na hora |
| `move_window` | No meio do caminho nenhuma peça sai da janela, passa do ponto ou volta. Interrompido, parte de onde está |
| `move_chart` | O ano se abre e se fecha entre os dois desenhos certos. Trocar de ano no meio termina no último pedido. Números e leitor de tela já são os finais |
| `move_panels` | Listas, avisos e opções terminam no mesmo desenho de hoje. Clicar em um item em movimento aciona o certo |
| `move_still` | Com animações desligadas, nenhum quadro intermediário |
| `move_rest` | Terminado cada movimento, nenhum relógio ligado |
| `sound_all`, `sound_mic` e `sound_priority`, de F6B | Passam a cobrir os sons novos. Com o microfone aberto, só **pode falar** e **falta 1 minuto** tocam |

### Resultado esperado dos testes

Escrito em 29/12/2026, antes do código. **P** é a janela pequena e **G**, a grande. A escolha é **Pequena, e abre ao pausar**, fora onde a linha diz outra coisa.

| Teste | Situação | O que se espera |
| --- | --- | --- |
| `small_start` | Sem `editor.json`, com um antigo de `compact` falso e com um de `compact` verdadeiro | P na primeira cena, antes de o microfone abrir |
| `small_start` | Ditado que terminou em G, e outro em seguida. O mesmo depois de fechar e abrir o programa | P de novo |
| `small_pause` | Tecla de pausar, botão da janela e soltar a tecla em **segurar para falar** | G já na cena em que a parada foi pedida, com o microfone ainda fechando e nenhum texto. Uma mudança de tamanho só |
| `small_pause` | Mouse 5 durante a fala, com o microfone demorando a fechar e a transcrição demorando 1 s | P em toda leitura, do começo da fala até o resultado sair. Zero mudança de tamanho |
| `small_pause` | Mouse 5 durante a fala com **exigir pausa** ligado | Nada acontece, e a gravação continua em P |
| `small_rules` | Pausar, retomar, pausar | G desde a primeira pausa, uma mudança só |
| `small_rules` | Pausar, encolher à mão, retomar, pausar | P até o fim daquele ditado. O seguinte abre em P e volta a expandir na pausa |
| `small_rules` | Microfone que falha ao abrir, motor ausente e destino que recusa o texto | P, com o triângulo. Clicar nele abre G com o aviso |
| `small_rules` | Reabrir, abrir rascunhos e editor vazio | G na primeira cena |
| `small_rules` | Novo rascunho com G à vista | G |
| `small_limit` | 8 min 59 s e 9 min de um trecho | Nenhum aviso, e depois **Falta 1 minuto**, uma vez, com um som. Em P, um balão com a largura da janela, 12 abaixo. Em G, um cartão sem botão |
| `small_limit` | Pausar aos 9 min 5 s, retomar e falar mais 9 min | O aviso some na pausa e só volta aos nove minutos do trecho novo |
| `small_limit` | Dez minutos, em P, em P encolhida à mão e com **Do jeito que ficou** em P | G, com **A gravação parou** e **Entendi**. Toca **precisa de atenção**, e não **pausar**. O texto tem os dez minutos inteiros. **Entendi** tira o cartão e não muda o texto |
| `small_limit` | Dez minutos com Mouse 5 já pedido | P, e a entrega segue |
| `small_keep` | **Do jeito que ficou**, com o último em P e em G | Abre como ficou. Pausar não muda o tamanho |
| `small_keep` | Expandir sozinha, cinco ditados seguidos | `editor.json` com os mesmos bytes |
| `small_keep` | Fechar e abrir, exportar e importar | A escolha volta igual. Um arquivo sem ela vale o padrão |
| `small_mic` | Pausar, encolher, retomar e expandir, 20 vezes, sem espera entre os comandos | Uma abertura e um fechamento por trecho, nenhum fora da ordem, e todas as amostras faladas no texto |
| `small_deliver` | Mouse 5, Esc e dez letras digitadas a cada 50 ms do movimento | Uma entrega, com o texto e as dez letras, ou nenhuma com Esc |
| `small_focus` | Pausar com outro programa na frente | A janela da frente continua a mesma, zero ativação. O nome para o leitor de tela já é o novo na primeira leitura |
| `move_window` | Conta pura, de P para G e de volta, a cada 1% do tempo | Cada peça dentro da janela, sempre na direção do destino e sem passar dele. No fim, as medidas de sempre |
| `move_window` | Trocar de novo com 30%, 50% e 80% do caminho | O primeiro ponto do novo caminho é o último do anterior |
| `move_chart` | Três anos de semanas. De cada ano e de **Todos os anos** para os outros, ida e volta | No primeiro quadro, cada barra está onde estava. No fim, o mesmo desenho, ponto a ponto, de uma página aberta direto naquele ano. Os números e os nomes para o leitor de tela já são os finais desde o clique |
| `move_chart` | Pedir 2024, 2026 e **Todos os anos** com 0,03, 0,1 e 0,25 s entre eles | Cada pedido parte de onde o desenho está, e o fim é o do último |
| `move_chart` | Hoje, Semana e Total | As barras saem da linha e terminam no desenho de hoje |
| `move_panels` | Tirar um termo do dicionário e devolver, com o aviso entrando e saindo no meio | Os de baixo sobem sem passar do lugar. No fim, o mesmo desenho de uma página aberta direto naquele estado |
| `move_panels` | Clicar em um termo que ainda anda | Abre o termo que está embaixo do ponteiro |
| `move_panels` | Opções e chaves de Áudio, Aparência e Desempenho | No fim, o mesmo desenho de hoje |
| `move_still` | Animações desligadas no Windows e no Enuncy | O primeiro quadro depois da mudança já é o final |
| `move_rest` | Depois de cada movimento | Nenhum relógio da janela, e nenhum quadro novo em 300 ms |
| `sound_all` | Os seis sons novos | Cada um toca uma vez, só com a chave geral e a do grupo |
| `sound_mic` | As sequências de F6B, com nove minutos de fala | Com o microfone aberto, só **pode falar** e **falta 1 minuto** |
| `sound_priority` | Limite de dez minutos, pausa com a janela expandindo e janela que volta a P escondida | **Precisa de atenção**, **pausar** e nada |

**Erros plantados e atrasos** só em `small_mic`, `small_deliver`, `small_limit` e no caso do Mouse 5 em `small_pause`: microfone, entrega e perda de texto. O resto fica com testes normais. As imagens do estado final continuam iguais às aprovadas em `panel_pages` e nas cenas do editor.

**Na tela.** A thread confere sozinha nos dois monitores, nos dois temas, com microfone e motor falsos. Depois Rennan usa.

**Aceite.** Os testes acima passam em Debug e Release. A suíte completa passa uma vez no fim, com compilação limpa. Rennan aprova o protótipo, os sons e o uso.

**Documentos da etapa.** O resultado neste arquivo. O visual e os tempos em [docs/ux](../ux/README.md). No [README](../../README.md), o modo pequeno, a escolha nova e a linha que diz que a janela lembra o tamanho. No roadmap, o alto da página e a tabela.

**O que muda em G7.** A sessão guiada começa na janela pequena, inclui pausar e inserir direto, e confere a escolha nova na cópia da pasta de F13.

## Resultado

**Aprovada por Rennan no uso em 30/12/2026**, em duas vezes: primeiro a janela e os avisos de tempo, depois as estatísticas, os painéis e os sons. Ele não pediu mudanças.

**No programa.** A janela em [editor_window.cpp](../../src/editor_window.cpp), o estado dela em [scene.cpp](../../src/scene.cpp), as estatísticas e os painéis em [panel_window.cpp](../../src/panel_window.cpp) e os sons em [sound.cpp](../../src/sound.cpp). Nada foi cortado: tema, rolagem e fundo dos botões também entraram.

**Diferenças em relação ao plano**

| Ponto | Como ficou |
| --- | --- |
| Relógio de 15 ms | A medida mostrou a moldura e o conteúdo fora do passo. Durante a troca de tamanho, a janela agora segue o ritmo da tela. Fora dela, nada mudou |
| Frase embaixo do gráfico | Não anda com as barras. Troca como os outros textos |

**Medido**

- **A janela mudando de tamanho durante a transcrição**, nos dois monitores, quadro a quadro como a tela os mostrou. Antes, 32 de 82 quadros ao encolher tinham os botões cortados pela borda no primeiro monitor. Com a correção, nenhum, nos dois monitores, em três trocas em cada um. O maior intervalo entre dois quadros durante a troca foi de 36 ms. Ao pausar, o primeiro quadro novo leva até uns 0,1 s.
- Os 23 testes com a etiqueta `G6B`, 13 deles novos, passam em Debug e em Release. Na suíte completa, com compilação limpa, passaram 540 de 543 em cada uma. Os três que caíram, `local_edit`, `local_profiles_pending` e `panel_access`, contavam com a janela grande durante a fala e com o número antigo de opções e botões. Só os testes mudaram, e os três passaram nas duas depois disso. Com a correção que veio depois da PR #144, a suíte inteira passou de novo: 543 de 543 em cada configuração.
- `panel_pages` compara as cenas dos painéis com o protótipo. Só a escolha nova e as linhas de som mudaram.
- **Erros plantados**, oito, em `small_pause`, `small_limit`, `small_mic` e `small_deliver`. Sete foram pegos de primeira. O oitavo, a janela abrir no limite com Mouse 5 já pedido, mostrou que essa linha da tabela não tinha teste. O programa estava certo, e `small_limit` agora a confere.
- `scripts/slow_tests.py -L "^G6B$"` rodou com os 14 atrasos. Só `sound_mic` passou do prazo de 120 s, com o título lento, sem erro nenhum: ele leva nove minutos de fala ao programa. O prazo dele agora é de 300 s.

**Corrigido no caminho**

- **Entendi**, no cartão dos dez minutos, não chegava ao programa.
- A moldura e o conteúdo chegavam à tela com um quadro de diferença, e os botões apareciam cortados.
- Depois da PR #144, o CI mostrou mais um. Um ditado começado enquanto a janela grande ainda contava o resultado do anterior, por menos de 1 s, continuava grande. Agora começa pequeno, e `small_start` confere. O teste antigo que caiu, `local_rules`, espera o resultado na janela pequena, que fica dez segundos à vista.
- Na troca de ano, a frase **Cada barra soma uma semana** passava por cima dos meses. `move_chart` agora confere que só meses e anos andam com as barras.

**Na tela.** Com as autorizações 1 e 2, em 30/12/2026, nos dois monitores, em claro e escuro, na versão Release. O roteiro passou inteiro sozinho, com números inventados e o motor, o microfone e o destino falsos. Depois Rennan experimentou com o fone.

## Decisões de Rennan

**Respondidas por Rennan em 29/12/2026.** As quatro primeiras valem como recomendadas. Na quinta, ele escolheu manter. Aceitar uma decisão não concede nenhuma autorização.

| # | Decisão | Recomendação | Alternativa |
| --- | --- | --- | --- |
| 1 | Quando a janela começa pequena | **Em todo ditado novo** | Só no primeiro depois de abrir o programa |
| 2 | Voltar a falar depois de pausar | **Continua grande** até aquele ditado terminar | Encolhe ao retomar e cresce na próxima pausa. Muda de tamanho mais vezes |
| 3 | Aviso de comando de voz na janela pequena | **Mostrar a nota abaixo dela** | Continuar sem aviso visível |
| 4 | Sons novos | **Os quatro propostos na tabela**, e **atenção** no limite de dez minutos. Ele ouve e escolhe antes | Nenhum, ou só parte deles |
| 5 | Balanço do campo ao tentar colar no teste de digitação | Trocar por um contorno laranja | **Manter, com um som de erro.** Foi a escolha dele |

## Autorizações necessárias

O plano não concede nenhuma. Pedir perto do uso.

| # | Pedido a Rennan |
| --- | --- |
| 1 | Abrir janelas na tela em uso, nos dois monitores, com teclado e mouse, durante um roteiro |
| 2 | Tocar os sons do programa no fone |

As duas foram concedidas e usadas em 30/12/2026.

A etapa não usa microfone de verdade, modelos nem janela de administrador, e não baixa nada. Rennan só tem fone.

## Riscos

| Risco | Resposta |
| --- | --- |
| Mouse 5 direto abrir a janela grande por um instante | `small_pause`, com atraso de propósito na transcrição |
| A janela crescer em cima do que a pessoa está lendo | Só cresce na pausa, no mesmo lugar, e a escolha **Do jeito que ficou** desliga |
| Animação atrasar entrega ou microfone | Regra 7, `small_mic` e `small_deliver` |
| Clicar em um botão que ainda está andando | O clique vale pelo estado final, e o botão que já existia mantém a função durante todo o caminho |
| Ficar exagerado | Regras 1, 2 e 5, e aprovação no protótipo em velocidade normal |
| Texto cancelado continuar visível ao fechar | 0,18 s, só a imagem. Ao bloquear a tela ou sair do programa, some na hora |
| Conflito com G6, que mexe nos mesmos arquivos | Começar a programar só depois de G6 aprovada, a partir da branch dela |
