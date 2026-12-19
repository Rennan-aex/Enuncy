# A2 · Coleta voluntária no Windows

[Protocolo v1](README.md) · [Executor e campos obrigatórios](a2.md) · [Roteiros](roteiros.txt) · [Consentimento](consentimento.md)

**Campanha geral v1 pendente.** Para a fase pessoal, consulte a [v2](pessoal.md). Execute da raiz do projeto com PowerShell 7 e Python 3.11+ x64 local confiável. Sem dependências de áudio externas. Não abra o microfone antes da autorização. Use editor local sem sincronização ou cópias automáticas, fones de ouvido e ambiente reservado. Não compartilhe formulários, telas, caminhos reais, referências, áudio, hashes ou logs.

## Preparar uma única vez

Em máquina nova e como usuário comum, execute os comandos abaixo separadamente. Se a pasta e o inventário já foram preparados, pule esta etapa. Em qualquer falha, pare e confira localmente antes de prosseguir.

~~~powershell
& .\docs\benchmarks\preparar.ps1
$env:ENUNCY_V1 = [Environment]::GetEnvironmentVariable('ENUNCY_V1','User')
& .\docs\benchmarks\ambiente.ps1
~~~

O [preparador](preparar.ps1) exige destino novo em NTFS fixo, restringe a pasta ao usuário e SYSTEM e persiste ENUNCY_V1 no perfil. Em terminal já aberto use a segunda linha. Confira a ACL com Get-Acl e confirme que a pasta não é compartilhada, sincronizada ou versionada. Preserve a estrutura sem links. Guarde contatos e a correspondência entre pessoas e códigos em contatos, originais em documentos e apenas dados codificados em v1. Não execute duas instâncias em paralelo.

O [inventário](ambiente.ps1) usa CIM, powercfg e nvidia-smi com uma GPU. Verifique o disco de C, o plano de energia, a RAM visível e a memória dedicada reportada pelo driver. CUDA indica suporte do driver. Confira capacidades e versões antes de cada série. Em ambiente.json preencha fundo com a carga observada e reinicio com true apenas na primeira passagem após reiniciar, false nas demais. Ambos começam nulos para impedir execução prematura. Registre mudanças em série separada e preserve as tabelas anteriores. O congelamento não valida o ambiente.

## Obter autorização antes de qualquer tomada

1. Recrute pessoas voluntárias com variação regional e de ritmo em ambas as partições. Reserve uma pessoa distinta por vaga. Não troque locutores entre grupos ou reaproveite textos, paráfrases, fontes de ruído ou variantes entre partições. Use fontes controladas independentes. Não inclua gravações de terceiros.
2. Preencha o formulário por fonte, incluindo ambiente, autoria dos roteiros e permissão para derivados. Nomeie avaliadores, combine prazo e canal de retirada. Guarde a evidência antes da captura. Sem cobertura integral, não colete. Trate publicação de agregados separadamente.
3. Em v1, copie modelo.jsonl para autorizacoes.jsonl. O modelo agrupa os IDs por vaga e os dez controles em uma linha separada. Divida linhas por escopo quando necessário. Para cada caso mantenha um único vínculo consolidado, com todos os documentos aplicáveis e o menor vencimento. Preencha os [campos do registro](a2.md) em UTF-8 sem BOM, um objeto por linha, com códigos opacos e datas reais. Somente após conferência registre estado ativo e derivados true. Mantenha distribuicao false. O programa não comprova consentimento.
4. Na retirada, vencimento ou fim de A6, interrompa o uso, apague os materiais afetados inclusive cópias, contatos, arquivos de entrada, fichas, tabelas, logs, caches e vínculos conforme o protocolo. Invalide a campanha e refaça a preparação em nova pasta. Preserve apenas contagem e motivo anônimos.

| Vaga planejada | Casos | Partição | Cotidianos | Longos | Sem fala |
| --- | --- | --- | ---: | ---: | ---: |
| a01 e a02 | c001–005 e c006–010 | Ajuste | 8 | 2 | 0 |
| b01 e b02 | c011–020 e c021–030 | Reserva | 16 | 4 | 0 |
| b03 e b04 | c031–040 e c041–050 | Reserva | 16 | 4 | 0 |
| Sem locutor | c051–052 | Ajuste | 0 | 0 | 2 |
| Sem locutor | c053–060 | Reserva | 0 | 0 | 8 |

O plano local está em plano.jsonl. Apresente somente o guia do caso ao participante. Cada linha pública traz vaga, uso, ambiente, marcações e guia. Nos cotidianos diga o texto naturalmente em 5–30 s. Nos longos desenvolva os tópicos com fatos fictícios em 60–180 s. Não leia instruções entre colchetes. Em inicio comece imediatamente após a ativação. Em retificacao separe a correção da frase anterior com pausa. Nos controles grave por exemplo 10 s sem fala. Descarte vozes incidentais e tomadas cortadas.

## Isolamento e auditoria externos

Prepare uma sessão dedicada, sem outros trabalhos no mesmo Python. Mantenha a máquina desconectada de redes externas durante a coleta e a bancada. O gancho Python é complementar. A administração precisa verificar a política local e o log Security. Não execute o gravador ou o executor como administrador.

