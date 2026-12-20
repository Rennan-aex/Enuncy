# Piloto A4 v1 · Revisão conservadora

O objetivo é detectar regressões antes de uma nova campanha. A [matriz principal](../a4.md) permanece pausada. Usar os mesmos dez casos de ajuste em cada fonte, incluindo dois controles sem fala. Uma passagem por fonte na primeira rodada quente normal, modo pausa, com um aquecimento descartado por lote. Ordem interna idêntica à da rodada 3 original. Comparar cada configuração com o mesmo modelo Q4 anterior. O piloto não seleciona finalistas.

## Protocolo

- O [iniciador](iniciar.ps1) copia os fontes públicos para um diretório novo fora do checkout. Verifica substituições únicas na cópia do orquestrador e do adaptador. Assim o painel, os hashes dos arquivos da série original, os pesos e a build anterior ficam intactos. O novo adaptador limita a geração a min(512, n + piso(n/2) + 16), com n medido pelo tokenizador do modelo no ditado. Truncamento é falha.
- O [executor](piloto.py) usa os templates anteriores com instrução nova, exemplos sintéticos e um campo JSON escapado seguido de lembrete. A proteção rejeita expansão excessiva, perda de interrogação, marcação de raciocínio e mudanças na sequência lexical normalizada, com exceção limitada para hesitações. O resultado entregue em caso de falha é o bruto. Uma rejeição fica fora da votação e conta como falha. Registrar a candidata completa quando disponível. Esse filtro pode rejeitar retificações válidas e permitir pontuação que muda o sentido.
- O [plano de lotes](lotes.ps1) pede todas as camadas do 4B e 24, 34 ou 37 do 8B. As condições de 4B e 24 camadas mantêm as margens anteriores. Para 34 e 37, estimar respectivamente 4.105 e 4.456 MiB de tensores a partir dos offsets GGUF, incluindo a saída, mais 528 e 576 MiB de cache. Reservar 512 MiB adicionais para runtime neste piloto, pois o excedente observado no 8B anterior foi cerca de 206 MiB. Exigir ainda 1.024 MiB livres e ao menos 5 GiB de RAM antes da carga. Excluir o lote se faltar margem. Verificar mínimos observados de 2.048 MiB de RAM e 1.024 MiB de VRAM e uso compartilhado.
- Mesmo isolamento WFP e controle positivo da campanha. Apenas o monitor requer UAC. Selo e entradas conferidos a partir dos recibos congelados de ajuste, sem abrir áudio ou reserva. Cada execução cria uma pasta piloto independente em Tecnica. Para interromper entre lotes, criar PARAR-PILOTO.txt na pasta local Enuncy-A4. O sinal PARAR.txt se aplica à campanha original.
- O [comparador](comparar.py) confere origem, restauração, eventos, recibos e entradas antes de exibir agregados. Não juntar repetições de configurações diferentes. Medir tempo total por tentativa, inclusive falhas, separado da carga. Declarar mediana, p95 superior e máximo. A [rubrica](../rubrica.md) continua válida. Parecer assistido exige conferência de críticos e dúvidas.

## Reprodução

Com os pré-requisitos da campanha, definir Raiz como a raiz privada v2, Original como a sessão pausada que contém dados.json e Piloto como a nova pasta piloto após restauração. Não executar a matriz principal em paralelo.

```powershell
python -B docs/benchmarks/piloto/test_piloto.py
powershell.exe -NoProfile -File docs/benchmarks/piloto/iniciar.ps1 -Raiz "$Raiz" -Verificar
powershell.exe -NoProfile -File docs/benchmarks/piloto/iniciar.ps1 -Raiz "$Raiz"
python -B -S docs/benchmarks/piloto/comparar.py "$Original" "$Piloto"
```

## Resultado pessoal exploratório

RTX 4060 de 8 GiB e 16 GiB de RAM. Doze lotes auditados, 120 medidas, 12 aquecimentos. Controle de bloqueio positivo e demais executores sem eventos de conexão. Restauração confirmada. A série anterior conservou 1.620 recibos e 2.970 medidas, com os mesmos hashes da avaliação preliminar. O recorte anterior usa somente a primeira rodada quente normal no modo pausa. Um locutor e sete cotidianos distintos. As duas saídas de cada áudio são correlacionadas.

### Tempo total e recursos

