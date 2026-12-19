# Preparacao local, sem acesso ao corpus. Entradas ja baixadas e licencas conferidas.
param([switch]$Verificar)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ambiente-a3.ps1"
$base = Join-Path $env:LOCALAPPDATA 'Enuncy-A3'
$lista = Join-Path $base 'integridade.json'
function Conferir-A3($nome, $hash) {
    $item = Get-Item -LiteralPath (Join-Path $base $nome)
    if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        (Obter-HashA3 $item.FullName) -ne $hash) { throw "Integridade: $nome" }
}
if ($Verificar) {
    if (!(Get-Item -LiteralPath $lista).IsReadOnly) { throw 'Inventario nao protegido' }
    $arquivos = Get-Content -Raw -LiteralPath $lista | ConvertFrom-Json
    foreach ($nome in 'cpu\a3.dll','cuda\a3.dll','cuda\ggml-cuda.dll','vad.bin',
        'ggml-small-q8_0.bin','ggml-large-v3-q8_0.bin','ggml-large-v3-turbo.bin','ggml-large-v3-turbo-q8_0.bin') {
        if ($nome -notin $arquivos.nome) { throw 'Inventario incompleto' }
    }
    foreach ($a in $arquivos) { Conferir-A3 $a.nome $a.hash }
    foreach ($backend in 'cpu','cuda') {
        Get-ChildItem -LiteralPath (Join-Path $base $backend) -File | ForEach-Object {
            if ("$backend\$($_.Name)" -notin $arquivos.nome) { throw 'Arquivo inesperado' }
        }
    }
    return
}
if (Test-Path $lista) { throw 'Preserve o inventario anterior' }
Conferir-A3 'ggml-large-v3-turbo-q8_0.bin' '317eb69c11673c9de1e1f0d459b253999804ec71ac4c23c17ecf5fbe24e259a1'
Conferir-A3 'ggml-large-v3-turbo.bin' '1fc70f774d38eb169993ac391eea357ef47c88757ef72ee5943879b7e8e2bc69'
Conferir-A3 'ggml-large-v3.bin' '64d182b440b98d5203c4f9bd541544d84c605196c4f7b845dfa11fb23594d1e2'
Conferir-A3 'ggml-small-q8_0.bin' '49c8fb02b65e6049d5fa6c04f81f53b867b5ec9540406812c643f177317f779f'
Conferir-A3 'cuda.zip' '34f872ce724ca1ff0a4afca481853e5ee74250f8cb22153e499f953562846039'
Conferir-A3 'cpu.zip' 'ecca07b277d943e9b9f4712856a144b857271a6b333104e511e1988e80db582b'
Conferir-A3 'ggml-alloc.h' 'D114067F9099C4A0E2BBC0625C676D4894D9CF0EA27168EE072C7DE0E71BB51D'
Conferir-A3 'ggml-backend.h' '34464DA4B46314C710CD634626578C6F2A6811431D41EDDAF5E8AA77082FEA2A'
Conferir-A3 'ggml-cpp.h' 'BC15BA002C68685DF23FAAE42DF0D2B3D58032011F88B649021AB92485862C72'
Conferir-A3 'ggml-cpu.h' '316279E004CDEB8E6EF78599ACB602BF79A8ABDF897FED9FD1914808C1518C6E'
Conferir-A3 'ggml.h' 'BDB0E75BE8EEB1FC14A742015025505F5810D8200CBB40BDA7E981101413440B'
Conferir-A3 'whisper.h' 'A7D19F7FEB5BE52426628FF07E0602DE28A30DC4312D0D0603E1E536753F76DD'
Conferir-A3 'vad.bin' '2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987'
Push-Location $base
try {
    foreach ($backend in 'cpu','cuda') {
        if (!(Test-Path $backend)) { New-Item -ItemType Directory $backend | Out-Null }
        if ((Get-Item $backend).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Link' }
        $permitidos = @(tar.exe -tf "$backend.zip" | ForEach-Object { Split-Path $_ -Leaf })
        foreach ($item in Get-ChildItem $backend -Force) {
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint -or
                ($item.Name -ne 'a3.dll' -and $item.Name -notin $permitidos)) { throw 'Diretorio inesperado' }
        }
        tar.exe -xf "$backend.zip" -C $backend --strip-components 1 'Release/ggml*.dll' Release/whisper.dll Release/whisper-quantize.exe
        if ($LASTEXITCODE) { throw 'Extracao' }
        if ($backend -eq 'cuda') {
            tar.exe -xf cuda.zip -C cuda --strip-components 1 'Release/cu*.dll'
            if ($LASTEXITCODE) { throw 'Runtime CUDA' }
        }
        g++.exe -std=c++20 -I. -O2 -shared -static "$PSScriptRoot\a3.cpp" "$backend/whisper.dll" -o "$backend/a3.dll"
        if ($LASTEXITCODE) { throw 'Compilacao' }
    }
    if (Test-Path ggml-large-v3-q8_0.bin) { throw 'Saida ja existe' }
    $temporario = "conversao-$([guid]::NewGuid()).bin"
    & .\cpu\whisper-quantize.exe ggml-large-v3.bin $temporario q8_0
    if ($LASTEXITCODE) { throw 'Quantizacao' }
    Rename-Item -LiteralPath $temporario -NewName 'ggml-large-v3-q8_0.bin'
    $itens = Get-ChildItem cpu,cuda -File
    $itens += Get-ChildItem ggml-*.bin,vad.bin,*.h,cpu.zip,cuda.zip -File
    $itens | ForEach-Object {
        [ordered]@{nome=$_.FullName.Substring($base.Length+1); hash=(Obter-HashA3 $_.FullName)}
    } | ConvertTo-Json | Set-Content -LiteralPath $lista -Encoding UTF8
    (Get-Item $lista).IsReadOnly = $true
} finally { Pop-Location }
