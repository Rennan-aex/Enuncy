# Windows PowerShell 5.1. Reutiliza o protocolo WFP e os recibos da fase pessoal.
function Preparar-A4 {
    $base = "$env:LOCALAPPDATA\Enuncy-A4"
    $lock = [IO.File]::Open("$base\fila.lock",'Open','ReadWrite','None')
    try {
        $dir = & python.exe -E -s -B -S "$PSScriptRoot\preparar_a4.py"
        if ($LASTEXITCODE -or !$dir -or !(Test-Path -LiteralPath "$dir\build.json")) {
            throw 'Confira downloads e compilacao A4'
        }
        return $dir
    } finally { $lock.Dispose() }
}

function Recursos-A4($perfil, $n, $esperar = $false) {
    $relogioRecursos = [Diagnostics.Stopwatch]::StartNew()
    do {
        if (Test-Path "$env:LOCALAPPDATA\Enuncy-A4\PARAR.txt") { throw 'Pausa solicitada' }
        $estado = Aguardar-RecursosA3 ($perfil -ne 'cpu')
        if ($estado -notmatch 'VRAM livre (\d+) MiB, RAM livre (\d+) KiB') { throw 'Memoria' }
        $vram = [int]$Matches[1]
        $ram = [int]$Matches[2] / 1024
        $minimo = @{pequeno=3681; medio=5006; grande=7419; preciso=6707; cpu=0}
        if ($n -eq 24) { $minimo.grande=5821; $minimo.preciso=5346 }
        if ($vram -lt $minimo[$perfil] -or ($n -eq 24 -and $ram -lt 5120) -or
            ($perfil -eq 'cpu' -and $ram -lt 4700)) {
            if (!$esperar -or $relogioRecursos.Elapsed.TotalSeconds -gt 90) {
                throw "Margem insuficiente para $perfil"
            }
            Write-Host "Aguardando margem de memoria para $perfil"
            Start-Sleep -Seconds 5
        } else { return $estado }
    } while ($true)
}

function Executar-CampanhaA4 {
    $alvo = """$destino"" ""$build"""
    Executar-A2 ausente "campanha_a4.py ausente $alvo"
    $perfis = 'pequeno','medio','grande','preciso','cpu'
    $null = Aguardar-RecursosA3 $true
    $livre = nvidia-smi.exe --query-gpu=memory.free --format=csv,noheader,nounits
    if ($LASTEXITCODE -or $livre -notmatch '^\d+$') { throw 'VRAM' }
    $camadas = [ordered]@{pequeno=99; medio=99; grande=99; preciso=99; cpu=0}
    if ([int]$livre -lt 7419) { $camadas.grande=24 }
    if ([int]$livre -lt 6707) { $camadas.preciso=24 }
    # Nao trocar de serie por uma flutuacao de VRAM ao retomar.
    $plano = Join-Path $pasta "camadas-a4-$(Split-Path $build -Leaf).json"
    if (Test-Path -LiteralPath $plano) {
        $anterior = Get-Content -Raw -LiteralPath $plano | ConvertFrom-Json
        foreach ($k in 'grande','preciso') {
            if ($anterior.$k -notin 24,99) { throw 'Plano de camadas' }
            $camadas[$k] = [int]$anterior.$k
        }
    }
    foreach ($perfil in $perfis) {
        $n = $camadas[$perfil]
        $null = Recursos-A4 $perfil $n $true
        Executar-A2 "prova-$perfil" "campanha_a4.py prova $alvo $perfil $n"
    }
    if (!(Test-Path -LiteralPath $plano)) {
        [IO.File]::WriteAllText($plano, ($camadas | ConvertTo-Json), $utf)
    }
    Executar-A2 preparar "campanha_a4.py preparar $alvo $($camadas.Values -join ' ')"
    $fila = Get-Content -Raw -LiteralPath "$destino\fila.json" | ConvertFrom-Json
    if ($fila.serie -notmatch '^[a-f0-9]{64}$') { throw 'Serie' }
    $progresso = Join-Path $pasta "progresso-a4-$($fila.serie)"
    $serie = (New-Item -ItemType Directory -Path "$destino\medidas").FullName
    $i = 0
    foreach ($fundo in 'normal','carga') {
        if ($fundo -eq 'carga') { [FundoA3]::Iniciar() }
        try {
            foreach ($lote in $fila.lotes) {
                if ($lote -cnotmatch '^(normal|carga)-(pequeno|medio|grande|preciso|cpu)-(pausa|incremental)-(literal|large|turbo16)-([0-2]-p(0[1-9]|10)|[3-7])$') { throw 'Lote' }
                if ($Matches[1] -ne $fundo) { continue }
                $perfil = $Matches[2]
                $i++
                Write-Host "A4 $i/$($fila.lotes.Count) $lote"
                $estado = Recursos-A4 $perfil $camadas[$perfil] $true
                $dados.fundo = "$fundo, $estado, $(@(Get-Process).Count) processos"
                $dados.reinicio = $false
                [IO.File]::WriteAllText("$serie\$lote.json", ($dados | ConvertTo-Json), $utf)
                Executar-A2 "medidas-$lote" "campanha_a4.py lote $alvo $lote"
                Salvar-LoteA3 medidas $lote
            }
        } finally { [FundoA3]::Parar() }
    }
    Executar-A2 resumo "campanha_a4.py resumo $alvo"
    Write-Host "A4: $destino"
}
