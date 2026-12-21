param([string]$Raiz='C:\Enuncy-Privado\v2', [switch]$Excluidos, [switch]$Conferir)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\ambiente-a3.ps1"
$Host.UI.RawUI.WindowTitle = 'Enuncy A5 | Integracao'
$base = "$env:LOCALAPPDATA\Enuncy-A5"
if (!(Test-Path $base)) { $null = New-Item -ItemType Directory $base }
$lock = [IO.File]::Open("$base\painel.lock",'OpenOrCreate','ReadWrite','None')
$plano = [ordered]@{turbo=190; large=195; cpu=65; serial=30; parcial=55
    'carga-turbo'=190; 'carga-large'=195; ciclo1=55; ciclo2=55; ciclo3=55}
function Conferir-A5 {
    $script:feitos = @{}
    foreach ($item in Get-ChildItem $base -Filter sessao -Recurse -File) {
        $id = [guid]::Parse([IO.File]::ReadAllText($item.FullName))
        $p = "$Raiz\Tecnica\a5-$id"
        if ((Get-Content "$p\monitor.txt" -Last 1) -notmatch ' RESTAURADO$') { throw 'Verifique o monitor' }
        if (!(Test-Path "$p\resumo.json")) { continue }
        $r = Get-Content "$p\resumo.json" -Raw | ConvertFrom-Json
        foreach ($k in $r.PSObject.Properties.Name) {
            if (!$k) { continue }
            if (!$plano.Contains($k)) { throw 'Lote inesperado' }
            if ($r.$k -eq 'sem-margem') {
                if (!$feitos.ContainsKey($k)) { $feitos[$k]='excluido' }
                continue
            }
            if ($feitos.ContainsKey($k) -and $feitos[$k] -ne 'excluido') { throw 'Lote repetido' }
            if ($r.$k -eq 'corte-anterior') { $feitos[$k]='corte'; continue }
            if ((Obter-HashA3 "$p\$k.dados") -ne $r.$k) { throw 'Hash divergente' }
            $dados = Get-Content "$p\$k.dados" -Encoding UTF8 -Raw | ConvertFrom-Json
            $feitos[$k] = if ($dados.corte) { $dados.corte } else { 'ok' }
        }
    }
}
try {
    $tentados = @()
    do {
        Conferir-A5
        if ($Excluidos) {
            if ($feitos.Count -ne $plano.Count) { throw 'Campanha inicial incompleta' }
            foreach ($k in $plano.Keys) {
                if ($feitos[$k] -eq 'excluido' -and $k -notin $tentados) { $feitos.Remove($k) }
            }
        }
        $fila = @($plano.Keys | Where-Object { !$feitos.ContainsKey($_) })
        if ($Conferir) { Write-Output $fila; return }
        if (!$fila.Count) { break }
        $controle = (New-Item -ItemType Directory "$base\$([guid]::NewGuid())").FullName
        $env:ENUNCY_A5 = $controle
        $env:ENUNCY_CORTES = @($feitos.Keys | Where-Object { $feitos[$_] -ne 'ok' }) -join ','
        [IO.File]::WriteAllLines("$controle\fila",[string[]]$fila)
        $arg = "-NoProfile -NonInteractive -File ""$PSScriptRoot\preparar.ps1"" -Raiz ""$Raiz"""
        $proc = Start-Process "$PSHOME\powershell.exe" -ArgumentList $arg -PassThru -WindowStyle Hidden -RedirectStandardOutput "$controle\info.txt" -RedirectStandardError "$controle\erro.txt"
        $null = $proc.Handle
        $tempo = [Diagnostics.Stopwatch]::StartNew()
        $antes = ''
        Clear-Host
        while (!$proc.HasExited) {
            $linhas = @(Get-Content "$controle\info.txt" -ErrorAction SilentlyContinue)
            $fase = 'Verificando pesos e isolamento. Aceite o UAC do monitor.'
            $n = 0
            $resta = 85
            foreach ($k in $fila) {
                if ($linhas -match "^Executando par-$k\.") {
                    $n = [array]::IndexOf($fila,$k)
                    $fase = "Medindo $k"
                    $resta = 0
                }
            }
            if ($fase -ne $antes) { $inicio = $tempo.Elapsed.TotalSeconds; $antes = $fase }
            $decorrido = $tempo.Elapsed.TotalSeconds - $inicio
            $fracao = [math]::Min(.95,$decorrido / $(if ($resta) {85} else {$plano[$fila[$n]]}))
            for ($j=$n; $j -lt $fila.Count; $j++) { $resta += $plano[$fila[$j]] }
            $minutos = [math]::Max(1,[math]::Ceiling(($resta-$decorrido)/60))
            $pct = [int](100*($feitos.Count+$n+$(if ($resta -and $fase -like 'Medindo*') {$fracao} else {0}))/$plano.Count)
            $barra = [math]::Floor($pct*.4)
            if ([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'P') {
                [IO.File]::WriteAllText("$controle\pausa",'1')
            }
            $tecla = if (Test-Path "$controle\pausa") {'Pausa solicitada. Aguarde o lote e a auditoria.'} else {'P   Pausar entre lotes'}
            [Console]::SetCursorPosition(0,0)
            Write-Host '  ENUNCY    /    A5     Integracao local' -ForegroundColor Cyan
            Write-Host ("  ["+('#' * $barra)+('-' * (40-$barra))+"] $pct%   ") -ForegroundColor Green
            Write-Host "  $($fase.PadRight(64))"
            Write-Host "  Estimativa restante: $minutos min   |   $([int]$tempo.Elapsed.TotalSeconds) s decorridos    "
            Write-Host "  $($tecla.PadRight(64))"
            Start-Sleep -Milliseconds 750
        }
        $proc.WaitForExit()
        if ($proc.ExitCode -ne 0) { throw 'Coleta interrompida. Confira a restauracao.' }
        $id = [guid]::Parse([IO.File]::ReadAllText("$controle\sessao"))
        $tentados += (Get-Content "$Raiz\Tecnica\a5-$id\resumo.json" -Raw | ConvertFrom-Json).PSObject.Properties.Name
        Conferir-A5
        if ($feitos.Count -lt $plano.Count -or (Test-Path "$controle\pausa")) {
            Write-Host '  Pausado. R para retomar ou S para sair.'
            do { $k = [Console]::ReadKey($true).Key } until ($k -in 'R','S')
            if ($k -eq 'S') { return }
        }
    } while ($feitos.Count -lt $plano.Count -or (Test-Path "$controle\pausa"))
    Write-Host '  100%   Fim da triagem. Monitor restaurado.' -ForegroundColor Green
    foreach ($k in $plano.Keys) { Write-Host "  $k   $($feitos[$k])" }
} catch {
    if ($Conferir) { throw }
    Write-Host "  Atencao. $($_.Exception.Message)" -ForegroundColor Yellow
} finally {
    $lock.Dispose()
    if (!$Conferir) { $null = Read-Host '  Avise no chat. Enter para fechar' }
}
