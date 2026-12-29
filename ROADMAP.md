# Roadmap do Enuncy

[Produto e requisitos](README.md) · [Fluxo dos agentes](AGENTS.md)

**A2 concluída na fase pessoal v2** — [Campanha e evidências](docs/benchmarks/pessoal.md) com 20 referências conferidas e congeladas. Duas rodadas simuladas de ajuste com isolamento externo e auditoria por processo entregaram 7.512 quadros cada, sem perdas, duplicações ou eventos de conexão dos executores. A reserva ficou fora da reprodução. **A3 concluída na fase pessoal com avaliação mista aceita pelo titular.** [Pareceres por modelo](docs/benchmarks/pareceres-a3.md) e [resultados v3](docs/benchmarks/resultados-a3.md). Quinze avaliações do titular e 50 assistidas. Finalistas integrais com VAD, Large v3 Q8_0 e Turbo FP16. Sem necessidade atual de ensaio adicional do Turbo Q8_0. Reserva fechada.

**A4 pessoal concluída com resultado misto.** O titular aceitou a [avaliação assistida e seus limites](docs/benchmarks/a4.md). Manter o texto direto, as regras locais e o Qwen3-4B-Instruct-2507 Q4_K_M integral em CUDA como opção experimental. O 8B sai da seleção. O ganho de qualidade segue inconclusivo. A campanha histórica permanece pausada com 1.620 lotes e a reserva fechada. A5 encerrada na fase pessoal com [resultado técnico misto](docs/benchmarks/a5/README.md). Os dez lotes de ajuste passaram na auditoria. O p95 quente cotidiano ficou abaixo de 3 s, mas o processo de fala reteve mais RAM que o limite após a descarga. Sem aprovação para revisão automática.

**Bloco A encerrado com resultado misto.** A [decisão da A6](docs/decisions/a6.md) consolida os cinco ensaios complementares e recomenda transcrição direta com conferência humana. O host guarda o rascunho, prioriza a fala e encerra o auxiliar após receber o texto. O revisor opcional fica isolado e pode interromper gerações obsoletas. A fidelidade e o ciclo de vida impedem aprovar a dupla automática. Reserva fechada.

**Bloco B encerrado com ressalvas.** O [plano da base nativa](docs/plans/b0.md) registra o aceite da bandeja, das preferências locais, da sessão simulada, dos atalhos, dos auxiliares, da prioridade da fala e dos três ciclos de inatividade e recarga. A auditoria offline de B10 cobriu os oito processos do Enuncy no desktop testado. O teto de VRAM por processo de B9 continua inconclusivo. O CI do Windows x64 compila e testa o host e o núcleo em Debug e Release.

