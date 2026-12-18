# Bancada PT-BR · Protocolo v1

A campanha pessoal atual segue o [protocolo v2](pessoal.md). Esta versão permanece para a validação geral futura.

A1 congela o contrato e os controles. Para reproduzir esta versão, use o commit da entrega, incluindo as seções de corpus, matriz, medição e arquitetura do [plano A0](../../ROADMAP.md). Qualquer mudança em critérios, esquema ou normalização exige nova versão e tabela separada. Nenhum resultado de modelo foi medido.

## Ensaio de contrato em checkout limpo

Na raiz, com Python 3.11+ padrão e rede desligada, execute cada comando separadamente. Compare a saída na ordem abaixo. O primeiro deve retornar 0 e os demais 1. Cada arquivo representa um manifesto independente.

```text
python docs/benchmarks/validar.py docs/benchmarks/validos.jsonl
python docs/benchmarks/validar.py docs/benchmarks/duplicado.jsonl
python docs/benchmarks/validar.py docs/benchmarks/sem_autorizacao.jsonl
python docs/benchmarks/validar.py docs/benchmarks/locutor.jsonl
python docs/benchmarks/validar.py docs/benchmarks/variante.jsonl
```

```text
OK 3 sinteticos, 0 elegiveis
ERRO linha 2: id repetido
ERRO linha 1: autorizacao
ERRO linha 2: grupo entre particoes
ERRO linha 2: roteiro entre particoes
```

Complete a conferência com os controles da [rubrica](rubrica.md) e confira todas as linhas do [inventário](licencas.md). O [validador](validar.py) verifica a estrutura sintética e os vínculos por ID. A revisão humana confirma sentido, procedência e agrupamento de variantes.

## Fontes e autorização

| Fonte | Finalidade e acesso | Retenção e exclusão | Distribuição |
| --- | --- | --- | --- |
| ficcao-v1 | Frases originais criadas para testar o contrato, inclusive casos inválidos | Manter no Git com a versão. Corrigir em nova revisão, histórico público persiste | Apenas exemplos artificiais públicos |
| Voz voluntária em A2 | Obter aceite prévio para captura, transcrição, comparação offline e acesso dos avaliadores nomeados | Até a primeira entre revogação, validade acordada e encerramento de A6 | Sem publicação de voz ou texto real |
| Roteiros privados, silêncio e ruído controlado | Registrar autoria, permissão do ambiente e direito de derivar variantes antes da coleta. Descartar vozes incidentais | Mesmo limite acima, respeitar o prazo mais curto de todas as fontes | Exigir permissão separada, manter fora do Git |
| Referências, marcações, saídas e logs | Derivados locais restritos aos mesmos avaliadores e finalidade | Herdar o menor prazo dos insumos | Somente agregados anônimos autorizados |

Em A2, registrar fora do checkout, em pasta local restrita sem sincronização, ID de autorização, fontes e casos cobertos, responsável, data, finalidade, derivados, avaliadores, prazo, canal de retirada, estado e permissão independente para distribuição (padrão negada). Separar contatos dos dados. Antes de cada rodada resolver o vínculo e excluir qualquer item sem autorização válida. Na retirada ou vencimento apagar originais, cópias, cache, referências, logs, derivados e vínculo, invalidar o conjunto afetado e refazer o congelamento. Registrar só contagem e motivo sem identificação.

## Manifesto v1

Um objeto por linha UTF-8, sem linhas vazias, chaves extras, repetidas ou ausentes. Versão definida pelo diretório local de campanha v1. Validar o conjunto inteiro antes de separar partições.

| Campos obrigatórios | Domínio |
| --- | --- |
| tipo | Texto `sintetico` nos exemplos ou `audio` na bancada privada. Nunca misturar |
| id, roteiro, grupo | Strings opacas de 3 a 32 letras ASCII minúsculas ou dígitos. ID único. Um grupo por locutor, nulo apenas sem fala. Mesmo roteiro para paráfrases e versões com ruído, inclusive mesma fonte sem fala. Grupo e roteiro restritos a uma partição |
| particao, classe | `ajuste` ou `reserva`. Classes `cotidiano`, `longo`, `silencio`, `ruido` (últimas duas sem fala) |
| duracao_ms, formato | Inteiro positivo em ms, múltiplo de 20, e string `pcm_s16le_16000_mono` para PCM bruto. 5–30 s cotidiano, 60–180 s longo, inclusive |
| caminho, sha256 | String relativa à raiz privada, sem travessia, links ou unidade. Digest dos bytes completos em 64 hexadecimais minúsculos |
| literal, revisao | Strings não vazias da fala exata e de uma solução admissível. Ambas vazias sem fala |
| fatos, retificacao | Lista de textos não vazios com fatos finais protegidos e texto da correção final presente na lista ou null se inexistente. Sem fala usar [] e null |
| autorizacao | Chave opaca do registro privado vigente. A chave pública ficcao-v1 vale exclusivamente para sintéticos |

