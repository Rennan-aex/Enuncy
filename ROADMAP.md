# Roadmap do Enuncy

[Produto e requisitos](README.md) · [Fluxo dos agentes](AGENTS.md)

**Atualizado em 31/12/2026.** Sete dos oito blocos estão encerrados, de A a G, e a etapa extra do revisor também. O titular confirmou o encerramento do bloco **G**, estatísticas e conquistas, com as ressalvas do [Resultado de G7](docs/plans/g0.md#resultado-de-g7). Na sessão, a contagem bateu com as palavras contadas à mão, e a auditoria não achou nenhuma conexão. O [plano do bloco **H**](docs/plans/h0.md), que deixa o programa pronto para instalar, foi aprovado pelo titular em 30/12/2026. **H1**, o pacote do programa, **H2**, a pasta dos motores com proteção contra troca de arquivo, **H3**, o instalador, **H4**, o Narrador com outro programa na frente, e **H5**, os requisitos mínimos e o guia de compilação, estão prontas. **H6**, os testes finais com o programa instalado, terminou, e falta o titular confirmar o resultado. O próximo passo é **H7**, publicar.

## O que o Enuncy já faz

Funciona no computador do titular, compilado do código. Já há um instalador, testado em um Windows limpo, mas ainda sem versão publicada.

- **Ditar.** Ctrl + Mouse 4 abre o microfone, o Whisper Turbo transcreve na placa de vídeo, sem internet, e uma prévia aparece durante a fala.
- **Editar.** A janela flutuante deixa corrigir, ditar no meio do texto, desfazer e manter até cinco rascunhos.
- **Entregar.** Mouse 5 insere o texto no programa em uso, confere se ele chegou e permite desfazer. Dá para escolher copiar ou enviar, por programa e por site.
- **Ajustar.** Doze páginas de painéis para microfone, teclas, aparência, sons, desempenho, comandos de voz, destinos, dicionário, histórico, privacidade, importação e estatísticas.
- **Aprender.** O dicionário troca nomes que o motor erra e pode aprender com as correções, sempre com **Desfazer**.
- **Opcional.** As regras locais, o revisor com o Qwen e os comandos de voz começam desligados. Os dois últimos são experimentais.

Nada do que se fala vai para o disco, a menos que a pessoa ligue em **Privacidade**. As estatísticas também começam desligadas e só guardam números e datas.

## Blocos

| Bloco | O que entrega | Estado |
| --- | --- | --- |
| [x] A | [Viabilidade local e arquitetura](docs/plans/a0.md) | Encerrado em 21/12/2026, com [resultado misto](docs/decisions/a6.md): texto direto com conferência da pessoa, revisor só como opção |
| [x] B | [Base nativa do Windows](docs/plans/b0.md) | [Encerrado com ressalvas](docs/plans/b0.md#decisão-de-b10) |
| [x] C | [Captura e ditado local](docs/plans/c0.md) | [Encerrado com ressalvas](docs/plans/c0.md#resultado-de-c107) em 22/12/2026 |
| [x] D | [Revisão e editor flutuante](docs/plans/d0.md) | [Encerrado com ressalvas](docs/plans/d0.md#resultado-de-d10) em 24/12/2026 |
| [x] E | [Destinos e perfis](docs/plans/e0.md) | [Encerrado com ressalvas](docs/plans/e0.md#resultado-de-e10) em 25/12/2026 |
| [x] R | [Revisor que corrige mais](docs/plans/r0.md), etapa extra | [Concluída](docs/plans/r0.md#resultado-da-terceira-prova) em 26/12/2026 |
| [x] F | [Personalização e aprendizado](docs/plans/f0.md) | [Encerrado com ressalvas](docs/plans/f0.md#resultado-de-f13) em 29/12/2026 |
| [x] G | [Estatísticas e conquistas](docs/plans/g0.md) | [Encerrado com ressalvas](docs/plans/g0.md#resultado-de-g7) em 30/12/2026 |
| [ ] H | [Estabilização e distribuição](docs/plans/h0.md) | Plano aprovado em 30/12/2026. [H1](docs/plans/h0.md#resultado-de-h1), [H2](docs/plans/h0.md#resultado-de-h2), [H3](docs/plans/h0.md#resultado-de-h3) e [H4](docs/plans/h0.md#resultado-de-h4) prontas |

Cada bloco começa por uma etapa de planejamento. Em X0, leia os requisitos, defina escolhas, riscos, dependências e testes, e desdobre apenas esse bloco em X1, X2 e quantas entregas pequenas forem necessárias. Planejamento termina com critérios verificáveis para X1. Aguarde uma tarefa de implementação para começar X1.

Atualize o progresso na própria entrega, distinguindo plano pronto de bloco implementado. Ao fechar uma etapa, atualize também o alto desta página, a tabela e a lista do que falta. Na retomada, confirme o merge no GitHub antes de assumir que uma etapa entrou na main.

## O que falta

### Bloco G · Estatísticas e conquistas

O [plano de G0](docs/plans/g0.md) define sete etapas, cinco autorizações e [seis decisões](docs/plans/g0.md#decisões-de-rennan), que o titular aceitou como recomendadas. Em G1, ele mudou os prazos de uma delas. Tudo começa desligado, e no disco ficam só números e datas.

- [x] G0 — [Plano do bloco](docs/plans/g0.md), aprovado em 29/12/2026
- [x] G1 — [O que faltava no visual](docs/plans/g0.md#resultado-de-g1), aprovado em 29/12/2026: teste de digitação, página desligada, linha em **Privacidade**, avisos, comparações e um gráfico do Total mais detalhado. Só protótipo
- [x] G2 — [Contagem no núcleo](docs/plans/g0.md#resultado-de-g2), em 29/12/2026: cada palavra ditada e confirmada, uma vez só, com horas, dias, semanas, recordes e marcos. Só em memória
- [x] G3 — [Guardar, apagar e a chave](docs/plans/g0.md#resultado-de-g3), aprovado em 29/12/2026: `statistics.json` só com números e datas, e a linha em **Privacidade**, desligada no começo
- [x] G4 — [Página Estatísticas](docs/plans/g0.md#resultado-de-g4), aprovada em 29/12/2026: hoje, semana, total, um ano em detalhe, recordes, marcos e a tela de conquistas, na 12ª página dos painéis
- [x] G5 — [Teste de digitação e tempo poupado](docs/plans/g0.md#resultado-de-g5), aprovado em 29/12/2026: um minuto copiando um texto, só a velocidade e a data no disco, e o tempo poupado sempre dito como estimativa
- [x] G6 — [Avisos e som de conquista](docs/plans/g0.md#resultado-de-g6), aprovados em 29/12/2026: uma nota por ditado e três por dia, nunca com o microfone aberto, com chave própria e um som só
- [x] G6B — [Movimento, sons e janela que abre pequena](docs/plans/g6b.md#resultado), etapa extra a pedido do titular, aprovada em 30/12/2026: a janela começa pequena e abre ao pausar, as trocas ganham transições limpas, e alguns acontecimentos mudos ganham som
- [x] G7 — [Aceite do bloco](docs/plans/g0.md#resultado-de-g7), confirmado em 30/12/2026, com ressalvas: a sessão, a conferência à mão e as auditorias. A pedido do titular, o botão de confirmar da janela pequena vira **Desfazer** depois de inserir

### Bloco H · Estabilização e distribuição

O [plano de H0](docs/plans/h0.md) define sete etapas, um último passo local, oito autorizações e [cinco decisões](docs/plans/h0.md#decisões-de-rennan), que o titular aceitou como recomendadas. O programa e o instalador nunca acessam a internet.

- [x] H0 — [Plano do bloco](docs/plans/h0.md), aprovado em 30/12/2026
- [x] H1 — [Pacote do programa, versão e avisos de licença](docs/plans/h0.md#resultado-de-h1), aprovado em 30/12/2026: um comando monta a pasta só com o produto, na versão 1.0.0, sob a licença MIT, com uma linha de licença por arquivo
- [x] H2 — [Montar os motores e proteger contra troca de arquivo](docs/plans/h0.md#resultado-de-h2), aprovado em 30/12/2026: um script monta e confere as pastas, o programa acha os motores ao lado dele e segura os arquivos enquanto está aberto
- [x] H3 — [Instalar, atualizar e remover](docs/plans/h0.md#resultado-de-h3), aprovado em 30/12/2026: um arquivo só, em português e sem internet, que atualiza sem tocar nos dados e, ao remover, pergunta o que fazer com eles
- [x] H4 — [Narrador com outro programa na frente](docs/plans/h0.md#resultado-de-h4), aprovado em 30/12/2026: ele diz o resultado e o que impede ditar, uma vez, sem ler o ditado nem tirar o foco
- [x] H5 — [Requisitos mínimos e guia de compilação](docs/plans/h0.md#resultado-de-h5), aprovado em 30/12/2026: README para usar e para compilar, com o passo a passo dos motores, o que foi testado e o aviso sobre o Qwen. O programa diz por que o motor não funciona em um computador, sem ligar o microfone
- [ ] H6 — [Testes finais com o programa instalado](docs/plans/h0.md#resultado-de-h6), feitos em 31/12/2026, à espera da confirmação do titular: ele instalou sozinho e aprovou o uso. Privacidade, acessibilidade, desempenho e dez minutos seguidos passaram. O Qwen ficou sem teste, por escolha dele
- [ ] H7 — [Publicar a versão e encerrar](docs/plans/h0.md#h7--publicar-e-encerrar-no-github)
- [ ] Último passo — [Limpar o computador do titular](docs/plans/h0.md#último-passo--limpar-o-computador), a pedido dele. É local e não gera PR

### Pendências sem bloco definido

O plano de H0 [dá um destino a cada linha](docs/plans/h0.md#pendências-sem-bloco-definido): entra em H, fica como limite conhecido ou espera um aparelho.

| O que falta | De onde vem |
| --- | --- |
| Falar no instante exato do botão perde de 50 a 72 ms. A orientação é esperar **Gravando** | [C10.6](docs/plans/c0.md#resultado-de-c106), reprovado e aceito |
| Trocar o microfone padrão durante a fala e usar um aparelho com outra taxa só foram testados com microfone falso | [C10.5](docs/plans/c0.md#resultado-de-c105), falta o aparelho |
| O envio automático nunca foi usado em uma conversa real | [E10](docs/plans/e0.md#resultado-de-e10), opcional |
| O filtro atual do revisor não foi testado com voz real e errou um caso com gravidade na prova. O titular não quis testar o Qwen instalado | [Terceira prova](docs/plans/r0.md#resultado-da-terceira-prova), aceito, e [H6](docs/plans/h0.md#resultado-de-h6) |
| Os sons não foram medidos com caixa de som | [F6](docs/plans/f0.md#resultado-de-f6), o titular só tem fone |
| Semanas, meses, marcos grandes e o recorde de velocidade só foram vistos com números inventados | [G7](docs/plans/g0.md#resultado-de-g7), aceito. Só o tempo de uso prova |
| Ninguém falou dez minutos seguidos com o microfone de verdade. Com voz sintética, passou em H6 | [G7](docs/plans/g0.md#resultado-de-g7), aceito |
| Em uma conta comum do Windows, o programa instalado abriu, mas ninguém ditou | [H6](docs/plans/h0.md#resultado-de-h6) |
| Outra placa, outro processador, outro driver ou menos memória nunca foram testados. As faltas foram simuladas | [H5](docs/plans/h0.md#resultado-de-h5), falta o aparelho |
| Dos leitores de tela, só o Narrador foi testado | [H4](docs/plans/h0.md#resultado-de-h4) |
| Tudo foi aceito com uma voz e um computador, com RTX 4060 de 8 GB | Aceites de C a G |

**Ideias que ficaram fora de F**, sem etapa: idioma automático, outros modelos e uso sem placa de vídeo, instruções próprias, intensidade, gírias, números e estilo por destino no revisor, teclas por programa e aprender com o texto já inserido em outro programa. Os motivos estão nas [decisões 8 a 10](docs/plans/f0.md#decisões-de-rennan) e na [matriz de F13](docs/plans/f0.md#resultado-de-f13). O vocabulário no motor de fala foi [medido e reprovado](docs/plans/f0.md#resultado-de-f11).

# Etapas concluídas

Do bloco mais novo para o mais antigo.

## Bloco F · Personalização e aprendizado

Encerrado com ressalvas em 29/12/2026. O [plano de F0](docs/plans/f0.md) define catorze etapas, seis autorizações e dez decisões do titular, cada uma com recomendação. O titular aprovou os protótipos no visual Fio e aceitou as dez recomendações. As onze páginas do bloco F e a bandeja estão no programa. Tudo que grava conteúdo no disco começa desligado. O filtro do revisor não muda.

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
- [x] F13 — [Aceite do bloco](docs/plans/f0.md#resultado-de-f13): encerrado com ressalvas pelo titular em 29/12/2026. As auditorias de rede e escrita passaram. Na sessão guiada, ele não achou o **Apagar tudo**, que depois foi para o alto de **Privacidade**

## Etapa extra · Revisor que corrige mais

Concluída em 26/12/2026, entre os blocos E e F. O [plano de R0](docs/plans/r0.md) define cinco etapas e a medida de acertos e erros. O filtro do Qwen barrava também correções boas, como em [D9](docs/plans/d0.md#resultado-de-d9) e [D10](docs/plans/d0.md#resultado-de-d10). O titular aceita mais erros em troca de bem mais acertos, por exemplo 15 acertos para 5 erros, porque restaurar é fácil.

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
- [x] Terceira rodada, prova — [120 casos novos](docs/plans/r0.md#resultado-da-terceira-prova): 50 acertos em 60, contra 34 da versão anterior, e um erro grave, que reprova pela regra escrita. O titular aceitou o filtro assim

## Bloco E · Destinos e perfis

Encerrado com ressalvas em 25/12/2026. O [plano de E0](docs/plans/e0.md) define dez etapas, seis autorizações e três resultados possíveis para cada inserção: inserido, não conferido e não inserido. Enter só com perfil escolhido pela pessoa e texto conferido. E1 não precisa de autorização, janela ou outro programa.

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

Encerrado com ressalvas em 24/12/2026. O [plano de D0](docs/plans/d0.md) define dez etapas, sete autorizações e a aprovação do visual antes de programar a janela. O texto direto continua como padrão. O revisor real é opcional e não impede encerrar o bloco. D1 definiu o [visual Fio](docs/ux/README.md), aprovado pelo titular. D2 [aprovou o Rich Edit](docs/plans/d0.md#resultado-de-d2) em uma prova fora do produto. D3 entregou o [modelo de edição](docs/plans/d0.md#resultado-de-d3) no núcleo, sem tela. D4 pôs a [janela do editor](docs/plans/d0.md#resultado-de-d4) no modo local. D5 ligou a [edição, a retomada no cursor e a cópia](docs/plans/d0.md#resultado-de-d5). D6 trouxe os [rascunhos e a reabertura do último ditado](docs/plans/d0.md#resultado-de-d6), só em memória. D7 ligou as [regras locais e os destaques](docs/plans/d0.md#resultado-de-d7), desligados por padrão. D8 acrescentou o [revisor real opcional](docs/plans/d0.md#resultado-de-d8), experimental e só por argumento de execução. D9 [mediu a convivência com o Turbo e a fidelidade](docs/plans/d0.md#resultado-de-d9): os dois cabem na placa com o PC livre, e o ganho no texto foi pequeno, sem erro crítico novo. D10 [encerrou o bloco](docs/plans/d0.md#resultado-de-d10) com a voz de Rennan, o Narrador e a auditoria de rede e escrita, em uma máquina.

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

Encerrado com ressalvas em 22/12/2026. O [plano de C0](docs/plans/c0.md) e a [matriz de C10](docs/plans/c0.md#resultado-de-c107) guardam as medidas. C1 a C8 foram feitas com motor e microfone falsos. O Whisper Turbo, a detecção de fala e o microfone de verdade rodaram em C9 e C10.

- [x] C1 — [Fila de áudio em memória](docs/plans/c0.md#c1--fila-de-áudio-em-memória)
- [x] C2 — [Conversão e continuidade](docs/plans/c0.md#resultado-de-c2)
- [x] C3 — [Fonte de áudio do Windows e privacidade](docs/plans/c0.md#resultado-de-c3). Desconexão, acesso negado e suspensão de verdade passaram em [C10](docs/plans/c0.md#resultado-de-c105)
- [x] C4 — [Transporte e recuperação](docs/plans/c0.md#resultado-de-c4)
- [x] C5 — [Detecção de fala](docs/plans/c0.md#resultado-de-c5), com o detector real medido em C9
- [x] C6 — [Transcrição do trecho inteiro na pausa](docs/plans/c0.md#resultado-de-c6), com o motor real medido em C9
- [x] C7 — [Prévia durante a fala](docs/plans/c0.md#resultado-de-c7), com o motor real medido em C9
- [x] C8 — [Pausa, retomada e confirmação](docs/plans/c0.md#resultado-de-c8), com o motor real em [C10.2](docs/plans/c0.md#resultado-de-c102)
- [x] C9 — [Recursos e desempenho](docs/plans/c0.md#resultado-de-c95), com a fala aprovada em uma máquina e o Turbo recomendado
- [x] C10 — [Aceite e encerramento](docs/plans/c0.md#resultado-de-c107). A captura no instante exato do botão ficou reprovada

## Bloco B · Base nativa do Windows

Encerrado com ressalvas. O [plano de execução e aceite](docs/plans/b0.md) é a referência para cada entrega. B terminou com o programa na bandeja, offline, com auxiliares simulados.

- [x] B1 — [Compilação x64 reproduzível e teste mínimo](docs/etapas.md#compilar-e-testar-a-base-b1)
- [x] B2 — [CI nativo no Windows](.github/workflows/native.yml)
- [x] B3 — Host Win32, instância única e bandeja com navegação por teclado
- [x] B4 — Configurações locais versionadas
- [x] B5 — Sessão, versões e confirmação simulada
- [x] B6 — Atalhos contextuais e suspensão
- [x] B7 — Processos auxiliares simulados e comunicação local
- [x] B8 — Prioridade da fala e interrupção de trabalho obsoleto
- [x] B9 — Recursos, inatividade e recuperação
- [x] B10 — [Aceite integrado offline e decisão de encerramento](docs/plans/b0.md#decisão-de-b10) com observação de sessões de entrada por PID e identificação dos processos do Job

## Bloco A · Viabilidade local

Encerrado com resultado misto em 21/12/2026. O [plano e o que foi medido](docs/plans/a0.md) estão em um arquivo próprio. A [reserva](docs/decisions/a6.md#o-que-permanece-bloqueado) de áudio, guardada para uma validação futura, continua fechada.

- [x] A1 — [Protocolo e exemplos](docs/benchmarks/README.md)
- [x] A2 — [Gravações pessoais e executor](docs/benchmarks/pessoal.md)
- [x] A3 — [Transcrição isolada](docs/benchmarks/resultados-a3.md)
- [x] A4 — [Revisão isolada](docs/benchmarks/a4.md)
- [x] A5 — [Fala e revisão juntas](docs/benchmarks/a5/README.md)
- [x] A6 — [Decisão de arquitetura](docs/decisions/a6.md)
