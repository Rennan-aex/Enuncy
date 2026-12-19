# Executar em Windows PowerShell 5.1 comum. So a preparacao usa a rede.
param([Parameter(Mandatory)][string]$Raiz, [switch]$Verificar)
$ErrorActionPreference = 'Stop'
$base = Join-Path $env:LOCALAPPDATA 'Enuncy-A3'
function Completar-A3($nome, $url, $bytes) {
    $caminho = Join-Path $base $nome
    if (Test-Path -LiteralPath $caminho) {
        $item = Get-Item -LiteralPath $caminho
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Link inesperado' }
        if ($item.Length -eq $bytes) { return }
        if ($item.Length -gt $bytes) { throw "Tamanho inesperado: $nome" }
        while ($true) {
            try {
                $teste = [IO.File]::Open($caminho,'Open','ReadWrite','None')
                $teste.Dispose()
                break
            } catch [IO.IOException] {
                Write-Host "Aguardando o download em andamento de $nome..."
                Start-Sleep -Seconds 15
            }
        }
        if ((Get-Item $caminho).Length -eq $bytes) { return }
    }
    Write-Host "Completando $nome antes do isolamento..."
    curl.exe --proto '=https' --proto-redir '=https' --fail --location --retry 3 --continue-at - --output $caminho $url
    if ($LASTEXITCODE -or (Get-Item $caminho).Length -ne $bytes) { throw "Download: $nome" }
}
try {
    if (!(Test-Path -LiteralPath $base)) { throw 'Confira a preparacao de licencas e cabecalhos' }
    if ((Get-Item $base).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Base invalida' }
    if (Test-Path "$base\PARAR.txt") { throw 'Retire PARAR.txt para iniciar' }
    foreach ($nome in 'g++.exe','tar.exe','curl.exe','python.exe','nvidia-smi.exe') {
        $null = Get-Command $nome -ErrorAction Stop
    }
    do {
        $vram = nvidia-smi.exe --query-gpu=memory.free --format=csv,noheader,nounits
        if ($LASTEXITCODE -or $vram -notmatch '^\d+$') { throw 'Confira a GPU' }
        $ram = [int]((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1024)
        Write-Host "Livres: RAM $ram MiB, VRAM $vram MiB."
        if ([int]$vram -ge 5120 -and $ram -ge 5120) { break }
        Write-Host 'Preparacao requer 5120 MiB livres de RAM e VRAM. Feche aplicativos pesados.' -ForegroundColor Yellow
        if ($Verificar) { break }
        if (Test-Path "$base\PARAR.txt") { throw 'Parada solicitada' }
        Start-Sleep -Seconds 10
    } while ($true)
    if ((Get-PSDrive C).Free -lt 16GB) { throw 'Libere pelo menos 16 GiB de disco' }
    if ($Verificar) {
        & "$PSScriptRoot\rodadas-v2.ps1" -Raiz $Raiz -A3 -Verificar
        if (!$?) { throw 'Pre-requisitos A2' }
        return
    }
    Add-Type -TypeDefinition @"
using System.Runtime.InteropServices;
public class EnergiaA3 {
    [DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint estado);
}
"@
    if (![EnergiaA3]::SetThreadExecutionState(2147483649)) { throw 'Falha ao manter o PC acordado' }
    if (!(Test-Path "$base\integridade.json")) {
        $hf = 'https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1'
        $gh = 'https://github.com/ggml-org/whisper.cpp/releases/download/b5907'
        Completar-A3 'ggml-small-q8_0.bin' "$hf/ggml-small-q8_0.bin" 264464607
        Completar-A3 'ggml-large-v3-turbo-q8_0.bin' "$hf/ggml-large-v3-turbo-q8_0.bin" 874188075
        Completar-A3 'ggml-large-v3-turbo.bin' "$hf/ggml-large-v3-turbo.bin" 1624555275
        Completar-A3 'ggml-large-v3.bin' "$hf/ggml-large-v3.bin" 3095033483
        Completar-A3 'cuda.zip' "$gh/whisper-bin-win-cuda-12.4.0-x64.zip" 735571214
        Completar-A3 'cpu.zip' "$gh/whisper-bin-x64.zip" 9168428
        & "$PSScriptRoot\preparar-a3.ps1"
    }
    Write-Host 'A3: triagem e validacao. Internet liberada para os outros programas. Evite suspender o PC.'
    & "$PSScriptRoot\rodadas-v2.ps1" -Raiz $Raiz -A3
} catch {
    Write-Host "Preparacao interrompida. $($_.Exception.Message)" -ForegroundColor Yellow
    if ($Verificar) { throw }
    Read-Host 'Pressione Enter para fechar' | Out-Null
    exit 1
} finally {
    if ('EnergiaA3' -as [type]) { $null = [EnergiaA3]::SetThreadExecutionState(2147483648) }
}
