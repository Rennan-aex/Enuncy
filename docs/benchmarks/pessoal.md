# Enuncy A2 · Coleta pessoal v2

## Resultado da campanha pessoal

O titular conferiu as 20 referências, incluindo os dois improvisos com transcrição assistida autorizada. Essa preparação teve assistência externa. O isolamento medido abrange a bancada, desde os controles até as duas rodadas. A autorização de avaliação estava vigente, sem distribuição. As duas sessões independentes tiveram sete cotidianos, um longo, um silêncio e um ruído cada. A validação conferiu formato declarado, tamanho, duração, sinal, SHA-256, origens distintas e separação das sessões. Sem pendências no congelamento. O selo tem cópia privada e proteção contra escrita.

| Rodada | Casos de ajuste | Quadros de 20 ms | Quadros de aquecimento excluídos | Amostras por alvo com aquecimento | CPU global ausente |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 10 | 7.512 | 310 | 1.610 | 29 |
| 2 | 10 | 7.512 | 388 | 1.626 | 33 |

Em cada rodada a ordem correspondeu à semente prevista, sem reprodução da reserva. Os 150,24 s de ajuste chegaram sem perda ou duplicação. As respostas simuladas reproduziram as referências, com zero substituições, exclusões, inserções e falsos positivos. Essa igualdade testa o executor. A precisão e a latência de modelos continuam desconhecidas.

O controle positivo produziu um evento 5157 do processo esperado. O monitor encontrou zero eventos 5156 e 5157 para cada PID dos testes de executor e coleta, sonda, congelamento e duas rodadas. Os controles incluíram atraso, saturação, timeout, arquivo ausente e hash incorreto. O monitor confirmou a restauração da política e remoção da regra.

O intervalo máximo observado foi de 115,7 ms para alvo de 100 ms. Houve amostras em repouso, reprodução, fim e liberação em todas as tentativas. A carga simulada durou menos de 0,06 ms e não apareceu nas amostras das rodadas. A sonda de 300 ms capturou três amostras de carga por alvo. CPU do processo e RAM dos dois alvos tiveram cobertura completa nas rodadas. GPU e VRAM globais foram registradas, mas os contadores gráficos do processo ficaram indisponíveis. Não inferir consumo zero ou margem de hardware. A amostra de uma voz e a conferência por um único titular limitam a generalização.

## Coleta e conferência

1. Abra **Enuncy A2** na Área de Trabalho ou **Gravar** na pasta privada. Escolha o microfone. Clique em Testar, leia a autorização e decida. Fale, pare, ouça e descarte o teste.
2. Clique em Gravar. Espere aparecer Gravando. Nos casos literais, leia só o texto grande, incluindo hesitações. Faça pausas naturais para indicar pontuação. Nos improvisos invente tudo, sem ler as instruções. Nos controles simule apenas o som indicado, sem outras vozes.
3. Pare, ouça e aceite se estiver completo. Se cortou o início, faltou texto ou houve interferência, descarte e repita. Se o ditado curto durar menos de cinco segundos, fale mais devagar. A ferramenta salva ao aceitar. Fechar descarta a prévia e preserva os aceitos.
4. Faça p01–p10 e volte em outro momento para p11–p20, com nova sessão de gravação. Pode interromper antes e reabrir. Não reutilize uma gravação, trecho ou versão com ruído na outra sessão.
5. Se preferir outro gravador, clique em Importar e autorize antes de coletar, depois cancele a seleção, guarde um arquivo por tomada em Importar e clique em Importar no roteiro correspondente. Prefira WAV, FLAC ou MP3. Ouça e aceite. Mantenha as duas sessões independentes inclusive na origem.
6. Ao completar 20, clique em **Conferir** e **Ouvir tudo** com fones. Nos 14 cotidianos, corrija as sugestões do roteiro pelo que realmente ouviu, inclusive primeira sílaba, hesitações, fatos e correção final. A fala preserva o que foi dito e a revisão preserva o sentido final. A correção final também entra nos fatos.
7. Nos dois improvisos, transcreva a fala. Para repetir um trecho, escolha o segundo inicial e ouça oito segundos. Copie a fala para a revisão vazia e ajuste o texto. Complete os fatos e a primeira sílaba. Nos quatro controles, verifique o som esperado e a ausência de fala.
8. Confirme cada item apenas após escutar e conferir também a independência das tomadas. A janela salva a confirmação e avança. Fechar antes de confirmar descarta as edições daquele item. Se houver corte, outra voz, reutilização de áudio ou erro já aceito, pare e informe apenas o código e o tipo de problema. Ao concluir, avise na conversa. Não envie dados privados nem edite a pasta Tecnica.