Sintéticos exigem null em duracao_ms, formato, caminho e sha256. Sempre rejeitá-los no executor. Em A2 verificar existência, resolução dentro da raiz, digest, ausência de duplicatas de áudio, formato de origem e tamanho de 32 bytes/ms. Conferir manualmente primeira sílaba, fatos e variantes em ficha por ID. Falta ou inconsistência interrompe a rodada sem buscar nada.

Congelar manifesto, fichas e hashes antes da comparação. Conferir 12 de ajuste (8 cotidianos, 2 longos, 2 sem fala) e 48 reservados (32, 8, 8), com pelo menos 2 e 4 vozes distintas respectivamente. Documentar cobertura regional, ritmo e cenários do plano. Usar apenas ajuste em A3–A5. Abrir reserva em A6 após fixar finalistas e parâmetros. Recalibração exige nova reserva.

## Registro privado de execução v1 para A2 em diante

JSONL por tentativa, inclusive falhas. Todas as chaves abaixo são obrigatórias. Usar null apenas para evento não atingido ou campo inaplicável, explicando em motivo. Resolver IDs de tabelas locais congeladas antes de agregar.

| Chaves | Conteúdo obrigatório |
| --- | --- |
| versao, caso, execucao, ambiente, configuracao | Inteiro 1, ID do caso elegível, ID único da tentativa e IDs de ambiente e configuração |
| regime, repeticao, ordem, reinicio | frio ou quente, índices inteiros desde 1, booleano para primeira passagem após reinício |
| tempos | Objeto de marcas monotônicas em ms desde ativação zero para primeiro quadro, início/fim de carga por motor, prévia útil, pausa, transcrição final e revisão disponível. Por tarefa registrar entrada na fila, início e fim |
| contadores | Inteiros não negativos de quadros previstos, recebidos, perdidos, duplicados, tentativas de rede, truncamentos, tokens de entrada e saída, S/D/I/N por palavra e caractere |
| recursos | Série de objetos com ms, fase, processo ou sistema, CPU normalizada e GPU em %, RAM residente, comprometida e disponível, VRAM dedicada usada/livre e compartilhada em bytes, paginação em bytes/s e picos do alocador se disponíveis |
| resultado, motivo, bruto, revisado | Estado ok, erro, timeout ou cancelado, texto explicativo obrigatório em falha e strings das saídas locais (vazia se silêncio correto) |
| notas | Lista por avaliador e par cego com eixos, preferência, justificativa, eventos críticos, origem e adjudicação conforme rubrica |

Ambiente de referência Windows x64, RTX 4060 de 8 GB e 16 GB de RAM DDR4 3200 MHz. Registrar variante, CPU e núcleos, disco, build do Windows, driver, CUDA, energia e carga de fundo. Configuração inclui SHA do protocolo e manifesto, compilador e flags, commits de motores e conversores, revisão, hash, formato e quantização por peso, backend, threads, camadas GPU, lote, contexto, limite de saída, prompt, template, decodificação, VAD, janelas, semente e timeout pré-fixado.

Bloquear saída de rede e monitorar por processo mesmo com artefato ausente. Exigir zero tentativas. Reproduzir quadros numerados de 20 ms (320 amostras) em tempo real desde a ativação. Conferir sequência e total esperado = duração/20. Separar perda física de quadro de erro de reconhecimento inicial. Amostrar recursos a cada 100 ms desde repouso até liberação, repetir sob carga documentada.

Alternar ordem por semente. Fazer três repetições frias por caso/configuração com processo novo e pesos descarregados, sem pressupor cache vazio. Fazer cinco quentes com pesos residentes após aquecimento descartado de ajuste, limpando contexto entre casos. Validar intervalos não negativos, referências e contadores offline. Preservar falhas e séries incompletas. Não agregar ambientes, regimes, classes ou versões diferentes.
