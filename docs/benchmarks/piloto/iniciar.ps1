# Windows PowerShell 5.1. Nenhum arquivo da serie pausada e alterado.
param([Parameter(Mandatory)][string]$Raiz, [switch]$Verificar, [switch]$Triagem, [switch]$Refinar, [switch]$Seletiva, [switch]$Hibrida, [switch]$Destaques, [switch]$Diagnostico)
if ($Diagnostico) { $Destaques = $true }
$ErrorActionPreference = 'Stop'
$origem = Split-Path $PSScriptRoot
$dir = (New-Item -ItemType Directory -Path "$env:LOCALAPPDATA\Enuncy-Piloto-$([guid]::NewGuid())\docs\benchmarks").FullName
Get-ChildItem -LiteralPath $origem -File | Where-Object Extension -in '.py','.cpp','.ps1','.jsonl','.txt' |
    Copy-Item -Destination $dir
Copy-Item -LiteralPath "$PSScriptRoot\piloto.py","$PSScriptRoot\lotes.ps1" -Destination $dir
function Trocar-Unico($arquivo, $antes, $depois) {
    $p = Join-Path $dir $arquivo
    $s = [IO.File]::ReadAllText($p)
    if ([regex]::Matches($s,[regex]::Escape($antes)).Count -ne 1) { throw "Versao divergente: $arquivo" }
    [IO.File]::WriteAllText($p,$s.Replace($antes,$depois),[Text.UTF8Encoding]::new($false))
}
if ($Triagem -or $Refinar -or $Seletiva -or $Hibrida -or $Destaques) {
    Copy-Item -LiteralPath "$origem\triagem\triagem.py","$origem\triagem\rapida.ps1" -Destination $dir
    Trocar-Unico rodadas-v2.ps1 'try { Executar-CampanhaA4 }' 'try { . "$PSScriptRoot\rapida.ps1"; Executar-Triagem }'
    if ($Hibrida -or $Destaques) {
        Copy-Item -LiteralPath "$origem\triagem\seletiva.py","$origem\triagem\motor_v3.py","$origem\triagem\motor_v4.py","$origem\triagem\filtro_v4.py" -Destination $dir
        if ($Destaques) {
            Copy-Item -LiteralPath "$origem\triagem\destaques.py","$origem\triagem\motor_v5.py" -Destination $dir
            if ($Diagnostico) {
                Copy-Item -LiteralPath "$origem\triagem\motor_v51.py" -Destination $dir
                Trocar-Unico rodadas-v2.ps1 '"auditoria-$canal"' '"diagnostico-$canal"'
            } else {
                Trocar-Unico rodadas-v2.ps1 '"auditoria-$canal"' '"destaques-$canal"'
            }
            Trocar-Unico rapida.ps1 "in 'grande-37','medio-99'" "in 'medio-99'"
        } else {
            Trocar-Unico rodadas-v2.ps1 '"auditoria-$canal"' '"hibrida-$canal"'
        }
    } elseif ($Seletiva) {
        Copy-Item -LiteralPath "$origem\triagem\seletiva.py","$origem\triagem\motor_v3.py" -Destination $dir
        Trocar-Unico rodadas-v2.ps1 '"auditoria-$canal"' '"seletiva-$canal"'
    } elseif ($Refinar) {
        Trocar-Unico rodadas-v2.ps1 '"auditoria-$canal"' '"refinamento-$canal"'
    } else {
        Trocar-Unico rodadas-v2.ps1 '"auditoria-$canal"' '"triagem-$canal"'
    }
} else {
    Trocar-Unico rodadas-v2.ps1 'try { Executar-CampanhaA4 }' 'try { . "$PSScriptRoot\lotes.ps1"; Executar-Piloto }'
    Trocar-Unico rodadas-v2.ps1 '"auditoria-$canal"' '"piloto-$canal"'
}
Trocar-Unico a4.cpp 'for (int i = 0; i < 512; ++i)' 'for (int i = 0; i < limite; ++i)'
Trocar-Unico a4.cpp 'static llama_context *ctx;' @'
static llama_context *ctx;
static int limite = 512;
extern "C" __declspec(dllexport) int limitar(const char *texto) {
    llama_token t[4096];
    int n = llama_tokenize(llama_model_get_vocab(modelo), texto, strlen(texto), t, 4096, false, false);
    if (n <= 0) return -1;
    return limite = std::min(512, n + n/2 + 16);
}
'@
& "$dir\rodadas-v2.ps1" -Raiz $Raiz -A4 -Verificar:$Verificar
if (!$? -or $LASTEXITCODE) { exit 1 }
