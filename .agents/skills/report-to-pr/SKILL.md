---
name: report-to-pr
description: Relate a entrega do Enuncy por último ao usuário e gere um prompt de continuidade, inclusive em bloqueios ou sem PR.
---

# Encerrar no chat

Use português simples, uma linha por item. Agrupe itens vazios. Não publique comentários extras sem pedido.

- **Entrega** — resultado, etapa, link da PR ou branch local e estado verificado.
- **Validação** — o que passou, falhou ou não rodou. Diferencie CI pendente, auto-merge e merge confirmado.
- **Atenção** — riscos, pendências e decisões relevantes tomadas sem orientação.
- **Perguntas e decisões** — apenas as indispensáveis, com recomendação. Se não houver, diga isso.

Termine com um bloco copiável preenchido com dados reais, sem segredos. Não escreva nada depois dele.

```text
Continue o Enuncy em Rennan-aex/Enuncy. Leia AGENTS.md, README.md e ROADMAP.md e siga as skills locais. Confira [PR, branch e SHA]. Foi entregue [resultado] e validado [evidência]. [Pendências ou decisões]. Próxima tarefa [etapa e objetivo]. [Retome a branch pendente ou crie uma nova desde origin/main após confirmar o merge]. Conclua quando [critério e teste]. Termine com end-session e report-to-pr, sem esperar o CI da PR: ligue o auto-merge, entregue o prompt da próxima tarefa e fique ocioso acompanhando. Se falhar, resolva e diga o que mudou.
```
