$ErrorActionPreference = 'Stop'
$base = "$env:LOCALAPPDATA\Enuncy-A4"
if (!(Test-Path $base)) { New-Item -ItemType Directory $base | Out-Null }
if ((Get-Item $base).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Base invalida' }
$trava = [IO.File]::Open("$base\fila.lock",'OpenOrCreate','ReadWrite','None')
function Baixar-A4($nome,$url,$hash) {
    $p = Join-Path $base $nome
    if ((Test-Path $p) -and ((Get-Item $p).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Link' }
    if (!(Test-Path $p) -or (Get-FileHash $p).Hash -ne $hash) {
        curl.exe -fsSL --connect-timeout 45 --speed-limit 1024 --speed-time 180 --proto '=https' --proto-redir '=https' --retry 10 -C - -o $p $url
        if ($LASTEXITCODE -or (Get-FileHash $p).Hash -ne $hash) { throw $nome }
    }
    Write-Host "$nome OK"
}
try {
$gh = 'https://github.com/ggml-org/llama.cpp/releases/download/b13519'
$hf = 'https://huggingface.co'
$q4 = "$hf/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/a06e946bb6b655725eafa393f4a9745d460374c9/Qwen3-4B-Instruct-2507"
$src = 'https://raw.githubusercontent.com/ggml-org/llama.cpp/cf23f7b4b8bb418e511f0dcc42e0da59b12cae50'
Baixar-A4 LICENSE "$src/LICENSE" 94F29BBED6A22C35B992C5C6EBF0E7C92F13B836B90F36F461C9CF2F0F1D010D
Baixar-A4 llama.h "$src/include/llama.h" 0FF784CE6AD1D80EEA7B65142923C446ED440708E15766F255585DEB7557EB86
Baixar-A4 ggml.h "$src/ggml/include/ggml.h" 08E576B8622D7B44F1C790FF0B64CAA986C557E977C350A9E9DF999ECD1AC159
Baixar-A4 ggml-alloc.h "$src/ggml/include/ggml-alloc.h" D759012AA9A7EC0BC9B23A690D17BB42D56D839B2131D7AC3E65D45F764EAC84
Baixar-A4 ggml-backend.h "$src/ggml/include/ggml-backend.h" 9C6AE50C00C698B4433166DC2E938863C84245A57AB2DB4C99601466D8B80482
Baixar-A4 ggml-cpu.h "$src/ggml/include/ggml-cpu.h" 316279E004CDEB8E6EF78599ACB602BF79A8ABDF897FED9FD1914808C1518C6E
Baixar-A4 ggml-opt.h "$src/ggml/include/ggml-opt.h" 3586DE1BC8A934B5C72339E2B6937B0641E8F149B512231E666F67DE0736EEA2
Baixar-A4 gguf.h "$src/ggml/include/gguf.h" 108CB431B4E2C04E1FF1F1F21A8588A019DA7D1F24CECA610D0D1FF0E24769FA
Baixar-A4 llama.zip "$gh/llama-b13519-bin-win-cuda-12.4-x64.zip" 5eea392f4338394dffe79741aedc78f521764c3466912167f3f2e29a7c225514
Baixar-A4 cuda.zip "$gh/cudart-llama-bin-win-cuda-12.4-x64.zip" 8c79a9b226de4b3cacfd1f83d24f962d0773be79f1e7b75c6af4ded7e32ae1d6
Baixar-A4 pequeno.gguf "$hf/unsloth/Qwen3-1.7B-GGUF/resolve/d7f544eead698dbd1f15126ef60b45a1e1933222/Qwen3-1.7B-Q4_K_M.gguf" b139949c5bd74937ad8ed8c8cf3d9ffb1e99c866c823204dc42c0d91fa181897
Baixar-A4 medio.gguf "$q4-Q4_K_M.gguf" 3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597
Baixar-A4 grande.gguf "$hf/Qwen/Qwen3-8B-GGUF/resolve/7c41481f57cb95916b40956ab2f0b139b296d974/Qwen3-8B-Q4_K_M.gguf" d98cdcbd03e17ce47681435b5150e34c1417f50b5c0019dd560e4882c5745785
Baixar-A4 preciso.gguf "$q4-Q8_0.gguf" 391c1e410fd9f4cf2de2b510273b56a84c19ce18f4fa3bfb3774031dac4ef068
} finally { $trava.Dispose() }
