---
name: verify-change
description: Valide alterações do Enuncy contra os critérios da etapa antes do commit e após correções de CI.
---

# Verificar a entrega

1. Relacione cada critério a uma evidência. Execute `python scripts/check_docs.py` na raiz com Python 3.11+ e PyYAML conforme o workflow.
2. Para código execute build e testes relevantes disponíveis. Verifique o caminho principal e falhas introduzidas pela mudança. Para envio cubra perda de foco, cancelamento, duplicação e silêncio. Para desempenho use o mesmo áudio e separe inicialização de inferência. Se a mudança cria ou altera teste com janela, auxiliar ou microfone falso, execute também `python scripts/slow_tests.py` com os rótulos da etapa. Espere o efeito que o teste confere, e não um sinal que chega antes dele.
3. Leia arquivos novos e revise `git status --short`, `git diff`, `git diff --cached` e `git diff origin/main...HEAD`. Execute `git diff --check` e `git diff --cached --check`. Procure dados privados, artefatos e alterações fora do escopo.
4. Corrija falhas da tarefa e repita testes afetados. Registre comandos, resultados e limites reais. CI documental não comprova compilação nem funcionamento do aplicativo.
