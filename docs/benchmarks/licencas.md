# Inventário de procedência v1

O estado atual, por arquivo, está em [H1](#h1--uma-linha-por-arquivo). O resto desta página é o histórico.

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

## H1 · Uma linha por arquivo

Conferido em 30/12/2026. É a leitura dos termos por quem programa, não um parecer jurídico. O teste `package_inventory` reprova um arquivo sem linha aqui e um SHA-256 diferente do que o programa exige.

### O que vai no pacote do programa

| Arquivo | Origem oficial | Versão | SHA-256 | Licença | Decisão |
| --- | --- | --- | --- | --- | --- |
| `enuncy.exe` | Este repositório. O programa | 1.0.0 | Muda a cada compilação. Sai em `SHA256.txt` | [MIT](../../LICENSE) | Vai no pacote |
| `enuncy_whisper.exe` | Este repositório. Auxiliar de fala. Leva só os cabeçalhos do whisper.cpp | 1.0.0 | Muda a cada compilação. Sai em `SHA256.txt` | [MIT](../../LICENSE) e [MIT](https://github.com/ggml-org/whisper.cpp/blob/5eaee0cc9024eb9e9a99469199920c8b7f5cb9ec/LICENSE) | Vai no pacote |
| `enuncy_llama.exe` | Este repositório. Auxiliar do revisor. Leva só os cabeçalhos do llama.cpp | 1.0.0 | Muda a cada compilação. Sai em `SHA256.txt` | [MIT](../../LICENSE) e [MIT](https://github.com/ggml-org/llama.cpp/blob/cf23f7b4b8bb418e511f0dcc42e0da59b12cae50/LICENSE) | Vai no pacote |
| `msvcp140.dll` | [Lista do Visual Studio 2022](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution), pasta `VC\Redist`, `Microsoft.VC143.CRT` | 14.44.35211 | `0f885b509a685d2bbfa652fed26b5fb31d88fbdab0a978c641d1c7b8aa460aa9` | [Termos do Visual Studio](https://visualstudio.microsoft.com/license-terms/vs2022-ga-community/) | Vai no pacote, sem mudança. A assinatura da Microsoft é conferida |
| `msvcp140_atomic_wait.dll` | [Lista do Visual Studio 2022](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution), pasta `VC\Redist`, `Microsoft.VC143.CRT` | 14.44.35211 | `640b2aefced484d0368eea5bdd06addd0658a3a70a49256e560d6923b404a479` | [Termos do Visual Studio](https://visualstudio.microsoft.com/license-terms/vs2022-ga-community/) | Vai no pacote, sem mudança. A assinatura da Microsoft é conferida |
| `vcruntime140.dll` | [Lista do Visual Studio 2022](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution), pasta `VC\Redist`, `Microsoft.VC143.CRT` | 14.44.35211 | `d5e4d9a3e835fa679450145d6a7d94e36573a509317111904d9b3712c30d9066` | [Termos do Visual Studio](https://visualstudio.microsoft.com/license-terms/vs2022-ga-community/) | Vai no pacote, sem mudança. A assinatura da Microsoft é conferida |
| `vcruntime140_1.dll` | [Lista do Visual Studio 2022](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution), pasta `VC\Redist`, `Microsoft.VC143.CRT` | 14.44.35211 | `1f2d41c4aa5db0bc33ebf7b66d72943a817d7ce6cbe880502a9403823633093f` | [Termos do Visual Studio](https://visualstudio.microsoft.com/license-terms/vs2022-ga-community/) | Vai no pacote, sem mudança. A assinatura da Microsoft é conferida |
| `vcomp140.dll` | [Lista do Visual Studio 2022](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution), pasta `VC\Redist`, `Microsoft.VC143.OpenMP` | 14.44.35211 | `55aba23cdcd6484fbb06f4155b8ca75adfce7a881f10afd0c49457165e677164` | [Termos do Visual Studio](https://visualstudio.microsoft.com/license-terms/vs2022-ga-community/) | Vai no pacote, sem mudança. A assinatura da Microsoft é conferida |
| `LICENSE.txt` | [LICENSE](../../LICENSE) deste repositório | 1.0.0 | O do arquivo no repositório | MIT, de Rennan | Vai no pacote |
| `AVISOS.txt` | [AVISOS.txt](../../AVISOS.txt) deste repositório | 1.0.0 | O do arquivo no repositório | Reúne os avisos de terceiros | Vai no pacote |

- **Bibliotecas do Visual C++.** A lista da Microsoft permite copiar qualquer arquivo de `VC\Redist` e das subpastas, menos `debug_nonredist`. As cinco saem de lá, inclusive `vcomp140.dll`, da pasta `Microsoft.VC143.OpenMP`. Os termos pedem que o programa tenha função própria e que quem o recebe aceite termos que protejam esses arquivos. O texto está em [AVISOS.txt](../../AVISOS.txt), e H3 precisa mostrá-lo ao instalar.
- **Os números acima são os deste computador.** O GitHub compila com o Visual Studio 2026 e leva as bibliotecas dele, com os mesmos nomes. A [lista de 2026](https://learn.microsoft.com/en-us/visualstudio/releases/2026/redistribution) dá a mesma permissão. O SHA-256 delas sai no passo **Package** do [workflow](../../.github/workflows/native.yml), e o do arquivo publicado entra na página da versão, em H7.

### O que cada pessoa monta no próprio computador

As pastas `fala` e `revisor` são as que o [script de H2](../../scripts/motores/montar.ps1) monta. Nada daqui é publicado pelo projeto.

| Arquivo | Origem oficial | Versão | SHA-256 | Licença | Decisão |
| --- | --- | --- | --- | --- | --- |
| `fala/cuda/ggml-base.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | b5907 | `b54a7ed111effca72ed1b9b06b826a246441539f05c54077c2358d32201ac25c` | [MIT](https://github.com/ggml-org/whisper.cpp/blob/5eaee0cc9024eb9e9a99469199920c8b7f5cb9ec/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `fala/cuda/ggml.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | b5907 | `2f78d9b76139cec82e8b6e039e5e79167bd3f51382fd69032969b8b0d701fffe` | [MIT](https://github.com/ggml-org/whisper.cpp/blob/5eaee0cc9024eb9e9a99469199920c8b7f5cb9ec/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `fala/cuda/whisper.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | b5907 | `c7d9775804955884e1a12bb2cdefb92d66150e5ddd15fee9d665737cc380c842` | [MIT](https://github.com/ggml-org/whisper.cpp/blob/5eaee0cc9024eb9e9a99469199920c8b7f5cb9ec/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `fala/cuda/ggml-cpu-haswell.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | b5907 | `8204e9a317921f307ae72bf66a7b1551fb67c9bcfa3e771f7fbfcffe97c6859c` | [MIT](https://github.com/ggml-org/whisper.cpp/blob/5eaee0cc9024eb9e9a99469199920c8b7f5cb9ec/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `fala/cuda/cudart64_12.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | CUDA 12.4, arquivo 6.14.11.12040 | `d28e42265da7462162a54da6b7a99ea4fa2caf8139d862bb500db875d0b32dfc` | [Contrato do CUDA 12.4](https://docs.nvidia.com/cuda/archive/12.4.0/eula/index.html), com condições | Fora do que é publicado. A pessoa busca na origem |
| `fala/cuda/cublasLt64_12.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | CUDA 12.4, arquivo 6.14.11.1245 | `2a896460bef60ed57ef32b0875812f355a6984e671d638bb632f5e8c1d7a831f` | [Contrato do CUDA 12.4](https://docs.nvidia.com/cuda/archive/12.4.0/eula/index.html), com condições | Fora do que é publicado. A pessoa busca na origem |
| `fala/cuda/cublas64_12.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | CUDA 12.4, arquivo 6.14.11.1245 | `e40202fe4223c1cd2d2dce7beec59e1ed61c7801bd827309183be9b50e358f4c` | [Contrato do CUDA 12.4](https://docs.nvidia.com/cuda/archive/12.4.0/eula/index.html), com condições | Fora do que é publicado. A pessoa busca na origem |
| `fala/cuda/ggml-cuda.dll` | [whisper.cpp b5907](https://github.com/ggml-org/whisper.cpp/releases/tag/b5907), pacote CUDA 12.4 | b5907 | `8d3577a656c3cee098d59f607feb979f88b92512a7c07d58c928db40a92fcdff` | [MIT](https://github.com/ggml-org/whisper.cpp/blob/5eaee0cc9024eb9e9a99469199920c8b7f5cb9ec/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `fala/ggml-large-v3-turbo.bin` | [ggerganov/whisper.cpp](https://huggingface.co/ggerganov/whisper.cpp/blob/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo.bin), convertido do [modelo da OpenAI](https://huggingface.co/openai/whisper-large-v3-turbo) | Revisão `5359861` | `1fc70f774d38eb169993ac391eea357ef47c88757ef72ee5943879b7e8e2bc69` | MIT nas duas fichas | Fora do que é publicado. A pessoa busca na origem |
| `fala/vad.bin` | [ggml-org/whisper-vad](https://huggingface.co/ggml-org/whisper-vad/blob/9ffd54a1e1ee413ddf265af9913beaf518d1639b/ggml-silero-v6.2.0.bin), lá com o nome `ggml-silero-v6.2.0.bin` | Silero 6.2.0 | `2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987` | MIT na ficha e na [origem](https://github.com/snakers4/silero-vad/blob/446da2ad95fc90d67a3b12e12ea3f5410b9b3ec4/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/libomp.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote CUDA 12.4 | LLVM OpenMP, sem número | `1e4222f195d84e7355109d778e751dfe3c085e42c947f7fe3d7853181329dd40` | [Apache 2.0 com exceção do LLVM](https://github.com/llvm/llvm-project/blob/main/openmp/LICENSE.TXT), com o texto no pacote | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/ggml-base.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote CUDA 12.4 | b13519 | `675276aeb266fc0768d94d559f29894e0a2a6862b846f6aac1c22f6055ad15ed` | [MIT](https://github.com/ggml-org/llama.cpp/blob/cf23f7b4b8bb418e511f0dcc42e0da59b12cae50/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/ggml.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote CUDA 12.4 | b13519 | `741c356b22f30b262fdff8bcd27302f9434b8cd5954f5e6a8288c9bfc60b3358` | [MIT](https://github.com/ggml-org/llama.cpp/blob/cf23f7b4b8bb418e511f0dcc42e0da59b12cae50/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/llama.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote CUDA 12.4 | b13519 | `2e89ab62819efcbd75fc9523ac7ac513168576184694bc8ddf3d843f18471de2` | [MIT](https://github.com/ggml-org/llama.cpp/blob/cf23f7b4b8bb418e511f0dcc42e0da59b12cae50/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/ggml-cpu-haswell.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote CUDA 12.4 | b13519 | `cf756fdbb954519d47cb1a0ea98f5815e05663e83cab09780137355e3c80be8c` | [MIT](https://github.com/ggml-org/llama.cpp/blob/cf23f7b4b8bb418e511f0dcc42e0da59b12cae50/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/cudart64_12.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote `cudart` | CUDA 12.4, arquivo 6.14.11.12040 | `d28e42265da7462162a54da6b7a99ea4fa2caf8139d862bb500db875d0b32dfc` | [Contrato do CUDA 12.4](https://docs.nvidia.com/cuda/archive/12.4.0/eula/index.html), com condições | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/cublasLt64_12.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote `cudart` | CUDA 12.4, arquivo 6.14.11.1245 | `2a896460bef60ed57ef32b0875812f355a6984e671d638bb632f5e8c1d7a831f` | [Contrato do CUDA 12.4](https://docs.nvidia.com/cuda/archive/12.4.0/eula/index.html), com condições | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/cublas64_12.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote `cudart` | CUDA 12.4, arquivo 6.14.11.1245 | `e40202fe4223c1cd2d2dce7beec59e1ed61c7801bd827309183be9b50e358f4c` | [Contrato do CUDA 12.4](https://docs.nvidia.com/cuda/archive/12.4.0/eula/index.html), com condições | Fora do que é publicado. A pessoa busca na origem |
| `revisor/cuda/ggml-cuda.dll` | [llama.cpp b13519](https://github.com/ggml-org/llama.cpp/releases/tag/b13519), pacote CUDA 12.4 | b13519 | `e59b978aea61defcd20d6f777eaf6e6adcf836a93df7a406357423e1b96056f1` | [MIT](https://github.com/ggml-org/llama.cpp/blob/cf23f7b4b8bb418e511f0dcc42e0da59b12cae50/LICENSE) | Fora do que é publicado. A pessoa busca na origem |
| `revisor/Qwen3-4B-Instruct-2507-Q4_K_M.gguf` | [unsloth](https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/blob/a06e946bb6b655725eafa393f4a9745d460374c9/Qwen3-4B-Instruct-2507-Q4_K_M.gguf), convertido do [modelo da Qwen](https://huggingface.co/Qwen/Qwen3-4B-Instruct-2507) | Revisão `a06e946` | `3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597` | [Apache 2.0](https://huggingface.co/Qwen/Qwen3-4B-Instruct-2507/blob/main/LICENSE) | Fora do que é publicado. A pessoa busca na origem |

**Como foi conferido.** O SHA-256 de cada pacote baixado em A3 e A4 é o que o GitHub informa hoje para o arquivo da versão: `34f872ce…` no whisper.cpp, `5eea392f…` e `8c79a9b2…` no llama.cpp. Cada DLL dentro deles tem o SHA-256 da tabela. Os dois modelos e o detector têm o SHA-256 que o Hugging Face informa na revisão fixada.

**O que não tem prova.** Nenhuma DLL dos motores é assinada, nem as três da NVIDIA. A origem delas é o pacote oficial do motor, e não um arquivo da NVIDIA comparado byte a byte. O pacote do whisper.cpp não traz nenhum texto de licença, e o do llama.cpp traz só o do LLVM. Por isso ficam fora do que é publicado, e o script de H2 põe os textos de [fala](../../scripts/motores/fala.txt) e [revisor](../../scripts/motores/revisor.txt) em `motores\licencas`.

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
