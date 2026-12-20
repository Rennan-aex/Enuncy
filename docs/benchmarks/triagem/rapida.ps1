function Executar-Triagem {
    $alvo = """$destino"" ""$build"""
    $controle = $env:ENUNCY_TRIAGEM
    if (!$controle -or !(Test-Path -LiteralPath $controle -PathType Container)) { throw 'Painel ausente' }
    [IO.File]::WriteAllText("$controle\sessao",$canal.ToString(),$utf)
    Executar-A2 ausente "campanha_a4.py ausente $alvo"
    $serie = (New-Item -ItemType Directory -Path "$destino\medidas").FullName
    $progresso = (New-Item -ItemType Directory -Path "$destino\recibos").FullName
    Executar-A2 plano "triagem.py plano $alvo"
    foreach ($config in 'grande-37','medio-99') {
        if ($env:ENUNCY_FEITOS.Split(',') -contains $config -or (Test-Path "$controle\pausa")) {
            Registrar-A2 "$config ADIADO"
            continue
        }
        $estado = Aguardar-RecursosA3 $true
        if ($estado -notmatch 'VRAM livre (\d+) MiB, RAM livre (\d+) KiB') { throw 'Recursos' }
        $minimo = @{'medio-99'=5006; 'grande-37'=6568}
        if ([int]$Matches[1] -lt $minimo[$config] -or [int]$Matches[2] -lt 5242880) {
            Registrar-A2 "$config EXCLUIDO"
            continue
        }
        $lote = "$config-misto"
        $dados.fundo = "normal, $estado"
        $dados.reinicio = $false
        [IO.File]::WriteAllText("$serie\$lote.json", ($dados | ConvertTo-Json), $utf)
        Executar-A2 "medidas-$lote" "triagem.py $config $alvo"
        Salvar-LoteA3 medidas $lote
    }
    Executar-A2 resumo "triagem.py resumo $alvo"
}
