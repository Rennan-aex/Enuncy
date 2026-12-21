function Executar-A5 {
    $controle = $env:ENUNCY_A5
    [IO.File]::WriteAllText("$controle\sessao",$canal.ToString(),$utf)
    Executar-A2 ausenteWhisper 'a3.py ausente'
    Executar-A2 ausenteQwen "campanha_a4.py ausente ""$destino"" ""$build"""
    $resumo = [ordered]@{}
    $cortados = @($env:ENUNCY_CORTES -split ',')
    $fila = Get-Content "$controle\fila"
    foreach ($lote in $fila) {
        if ($lote -notmatch '^(turbo|large|cpu|serial|parcial|ciclo[123]|carga-(turbo|large))$') { throw 'Lote' }
        if (Test-Path "$controle\pausa") { break }
        $pressao = $lote -like 'carga-*'
        if ($pressao -and ($lote.Substring(6) -in $cortados)) {
            $resumo[$lote] = 'corte-anterior'
            continue
        }
        if ($pressao) { [FundoA3]::Iniciar() }
        try {
            $estado = Aguardar-RecursosA3 ($lote -ne 'cpu')
            if ($estado -notmatch 'VRAM livre (\d+) MiB, RAM livre (\d+) KiB') { throw 'Recursos' }
            $vram = [int]$Matches[1]
            $ram = [int]$Matches[2]/1024
            $min = if ($lote -eq 'cpu') { 0 } elseif ($lote -eq 'serial') { 5006 }
                   elseif ($lote -eq 'parcial') { 5500 } elseif ($lote -like '*large') { 6378 } else { 6080 }
            $dados.fundo = "$estado, $(@(Get-Process).Count) processos, carga=$pressao"
            $dados.reinicio = $false
            [IO.File]::WriteAllText("$destino\$lote.json",($dados | ConvertTo-Json),$utf)
            if ($vram -lt $min -or $ram -lt 6144) {
                $resumo[$lote] = 'sem-margem'
                $cortados += $lote
                continue
            }
            Executar-A2 "par-$lote" "integracao.py ""$destino"" ""$build"" $lote"
            $resumo[$lote] = Obter-HashA3 "$destino\$lote.dados"
            if ((Get-Content "$destino\$lote.dados" -Raw -Encoding UTF8 | ConvertFrom-Json).corte) {
                $cortados += $lote
            }
        } finally { if ($pressao) { [FundoA3]::Parar() } }
    }
    [IO.File]::WriteAllText("$destino\parcial.json",($resumo | ConvertTo-Json),$utf)
}
