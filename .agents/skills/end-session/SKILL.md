---
name: end-session
description: Finalize a tarefa do Enuncy com identidade verificada, PR, squash, auto-merge e acompanhamento do CI. Respeite pedidos de entrega local.
---

# Antes de cada commit e push

- Confira escopo, autorização, branch e `git fetch origin`. Conclua verify-change. Use `git add -- <arquivos>` apenas para a tarefa e revise o índice. Nunca envie à main.
- Rode `python scripts/check_identity.py` e exija saída zero. GitHub **Rennan-aex**, ID **294630637**, autor e committer locais **Rennan <294630637+Rennan-aex@users.noreply.github.com>**. Se divergir ou falhar a consulta, pare. Nunca invente ID nem altere a identidade global.
- **Proibida autoria ou coautoria do agente.** Nunca inclua Co-authored-by, assinatura de IA ou crédito equivalente em mensagem, trailer, PR ou squash. Confira hooks e templates. Use `git commit -m "<resumo>"` sem pular hooks. Leia `git show -s --format=fuller HEAD` e rode o script novamente antes do push. Pare em caso de divergência. Não reescreva histórico publicado.
- Não crie commit vazio. Se o escopo for local, pule publicação.

# Entregar e verificar

1. Execute `git push -u origin HEAD` na branch conferida. Reutilize a PR da tarefa ou use `gh pr create --base main --head <branch> --title "<título>" --body "<resumo, testes e limites>"`. Confira autor, base, SHA, mensagens e commits da PR. Exija o mesmo SHA de HEAD e autoria correta.
2. Confirme squash, auto-merge e os checks obrigatórios em main: `Docs and skills` e os dois `Windows x64`. Se faltar proteção ou CI, informe o bloqueio sem fazer merge. Nunca use bypass administrativo.
3. Use `gh pr merge <numero> --auto --squash --match-head-commit <sha> --subject "<título>" --body "<resumo>"` com texto limpo. Pode integrar imediatamente se tudo já passou. Confira `gh pr view <numero> --json state,autoMergeRequest,headRefOid,mergeCommit`.
4. **Não espere o CI da PR.** Regra de Rennan de 24/12/2026: com a validação local aprovada e o auto-merge ligado, termine já com report-to-pr, incluindo o prompt da próxima tarefa e esta regra. Depois, fique ocioso acompanhando o CI. Os testes `Janelas e prazos` não barram a PR e rodam de novo na `main`: uma falha neles também é investigada. Se tudo passar, só encerre. Se a main andar, atualize a branch, porque a proteção exige isso. Em falha, leia logs, corrija na mesma branch, repita testes, identidade e publicação, reconfirme auto-merge e conte o que mudou, mesmo que a próxima tarefa já tenha começado. Se a PR já entrou, corrija em outra branch e PR. Se depender de terceiros, acesso ou indisponibilidade persistente, informe o estado real e como retomar. CI verde não confirma merge.
5. Após MERGED verifique SHA, autor GitHub e ausência de coautoria no commit integrado via API. O GitHub pode registrar web-flow como committer técnico. Confira a exclusão automática remota sem forçar. Com árvore limpa volte à main e atualize somente por fast-forward, exceto se outra tarefa já estiver usando a pasta. Preserve mudanças locais.
