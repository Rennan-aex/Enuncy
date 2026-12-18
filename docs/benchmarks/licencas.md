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
