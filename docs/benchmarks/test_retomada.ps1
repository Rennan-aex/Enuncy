# Teste local sem UAC, sem rede, sem dados da campanha e sem alteracao de firewall.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ambiente-a3.ps1"
$utf = [Text.UTF8Encoding]::new($false)
$canal = [guid]::NewGuid()
$raiz = Join-Path ([IO.Path]::GetTempPath()) "enuncy-teste-$canal"
$destino = Join-Path $raiz "Tecnica\auditoria-$canal"
$diario = Join-Path $destino 'monitor.txt'
$progresso = Join-Path $raiz 'progresso'
$novo = Join-Path $raiz 'novo'
foreach ($p in "$destino\triagem",$progresso,"$novo\triagem") {
    New-Item -ItemType Directory -Path $p | Out-Null
}
$lote = 'turbo8-integral-sem-3-0'
$id = "triagem-$lote"
[IO.File]::WriteAllText($diario,"t $id PID 9`nt Saida 0`nt EVENTOS 9 0 0`nt $id OK`n",$utf)
[IO.File]::WriteAllText("$destino\$id.txt","PID 9",$utf)
[IO.File]::WriteAllText("$destino\$id-erro.txt","",$utf)
[IO.File]::WriteAllText("$destino\triagem\$lote.json","{}",$utf)
[IO.File]::WriteAllText("$destino\triagem\$lote.jsonl","{}",$utf)
Salvar-LoteA3 triagem $lote
$script = "import sys; from pathlib import Path; from retomar_a3 import recuperar; assert len(recuperar(*map(Path,sys.argv[1:])))==1"
Push-Location $PSScriptRoot
try {
    python -B -S -c $script $raiz $novo $progresso
    if ($LASTEXITCODE) { throw 'Recuperacao' }
} finally { Pop-Location }
if (!(Test-Path "$novo\triagem\$lote.jsonl")) { throw 'Ausente' }
Write-Host 'Recibo e recuperacao OK'
