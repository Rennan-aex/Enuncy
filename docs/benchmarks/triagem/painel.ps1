param([Parameter(Mandatory)][string]$Raiz, [switch]$Verificar, [switch]$Refinar, [switch]$Seletiva,
      [switch]$Somente8B, [switch]$Hibrida, [switch]$Destaques, [switch]$Diagnostico)
$ErrorActionPreference = 'Stop'
if ($Diagnostico) { $Destaques = $true }
$motor = Join-Path (Split-Path $PSScriptRoot) 'piloto\iniciar.ps1'
$base = "$env:LOCALAPPDATA\Enuncy-A4"
if (($Seletiva -and $Refinar) -or ($Hibrida -and ($Refinar -or $Seletiva))) { throw 'Escolha uma fase' }
if ($Somente8B -and !$Seletiva) { throw 'Retomada exclusiva do piloto seletivo' }
$etapa = if ($Seletiva) { 'seletiva' } elseif ($Refinar) { 'refinamento' } else { 'triagem' }
$opcao = if ($Seletiva) { '-Seletiva' } elseif ($Refinar) { '-Refinar' } else { '-Triagem' }
$janela = if ($Seletiva) { Join-Path $base 'seletiva-v3' } else { Join-Path $base "$etapa-v2" }
if ($Hibrida) {
    $etapa = 'hibrida'
    $opcao = '-Hibrida'
    $janela = Join-Path $base 'hibrida-v4'
}
$quantidade = 2
if ($Destaques) {
    if ($Somente8B -or $Seletiva -or $Refinar -or $Hibrida) { throw 'Escolha uma fase' }
    $etapa = 'destaques'
    $opcao = '-Destaques'
    $janela = Join-Path $base 'destaques-v5'
    $quantidade = 1
}
if ($Diagnostico) {
    $etapa = 'diagnostico'
    $opcao = '-Diagnostico'
    $janela = Join-Path $base 'diagnostico-v51'
}
if ($Verificar) { & $motor -Raiz $Raiz -Triagem -Seletiva:$Seletiva -Refinar:$Refinar -Hibrida:$Hibrida -Destaques:$Destaques -Diagnostico:$Diagnostico -Verificar; exit $LASTEXITCODE }
$Host.UI.RawUI.WindowTitle = "Enuncy | A4 - $etapa"
if (!(Test-Path $janela)) { $null = New-Item -ItemType Directory -Path $janela }
if ((Get-Item $janela).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Pasta invalida' }
$lock = [IO.File]::Open("$janela\painel.lock",'OpenOrCreate','ReadWrite','None')
function Conferir-Lotes {
    $script:aviso = $null
    $script:falhas = 0
    $lista = @()
    foreach ($arquivo in Get-ChildItem $janela -Filter sessao -File -Recurse) {
        $id = [guid]::Parse([IO.File]::ReadAllText($arquivo.FullName))
        $pasta = "$Raiz\Tecnica\$etapa-$id"
        if (!(Test-Path "$pasta\resumo.json")) { continue }
        if ((Get-Content "$pasta\monitor.txt" -Last 1) -notmatch ' RESTAURADO$') { throw 'Verificar monitor' }
        $resumo = Get-Content "$pasta\resumo.json" -Raw | ConvertFrom-Json
        foreach ($k in 'grande-37','medio-99') {
            if ($resumo.lotes.$k) {
                if ($Destaques -and $k -ne 'medio-99') { throw 'Recibo inesperado' }
                $sha = [Security.Cryptography.SHA256]::Create()
                try {
                    $bytes = [IO.File]::ReadAllBytes("$pasta\recibos\medidas-$k-misto.json")
                    $hash = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','')
                } finally { $sha.Dispose() }
                if ($hash -ne $resumo.lotes.$k.hash) {
                    throw 'Recibo divergente'
                }
                $lote = $resumo.lotes.$k
                $previsto = if ($Diagnostico) { 22 } elseif ($Destaques -or $Hibrida -or $Seletiva) { 30 } elseif ($Refinar) { 26 } else { 8 }
                if ($lote.corte -or $lote.n -ne $previsto) {
                    $script:aviso = "Corte antecipado em $k. $($lote.n)/$previsto entradas medidas."
                    $script:percentual = [Math]::Min(99,[int](100*$lote.n/$previsto))
                }
                $script:falhas += [int]$lote.falhas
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
        if ($aviso -or $feitos.Count -eq $quantidade) { break }
        if ($Somente8B -or $Hibrida -or $Destaques) {
            if ($Somente8B -and ($feitos.Count -ne 1 -or $feitos[0] -ne 'medio-99')) { throw 'Confira o recibo do 4B' }
            $minimo = if ($Destaques -or $feitos -contains 'grande-37') { 5006 } else { 6568 }
            $espera = if ($Diagnostico) { 'A4 v5.1 - Aguardando memoria para Qwen 4B.' } elseif ($Destaques) { 'A4 v5 - Aguardando memoria para Qwen 4B.' } elseif ($Hibrida) { 'A4 v4 - Aguardando memoria para os lotes pendentes.' } else { '4B confirmado. Aguardando memoria para o 8B / 37 camadas.' }
            $minutos = if ($Destaques -or $feitos.Count) { 2 } else { 3 }
            $amostras = 0
            while ($amostras -lt 2) {
                $livre = nvidia-smi.exe --query-gpu=memory.free --format=csv,noheader,nounits
                if ($LASTEXITCODE -or $livre -notmatch '^\d+$') { throw 'VRAM indisponivel' }
                $ram = [math]::Floor((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory/1024)
                if ([int]$livre -ge $minimo -and $ram -ge 5120) { $amostras++ } else { $amostras = 0 }
                Mostrar $espera (50*$feitos.Count) "VRAM $livre/$minimo MiB livres | RAM $ram/5120 MiB livres" "Inicio automatico. Cerca de $minutos min apos liberar memoria. S para sair."
                if ([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'S') { exit 0 }
                Start-Sleep -Seconds 4
            }
        }
        $controle = (New-Item -ItemType Directory -Path "$janela\$([guid]::NewGuid())").FullName
        $env:ENUNCY_TRIAGEM = $controle
        $env:ENUNCY_FEITOS = (@('inicio')+$feitos) -join ','
        $tempo = [Diagnostics.Stopwatch]::StartNew()
        $inicioLotes = $null
        $media = $null
        $arg = "-NoProfile -NonInteractive -File ""$motor"" -Raiz ""$Raiz"" $opcao"
        $proc = Start-Process "$PSHOME\powershell.exe" -ArgumentList $arg -WindowStyle Hidden -PassThru -RedirectStandardOutput "$controle\info.txt" -RedirectStandardError "$controle\erro.txt"
        # No Windows PowerShell 5.1, mantenha o handle aberto antes de consultar
        # HasExited. Sem ele, ExitCode pode voltar nulo mesmo em caso de sucesso.
        $null = $proc.Handle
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
                $pct = 45 + 46*$n/$quantidade
                $passo = "Lotes registrados: $n/$quantidade  |  Preparando entradas"
                if ($linhas[-1] -match 'medidas-(grande|medio)') {
                    $modelo = if ($Matches[1] -eq 'grande') { '8B / 37 camadas' } else { '4B / GPU' }
                    $passo = "Lotes registrados: $n/$quantidade  |  Qwen $modelo"
                }
                if ($linhas[-1] -match 'resumo') { $passo = 'Auditando recibos e restaurando a rede'; $pct = 96 }
            }
            if ($linhas[-1] -match 'Aguardando recursos') { $passo = 'Aguardando margem de memoria e GPU' }
            $teclas = 'P  Pausar depois do lote atual'
            if ([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'P') {
                [IO.File]::WriteAllText("$controle\pausa",'1')
            }
            if (Test-Path "$controle\pausa") { $teclas = 'Pausa solicitada. Aguarde o fechamento do lote.' }
            $total = if ($Destaques) { 115 } elseif ($Hibrida) { 170-48*$feitos.Count } elseif ($Refinar) { 215-65*$feitos.Count } else { 125-22*$feitos.Count }
            $seg = [math]::Ceiling([math]::Max(5, $total-$tempo.Elapsed.TotalSeconds))
            if ($null -ne $media) {
                $seg = [math]::Ceiling([math]::Max(5, $inicioLotes + $media*($quantidade-$feitos.Count) + 6 - $tempo.Elapsed.TotalSeconds))
            }
            $eta = "Estimativa aproximada: $seg s restantes  |  $([int]$tempo.Elapsed.TotalSeconds) s decorridos"
            if ($passo -like 'Aguardando*') { $eta = 'Estimativa suspensa durante a espera por recursos.' }
            if ($Somente8B) { $pct = [math]::Max(50,$pct) }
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
        if ($aviso) { break }
        if ($feitos.Count -lt $quantidade) {
            Mostrar "Pausa ou memoria insuficiente. Lotes completos: $($feitos.Count)/$quantidade" (50*$feitos.Count) 'Tempo suspenso.' 'R  Retomar pendentes     S  Sair'
            do { $k = [Console]::ReadKey($true).Key } until ($k -in 'R','S')
            if ($k -eq 'S') { exit 0 }
        }
    } while ($feitos.Count -lt $quantidade)
    if ($aviso) {
        Mostrar $aviso $percentual 'Coleta incompleta. Rede restaurada. Recibo preservado.' 'Avise no chat antes de repetir. Enter para sair.'
    } elseif ($falhas) {
        Mostrar "Coleta encerrada com $falhas falha(s). Rede restaurada." 100 'Confira as falhas no chat.' 'Enter para sair.'
    } else {
        Mostrar "Coleta encerrada. $quantidade/$quantidade. Rede restaurada." 100 'Tempo restante: 0 s' 'Avise no chat para analisar os resultados. Enter para sair.'
    }
    $null = Read-Host
} finally { $lock.Dispose() }
