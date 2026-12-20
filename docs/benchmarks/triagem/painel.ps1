param([Parameter(Mandatory)][string]$Raiz, [switch]$Verificar, [switch]$Refinar)
$ErrorActionPreference = 'Stop'
$motor = Join-Path (Split-Path $PSScriptRoot) 'piloto\iniciar.ps1'
$base = "$env:LOCALAPPDATA\Enuncy-A4"
$etapa = if ($Refinar) { 'refinamento' } else { 'triagem' }
$opcao = if ($Refinar) { '-Refinar' } else { '-Triagem' }
$janela = Join-Path $base "$etapa-v2"
if ($Verificar) { & $motor -Raiz $Raiz -Triagem -Refinar:$Refinar -Verificar; exit $LASTEXITCODE }
$Host.UI.RawUI.WindowTitle = "Enuncy | A4 - $etapa"
if (!(Test-Path $janela)) { $null = New-Item -ItemType Directory -Path $janela }
if ((Get-Item $janela).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Pasta invalida' }
$lock = [IO.File]::Open("$janela\painel.lock",'OpenOrCreate','ReadWrite','None')
function Conferir-Lotes {
    $lista = @()
    foreach ($arquivo in Get-ChildItem $janela -Filter sessao -File -Recurse) {
        $id = [guid]::Parse([IO.File]::ReadAllText($arquivo.FullName))
        $pasta = "$Raiz\Tecnica\$etapa-$id"
        if (!(Test-Path "$pasta\resumo.json")) { continue }
        if ((Get-Content "$pasta\monitor.txt" -Last 1) -notmatch ' RESTAURADO$') { throw 'Verificar monitor' }
        $resumo = Get-Content "$pasta\resumo.json" -Raw | ConvertFrom-Json
        foreach ($k in 'grande-37','medio-99') {
            if ($resumo.lotes.$k) {
                if ((Get-FileHash "$pasta\recibos\medidas-$k-misto.json").Hash -ne $resumo.lotes.$k.hash) {
                    throw 'Recibo divergente'
                }
                $lista += $k
            }
        }
    }
    $lista | Sort-Object -Unique
}
function Mostrar($fase, $percentual, $estimativa, $teclas) {
    $n = [math]::Floor($percentual / 2.5)
    $barra = ('#' * $n) + ('-' * (40-$n))
    [Console]::SetCursorPosition(0,0)
    Write-Host "  ENUNCY   /   A4     $($etapa.ToUpper())                     " -ForegroundColor Cyan
    Write-Host "  [$barra]  $percentual%  " -ForegroundColor Green
    foreach ($s in $fase, $estimativa, $teclas, 'A campanha antiga continua pausada.') {
        Write-Host ('  '+$s.PadRight(70))
    }
}
try {
    Clear-Host
    do {
        $feitos = @(Conferir-Lotes)
        if ($feitos.Count -eq 2) { break }
        $controle = (New-Item -ItemType Directory -Path "$janela\$([guid]::NewGuid())").FullName
        $env:ENUNCY_TRIAGEM = $controle
        $env:ENUNCY_FEITOS = (@('inicio')+$feitos) -join ','
        $tempo = [Diagnostics.Stopwatch]::StartNew()
        $inicioLotes = $null
        $media = $null
        $arg = "-NoProfile -NonInteractive -File ""$motor"" -Raiz ""$Raiz"" $opcao"
        $proc = Start-Process "$PSHOME\powershell.exe" -ArgumentList $arg -WindowStyle Hidden -PassThru -RedirectStandardOutput "$controle\info.txt" -RedirectStandardError "$controle\erro.txt"
        [IO.File]::WriteAllText("$controle\pid.txt",$proc.Id.ToString())
        while (!$proc.HasExited) {
            $passo = 'Preparando pesos e auditoria. Aceite o UAC quando aparecer.'
            $linhas = @(Get-Content "$controle\info.txt" -ErrorAction SilentlyContinue)
            $n = $feitos.Count
            $pct = [math]::Min(30,[int]($tempo.Elapsed.TotalSeconds/2))
            if ($linhas -match 'Executando controle') {
                $passo = 'Conferindo isolamento de rede e ambiente'
                $pct = 35
            }
            if (Test-Path "$controle\sessao") {
                if ($null -eq $inicioLotes) { $inicioLotes = $tempo.Elapsed.TotalSeconds }
                $id = [IO.File]::ReadAllText("$controle\sessao")
                $pasta = "$Raiz\Tecnica\$etapa-$id"
                $recibos = @(Get-ChildItem "$pasta\recibos" -Filter '*.json' -ErrorAction SilentlyContinue)
                $n += $recibos.Count
                if ($recibos.Count -gt 0 -and $null -eq $media) {
                    $media = ($tempo.Elapsed.TotalSeconds - $inicioLotes)/$recibos.Count
                }
                $pct = 45 + 23*$n
                $passo = "Lotes registrados: $n/2  |  Preparando entradas"
                if ($linhas[-1] -match 'medidas-(grande|medio)') {
                    $modelo = if ($Matches[1] -eq 'grande') { '8B / 37 camadas' } else { '4B / GPU' }
                    $passo = "Lotes registrados: $n/2  |  Qwen $modelo"
                }
                if ($linhas[-1] -match 'resumo') { $passo = 'Auditando recibos e restaurando a rede'; $pct = 96 }
            }
            if ($linhas[-1] -match 'Aguardando recursos') { $passo = 'Aguardando margem de memoria e GPU' }
            $teclas = 'P  Pausar depois do lote atual'
            if ([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'P') {
                [IO.File]::WriteAllText("$controle\pausa",'1')
            }
            if (Test-Path "$controle\pausa") { $teclas = 'Pausa solicitada. Aguarde o fechamento do lote.' }
            $total = if ($Refinar) { 215-65*$feitos.Count } else { 125-22*$feitos.Count }
            $seg = [math]::Ceiling([math]::Max(5, $total-$tempo.Elapsed.TotalSeconds))
            if ($null -ne $media) {
                $seg = [math]::Ceiling([math]::Max(5, $inicioLotes + $media*(2-$feitos.Count) + 6 - $tempo.Elapsed.TotalSeconds))
            }
            $eta = "Estimativa aproximada: $seg s restantes  |  $([int]$tempo.Elapsed.TotalSeconds) s decorridos"
            if ($passo -like 'Aguardando*') { $eta = 'Estimativa suspensa durante a espera por recursos.' }
            Mostrar $passo $pct $eta $teclas
            Start-Sleep -Milliseconds 750
        }
        $proc.WaitForExit()
        $feitos = @(Conferir-Lotes)
        if ($proc.ExitCode -ne 0) {
            Mostrar 'Atencao: a coleta foi interrompida.' 0 'Confira a restauracao antes de repetir.' 'Avise no chat. Enter para fechar.'
            $null = Read-Host
            exit 1
        }
        if ($feitos.Count -lt 2) {
            Mostrar "Pausa ou memoria insuficiente. Lotes completos: $($feitos.Count)/2" (50*$feitos.Count) 'Tempo suspenso.' 'R  Retomar pendentes     S  Sair'
            do { $k = [Console]::ReadKey($true).Key } until ($k -in 'R','S')
            if ($k -eq 'S') { exit 0 }
        }
    } while ($feitos.Count -lt 2)
    Mostrar 'Coleta encerrada. 2/2 lotes registrados. Rede restaurada.' 100 'Tempo restante: 0 s' 'Avise no chat para analisar os resultados. Enter para sair.'
    $null = Read-Host
} finally { $lock.Dispose() }
