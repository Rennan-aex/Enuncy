# A4 v3 a v5.1 · Quando vale revisar um ditado?

**Investigação encerrada.** A [decisão da A4](../a4.md) reúne os resultados comparáveis e os limites. Os comandos abaixo documentam a reprodução de cada etapa em ambiente privado. Não há campanha pendente para concluir a A4.

**Diagnóstico exploratório.** A v2 devolvia o texto inteiro ao bruto quando uma alteração lexical era rejeitada. Todos os longos foram bloqueados. No sentido oposto, comparar palavras normalizadas permite que uma mudança pequena inverta o sentido. A proposta é avaliar edições locais e manter a possibilidade de não editar. A [decisão v2](../a4.md) continua válida para as configurações medidas.

## O que outros projetos fazem

| Referência | Mecanismo documentado | Aplicação a investigar |
| --- | --- | --- |
| [Handy, PR 1310](https://github.com/cjpais/Handy/pull/1310) | Delimita o texto e instrui o modelo a ignorar comandos dentro dele | Manter a distinção entre dado e instrução que já usamos. Exigir também validação da saída |
| [linux-whisper, arquitetura](https://github.com/nbramia/linux-whisper/blob/main/architecture.md) | Separa pontuação e hesitações do trabalho de gramática e autocorreção do modelo | Comparar etapas isoladamente em PT-BR. Não extrapolar resultados de outro hardware ou idioma |
| [OpenWispr de mike576](https://github.com/mike576/openwispr) | Preserva segmentos e volta ao processamento individual quando a estrutura da resposta falha | Manter trechos estáveis e revisar em conjunto frases ligadas por uma correção |
| [Umless](https://github.com/jatinbishla/Umless) | Combina regras e revisor com verificação de fidelidade. Avalia a fala literal e o texto pretendido separadamente | Usar as duas referências já disponíveis no ajuste. Evitar que a métrica de transcrição penalize a remoção de uma opção abandonada |
| [GECToR, BEA 2020](https://aclanthology.org/2020.bea-1.16/) | Propõe transformações locais por token para correção gramatical | Usar operações delimitadas e reversíveis como representação. Não pressupor disponibilidade de pesos adequados ao português |

São referências de projeto. Nenhum código, peso ou dado externo foi incorporado à bancada. Não se propõe enviar texto a serviços, ler a tela ou executar comandos.

## Evidência local

O [script exploratório](investigar.py) confere as sessões completas de triagem e refinamento, usa apenas ajuste e imprime agregados. Não carrega pesos nem grava alterações. O primeiro comando executa só controles sintéticos. Para o segundo, definir as duas pastas privadas correspondentes à mesma execução v2.

```powershell
python -B -S docs/benchmarks/triagem/investigar.py
python -B -S docs/benchmarks/triagem/investigar.py "$Triagem" "$Refinamento"
```

**Amostra.** Seis das oito referências com fala já têm a revisão admissível idêntica à literal. As duas outras concentram as oportunidades de retificação e edição longa. Cada caso possui duas hipóteses Whisper correlacionadas. São 16 entradas com fala por revisor em pausa, de um único locutor. As experiências abaixo foram definidas após observar o ajuste. Não permitem estimar qualidade fora dele.

**Seleção retrospectiva.** Sinais básicos incluem hesitação explícita, marcadores de correção ou uma negação entre sinais de pontuação. Os dois últimos seletores da tabela são extensões independentes do básico. Os números indicam quantas entradas seriam encaminhadas, usando apenas o texto bruto. A contagem é a mesma para os dois modelos.

| Seleção | Triagem (6) | Refinamento (10) | Limite observado |
| --- | ---: | ---: | --- |
| Todos | 6 | 10 | O filtro final rejeitou as duas versões do longo |
| Sinais básicos | 1 | 1 | Perde a única vitória provisória de pontuação do 8B |
| Básico ou vírgula antes de “não” | 2 | 1 | Retém essa vitória, mas deixa os dois longos de fora |
| Básico ou 80 palavras ou mais | 1 | 3 | Inclui longos sem resolver sua rejeição e perde a vitória curta |

Com o seletor de três entradas, os tempos totais históricos do 8B somam 1.388 de 4.605 ms na triagem e 747 de 18.733 ms no refinamento. Não são latências novas. A simulação omite carga, custo de seleção e a revisão dos longos. Preservar o bruto por decisão prévia é uma abstenção a medir. Um retorno ao bruto após falha continua sendo falha.

**Regra determinística.** Simulamos descartar a primeira opção de dia quando aparece uma única sequência explícita como “na terça. Não, na quarta”. A soma de edições de palavras contra a revisão admissível caiu de 38 para 32 nos 14 cotidianos dos dois Whisper. Toda a diferença veio de um só ditado em duas transcrições. A regra pode apagar conteúdo citado ou ambíguo. Não aplicar automaticamente. A distância ignora pontuação e caixa, portanto não mede fidelidade.

**Longos.** Nas duas hipóteses do mesmo longo, a soma de edições até a revisão admissível foi 210 para o bruto, 208 para as candidatas rejeitadas do 8B e 180 para as do 4B. O 4B merece permanecer como comparação de edição longa. Aproximação lexical não comprova que preservou os requisitos, nomes e responsáveis.

**Limites das proteções.** O filtro v2 aceitou cinco de oito mudanças artificiais indesejadas. Perdeu, por exemplo, o sinal em uma quantidade negativa. Comparei também operadores, sinais, valores normalizados, pontuação imediatamente depois de “não” e identificadores com sublinhado respeitando caixa. Essa checagem adicional barrou as cinco, sem veto adicional nas 23 saídas aceitas dos dois revisores em pausa nas hipóteses Whisper. Em seis contraprovas separadas, três mudanças ainda passaram pelas duas verificações. Um operador deslocado, uma sigla convertida para minúsculas e uma afirmação transformada em pergunta. As listas de marcas não verificam a relação entre as palavras.

## Proposta para o próximo ensaio

1. Comparar cópia do bruto, regras isoladas e regras com revisor seletivo. Usar o 8B Q4 com 37 camadas como referência de velocidade. Comparar 4B Q4 integral apenas se houver benefício a investigar nos longos. Conservar o modo pausa no primeiro ensaio.
2. Produzir propostas com trecho original, posição, substituição e classe. Aplicar apenas onde o trecho ainda coincide. Rejeitar sobreposições, saídas fora do formato, respostas ao pedido e inserções sem apoio. Tratar mudanças interdependentes como uma única operação.
3. Proteger o escopo da negação, agente da ação, condição, quantidade com sinal e unidade, nomes e identificadores. Não inferir uma grafia de nome por semelhança. Manter a frase inteira quando houver dúvida, sem apagar melhorias independentes em outras frases.
4. Em longos, separar por unidades de sentido com contexto vizinho somente para leitura. Uma retificação pode cancelar a frase anterior. Nunca aplicar trechos parcialmente se isso mantiver as duas versões de um fato.
5. Antes de inferir, fixar uma bateria nova de pares mínimos artificiais em PT-BR, incluindo citações, números negativos, intervalos, operadores, siglas e negação. Usar casos positivos e negativos sem ajustar a regra nas contraprovas. Se houver inversão factual ou comando respondido, interromper a variante.
6. Só então propor uma passagem curta nos casos de ajuste. Pontuar às cegas por fonte contra o bruto e as regras. Registrar abstenções e oportunidades perdidas pelo seletor, falhas e latência total de todas as entradas. Manter a [rubrica](../rubrica.md). Sem evidência de ganho seguro, não abrir validação longa.

## Piloto seletivo v3

Hipótese experimental em bancada. O [seletor](seletiva.py) propõe mudanças delimitadas de pontuação, hesitação, retificação de dia e concordância. A alternativa A preserva o contexto e B muda somente o intervalo proposto. O [motor](motor_v3.py) recebe as duas possibilidades e retorna uma letra. Não se insere texto livre do modelo. Cada alteração é novamente conferida contra o original e a lista de operações válidas. Uma resposta fora do formato faz o caso voltar ao bruto e conta como falha. Preservar a proposta parcial para auditoria. Truncamento, resposta com mais de 12 caracteres ou segunda saída inválida encerram o perfil. O controle determinístico aplica espaçamento limitado, retificação e concordância sem IA.

Critérios exploratórios de entrada no piloto atendidos. Os nove controles positivos e vinte negativos passaram, junto às catorze alterações adversas anteriores. A simulação com as candidatas anteriores procura correspondência única do trecho corrigido, ignorando caixa e, na retificação, pontuação final. Recuperou uma separação de ordens com o 8B e uma correção de dia com o 4B. Nenhuma edição recuperada nos longos. É evidência de que a operação existe, sem inferir a preferência do modelo no novo formato.

Dois lotes, um aquecimento e uma passagem quente por modelo, em pausa e fundo normal. Q4 CUDA, 8B 37 camadas e 4B integral. Dez casos em cada uma das três fontes, sem misturar referências com hipóteses. Previsão por modelo de sete entradas encaminhadas e 13 decisões, além do aquecimento. As outras entradas servem para auditar abstenção e silêncio. Tempo de encaminhamento local com pesos carregados não estima a latência de recarga. Reutilizar a infraestrutura de isolamento, recibos e pares privados. Não acionar a matriz histórica.

```powershell
python -B docs/benchmarks/triagem/test_seletiva.py
python -B -S docs/benchmarks/triagem/investigar.py "$Triagem" "$Refinamento"
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Seletiva -Verificar
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Seletiva
```

Avaliar separadamente contra o bruto e o controle determinístico. Conferir a restauração, cortes, falhas, abstenções, omissões do seletor e escolhas A/B em contexto. O escopo de uma negação, citações ambíguas e a interação entre duas edições ainda exigem avaliação. Não há decisão de produto. Reserva, campanha antiga e A5 ficam fora do escopo.

### Retomada exclusiva e preparação da revisão híbrida

Com o recibo válido do 4B e apenas o 8B pendente, usar
`powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Seletiva -Somente8B`.
O painel espera duas leituras consecutivas com pelo menos 6.568 MiB de VRAM e 5.120 MiB de RAM livres antes de solicitar o monitor. Manter os recibos das duas sessões separados.

`python -B docs/benchmarks/triagem/hibrida.py` compara texto direto, regras, seleção simulada e revisão integral fictícia com reaplicação local. São 13 correções e 19 preservações, incluindo dois textos longos. Cada caso tem uma saída indevida conhecida. Qualquer outra diferença exige conferência, inclusive acertos parciais. Os alvos são exemplos de teste, sem acesso pelo candidato real.

Na simulação, mesmo com a resposta integral ideal, a reaplicação v3 recuperou apenas 7 das 13 correções. Com as respostas indevidas injetadas, preservou os 19 controles e nenhuma das 32 saídas reproduziu a alteração indevida. Isso testa o filtro em exemplos fixos, sem medir a qualidade dos modelos. Antes de ampliar a coleta, investigar as seis omissões e repetir os controles com `python -B docs/benchmarks/triagem/test_hibrida.py`.

## A4 v4 · Piloto híbrido

Na v3, o 8B aceitou as 13 sugestões e o 4B aceitou cinco. Contra o bruto nas 16 hipóteses com fala, a avaliação assistida provisória deu 2/14/0 e 1/15/0 em vitórias, empates e derrotas, respectivamente. As vitórias aguardam conferência. Não houve reparo de críticos. A literal teve uma perda de pontuação no 8B. A amostra é pequena e correlacionada.

A v4 pede uma candidata integral. O [filtro](filtro_v4.py) reconstrói edições a partir do bruto, com âncoras locais e catálogo ampliado. Inclui repetição de pronome, duas concordâncias, separação de ordens e retificações de quantidade e hora. Estas duas últimas exigem uma frase de formato restrito e a candidata final exata. Preserva citações e registra a candidata original em privado para medir omissões. O catálogo ainda limita a cobertura. Uma correspondência de trecho pode ocorrer fora de contexto.

Com candidatas ideais, recuperou 13/13 alvos conhecidos e cinco adicionais. Manteve 19/19 preservações. Nas 32 injeções a saída foi sempre o bruto ou o alvo. Passaram dez desafios novos e 14 contraprovas anteriores. São controles de desenvolvimento. Na simulação separada, duas grafias fictícias confirmadas corrigiram quatro ocorrências em três frases, preservando oito controles. A estimativa caiu de 16 caracteres a editar para zero. Não há aprendizado real. Na reaplicação exploratória às candidatas v2 em pausa, uma mudança por modelo em 16 hipóteses com fala. O filtro foi ajustado olhando esses casos.

Uma passagem em pausa por modelo com um aquecimento descartado e dez casos em cada fonte. Não repetir as outras fases. Duas falhas de geração encerram aquele modelo. Examinar cortes, falhas, respostas não aplicadas e utilidade comparada à v3. Separar casos em que uma edição local útil sobreviveu a uma extrapolação. Usar `trabalho(bruto, alvo) - trabalho(entregue, alvo)` como aproximação do saldo por fonte. A função soma o maior comprimento de cada bloco divergente alinhado em caracteres. Conferir também a rubrica e as margens do roadmap. O painel estima três minutos inicialmente e recalcula após o primeiro recibo. Se faltar memória, retomar só os pendentes.

```powershell
python -B docs/benchmarks/triagem/test_v4.py -v
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Hibrida -Verificar
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Hibrida
```

## A4 v5 · Destaques e restauração

Na v4, as duas retificações do 4B nas 16 hipóteses com fala coincidiram com as regras. O 8B não mudou nenhuma dessas transcrições. Ambos empataram com o bruto na rubrica assistida provisória. Há dúvidas e erros de origem a conferir. O novo piloto usa somente o 4B integral.

O [protótipo textual](destaques.py) guarda o intervalo de origem e a sugestão. A montagem devolve o texto aceito por padrão e, para cada destaque, o índice, os limites atuais em pontos de código, o nível e a versão original. Não são posições UTF-16 do Windows. A restauração trabalha por índice e remonta o texto a partir do original. Edição explícita invalida o destaque. Desfazer recupera o estado anterior. O protótipo não desenha controles, não insere texto em outras janelas e não aprende.

Há reformulações azuis, grafias técnicas e retificações em âmbar e correções discretas. Bloquear propostas sem equivalência reconhecida e tentar reaplicar somente operações locais. A cobertura é limitada a padrões. Aspas e estruturas protegidas podem impedir a revisão integral de um ditado. Considerar cada erro que chegaria ao envio sem intervenção mesmo se estiver sublinhado.

Antes de coletar, [reaplicar](reaplicar_v5.py) às candidatas da sessão v4 que contém o 4B. Nos 16 textos dos Whisper com fala, cinco mudanças em âmbar (três de grafia e duas retificações), nenhuma azul e seis entradas com algum veto. Estimativa por blocos divergentes de 1.101 caracteres no bruto, 1.071 nas regras e na v4, 1.067 na reaplicação. A diferença de quatro caracteres é exploratória e o filtro foi ajustado observando esses mesmos dados. Não equivale a medir tempo poupado. Verificar as reformulações azuis separadamente nos controles artificiais.

Um aquecimento e um lote de 30 entradas, em pausa, com uma passagem por fonte. Excluir aquecimento dos votos. Duas falhas encerram a passagem. Conferir cortes, silêncio, recibos, restauração do monitor, erros sem aviso e a utilidade do envio padrão. Parar após a coleta. A sessão tem prefixo próprio e não altera as anteriores.

```powershell
python -B docs/benchmarks/triagem/test_v5.py -v
python -B -S docs/benchmarks/triagem/reaplicar_v5.py "$SessaoHibrida4B"
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Destaques -Verificar
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Destaques
```

## A4 v5.1 · Diagnóstico de truncamento

Na v5, duas gerações atingiram os limites de 50 e 65 tokens. A sessão parou após sete literais, antes das hipóteses dos Whisper. A v4 preservou as mesmas duas entradas em 23 e 33 tokens. O controle de rede da v5 foi bloqueado, as medidas tiveram zero eventos e o monitor registrou restauração. Não há texto parcial para atribuir a causa a uma resposta indevida.

O [diagnóstico](motor_v51.py) volta a delimitar a entrada em JSON e reforça a instrução de preservar perguntas e pedidos. Não isola causalmente os dois efeitos. Com os mesmos limites, registra tamanho em bytes e sinal heurístico quando a geração trunca, sem entregar a saída parcial. Uma resposta completa suspeita conta como falha e conserva o bruto. A seleção de trechos elimina palavras idênticas nas bordas e mantém uma âncora legível para exclusões. Na retificação salva, o destaque passou de 79 para nove caracteres.

O painel usa os campos de corte e quantidade do resumo, além dos recibos e da restauração. A v5.1 tem pasta própria. Não repetir o lote parcial da v5. Conferir em separado os dois casos literais, 16 hipóteses com fala e quatro controles, excluindo o aquecimento. O monitor solicita elevação durante a coleta. A verificação do inventário não usa esse monitor.

```powershell
python -B docs/benchmarks/triagem/test_v51.py -v
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Diagnostico -Verificar
powershell.exe -NoProfile -File docs/benchmarks/triagem/painel.ps1 -Raiz "$Raiz" -Diagnostico
```
