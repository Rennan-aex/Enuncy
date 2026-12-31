# Como trabalhar no Enuncy

Responda em português brasileiro. Leia [README.md](README.md) e [ROADMAP.md](ROADMAP.md) antes de alterar o projeto. Os requisitos do produto estão em [docs/produto.md](docs/produto.md), e o funcionamento de cada parte, em [docs/etapas.md](docs/etapas.md). O repositório é público. O aplicativo deve funcionar offline, sem login, telemetria ou download obrigatório em execução.

## Autonomia e escopo

- Execute a etapa pedida até testar, revisar e entregar. Decida detalhes reversíveis seguindo as convenções existentes. Faça perguntas apenas quando faltarem dados indispensáveis ou houver impacto importante em produto, privacidade, custo, perda de dados ou permissões. Apresente uma recomendação e continue o que for independente.
- Respeite pedidos de somente consulta, planejamento ou trabalho local. Não publique nessas situações sem solicitação. Para tarefas de alteração com entrega no GitHub, siga o fluxo de PR abaixo. Nunca publique dados pessoais, gravações, tokens, modelos ou logs privados.
- Não inicie o bloco seguinte por conta própria. Distinga proposta, implementação e evidência medida. Preserve edições do usuário. Não desative verificações nem altere proteções para passar CI.

## Fluxo obrigatório para alterações

Se o agente não descobrir as skills automaticamente, leia os arquivos vinculados e siga-os na ordem.

1. [start-session](.agents/skills/start-session/SKILL.md) — conferir branch, base e trabalho pendente antes de editar. Uma branch por tarefa, nunca editar ou enviar diretamente à main.
2. [plan-stage](.agents/skills/plan-stage/SKILL.md) — em X0, planejar todo o bloco e definir X1 em diante. Nas demais tarefas, seguir os critérios da etapa.
3. [verify-change](.agents/skills/verify-change/SKILL.md) — testar o comportamento, revisar o diff e atualizar a documentação afetada.
4. [end-session](.agents/skills/end-session/SKILL.md) — conferir identidade, criar commit, publicar PR com squash e auto-merge quando autorizado, acompanhar CI e verificar o resultado.
5. [report-to-pr](.agents/skills/report-to-pr/SKILL.md) — sempre por último, inclusive se houver bloqueio. Entregar um resumo curto e terminar com um prompt copiável.

## Autoria obrigatória

Somente Rennan, GitHub **Rennan-aex**, ID **294630637**, e-mail **294630637+Rennan-aex@users.noreply.github.com**. Antes de cada commit e push, executar `python scripts/check_identity.py`. Conferir autor e committer efetivos, a conta autenticada e todos os commits da tarefa. Em caso de divergência, interromper a publicação. Não inventar ID nem alterar a configuração global.

**É proibido atribuir autoria ou coautoria ao agente.** Nunca incluir `Co-authored-by`, assinatura de IA, crédito automático ou atribuição equivalente em commits, trailers, PR ou squash. Usar o Git local e conferir o resultado. O GitHub pode registrar o serviço web-flow como committer técnico do squash. O autor final deve continuar sendo Rennan.
