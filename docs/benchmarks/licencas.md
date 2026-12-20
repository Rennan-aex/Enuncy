# Inventário de procedência v1

Triagem da matriz A0 em 18/12/2026. As permissões abaixo são indicações da origem. Nenhum binário, conversão ou peso específico foi aprovado ou obtido em A1.

| Fonte e cobertura | Uso local | Conversão ou modificação | Redistribuição e avisos | Pendente antes de liberar |
| --- | --- | --- | --- | --- |
| [Whisper](https://github.com/openai/whisper), código e pesos large-v3-turbo, large-v3, small multilíngue | MIT | MIT, verificar FP16 e Q8_0 | Condicional, preservar copyright e licença | Rastrear pesos, conversor e hashes de saída |
| [whisper.cpp](https://github.com/ggml-org/whisper.cpp) | MIT | MIT, incluir ferramentas | Condicional, copyright e licença | Conferir ggml, codecs e backend compilado |
| [llama.cpp](https://github.com/ggml-org/llama.cpp) | MIT | MIT para ferramentas GGUF | Condicional, copyright e licença | Inventariar ggml, conversores e dependências |
| [Silero VAD](https://github.com/snakers4/silero-vad) | MIT na origem | Conferir exportação do peso | Condicional, copyright e licença | Identificar versão, formato e runtime |
| [Qwen3-1.7B](https://huggingface.co/Qwen/Qwen3-1.7B) | Apache-2.0 | GGUF Q4_K_M, registrar mudanças | Regra Apache abaixo | Verificar tokenizador, template e GGUF |
| [Qwen3-4B-Instruct-2507](https://huggingface.co/Qwen/Qwen3-4B-Instruct-2507) | Apache-2.0 | GGUF Q4_K_M e Q8_0, registrar mudanças | Regra Apache abaixo | Verificar ambas as variantes, tokenizador e template |
| [Qwen3-8B](https://huggingface.co/Qwen/Qwen3-8B) | Apache-2.0 | GGUF Q4_K_M, registrar mudanças | Regra Apache abaixo | Verificar tokenizador, template e GGUF |
| [CUDA Toolkit](https://docs.nvidia.com/cuda/eula/index.html) | Condicionado à EULA da versão | Sem alteração prevista | Bloqueada até conferir lista e avisos de terceiros | Separar driver local, runtime e bibliotecas por DLL |
| [Runtime Visual C++](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files) | Conferir termos da ferramenta | Sem alteração prevista | Conferir direitos, lista REDIST e avisos | Determinar versão x64 e pré-requisito ou pacote |
| [Windows App SDK](https://github.com/microsoft/WindowsAppSDK) | Código MIT, conferir runtime | MIT no código coberto | Copyright e licença do código, validar termos dos pacotes | Identificar DLLs, frameworks e dependências futuras |
| Demais binários e ferramentas transitivas | Bloqueado sem origem e termos | Pendente por artefato | Bloqueada até listar avisos | Abrir linha individual antes de usar |
| [Corpus, referências e derivados](README.md) | Ficção pública para controle, demais sob autorização | Exigir permissão para derivados | Apenas ficção e agregados permitidos, respeitar créditos da fonte | Validar escopo, validade e retirada por fonte |

**Regra [Apache-2.0](https://www.apache.org/licenses/LICENSE-2.0)** — incluir licença, marcar arquivos modificados, preservar atribuições pertinentes e reproduzir avisos aplicáveis de NOTICE quando existir.

Antes de usar, registrar por artefato origem oficial, revisão imutável, SHA-256 conferido, licença arquivada, dependências transitivas, finalidade e decisão de uso. Para conversão ligar entrada, ferramenta, parâmetros e saída por versão e hash. Sem prova de permissão bloquear a operação. Registrar separadamente decisão de distribuição, arquivos permitidos, avisos e pendências. Manter pesos e material privado fora do Git mesmo com licença permissiva.

Controle de cobertura — quatro configurações de fala, quatro de revisão, dois motores, VAD, dependências de plataforma e corpus. Modo sem revisor não acrescenta peso. Um GGUF sem procedência reprova mesmo com ficha de origem identificada. Uma DLL permitida apenas localmente fica fora do pacote.

## A4 · Inspeção local do pacote b13519

O [manifesto de downloads](baixar-a4.ps1) fixa URLs e SHA-256. O pacote Windows CUDA 12.4 do llama.cpp e os cabeçalhos foram conferidos na preparação da [A4](a4.md). O teste local de vinculação e registro em CPU usou somente o subconjunto de DLLs do motor. Não distribuir os binários.

| Artefato | Evidência e limite de uso |
| --- | --- |
| llama.dll, ggml.dll, ggml-base.dll e variantes ggml-cpu | MIT do commit fixado. Conservar LICENSE e copyright. O carregador selecionou a variante Haswell neste teste |
| libomp.dll | Dependência observada de ggml-base e do backend CPU. Apache-2.0 com exceções LLVM segundo LICENSE-LLVM-OpenMP no ZIP. O preparo conserva esse arquivo fora do Git |
| Adaptador a4.dll | Compilado localmente com g++ e vinculado às DLLs de llama e ggml. Conferir runtime estático do compilador e avisos antes de qualquer distribuição |
| Dependências do sistema | Importações de KERNEL32, ADVAPI32, PSAPI, msvcrt, UCRT e runtimes MSVC 140. Usar instalação local e não copiar DLLs do Windows |
| ggml-cuda e runtime CUDA | ggml-cuda importa cudart64_12, cublas64_12, cublasLt64_12 e nvcuda do driver. Runtime 12.4 conferido para uso local com a EULA arquivada. As três DLLs extraídas importam componentes do Windows e cuBLASLt. Hashes registrados no inventário da build |

O extrator exclui servidor, RPC e utilitários. A validação do ZIP do motor não aprova pesos, templates, arquivos CUDA nem distribuição.

### A4 · Pesos e formatos de conversa

Os quatro GGUF coincidiram com os SHA-256 das revisões fixadas no [script](baixar-a4.ps1). As fichas de conversão apontam para os modelos Qwen correspondentes e indicam Apache-2.0. Conferidos os textos de licença das origens, arquivados com as fichas e os tokenizadores fora do Git. Nenhum peso foi convertido pelo projeto. Uso local de bancada apenas.

| Base conferida | GGUF | Forma do prompt |
| --- | --- | --- |
| [1.7B](https://huggingface.co/Qwen/Qwen3-1.7B/tree/70d244cc86ccca08cf5af4e1e306ecf908b1ad5e) | Unsloth Q4_K_M | enable_thinking falso |
| [4B Instruct 2507](https://huggingface.co/Qwen/Qwen3-4B-Instruct-2507/tree/cdbee75f17c01a7cc42f958dc650907174af0554) | Unsloth Q4_K_M e Q8_0 | Instrução direta |
| [8B](https://huggingface.co/Qwen/Qwen3-8B/tree/b968826d9c46dd6066d109eabc6255188de91218) | Qwen Q4_K_M | enable_thinking falso |

Antes de iniciar a campanha, renderizar com Jinja2 3.1.6 em ambiente isolado, trim_blocks e lstrip_blocks ativos, duas mensagens (system com a instrução congelada e user com texto artificial), add_generation_prompt verdadeiro e enable_thinking falso. Comparar o resultado de chat_template do tokenizador oficial e de tokenizer.chat_template do GGUF com a função prompt da bancada. Foram iguais nos quatro pesos para uma retificação entre frases e para um texto com números e quebra de linha. Os templates em si diferem. A comparação não cobre ferramentas, conversas de vários turnos ou outras opções.