1. Em terminal comum identifique o binário com `python -B -S -c "import sys; print(sys.executable)"`. Em terminal administrativo confira `auditpol /get /subcategory:"{0CCE9226-69AE-11D9-BED3-505054503030}"`. Se faltar auditoria de sucesso e falha de conexões da Plataforma de Filtragem, peça ao administrador para registrar o estado inicial, habilitar ambos na política avançada de auditoria e restaurar o estado original ao terminar. Isso afeta o log de segurança do sistema. Confira capacidade, acesso e retenção. Não limpe o log.
2. Para cada execução, rode `& .\docs\benchmarks\rede.ps1 -Python (Get-Command python.exe).Source` no terminal administrativo apenas se apontar para o mesmo executável. O [monitor](rede.ps1) aplica uma [regra de saída](https://learn.microsoft.com/en-us/powershell/module/netsecurity/new-netfirewallrule) temporária a todas as instâncias desse binário e verifica perfis, regra e auditoria. Aguarde o pedido de PID. Se falhar, não inicie o comando.
3. No terminal comum execute um comando. Ao terminar, informe ao monitor o PID impresso pelo comando. Confira a janela temporal e o executável no log local. Eventos 5156 ou [5157](https://learn.microsoft.com/windows/security/operating-system-security/network-security/windows-firewall/filter-origin-documentation) para o PID invalidam a execução. O monitor conta também eventos de entrada por precaução. O bloco finally remove a regra criada. Em interrupção abrupta confira o nome exibido e remova somente essa regra residual com Remove-NetFirewallRule -Name.
4. Antes de usar dados reais, valide o monitor em ambiente isolado com controle positivo de bloqueio conhecido pelo administrador e confirme que um evento bloqueado é detectado pelo PID correto. Repita com os [testes de controle](a2.md) incluindo arquivo ausente, hash e atraso, exigindo zero tentativas. Registre localmente janela, PID, política, controle, eventos e integridade do log. Contagem vazia sozinha não demonstra cobertura. Se houver perda, mudança de política, desacordo de PID, dúvida sobre DNS delegado ou tráfego fora da cobertura, exija monitoramento independente adicional e mantenha A2 aberta.

## Gravar e revisar um caso

Use um comando de cada vez, substituindo c001 pelo ID planejado.

~~~powershell
python -B -S docs/benchmarks/coleta.py gravar c001
python -B -S docs/benchmarks/coleta.py ouvir c001
~~~

O [gravador](gravador.py) usa a entrada padrão WinMM. Confira o microfone e permita acesso no Windows. Após conferir o guia e as permissões, digite SIM e depois GRAVAR. Enter encerra e Ctrl+C descarta. Ouça com fones. Somente SALVAR persiste a tomada. Para importar uma captura já autorizada, coloque entrada/c001.wav e use `python -B -S docs/benchmarks/coleta.py importar c001` em vez de gravar. Não substitua tomadas existentes. Se precisar repetir antes da consolidação, descarte localmente apenas o PCM e a revisão correspondentes e confira a fonte.

Na captura o Windows negocia PCM mono 16 kHz, 16 bits. A importação aceita WAV PCM inteiro de 8, 16, 24 ou 32 bits, mono ou estéreo a 16 kHz. Converte profundidade e faz a média dos canais. Rejeita outras taxas. O alinhamento acrescenta até 319 amostras nulas no fim, registradas em preenchimento_bytes. Confira origem e ausência de cortes, saturação ou cancelamento de canais. O PCM bruto final tem 640 bytes por quadro de 20 ms.

Em revisoes/c001.json preserve identificação, autorização, formato, hash e duração. Preencha literal pelo que ouviu, revisao com uma versão admissível, fatos com a lista de fatos finais e retificacao com o fato corrigido presente na lista ou null. Sem fala use duas strings vazias, lista vazia e null. Para fala marque primeira_silaba, regiao e ritmo. Ajuste cenarios ao observado. Confira manualmente variantes, partição, origem e fatos antes de marcar variantes_conferidas e fatos_conferidos como true. Nunca promova o guia a referência automaticamente.

## Consolidar antes de congelar

~~~powershell
python -B -S docs/benchmarks/coleta.py consolidar
python -B -S docs/benchmarks/executor.py sondar
~~~

A [consolidação](coleta.py) exige os 60 itens válidos e cria manifesto.jsonl e fichas.jsonl sem sobrescrever. Confira as contagens de cenários por partição e as frequências por região e ritmo sem rótulos. Documente lacunas e equilíbrio localmente. Revise os agrupamentos reais antes do selo. Não prossiga em caso de arquivo parcial ou inconsistência.

A sonda usa dois segundos de bytes de controle com 300 ms de carga simulada. Para cada alvo compare presentes com amostras, as cinco fases e o maior intervalo com a meta de 100 ms. A sonda omite RAM residente global e VRAM livre por não receber capacidades. GPU e VRAM do processo podem faltar sem contexto gráfico. Ausência não equivale a zero. Cada tentativa privada também imprime a cobertura, inclusive aquecimento. Confira horários completos no log, sobretudo fases curtas sem amostra.

Só então siga [congelamento e duas rodadas](a2.md) com o monitor em cada comando. Use apenas ajuste para reprodução, preserve a reserva e registre as limitações. A preparação por si só não aprova A2.
