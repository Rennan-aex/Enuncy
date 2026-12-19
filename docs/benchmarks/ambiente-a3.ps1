# Copia independente do interpretador instalado. Um venv poderia redirecionar para o Python geral.
function Novo-PythonA3([string]$origem, [guid]$canal) {
    $raiz = Split-Path $origem
    $versao = & $origem -I -B -S -c "import sys; print('python%d%d' % sys.version_info[:2])"
    if ($LASTEXITCODE -or $versao -notmatch '^python3[1-9][0-9]$') { throw 'Confira o Python local' }
    $dir = (New-Item -ItemType Directory -Path "$env:LOCALAPPDATA\Enuncy-A3\motor-$canal").FullName
    foreach ($nome in 'python.exe',"$versao.dll",'python3.dll','vcruntime140.dll','vcruntime140_1.dll') {
        $fonte = Join-Path $raiz $nome
        $copia = Join-Path $dir $nome
        Copy-Item -LiteralPath $fonte -Destination $copia
        if ((Obter-HashA3 $fonte) -ne (Obter-HashA3 $copia)) { throw 'Copia divergente' }
    }
    [IO.File]::WriteAllLines("$dir\$versao._pth", [string[]]@("$raiz\Lib","$raiz\DLLs",$PSScriptRoot), [Text.UTF8Encoding]::new($false))
    $exe = Join-Path $dir 'python.exe'
    $real = & $exe -I -B -S -c "import sys,ctypes,a3;print(sys.executable)"
    if ($LASTEXITCODE -or $real -ne $exe -or $real -eq $origem) { throw 'Interpretador dedicado invalido' }
    return $exe
}

function Aguardar-RecursosA3([bool]$gpu) {
    $inicio = [Diagnostics.Stopwatch]::StartNew()
    do {
        if (Test-Path "$env:LOCALAPPDATA\Enuncy-A3\PARAR.txt") { throw 'Parada solicitada' }
        $os = Get-CimInstance Win32_OperatingSystem
        $cpu = (Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'").PercentProcessorTime
        $medida = nvidia-smi.exe --query-gpu=utilization.gpu,memory.free --format=csv,noheader,nounits
        if ($LASTEXITCODE -or $null -eq $cpu -or $medida -notmatch '^(\d+),\s*(\d+)$') { throw 'Recursos indisponiveis' }
        $uso = [int]$Matches[1]
        $livre = [int]$Matches[2]
        $estado = "CPU $cpu%, GPU $uso%, VRAM livre $livre MiB, RAM livre $($os.FreePhysicalMemory) KiB"
        if ($os.FreePhysicalMemory -ge 4194304 -and $cpu -lt 65 -and
            (!$gpu -or ($uso -lt 45 -and $livre -ge 5120))) { return $estado }
        Write-Host "Aguardando recursos. $estado. Pause jogos, builds ou IA local." -ForegroundColor Yellow
        if ($inicio.Elapsed.TotalSeconds -gt 420) { throw 'Carga externa persistente' }
        Start-Sleep -Seconds 10
    } while ($true)
}

# Um recibo imutavel por lote, publicado somente apos o OK do monitor.
function Confirmar-DiscoA3($arquivo) {
    $f = [IO.File]::Open($arquivo,'Open','ReadWrite','Read')
    try { $f.Flush($true) } finally { $f.Dispose() }
}
function Salvar-LoteA3($fase, $lote) {
    $id = "$fase-$lote"
    $recibo = [ordered]@{sessao="$canal"; etapa=$id; arquivos=@{}}
    foreach ($nome in "$fase\$lote.json","$fase\$lote.jsonl","$id.txt","$id-erro.txt") {
        $arquivo = Join-Path $destino $nome
        Confirmar-DiscoA3 $arquivo
        $recibo.arquivos[$nome] = (Obter-HashA3 $arquivo)
    }
    Confirmar-DiscoA3 $diario
    $temp = Join-Path $progresso "$id-$canal.tmp"
    [IO.File]::WriteAllText($temp, ($recibo | ConvertTo-Json), $utf)
    Confirmar-DiscoA3 $temp
    [IO.File]::Move($temp,(Join-Path $progresso "$id.json"))
}

function Abrir-ProgressoA3 {
    $fontes = @($selo, "$env:LOCALAPPDATA\Enuncy-A3\integridade.json", $python, $inventario)
    $fontes += (Get-ChildItem $PSScriptRoot -File | Where-Object Extension -in '.py','.cpp','.ps1' | Sort-Object Name).FullName
    $assinatura = [Text.Encoding]::ASCII.GetBytes((($fontes | ForEach-Object { (Obter-HashA3 $_) }) -join ''))
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $chave = [BitConverter]::ToString($sha.ComputeHash($assinatura)).Replace('-','') }
    finally { $sha.Dispose() }
    $dir = Join-Path $pasta "a3-$chave"
    if (!(Test-Path $dir)) { New-Item -ItemType Directory $dir | Out-Null }
    if ((Get-Item $dir).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Progresso invalido' }
    return $dir
}
function Obter-HashA3([string]$arquivo) {
    $sha = [Security.Cryptography.SHA256]::Create()
    $fluxo = [IO.File]::OpenRead($arquivo)
    try { return [BitConverter]::ToString($sha.ComputeHash($fluxo)).Replace('-','') }
    finally { $fluxo.Dispose(); $sha.Dispose() }
}

function Arquivar-FalhaA3($fase, $lote, $vez) {
    $id = "$fase-$lote"
    foreach ($nome in "$fase\$lote.json","$fase\$lote.jsonl","$id.txt","$id-erro.txt") {
        $arquivo = Join-Path $destino $nome
        [IO.File]::Move($arquivo,"$arquivo.falha-$vez")
    }
}

function Executar-FaseA3 {
    $pendentes = @($lotes | Where-Object { !$retomados."$fundo-$_" })
    foreach ($vez in 1,2) {
        $fila = $pendentes
        $pendentes = @()
        $n = $lotes.Count - $fila.Count
        foreach ($lote in $fila) {
            $n++
            Write-Host "$fundo $n/$($lotes.Count) - tentativa $vez. Para parar crie PARAR.txt na pasta A3."
            $estado = Aguardar-RecursosA3 ($lote -notlike 'cpu-*')
            $dados.fundo = "$fundo, $estado, $(@(Get-Process).Count) processos"
            $dados.reinicio = $false
            $json = $dados | ConvertTo-Json
            [IO.File]::WriteAllText((Join-Path $serie "$lote.json"), $json, $utf)
            $passou = Executar-A2 "$fundo-$lote" "a3.py ""$Raiz"" ""$serie"" $lote"
            if ($passou -eq $true) {
                Salvar-LoteA3 $fundo $lote
            } else {
                Arquivar-FalhaA3 $fundo $lote $vez
                $pendentes += $lote
                Write-Host "Falha de transcricao em $lote. Prosseguindo com os demais." -ForegroundColor Yellow
            }
        }
    }
    return ($pendentes.Count -eq 0)
}