**Bloco C encerrado com ressalvas.** O [modo local](README.md#modo-local-com-motor-real-c10) dita com o microfone e o Turbo, sem conexão nem escrita de conteúdo na auditoria, em uma máquina e para uso experimental. A [decisão de C10](docs/plans/c0.md#resultado-de-c107) mantém reprovada a captura no instante exato do botão, que perde de 50 a 72 ms, e registra os itens inconclusivos. O texto exige conferência.

**Bloco D encerrado com ressalvas.** O [editor flutuante](docs/plans/d0.md#resultado-de-d10) dita, edita, guarda rascunhos em memória, corrige com regras locais e copia, com teclado e Narrador. O titular confirmou o encerramento em 24/12/2026. O revisor real segue experimental e desligado por padrão. A auditoria de rede e escrita foi repetida em [E10](docs/plans/e0.md#resultado-de-e10), sem achados.

**Bloco E encerrado com ressalvas.** O [modo local](docs/plans/e0.md#resultado-de-e10) insere o texto no programa, confere, desfaz, guarda a escolha por programa e site e envia quando a pessoa pede. O titular confirmou o encerramento em 25/12/2026. O envio em conversa real não foi ensaiado, e os comandos de voz seguem experimentais e desligados por padrão.

Cada bloco começa por uma etapa de planejamento. Em X0, leia os requisitos, defina escolhas, riscos, dependências e testes, e desdobre apenas esse bloco em X1, X2 e quantas entregas pequenas forem necessárias. Registre o plano aqui ou vincule um documento se for extenso. Planejamento termina com critérios verificáveis para X1. Aguarde uma tarefa de implementação para começar X1.

| Etapa | Planejar o bloco | Resultado esperado ao concluir o bloco |
| --- | --- | --- |
| [x] A0 | Viabilidade local e arquitetura | Comparação reproduzível de transcrição e revisão em PT-BR, latência fria e quente, memória, licenças e decisão de stack |
| [x] B0 | [Base nativa do Windows](docs/plans/b0.md) | Compilação reproduzível, CI de código, bandeja, configurações, atalhos e ciclo de vida |
| [x] C0 | [Captura e ditado local](docs/plans/c0.md) | Áudio desde o primeiro instante, detecção de fala, transcrição progressiva, pausa, retomada e descarregamento |
| [x] D0 | [Revisão e editor flutuante](docs/plans/d0.md) | Visual aprovado em protótipo, revisão fiel, edição protegida, seleção, rascunhos, posição persistente, confirmação direta e [destaques reversíveis](README.md#conferir-e-restaurar-uma-correção) por mouse e teclado |
| [x] E0 | [Destinos e perfis](docs/plans/e0.md) | Inserção verificada, envio por perfil, recuperação, proteção da área de transferência e comandos de voz |
| [x] F0 | [Personalização e aprendizado](docs/plans/f0.md), encerrado com ressalvas em F13 | Visual dos painéis [aprovado em protótipo](docs/plans/f0.md#f1--protótipos-dos-painéis-para-aprovação), painéis completos, dicionário adaptativo, controles de privacidade, importação e exportação |
| [ ] G0 | Estatísticas e conquistas | Contadores sem duplicação, marcos, teste de digitação e estimativas locais |
| [ ] H0 | Estabilização e distribuição | Testes de acessibilidade, desempenho, privacidade, instalação offline, atualização e documentação de compilação |

Atualize o progresso na própria entrega, distinguindo plano pronto de bloco implementado. Na retomada, confirme o merge no GitHub antes de assumir que uma etapa entrou na main.

## Etapa extra · Revisor que corrige mais

Pedida pelo titular em 24/12/2026. Vem depois do bloco E. O [plano de R0](docs/plans/r0.md) define cinco etapas, seis autorizações e a medida de acertos e erros. Hoje o filtro do Qwen barra também correções boas, como em [D9](docs/plans/d0.md#resultado-de-d9) e [D10](docs/plans/d0.md#resultado-de-d10). O titular aceita mais erros em troca de bem mais acertos, por exemplo 15 acertos para 5 erros, porque restaurar é fácil.

- Medir acertos e erros em casos novos, separados dos usados para ajustar.
- Valores, datas, negações e nomes continuam protegidos, sem troca de sentido.
- Toda mudança continua marcada e reversível. O revisor só passa a ligado por padrão se o titular decidir.
- **Ordem decidida pelo titular em 24/12/2026:** [depois do bloco E e antes de F0](docs/plans/e0.md#etapa-extra-do-revisor-depois-de-e).

- [x] R0 — [Plano da etapa](docs/plans/r0.md)
- [x] R1 — [Medida e casos de ajuste](docs/plans/r0.md#resultado-de-r1)
- [x] R2 — [Coletar as respostas do ajuste](docs/plans/r0.md#resultado-de-r2)
- [x] R3 — [Filtro que julga cada mudança](docs/plans/r0.md#resultado-da-segunda-versão-de-r3), segunda versão, aprovada. A [primeira](docs/plans/r0.md#resultado-de-r3) é a base de comparação
- [x] R4 — [Segunda prova](docs/plans/r0.md#resultado-da-segunda-prova) aprovada pelo titular: 41 acertos em 60 e um erro. A [primeira](docs/plans/r0.md#resultado-de-r4) deu 16 em 60
- [x] R5 — [Uso com a voz do titular e decisão](docs/plans/r0.md#resultado-da-sessão): dois acertos e dois erros em doze frases. O filtro novo fica, só para quem usa `--review`, e o revisor segue desligado por padrão
- [x] Terceira rodada, filtro — [Correção falada, som igual e repetição](docs/plans/r0.md#resultado-da-terceira-versão-de-r3), a versão em uso
- [x] Terceira rodada, prova — [120 casos novos](docs/plans/r0.md#resultado-da-terceira-prova): 50 acertos em 60, contra 34 da versão anterior, e um erro grave, que reprova pela regra escrita. O titular aceitou o filtro assim, e a próxima etapa é F0

As outras pendências de E10 têm [lugar proposto](docs/plans/r0.md#pendências-da-e10): envio em conversa real, opcional em R5 e ainda não feito, "literalmente" no meio da frase em [F7](docs/plans/f0.md#f7--comandos-de-voz-literalmente-e-destinos) e Narrador com outro programa na frente em H.

## Bloco F · Personalização e aprendizado

O [plano de F0](docs/plans/f0.md) define catorze etapas, seis autorizações e dez decisões do titular, cada uma com recomendação. O titular aprovou os protótipos no visual Fio e aceitou as dez recomendações. As onze páginas dos painéis e a bandeja já existem no programa. Tudo que grava conteúdo no disco começa desligado. O filtro do revisor não muda.

- [x] F1 — [Protótipos dos painéis](docs/plans/f0.md#resultado-de-f1), do menu e do ícone da bandeja e de três sons, aprovados pelo titular. Só protótipo
- [x] F2 — [Prova técnica da janela](docs/plans/f0.md#resultado-de-f2), fora do produto. Leitor de tela, teclado, tempo, escalas, custo e convivência com um ditado passaram, e os painéis terão desenho próprio
- [x] F3 — [Preferências do programa inteiro](docs/plans/f0.md#resultado-de-f3), inclusive no modo local, que agora abre sem argumento
- [x] F4 — [Janela dos painéis](docs/plans/f0.md#resultado-de-f4), com Geral, Transcrição e revisão, o menu e o ícone da bandeja. As pastas dos motores e o revisor já têm um lugar no programa
- [x] F5 — [Áudio e atalhos](docs/plans/f0.md#resultado-de-f5): escolher o microfone, testar o nível, trocar as teclas, segurar para falar e toque duplo, sem gancho de teclado
- [x] F6 — [Aparência, sons e desempenho](docs/plans/f0.md#resultado-de-f6): opacidade, posição perto do campo ou do mouse, três sons desligados no começo e dois perfis. O perfil Desempenho saiu, porque não ganhou tempo no uso normal
- [x] F6B — [Sons no programa inteiro](docs/plans/f0.md#resultado-de-f6b), a pedido do titular: 14 sons em quatro grupos, com uma chave geral, todos ouvidos e aprovados por ele e desligados no começo. O de palavra aprendida toca desde F10. O de conquista está aprovado e espera G
- [x] F7 — [Comandos de voz e destinos](docs/plans/f0.md#resultado-de-f7) nos painéis: criar, trocar e remover frases e escolhas por programa e site, envio com Ctrl, Alt e Shift, e "literalmente" no meio da frase
- [x] F8 — [Privacidade, histórico e rascunhos em disco](docs/plans/f0.md#resultado-de-f8), cifrados pela conta do Windows e desligados no começo, com prazo, busca, exclusão e a lista de tudo o que o Enuncy guarda
- [x] F9 — [Dicionário](docs/plans/f0.md#resultado-de-f9): termos com a grafia certa, variantes ouvidas, regra por programa e pausa, com a troca sempre marcada e com volta
- [x] F10 — [Aprender com as correções](docs/plans/f0.md#resultado-de-f10): nomes corrigidos entram no dicionário com nota e **Desfazer**, palavras comuns só com pergunta, e tudo começa desligado
- [x] F11 — [Vocabulário no motor de fala](docs/plans/f0.md#resultado-de-f11): medido e **reprovado**, com 6 nomes a mais em 40 para um mínimo de 8. O dicionário continua só no texto
- [x] F12 — [Importar e exportar](docs/plans/f0.md#resultado-de-f12): um arquivo com preferências, comandos, destinos e dicionário, com prévia, **Juntar** ou **Substituir** e volta completa se algo falhar. Nada é ligado por um arquivo. O histórico sai em texto, só a pedido
- [x] F13 — [Aceite do bloco](docs/plans/f0.md#resultado-de-f13): encerrado com ressalvas pelo titular. As auditorias de rede e escrita passaram, e na sessão guiada ele não achou o **Apagar tudo**

As estatísticas têm só o visual em F1. A contagem, a chave de privacidade delas e a página ficam em G.

## Bloco E · Destinos e perfis

O [plano de E0](docs/plans/e0.md) define dez etapas, seis autorizações e três resultados possíveis para cada inserção: inserido, não conferido e não inserido. Enter só com perfil escolhido pela pessoa e texto conferido. E1 não precisa de autorização, janela ou outro programa.

- [x] E1 — [Entrega no núcleo](docs/plans/e0.md#resultado-de-e1), com destino falso
- [x] E2 — [Prova nos sete programas](docs/plans/e0.md#resultado-de-e2) escolhidos pelo titular. Seis podem ser conferidos. Digitar por programa foi descartado
- [x] E3 — [Visual dos estados que faltam](docs/plans/e0.md#resultado-de-e3), aprovado pelo titular. Só protótipo
- [x] E4 — [Memorizar e reconhecer o destino](docs/plans/e0.md#resultado-de-e4). A janela mostra só o nome do programa
- [x] E5 — [Inserir, conferir e proteger a área de transferência](docs/plans/e0.md#resultado-de-e5). Mouse 5 insere no modo local e diz o resultado, sem Enter
- [x] E6 — [Recuperar e desfazer a inserção](docs/plans/e0.md#resultado-de-e6). Desfazer só com o trecho igual e no lugar. O rascunho muda de destino só a pedido
- [x] E7 — [Perfis por programa](docs/plans/e0.md#resultado-de-e7). Inserir ou copiar, escolhido na janela e guardado sem texto nem título
- [x] E8 — [Sites e envio](docs/plans/e0.md#resultado-de-e8). Escolha por site e envio com Enter, Ctrl+Enter ou Alt+Enter, só com o texto conferido
- [x] E9 — [Comandos de voz](docs/plans/e0.md#resultado-de-e9). Oito comandos no texto final da fala, desligados por padrão e experimentais, sem nenhum que confirme ou envie
- [x] E10 — [Aceite do bloco](docs/plans/e0.md#resultado-de-e10). Sessão guiada e auditoria aprovadas, inclusive a pendente de D, com o encerramento confirmado pelo titular

## Bloco D · Revisão e editor flutuante

O [plano de D0](docs/plans/d0.md) define dez etapas, sete autorizações e a aprovação do visual antes de programar a janela. O texto direto continua como padrão. O revisor real é opcional e não impede encerrar o bloco. D1 definiu o [visual Fio](docs/ux/README.md), aprovado pelo titular. D2 [aprovou o Rich Edit](docs/plans/d0.md#resultado-de-d2) em uma prova fora do produto. D3 entregou o [modelo de edição](docs/plans/d0.md#resultado-de-d3) no núcleo, sem tela. D4 pôs a [janela do editor](docs/plans/d0.md#resultado-de-d4) no modo local. D5 ligou a [edição, a retomada no cursor e a cópia](docs/plans/d0.md#resultado-de-d5). D6 trouxe os [rascunhos e a reabertura do último ditado](docs/plans/d0.md#resultado-de-d6), só em memória. D7 ligou as [regras locais e os destaques](docs/plans/d0.md#resultado-de-d7), desligados por padrão. D8 acrescentou o [revisor real opcional](docs/plans/d0.md#resultado-de-d8), experimental e só por argumento de execução. D9 [mediu a convivência com o Turbo e a fidelidade](docs/plans/d0.md#resultado-de-d9): os dois cabem na placa com o PC livre, e o ganho no texto foi pequeno, sem erro crítico novo. D10 [encerrou o bloco](docs/plans/d0.md#resultado-de-d10) com a voz de Rennan, o Narrador e a auditoria de rede e escrita, em uma máquina.

- [x] D1 — Protótipos visuais para aprovação, com o [Fio escolhido](docs/plans/d0.md#resultado-de-d1)
- [x] D2 — Prova técnica da janela, com o [Rich Edit aprovado](docs/plans/d0.md#resultado-de-d2)
- [x] D3 — Modelo de edição e trechos reversíveis, [só no núcleo](docs/plans/d0.md#resultado-de-d3)
- [x] D4 — Janela do editor, [no modo local](docs/plans/d0.md#resultado-de-d4)
- [x] D5 — [Editar, retomar e copiar](docs/plans/d0.md#resultado-de-d5)
- [x] D6 — [Rascunhos, confirmação e recuperação](docs/plans/d0.md#resultado-de-d6), só em memória
- [x] D7 — [Regras locais e destaques na tela](docs/plans/d0.md#resultado-de-d7), desligados por padrão
- [x] D8 — [Revisor real opcional](docs/plans/d0.md#resultado-de-d8), só por argumento de execução
- [x] D9 — [Recursos e fidelidade com o revisor](docs/plans/d0.md#resultado-de-d9), que segue experimental e desligado por padrão
- [x] D10 — [Aceite do bloco](docs/plans/d0.md#resultado-de-d10), com o encerramento confirmado pelo titular

## Bloco C · Captura e ditado local

Após o [planejamento de C0](docs/plans/c0.md), C1 validou a fila e C2 a conversão contínua, ambas com dados sintéticos. C3 ligou a fonte WASAPI ao host em modo local explícito e foi validada com fonte falsa. Um [ensaio curto com microfone real](docs/plans/c0.md#ensaio-com-microfone-real) passou em um dispositivo, com cenários físicos ainda pendentes. C4 levou o áudio ao auxiliar fictício com nova tentativa após falha e foi validada com dados sintéticos. C5 separou a detecção de fala no auxiliar e foi validada só com detector falso. O Silero real rodou depois, em C9. C6 carrega o motor durante a fala e transcreve o trecho inteiro na pausa, validada só com motor falso. O motor e os modelos reais rodaram depois, em C9. C7 mostra uma prévia descartável durante a fala, validada só com motor falso. A prévia com motor real rodou depois, em C9. C8 permite retomar com trechos anteriores ainda pendentes e confirma uma única vez, [validada só no simulado](docs/plans/c0.md#resultado-de-c8). C9 tem a [parte simulada concluída](docs/plans/c0.md#resultado-parcial-de-c9), com limites de memória por perfil e coleta validada por controles sintéticos. As medições reais seguiram o [plano do motor real](docs/plans/c0.md#plano-do-motor-real-em-c9). Os artefatos locais foram conferidos e o uso local foi autorizado pelo titular. O [adaptador](docs/plans/c0.md#resultado-de-c91) está pronto, e a [primeira carga real](docs/plans/c0.md#resultado-de-c92) deu o mesmo texto da A3 com voz sintética. Os [tempos e picos de memória](docs/plans/c0.md#resultado-de-c93) foram medidos nos dois modelos, inclusive após reinício. Nos dez casos de ajuste, a [qualidade integrada](docs/plans/c0.md#resultado-de-c94) repetiu a A3 sem erro crítico novo. O [perfil medido e a decisão](docs/plans/c0.md#resultado-de-c95) aprovam os recursos da fala em uma máquina e recomendam o Turbo. O aceite físico permanece sem aprovação. O [plano de C10](docs/plans/c0.md#plano-de-c10) define o modo local com o Turbo, sete etapas e seis autorizações. [C10.1](docs/plans/c0.md#resultado-de-c101) entregou esse modo, validado com DLL e fonte falsas. [C10.2](docs/plans/c0.md#resultado-de-c102) aprovou retomada, falhas e recuperação com o Turbo real e voz sintética em uma máquina. [C10.3](docs/plans/c0.md#resultado-de-c103) aprovou a GPU disputada por uma carga sintética. [C10.4](docs/plans/c0.md#resultado-de-c104) não encontrou conexão, sessão de microfone em repouso nem escrita em arquivo. [C10.5](docs/plans/c0.md#resultado-de-c105) aprovou o ditado com microfone real, a auditoria com ele aberto e os cenários físicos, com um erro crítico em vinte e cinco leituras curtas. [C10.6](docs/plans/c0.md#resultado-de-c106) mediu um corte de 50 a 72 ms ao falar no instante do botão, e nenhum a partir de 100 ms. A [matriz de C10.7](docs/plans/c0.md#resultado-de-c107) encerra o bloco com o modo local aprovado em uma máquina, por decisão do titular. Fora dele, o programa segue com o motor fictício.

- [x] C1 — Fila de áudio em memória
- [x] C2 — Conversão e continuidade
- [x] C3 — Fonte WASAPI e privacidade, com cenários físicos pendentes
- [x] C4 — Transporte e recuperação
- [x] C5 — Detecção de fala, com ensaio do Silero real pendente
- [x] C6 — Transcrição integral direta, com ensaio do motor real pendente
- [x] C7 — Prévia progressiva, com ensaio do motor real pendente
- [x] C8 — Pausa, retomada e confirmação, com ensaio do motor real pendente
- [x] C9 — Recursos e desempenho, com a fala aprovada em uma máquina e [itens inconclusivos](docs/plans/c0.md#resultado-de-c95) registrados
- [x] C10 — Aceite integrado offline e [decisão de encerramento](docs/plans/c0.md#resultado-de-c107), com a captura no instante do botão reprovada e itens inconclusivos registrados

## Bloco B · Base nativa do Windows

O [plano de execução e aceite](docs/plans/b0.md) é a referência para cada entrega. B termina com o host nativo operando offline com auxiliares simulados.

- [x] B1 — [Compilação x64 reproduzível e teste mínimo](README.md#compilar-e-testar-a-base-b1)
- [x] B2 — [CI nativo no Windows](.github/workflows/native.yml)
- [x] B3 — Host Win32, instância única e bandeja com navegação por teclado
- [x] B4 — Configurações locais versionadas
- [x] B5 — Sessão, versões e confirmação simulada
- [x] B6 — Atalhos contextuais e suspensão
- [x] B7 — Processos auxiliares simulados e comunicação local
- [x] B8 — Prioridade da fala e interrupção de trabalho obsoleto
- [x] B9 — Recursos, inatividade e recuperação
- [x] B10 — [Aceite integrado offline e decisão de encerramento](docs/plans/b0.md#decisão-de-b10) com observação de sessões de entrada por PID e identificação dos processos do Job

## Bloco A · Plano de viabilidade

A0 concluiu o planejamento. A6 encerrou a decisão técnica sem modelos aprovados ou requisitos mínimos. A pergunta é se uma dupla local preserva o sentido em PT-BR e entrega a revisão em até 3 s após a pausa, com modelos quentes e espaço para outros aplicativos. A faixa de 2 a 3 s vem do [produto](README.md). Os percentis, margens e cortes abaixo são propostas de teste. Congelar os critérios antes da avaliação e versionar qualquer mudança.

O bloco produz material de bancada e uma decisão técnica. Aplicativo, instalação do produto, interface, atalhos reais, aprendizado e inserção externa ficam nos blocos posteriores.

### Entregas e aceite

Cada etapa depende da anterior. Registrar instruções reproduzíveis no repositório e guardar insumos privados fora dele.

| Etapa | Resultado | Teste para aceitar a entrega |
| --- | --- | --- |
| [x] A1 | [Protocolo e manifesto v1](docs/benchmarks/README.md), [rubrica](docs/benchmarks/rubrica.md), [inventário](docs/benchmarks/licencas.md) e exemplos fictícios | Seguir o roteiro abaixo em checkout limpo, validar os exemplos positivos e negativos e recalcular a amostra à mão. Sem pesos ou gravações |
| [x] A2 | Corpus pessoal autorizado e executor offline com relógio, coleta de recursos e reprodução em tempo real | Validar todos os itens, congelar partições e executar duas vezes com resposta simulada. Conferir ordem, quadros e métricas esperadas. Injetar atraso, erro de hash e arquivo ausente, sem busca na rede |
| [x] A3 | [Bancada e tabela de transcrição isolada](docs/benchmarks/a3.md) | Triar a matriz de fala sem revisor e validar os selecionados com e sem VAD, incluindo Small em CPU. Relatar erros por classe e selecionar até dois candidatos ou justificar reprovação |
| [x] A4 | [Revisão isolada](docs/benchmarks/a4.md) | Comparação v2 a v5.1 encerrada. Destaques reversíveis testados em bancada. Revisor 4B opcional, sem aprovação para revisão automática |
| [x] A5 | [Ensaio combinado e ciclo de vida](docs/benchmarks/a5/README.md) | Cruzar os finalistas, medir pausa realista, pressão de memória e descarregamento. Repetir o par leve em CPU. Exercitar silêncio, falha de carga, revisão atrasada e cancelamento. Registrar inviabilidade se faltar candidato |
| [x] A6 | [Arquitetura recomendada e decisão de manter a reserva fechada](docs/decisions/a6.md) e atualização do README e roadmap | Reproduzir a escolha em nova sessão com a partição reservada, conferir cortes e licenças, publicar agregados e limitações. Se bloqueado antes do ensaio, reproduzir a causa e listar a evidência faltante |

#### Roteiro de A1

1. Documentar finalidade, autorização de uso, retenção e exclusão por fonte. Preparar frases originais fictícias e planejar coleta voluntária em A2. Separar autorização para avaliar da permissão para distribuir. Sem autorização, excluir o item.
2. Definir manifesto local JSONL com ID opaco, partição, grupo de locutor, classe, duração, formato, caminho relativo, SHA-256, referência literal, revisão admissível, fatos protegidos, retificação final e vínculo à autorização local. Reservar um tipo de exemplo sintético sem áudio, inelegível para medição.
3. Definir o registro de execução com ID do caso, ambiente, versões, parâmetros, tempos, contadores, resultado, motivo de falha e notas da rubrica. Documentar unidades, campos obrigatórios e validação offline. Fornecer comando e saída esperada para aceitar fala fictícia e silêncio e rejeitar ID repetido, autorização ausente e vazamento entre partições.
4. Fixar exemplos de controle. De “não envie três itens” para “envie três itens” há uma exclusão em quatro palavras (WER 25%) e falha crítica. Em “terça, não, quarta”, preservar quarta na revisão. Silêncio com texto conta como falso positivo. Pausa a 10 000 ms e revisão pronta a 12 400 ms dão 2 400 ms. Conferir também os limites de memória e a matriz de licenças abaixo.

### Corpus e condições de comparação

- Fase pessoal v2 para A2–A6 com uma única voz e 20 tomadas, dez por partição em sessões independentes. Aceitar A2 após validar e congelar as 20 e reproduzir o ajuste duas vezes com auditoria. Qualidade, naturalidade e desempenho valem só para o titular.
- Fase geral posterior, independente do avanço pessoal. Preservar o [protocolo v1](docs/benchmarks/README.md) para avaliar generalização com voluntários. Planejar 60 casos em PT-BR, 12 para ajuste e 48 reservados. Em cada conjunto usar respectivamente 8/32 cotidianos (5–30 s), 2/8 longos (60–180 s) e 2/8 sem fala (silêncio ou ruído). Distribuir entre pelo menos seis vozes autorizadas, duas de ajuste e quatro de avaliação, com variação regional e de ritmo. Separar locutores e roteiros, inclusive variantes com ruído. Reportar cobertura e lacunas da amostra.
- Balancear prompts e notas, ambiente limpo e ruidoso, início imediato, pausas, hesitações, retificações entre segmentos, negações, valores, datas, nomes fictícios, siglas, termos em inglês e ordens que só devem ser transcritas. Marcar primeira sílaba e fatos finais manualmente. Congelar PCM mono 16 kHz, 16 bits, e referências antes da comparação.
- A3–A5 usam ajuste. A6 congela seleção e parâmetros antes de abrir a reserva. Repetir finalistas e controles na reserva sem ajustar. Se houver nova calibração, exigir outra reserva para confirmação. Manter áudio, textos reais, autorizações, caminhos, hashes de gravações, pesos e logs fora do Git. Publicar apenas protocolo, exemplos artificiais e agregados sem identificação.
- Referência Windows x64, RTX 4060 com 8 GB de VRAM e 16 GB de RAM DDR4 3200 MHz. Registrar variante da GPU, CPU real, núcleos, disco, Windows, driver, CUDA, energia, carga de fundo, compilador, flags e commits dos motores. Fixar revisão e hash de cada peso, conversor, formato, quantização, threads, camadas na GPU, lote, contexto, prompt e semente. Máquinas e versões diferentes têm tabelas próprias.
- Preparar previamente os artefatos locais autorizados. Rodar com saída de rede bloqueada e observar tentativas por processo, inclusive ao faltar modelo. Exigir zero tentativas, sem credenciais, telemetria ou instalação automática. Guardar apenas agregados na entrega pública.

### Matriz de modelos

| Motor e configuração inicial | Comparação proposta | Hipótese a testar |
| --- | --- | --- |
| whisper.cpp, Whisper large-v3-turbo Q8_0 | Mesmo Turbo em FP16, large-v3 Q8_0 e small multilíngue Q8_0 | Isolar efeito da quantização do Turbo, ganho do modelo maior e custo da alternativa leve |
| llama.cpp, Qwen3-4B-Instruct-2507 GGUF Q4_K_M | Qwen3-1.7B e Qwen3-8B em Q4_K_M, mais 4B Q8_0 se houver margem | Medir fidelidade por tamanho e sensibilidade do 4B à quantização. As variantes têm instrução e treinamento distintos |
| Sem revisor | Texto original do transcritor | Medir ganho líquido e manter alternativa direta |

Começar em CUDA. Validar compatibilidade de cada conversão antes de medir. Para 8B e precisões maiores, estimar pesos, cache de atenção, buffers e contexto do motor antes da carga. Se exceder o orçamento, testar transferência parcial para CPU em série separada quando couber na RAM ou registrar exclusão. Tamanho em disco sozinho não demonstra viabilidade.

- **Fala** — fixar idioma português, transcrição sem tradução, decodificação gulosa, temperatura zero e sem dicionário. Comparar áudio integral com janelas progressivas de 10 s, avanço de 2 s e reconciliação do trecho sobreposto. Medir duplicações e perdas nas fronteiras. Fixar versão e limiar do Silero VAD e preservar áudio anterior ao início detectado.
- **Revisão** — usar referências literais e saídas reais congeladas de A3 separadamente. Fixar instrução de correção fiel, modelo de conversa oficial de cada variante, sem raciocínio explícito, geração gulosa, contexto inicial de 4 096 tokens e até 512 de saída por trecho. Contar truncamentos como falhas. Comparar revisão ao pausar com revisão incremental de frases estáveis, mantendo a última frase provisória. Incluir retificação que invalida uma frase anterior.

### A4 pessoal · Critérios e histórico dos pilotos

Os roteiros abaixo registram os ensaios encerrados. A [investigação](docs/benchmarks/triagem/investigacao.md) documenta os controles e o procedimento. A decisão preserva os limites originais de aprovação. Não houve validação longa nem medição conjunta com o transcritor.

#### V5.1 · Diagnóstico curto

A v5 parou com 7/30 entradas. Manter o recibo parcial e verificar a distinção entre lote fechado e amostra completa. Preservar os limites de geração. Reaplicar a lógica às candidatas disponíveis e testar a área restaurável. Rodar uma passagem com o 4B integral em pausa, com um aquecimento descartado, as duas literais que truncaram e as dez entradas de ajuste de cada Whisper. São 22 medições, incluindo quatro controles. Não repetir as outras literais. Em duas falhas, cortar e conservar a evidência. Comparar cada fonte separadamente e exigir auditoria, restauração e zero falhas para avançar. Parar para análise.

#### V5 · Revisão com destaques reversíveis

Somente Qwen 4B Q4 integral. Antes da inferência, reutilizar candidatas preservadas, testar destaque por risco e extensão, envio simulado sem interação, restauração individual, desfazer e precedência da edição manual. Exigir restauração exata, silêncio intacto, zero novos críticos nos controles e saldo favorável de edição antes de um único lote curto em pausa. Separar azul, laranja, alterações discretas e bloqueios. Não descontar erros supondo que o usuário os perceberá.

Na avaliação, comparar a versão aceita por padrão com o bruto, regras, v3 e v4. Relatar melhorias úteis, regressões, erros sem aviso, volume de destaques, restaurações necessárias, custo de edição e recursos. A restauração simulada não comprova usabilidade. Manter o critério de preferência e zero críticos novos. Parar para análise após o piloto.

Em D0, planejar a prévia do original, restauração por clique ou teclado e invalidação de trechos obsoletos. Em E0, a confirmação mantém as sugestões pendentes sem cliques individuais. Preservar a proteção de foco e envio único. Em F0, separar aceitação implícita de rejeição ou correção explícita, sem aprendizado permanente por simples envio.

#### V4 · Revisão híbrida

Testar a recuperação das seis omissões da v3 com candidatas artificiais, alterações indevidas e termos fictícios confirmados. Exigir mais de sete acertos em 13 com a candidata ideal, os 19 controles intactos e nenhuma alteração indevida nos desafios. Só então medir uma passagem quente em pausa por Qwen Q4 (8B com 37 camadas, 4B integral), em sessões próprias, com os mesmos casos da v3. Não treinar, aprender ou inserir o léxico sintético nos dados pessoais.

Separar proposta integral, edição aplicada, recuo e falha. Comparar contra o bruto e os controles por fonte. Relatar correções úteis, erros leves, críticos e diferença de caracteres a editar contra a revisão admissível. A distância é auxiliar e pode penalizar variantes válidas. Exigir mais vitórias que derrotas, zero críticos novos, silêncio preservado e conferência dos casos pendentes antes de recomendar validação. Parar depois do piloto.

#### V3 · Investigação

Primeiro reproduzir as falhas sem inferência, comparar critérios de seleção e identificar o que exige contexto. Antes de uma nova coleta, congelar controles independentes de PT-BR, versões, comparadores e critérios de parada. Avaliar separadamente omissões do seletor, alterações indevidas, recuos ao bruto e ganhos de preferência. Manter zero críticos novos e mais vitórias que derrotas. Não alterar notas históricas. A abertura desta investigação não reinicia as fases anteriores.

#### V2 · Coletas separadas

Matriz anterior encerrada como evidência parcial, sem executar os 480 lotes restantes. Preservar a pausa e os recibos. O 1.7B em CPU e CUDA e o 4B Q8 já têm resultados de ajuste desfavoráveis. Reaproveitar apenas medidas com as mesmas entradas, versões, parâmetros e regime. Mudança de prompt ou de proteção exige série própria. Manter o piloto v1 como controle histórico.

1. **Triagem rápida.** Dois lotes em CUDA Q4, 8B com 37 camadas e 4B integral. Uma passagem quente normal em pausa por modelo, seis cotidianos e dois controles sem fala após aquecimento. Usar entradas A3 congeladas de ajuste e confrontar com o bruto e o piloto v1. Registrar candidatas, rejeições, tempo e memória. Eliminar cedo por truncamento, resposta explícita ou expansão excessiva. Conferir manualmente outros erros críticos antes de avançar.
2. **Refinamento.** Só após análise da triagem. Até duas configurações promissoras nos dez casos de ajuste, com referências e as duas transcrições em grupos separados. Testar incremental apenas em frases múltiplas e retificações relevantes. Uma passagem quente por combinação nova. Comparar fidelidade, PT-BR e preferência cega. Investigar RAM residente e comprometida com as camadas na GPU, mantendo os limites livres.
3. **Validação.** Só após nova análise. Fixar preferencialmente um finalista e o melhor modo, no máximo dois finalistas justificados. Executar apenas combinações sobreviventes, com três repetições frias e cinco quentes em fundo normal e sob carga. Manter os critérios abaixo, incluindo falhas, margens e zero críticos novos. Sem ganho seguro, documentar e parar.

Cada fase terá painel separado com estimativa, pausa e retomada entre lotes. Não encadear fases. Os cortes exploratórios não certificam latência ou qualidade. Não contar saídas bloqueadas como vitórias. A reserva permanece fechada.

### Medição e decisão

1. Reproduzir os mesmos quadros de 20 ms em tempo real desde a ativação. Usar relógio monotônico para ativação, primeiro quadro, carga de cada motor, primeira prévia útil, pausa no fim do áudio, transcrição final e revisão disponível. Medir separadamente espera em fila, inferência e tempo total. Em A3, medir também tempo de processamento sem espera pela reprodução dividido pela duração do áudio (RTF).
2. **Frio** começa com processo novo e pesos descarregados, sem presumir cache de disco vazio. **Quente** mantém pesos residentes após uma passagem descartada de ajuste, limpando o contexto entre casos. Repetir cada caso três vezes a frio e cinco a quente por configuração, alternando ordem com semente registrada. Separar primeira execução após reinício. Informar quantidade, falhas, mediana, p95 por posto superior e máximo por classe e regime. Não contar repetições como novas vozes.
3. Amostrar a cada 100 ms CPU normalizada, GPU, RAM residente e comprometida, VRAM dedicada e compartilhada, memória disponível e paginação. Registrar processo e sistema, repouso, carga, pico simultâneo, fim e liberação. Complementar com picos do alocador quando disponíveis. Repetir com carga de fundo documentada. Propor pelo menos 2 GiB de RAM disponível e 1 GiB de VRAM dedicada livre no pico, sem falta de memória ou transferência involuntária para memória compartilhada.
4. Calcular WER e CER pela soma de substituições, exclusões e inserções sobre o total de palavras ou caracteres de referência, com Unicode NFC, minúsculas, espaços normalizados, sem pontuação e mantendo acentos. Avaliar valores e pontuação também no original. Excluir silêncio dos denominadores e reportar falsos positivos por caso. Distinguir perda de quadros de erro na palavra inicial.
5. Comparar pares anônimos em ordem aleatória por fidelidade, correção gramatical, pontuação e tom, com preferência ou empate e justificativa. Revisar divergências com segundo avaliador autorizado. Contar separadamente fatos inventados, troca de polaridade, nomes, termos, quantidades, retificações erradas e resposta a instrução ditada. Atribuir o erro à fala ou à revisão. Exigir mais vitórias que derrotas sobre o texto bruto e zero erros críticos novos na revisão.
6. Priorizar na triagem menor WER sem perda de áudio e menor taxa de erros críticos, depois latência e memória. Para recomendar a dupla na reserva, exigir fidelidade final sem erros críticos observados, silêncio sem texto, nenhum quadro perdido, testes offline e de ciclo de vida aprovados, margens de memória e **p95 quente de pausa até revisão ≤ 3 s nos cotidianos com fala**. Falhas e timeouts impedem aprovação, sem descartar casos lentos. Frio, longos e CPU têm resultados próprios, sem prometer a mesma meta. Desempatar por preferência, WER, p95 e VRAM, nessa ordem.

Se nenhuma dupla passar, documentar o gargalo e recomendar novo ensaio ou modo direto com suas limitações. Distinguir viabilidade técnica de permissão para distribuir. A6 pode concluir com resultado negativo ou inconclusivo, sem iniciar B0.

### Arquitetura proposta para o ensaio original

- **Host nativo** em C++20 e CMake. Avaliar WinUI 3, XAML e C++/WinRT para painéis e Win32/Direct2D para editor nos blocos próprios. Isolar dependências dos motores com adaptadores, comparando bibliotecas no processo com processo auxiliar se houver conflito de versões ou memória residual.
- **Captura** via WASAPI no produto, substituída por reprodução controlada na bancada. Iniciar fila circular em RAM antes da carga assíncrona, numerar quadros e medir atraso. Dimensionar pela pior carga fria mais margem. Em saturação, sinalizar falha sem descarte silencioso. A bancada não comprova latência física do microfone.
- **Sessão** recebe eventos de fala e revisão com ID de rascunho, intervalo e versão. Guardar original, revisão e edição separados. Invalidar resultados obsoletos em edição, retificação ou Esc. Pausa drena a fila. Confirmação repetida aguarda uma vez. Simular destino alterado e exigir texto recuperável sem envio. Manter UI Automation e área de transferência fora da inferência.
- **Recursos** sob um agendador com prioridade para áudio. Comparar pesos simultâneos com execução serial e offload parcial. Em erro, preservar original e oferecer CPU ou modo direto. Após cinco minutos ociosos ou liberação explícita, descarregar sem apagar rascunhos. Testar três ciclos, inclusive tarefa pendente no limite. Exigir zero inferência e captura em repouso, retorno a até 256 MiB acima da base por processo em RAM e VRAM após 30 s e nova carga sem perda inicial.
- **Dados** em memória por padrão na bancada. Propor JSON para preferências e SQLite para persistência local autorizada, com controles independentes e exclusão. Nenhum motor recebe acesso a ações do sistema.

### Licenças e procedência

Triagem inicial pelas fontes oficiais. Em A1 registrar por componente a origem, licença, uso local, conversão, redistribuição, avisos e pendências. Antes de usar cada artefato, conferir a revisão exata, integridade e dependências transitivas. Bloquear o uso sem permissão comprovada e a distribuição enquanto houver dúvida sobre ela.

| Item | Indicação inicial e verificação necessária |
| --- | --- |
| [Whisper e pesos](https://github.com/openai/whisper), [whisper.cpp](https://github.com/ggml-org/whisper.cpp), [llama.cpp](https://github.com/ggml-org/llama.cpp), [Silero VAD](https://github.com/snakers4/silero-vad) | MIT nos projetos de origem. Inventariar textos de licença e avisos de direitos autorais, conferir pesos convertidos e bibliotecas embutidas |
| Qwen3 [1.7B](https://huggingface.co/Qwen/Qwen3-1.7B), [4B Instruct 2507](https://huggingface.co/Qwen/Qwen3-4B-Instruct-2507) e [8B](https://huggingface.co/Qwen/Qwen3-8B) | Apache-2.0 nas fichas. Conferir licença, modificações, avisos e NOTICE aplicável para cada GGUF e tokenizador |
| [CUDA](https://docs.nvidia.com/cuda/eula/index.html), runtime C++, Windows App SDK e demais binários | Conferir termos e lista de redistribuíveis da versão escolhida por DLL. Separar pré-requisitos locais do que poderá integrar pacote offline |
| Corpus e referências | Verificar consentimento, termos da fonte e derivados. Não publicar material privado nem incluir pesos no repositório |