Entradas Large e Turbo FP16 juntas. Em ms, 14 cotidianos por linha, dois longos, duas cargas. Medianas de carga excluídas da revisão. Com n tão pequeno o p95 é o máximo. Contar inclusive as tentativas que acabaram em falha. RAM residente e comprometida e VRAM dedicada são picos do processo em MiB. As duas últimas colunas são mínimos livres do sistema nos mesmos lotes.

| Q4 | Carga mediana | Cotidiano mediana / p95 | Longo mediana / p95 | RAM res. | RAM compr. | VRAM | RAM livre | VRAM livre |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 4B anterior | 1381 | 570 / 7444 | 3858 / 3870 | 2946 | 3781 | 3141 | 7107 | 4112 |
| 4B piloto | 1531 | 459 / 583 | 3908 / 3956 | 2900 | 3745 | 3143 | 5606 | 3857 |
| 8B anterior 24 | 1815 | 2466 / 3470 | 21479 / 21783 | 5245 | 4433 | 3589 | 5003 | 3664 |
| 8B piloto 24 | 1980 | 2492 / 2805 | 19098 / 19659 | 5209 | 4408 | 3585 | 2429 | 3019 |
| 8B piloto 34 | 2259 | 1108 / 1407 | 9378 / 9584 | 5045 | 5503 | 4825 | 4035 | 2106 |
| 8B piloto 37 | 2421 | 740 / 948 | 6417 / 6512 | 4987 | 5837 | 5221 | 4119 | 1692 |

Nas entradas literais, sete cotidianos por perfil do piloto na ordem 4B, 8B 24, 34 e 37. Medianas e máximos de 466/559, 2671/3131, 1134/1370 e 776/920 ms. Longo único de 3805, 18740, 9021 e 6204 ms. Mínimos livres de todo o piloto de 2323 MiB de RAM e 1692 MiB de VRAM. Pico de VRAM compartilhada de 86 MiB no 4B e 90 MiB no 8B, iguais aos controles. Mesmas candidatas e entregas nas três divisões do 8B. De 24 para 37, apenas 222 MiB a menos de RAM residente e 1429 MiB a mais de memória comprometida nos lotes Whisper. A carga de fundo variou. Não inferir economia equivalente de RAM nem desempenho simultâneo com outros motores.

### Fidelidade

Parecer assistido provisório sobre 102 pares válidos do piloto. Reaplicadas notas anteriores a textos idênticos com a mesma referência. Duas novas formas avaliadas antes de consultar a chave. Os 24 controles sem fala continuaram vazios. A tabela considera somente os oito casos com fala por fonte, com contagens na ordem Large / Turbo FP16 / literal. Críticos contam pares com pelo menos um evento da classe, podendo coexistir. As três divisões do 8B têm o mesmo resultado e aparecem uma vez.

| Perfil | Vitórias | Empates | Derrotas | Falhas | Críticos novos | Persistentes | Reparados |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 4B anterior | 2/3/0 | 4/3/4 | 0/0/2 | 2/2/2 | 0/1/2 | 2/2/0 | 0/2/0 |
| 4B piloto | 0/0/0 | 5/3/4 | 0/0/0 | 3/5/4 | 0/0/0 | 1/1/0 | 0/0/0 |
| 8B anterior | 1/0/0 | 7/8/8 | 0/0/0 | 0/0/0 | 0/2/0 | 2/2/0 | 0/1/0 |
| 8B piloto | 0/0/0 | 8/7/6 | 0/0/1 | 0/1/1 | 0/0/0 | 2/2/0 | 0/0/0 |

Os seis truncamentos do 4B anterior desapareceram neste recorte. Todas as 18 falhas medidas no piloto foram bloqueios lexicais. Houve também um bloqueio de aquecimento por divisão do 8B e um truncamento de aquecimento no 4B anterior. A regra impediu troca de pessoa verbal, mas também barrou grafias equivalentes de números e horários. A derrota em literal envolve pontuação de hesitação. Restam 17 pares do piloto para conferência de críticos e dúvidas. Os erros herdados incluem termos técnicos, título e agente da ação.

**Decisão provisória.** Nenhum perfil demonstrou ganho seguro. Manter 37 camadas como referência de velocidade do 8B isolado quando houver margem. Antes de outra campanha longa, testar separadamente mudanças equivalentes e verificáveis de números, horários e retificações, com controles negativos de quantidade, negação e pessoa verbal. Não misturar estes resultados com a matriz pausada.
