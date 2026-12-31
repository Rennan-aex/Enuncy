# O produto

O que o Enuncy deve ser, com o que já existe e o que ainda é plano. Para usar ou compilar, veja o [README](../README.md). O funcionamento de cada parte está em [etapas.md](etapas.md).

## Um ditado do começo ao fim

1. Posicione o cursor no destino e pressione **Ctrl + Mouse 4**. O Enuncy memoriza a janela e o campo, abre o editor e começa a capturar imediatamente, inclusive enquanto carrega os modelos.
2. Espere **Gravando** e fale normalmente. Uma prévia aparece aos poucos, só para acompanhar.
3. **Mouse 4** pausa a captura, e o trecho inteiro é transcrito. Se a revisão estiver ligada, ela vem depois, sem prender a edição. Edite sem limite de tempo. Pressione novamente para ditar onde estiver o cursor ou substituir a seleção.
4. **Mouse 5** confirma a versão editada. Durante a gravação, também permite terminar e confirmar de uma vez. Durante a revisão, vale o texto que está na tela, e uma sugestão que chegar depois é descartada. É possível exigir pausa antes da confirmação.
5. O Enuncy valida o destino, aplica o perfil e volta à bandeja. **Esc** cancela a operação, inclusive uma confirmação pendente, e o último ditado pode ser reaberto. Se o destino mudou ou a inserção falhou, o texto continua recuperável e o programa não envia nada automaticamente.

Com o editor fechado, os botões laterais mantêm a navegação normal. Somente os eventos dos atalhos ativos são interceptados. Abrir o painel pela bandeja não liga o microfone.

### O que a revisão pode mudar