Reserve 15 a 25 minutos para coleta, incluindo teste, leitura, escuta e repetições, fora o intervalo e a revisão detalhada. Estimativa para cerca de seis minutos de áudio. Tudo fica local. Ao retirar autorização, ao encerrar a avaliação ou em 365 dias, o que ocorrer primeiro, interrompa o uso e exclua dados e cópias, inclusive originais externos.

## Protocolo técnico

A fase pessoal mede precisão, naturalidade e desempenho para uma voz. Os 60 casos da [v1](README.md) cobrem seis vozes e permanecem para generalização posterior. Aqui cada metade inclui sete cotidianos distintos para combinar comandos, notas, ritmo e fatos críticos, um longo para fronteiras e dois controles para distinguir silêncio de ruído. Dez por metade permitem repetir a mesma cobertura sem repetir texto. Pequena amostra exploratória, sensível a extremos no p95. Sem inferência populacional. O plano original previa o titular como único avaliador da [rubrica](rubrica.md). Para a A3 pessoal, aplicar a [emenda v3.1 de avaliação mista](a3.md) aceita após a coleta. Registrar o viés e manter as regras originais nas demais etapas. Não abrir reserva para ajuste. Revisão de dados e integridade são permitidas antes do selo.

Execute [instalar-v2.ps1](instalar-v2.ps1) uma vez na base restrita existente com Python, Tk e FFmpeg com DirectShow no PATH. Mantenha o checkout no lugar e use a main verificada. Só atalhos ficam no desktop local. Use uma única janela. A coleta usa FFmpeg local, sem rede, conversão em memória e preenchimento final inferior a 20 ms. O formato da ficha descreve a entrada canônica. Pico, fração ativa, duração, tamanho e SHA-256 detectam problemas técnicos e cópias exatas. Silêncio digital, fala cortada, reencodes e conteúdo exigem ouvido humano. Sessões registram a abertura da ferramenta. Para importações confirme também a origem independente.

Na raiz do projeto rode python -B docs/benchmarks/test_pessoal.py para controles descartáveis. Antes de congelar audite cobertura, sessões, consentimento, pendências e fichas. Registre carga de fundo e reinício reais no inventário técnico. Siga [isolamento e auditoria](coleta.md) com rede.ps1 para cada comando do [executor](a2.md), usando python -B -S docs/benchmarks/executor.py v2 congelar seguido do caminho absoluto da pasta v2. Troque congelar por 1 e depois 2. Exija zero tentativas por PID, cobertura de recursos e ordem, quadros e métricas conforme v1, agora com um aquecimento e dez tentativas de ajuste por rodada. Preserve Tecnica/v2.lock e os registros privados. Não execute modelos nesta etapa.

### Assistente de bancada no Windows com Hyper-V

Depois da aprovação humana, feche a janela de coleta e demais instâncias do Python. Em Windows PowerShell 5.1 comum, defina `$raiz` com a pasta privada v2 absoluta. Use uma sessão dedicada. Confira antes se a rede virtual Default Switch está isolada e sem convidados ativos.

~~~powershell
& .\docs\benchmarks\rodadas-v2.ps1 -Raiz $raiz -Verificar
& .\docs\benchmarks\rodadas-v2.ps1 -Raiz $raiz
~~~

O primeiro comando compara o inventário e confere pré-requisitos locais. O segundo pede a desconexão física e o UAC. Mantenha a janela aberta e aguarde o aviso para reconectar. Apenas o [monitor](monitor-v2.ps1) é elevado. Ele registra a política WFP inicial, habilita sucesso e falha se necessário, bloqueia a saída de todas as instâncias do binário Python selecionado e verifica a regra e a continuidade do log Security antes e depois de cada processo.

O [controle positivo](controle-rede.py) tenta enviar um datagrama vazio ao broadcast da rede virtual privada. Exige bloqueio local e evento 5157 do mesmo PID e executável. Exija zero eventos 5156 e 5157 para os testes, sonda, congelamento e duas rodadas. A sonda precede as duas passagens, por isso ambas registram reinicio falso. A carga de fundo é uma leitura de CPU, RAM disponível e número de processos antes de cada rodada.

Confira em Tecnica a pasta de auditoria da sessão, o registro de restauração, a cópia do selo e os resultados privados. Em caso de interrupção, confira a regra temporária pelo nome registrado e restaure a política anterior se necessário (0 desabilitada, 1 sucesso, 2 falha, 3 ambas). Nunca limpe o log. Preserve um selo já criado. Se uma rodada falhar após o congelamento, investigue a falha e use o procedimento individual auditado para retomar. Não presuma cobertura de rede ou de recursos apenas pela conclusão do processo.
