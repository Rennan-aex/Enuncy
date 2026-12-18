---
name: start-session
description: Inicie uma tarefa de alteração no Enuncy ou retome uma PR pendente antes de editar arquivos.
---

# Abrir sessão

1. Leia AGENTS.md, README.md, ROADMAP.md e a tarefa. Confira `git rev-parse --show-toplevel`, `git status --short --branch`, `git branch -vv`, `git remote -v` e `git log -1 --oneline`. Exija origin em Rennan-aex/Enuncy inclusive para push.
2. Execute `git fetch origin --prune`. Confira origin/main e PRs relacionadas. Não trate uma base desatualizada como atual.
3. Para nova tarefa, use nome descritivo único, por exemplo `git switch --no-track -c docs/a0-viabilidade origin/main`. Para retomada explícita da mesma tarefa ainda pendente, confira commits e PR e continue na branch correspondente. Nunca reutilize uma branch já integrada.
4. Preserve trabalho alheio. Com checkout ocupado, isole em worktree se permitido ou peça a decisão indispensável. Nunca faça stash, reset ou limpeza automática. Confira a branch ativa e o estado novamente antes da primeira edição. Trabalhe apenas nessa branch. Consultas sem alteração dispensam nova branch.