O padrão é a transcrição direta. As [regras locais](etapas.md#regras-locais-e-destaques-d7) e o [revisor com o Qwen](etapas.md#revisor-real-opcional-d8), experimental, são escolhas da pessoa. A [avaliação da A4](benchmarks/a4.md) não mostrou ganho consistente. Depois, o [filtro foi refeito](plans/r0.md) e acertou 50 de 60 ditados com erro na última prova, com um erro grave. O exemplo abaixo é o objetivo, não uma garantia.

> **Falado** — Eu tava pensando, é... marca uma reunião pra terça às três, não, pera, quarta às quatro da tarde.
>
> **Corrigido** — Eu estava pensando em marcar uma reunião para quarta às 16h.

O objetivo da revisão é corrigir português, pontuação e parágrafos, remover hesitações e reconhecer retificações. Deve preservar tom, negações, números, nomes e termos técnicos. Uma instrução ditada é conteúdo para transcrever. O revisor nunca deve executá-la, respondê-la, resumir ou acrescentar fatos.

Mantenha separadas a transcrição original, a revisão e a versão editável. Uma revisão atrasada não pode sobrescrever uma edição manual. Comparação, copiar, selecionar tudo, desfazer e refazer já existem. Revisar de novo a pedido e organizar em formato de prompt são ideias, sem etapa.

### Conferir e restaurar uma correção

No editor, uma reformulação importante fica sublinhada em azul. Uma mudança que mereça atenção especial, como uma retificação de horário, recebe um sublinhado ondulado laranja e uma indicação textual de risco. Mesmo uma palavra curta pode inverter o sentido. Ajustes simples de espaço e pontuação ficam sem destaque.

Passe o mouse sobre o trecho ou use o teclado para consultar o original e restaurar só aquele trecho. As [regras locais](etapas.md#regras-locais-e-destaques-d7) já funcionam assim. É possível desfazer a restauração. Se você editar um trecho, sua versão prevalece. Ao confirmar o envio, o editor mantém as demais sugestões sem pedir aprovação uma a uma. Passar o mouse, perder o foco ou esperar não envia nada.

O destaque complementa as proteções contra alterações de fatos e respostas a instruções ditadas. O envio sem conferir um trecho é apenas um sinal fraco de preferência. Por si só, não ensina uma correção permanente. O [aprendizado](etapas.md#aprender-com-as-correções-f10) existe desde F10 e só olha o que você corrige.

## Editor e destinos

Tudo desta lista já existe no programa: a [janela](etapas.md#janela-do-editor-d4), a [edição e a cópia](etapas.md#editar-retomar-e-copiar-d5), os [rascunhos](etapas.md#rascunhos-confirmar-e-reabrir-d6), a [inserção](etapas.md#inserir-no-programa-e5), o [desfazer](etapas.md#desfazer-e-trocar-de-destino-e6), a [escolha por programa](etapas.md#inserir-ou-copiar-por-programa-e7) e os [sites e o envio](etapas.md#sites-e-envio-e8). O envio automático ainda não foi usado em uma conversa real.

- Janela compacta, clara ou escura, translúcida, com desfoque e crescimento limitado. Arrastável e redimensionável mesmo gravando, sem tomar o foco até a edição. Lembrar tamanho e posição entre sessões, ajustando para monitores disponíveis e escala de tela.
- Mostrar estado, duração, nível do áudio, texto, destino e ação antes de confirmar. Permitir somente indicador, prévia progressiva ou correção ao pausar. Nenhuma barra permanente.
- Vários rascunhos independentes com destino próprio, recuperação do último ditado e histórico local opcional. Desfazer a última inserção externa apenas se for possível confirmar que o texto ainda é o mesmo.
- Perfis por aplicativo e site. Por padrão, apenas inserir. Permitir copiar, inserir e enviar com Enter ou usar uma combinação personalizada. Por exemplo, configurar envio no Codex e somente inserção no Keep. Sem identificação confiável da aba, evitar envio. Nunca simular Enter se a inserção não foi verificada. Preservar a área de transferência.
- Tratar silêncio, cancelamentos e confirmações repetidas sem inserir texto inventado, enviar mensagens vazias ou duplicar conteúdo.

## Personalização sem editar código

As [doze páginas e o menu da bandeja](etapas.md#painéis-e-bandeja-f4) já existem, com o [visual aprovado](ux/README.md#painéis-bandeja-e-aprendizado-f1). A tabela abaixo é a lista completa que se queria. A [matriz de F13](plans/f0.md#resultado-de-f13) diz, linha por linha, o que existe e o que ficou de fora: teclas por programa, idioma automático, escolha de modelo, intensidade, instruções, gírias, números, estilo por destino e uso sem placa de vídeo.

| Painel | Controles previstos |
| --- | --- |
| Geral e bandeja | Iniciar com Windows, abrir editor vazio, iniciar ditado, acessar rascunhos e painéis, suspender atalhos, carregar ou liberar modelos, sair |
| Áudio e atalhos | Microfone, nível, tecla única, combinações, botões do mouse, segurar, alternar, duplo toque, atalhos por perfil e conflitos |
| Transcrição e revisão | Idioma fixo ou automático, modelos, modos direto, seletivo e completo, intensidade, instruções, gírias, números, termos técnicos, estilo por destino |
| Comandos de voz | Frases configuráveis para linha, parágrafo, aspas, listas, apagar frase, desfazer e selecionar tudo. Permitir ditar as mesmas frases literalmente |
| Aparência | Tema, opacidade, tamanho, posição fixa ou próxima ao mouse ou campo, animações, sons, prévia e notificações |
| Desempenho | CPU ou GPU, perfis econômico, equilibrado e personalizado, limites, consumo, pré-carregamento e tempo ocioso |
| Privacidade | Controles separados de histórico, rascunhos, recuperação, aprendizado e estatísticas. Exclusão local e retenção configurável |

### Dicionário adaptativo

Já existe, com o [dicionário](etapas.md#dicionário-f9) e o [aprendizado](etapas.md#aprender-com-as-correções-f10). Aprender com o texto já inserido em outro programa ficou de fora.

Ao corrigir “Renan” para “Rennan”, o editor pode aprender a grafia e mostrar **Rennan adicionado ao dicionário · Desfazer**. Não transformar “amanhã” em “segunda-feira” só porque o usuário mudou de ideia. Exigir repetição ou confirmação quando houver ambiguidade. Usar o vocabulário no texto transcrito e na revisão, sem retreinar modelos. Mandá-lo também ao motor de fala foi [medido e reprovado](plans/f0.md#resultado-de-f11).

Aprendizado externo opcional, limitado ao trecho recém-inserido, por tempo curto e apenas em campos compatíveis. Excluir campos sensíveis e nunca registrar digitação geral. Permitir busca, frequência, edição, remoção, pausa, confirmação, variantes de pronúncia, maiúsculas, regras por aplicativo, importação, exportação e limpeza.

### Estatísticas e conquistas

O programa [conta e guarda](etapas.md#guardar-as-estatísticas-g3) os números, com a chave desligada no começo, e a [página](etapas.md#página-estatísticas-g4) os mostra. O [teste de digitação](etapas.md#teste-de-digitação-e-tempo-poupado-g5) estima o tempo poupado, e os [avisos](etapas.md#avisos-e-som-de-conquista-g6) contam cada conquista. A [contagem](plans/g0.md#resultado-de-g2) fica no núcleo. Execute `ctest --preset win-x64-debug -L "^G2$" --no-tests=error --output-on-failure` e repita em Release. Espere sete testes de G2. O [visual](ux/README.md#estatísticas-e-conquistas-g1) e o som de conquista já foram aprovados. O plano diz [o que conta](plans/g0.md#o-que-conta), [o que fica no disco](plans/g0.md#o-que-fica-no-disco) e [quando um aviso aparece](plans/g0.md#marcos-recordes-e-avisos).

Contar palavras confirmadas uma vez, sem contar prévias nem reenvios. Mostrar dia, semana, total, atividade, tempo falando, palavras por minuto, ditados, termos aprendidos e recordes. Manter agregados mesmo com o histórico textual desligado, se autorizado.

O teste opcional de digitação estima o tempo poupado pela diferença entre o tempo de digitação manual das palavras ditadas e o tempo real de fala, espera e edição. Identificar estimativas e equivalências como aproximadas.

- Marcos de 50, 100, 250, 500, 750, 1.000, 2.500, 5.000, 10.000, 25.000, 50.000, 100.000 e 1 milhão de palavras. Exemplo discreto no editor aberto — “750 palavras hoje · cerca de um artigo de jornal”.
- Primeiro ditado, primeiro dia com mil palavras, maior ditado, maior velocidade, recorde diário, sete dias seguidos, primeira hora economizada, cem palavras aprendidas e primeiro milhão. Notificações opcionais, sem abrir janelas em repouso.

## Desempenho e arquitetura proposta

A [decisão da A6](decisions/a6.md) definiu a arquitetura, que é a do programa de hoje. A transcrição direta é entregue para a pessoa conferir. O aplicativo principal guarda o rascunho e prioriza a fala. A fala e a revisão opcional rodam em processos separados. Depois de uma fala, o próximo processo de fala já fica carregado até o tempo ocioso acabar, menos no perfil **Econômico**. Se uma revisão já invalidada ainda estiver em andamento na próxima pausa, interromper a geração entre tokens e descartar o texto parcial.

Na bandeja, manter apenas controles essenciais e atalhos. Sem captura em repouso. Para modelos que continuarem carregados, liberar RAM e VRAM após **5 minutos de inatividade** por padrão, preservando rascunhos. Não interromper gravações nem tarefas válidas pendentes. Permitir liberação imediata, tempo personalizado ou manter carregado.

| Camada | O que o programa usa |
| --- | --- |
| Aplicativo e compilação | C++20, CMake e Ninja, sem biblioteca de interface. O WinUI 3 foi [descartado em F2](plans/f0.md#resultado-de-f2) |
| Editor, entrada e áudio | Win32, Direct2D, WASAPI, Silero VAD e UI Automation |
| Transcrição | whisper.cpp com Whisper Large V3 Turbo, só em português. O Large V3 Q8_0 foi medido e não é oferecido |
| Revisão | Regras locais, e opção experimental com llama.cpp e Qwen3-4B-Instruct-2507 Q4_K_M |
| Recursos e dados | CUDA em placa NVIDIA. Modelos em uma pasta local. Preferências em JSON, e histórico e rascunhos em arquivos cifrados pela conta do Windows |

Separar captura, inferência, edição e inserção para trocar modelos sem reescrever a interface. Validar instalação e execução sem rede com dependências e pesos disponíveis localmente. Conferir licenças antes de redistribuir componentes.

**Meta** — texto revisado em 2 a 3 segundos após a pausa em ditados cotidianos com modelos carregados. Medir separadamente partida a frio, ditados longos, perda da primeira sílaba, qualidade em PT-BR, uso de CPU, RAM e VRAM. Referência inicial de 16 GB de RAM e RTX 4060 de 8 GB. Na [triagem pessoal da A5](benchmarks/a5/README.md), o p95 quente até a revisão variou de 1,18 a 2,09 s nos sete ditados cotidianos. A partida sob carga chegou a 30,54 s de espera após a pausa. O processo de fala excedeu a meta de RAM após a descarga. No programa, com voz sintética, o texto direto chegou em [0,36 s](plans/f0.md#resultado-de-f6) depois da pausa em uma frase de 3,8 s. A revisão continua experimental, e os [requisitos mínimos](../README.md#do-que-o-computador-precisa) dizem o que foi testado.

**Limites da bancada.** O Turbo mantido em repouso reteve cerca de 454 MiB de RAM acima da base após 30 s, com limite de 256 MiB. O Large não teve teste equivalente. Ambos apresentaram erros de sentido no ajuste. A reserva continua fechada. A captura física e a prévia foram conferidas depois, em [C10](plans/c0.md#resultado-de-c107). A fidelidade da revisão automática continua sem aprovação.
