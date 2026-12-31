#Requires -RunAsAdministrator
# Parte elevada das auditorias de C10, D10 e E10. Mexe so em regras proprias de firewall, auditoria WFP e rastreio de arquivos.
# Nao executa programas da pasta nem comandos recebidos. Exporta so eventos dos PIDs informados e restaura tudo.
param([Parameter(Mandatory)][guid]$Canal, [Parameter(Mandatory)][string]$Pasta, [ValidateRange(60,3600)][int]$Prazo = 900, [string]$Instalado = '')
$ErrorActionPreference = 'Stop'
$categoria = '{0CCE9226-69AE-11D9-BED3-505054503030}'
$arquivosKernel = '{EDD08927-9CC4-4E65-B970-C2560FB5C289}'
$sessao = "Enuncy-C10-$Canal"
$Pasta = (Get-Item -LiteralPath $Pasta).FullName.TrimEnd('\')
$programas = @('enuncy.exe','enuncy_whisper.exe','enuncy_llama.exe','enuncy_speech.exe','enuncy_review.exe','audit_tests.exe' |
    ForEach-Object { (Get-Item -LiteralPath (Join-Path $Pasta "programas\$_")).FullName })
# O programa instalado roda de onde esta. As copias acima continuam bloqueadas.
if ($Instalado) {
    $Instalado = (Get-Item -LiteralPath $Instalado).FullName.TrimEnd('\')
    $programas += 'enuncy.exe','enuncy_whisper.exe','enuncy_llama.exe' | ForEach-Object { (Get-Item -LiteralPath (Join-Path $Instalado $_)).FullName }
}
$privada = Join-Path $env:SystemRoot "Temp\$sessao"
$registro = Join-Path $Pasta 'monitor.txt'
function Anotar([string]$texto) { Add-Content -LiteralPath $registro -Value $texto -Encoding UTF8 }

function Ler-Politica {
    $linha = @(auditpol.exe /get "/subcategory:$categoria" /r | Where-Object { $_ -match [regex]::Escape($categoria) })
    if ($LASTEXITCODE -or $linha.Count -ne 1) { throw 'Politica WFP ilegivel' }
    if ($linha[0] -match ',"?([0123])"?\s*$') { return [int]$Matches[1] }
    $campos = $linha[0].Split(',')
    if ($campos.Count -lt 5 -or $campos[3].Trim('"') -ne $categoria) { throw 'Formato WFP desconhecido' }
    switch -Regex ($campos[4].Trim('" ')) {
        '^(Sem Auditoria|No Auditing)$' { return 0 }
        '^(Sucesso|Success|\u00caxito)$' { return 1 }
        '^(Falha|Failure)$' { return 2 }
        '^(Sucesso e Falha|\u00caxito e Falha|Success and Failure)$' { return 3 }
        default { throw 'Estado WFP desconhecido' }
    }
}
function Definir-Politica([int]$valor) {
    $s = @('disable','enable')[$valor -band 1]
    $f = @('disable','enable')[($valor -band 2) / 2]
    auditpol.exe /set "/subcategory:$categoria" "/success:$s" "/failure:$f" | Out-Null
    if ($LASTEXITCODE -or (Ler-Politica) -ne $valor) { throw 'Falha ao configurar WFP' }
}
function Confirmar-Bloqueio {
    $perfis = @(Get-NetFirewallProfile -PolicyStore ActiveStore)
    if ((Ler-Politica) -ne 3 -or $perfis.Count -ne 3 -or $perfis.Where({$_.Enabled -ne 'True'}).Count) {
        throw 'Auditoria ou firewall inativo'
    }
    foreach ($programa in $programas) {
        $regra = Get-NetFirewallRule -Name (Nome-Regra $programa) -PolicyStore ActiveStore
        if ($regra.Enabled -ne 'True' -or $regra.Action -ne 'Block' -or $regra.Direction -ne 'Outbound' -or
            $regra.Profile -ne 'Any' -or ($regra | Get-NetFirewallApplicationFilter).Program -ne $programa) {
            throw 'Regra inativa ou divergente'
        }
    }
}
function Nome-Regra([string]$programa) {
    $origem = if ($Instalado -and $programa.StartsWith("$Instalado\", 'OrdinalIgnoreCase')) { 'instalado-' } else { '' }
    "$sessao-$origem$([IO.Path]::GetFileNameWithoutExtension($programa))"
}
function Rastreio-Ativo { logman.exe query $sessao -ets | Out-Null; return $LASTEXITCODE -eq 0 }

# Le em grupos, porque o filtro do Windows aceita poucos termos.
function Exportar([hashtable]$origem, [string]$ids, [int[]]$processos, [string]$destino, [switch]$Rede) {
    $escrita = [IO.StreamWriter]::new($destino, [bool]$Rede, [Text.UTF8Encoding]::new($false))
    try {
        if ($Rede) {
            # O PID fica nos dados do evento. O caminho pega tambem um processo nao informado.
            $fim = '\programas\'
            $sufixo = ($Pasta.Substring(2) + $fim).ToLowerInvariant()
            $fixo = if ($Instalado) { ($Instalado.Substring(2) + '\').ToLowerInvariant() } else { $sufixo }
            Get-WinEvent @origem -FilterXPath $ids -ErrorAction SilentlyContinue | ForEach-Object {
                $xml = $_.ToXml()
                $dados = ([xml]$xml).Event.EventData.Data
                $pidEvento = ($dados | Where-Object Name -in 'ProcessID','ProcessId' | Select-Object -First 1).'#text'
                $programa = [string]($dados | Where-Object Name -eq 'Application' | Select-Object -First 1).'#text'
                if ($_.Id -in 1101,1102,1104,4719 -or $programa.ToLowerInvariant().Contains($sufixo) -or $programa.ToLowerInvariant().Contains($fixo) -or
                    ($pidEvento -and [int64]$pidEvento -in $processos)) { $escrita.WriteLine(($xml -replace '\s*[\r\n]+\s*', ' ')) }
            }
        } else {
            for ($i = 0; $i -lt $processos.Count; $i += 8) {
                $grupo = $processos[$i..([Math]::Min($i + 7, $processos.Count - 1))]
                $filtro = '*[System[Execution[' + (($grupo | ForEach-Object { "@ProcessID=$_" }) -join ' or ') + ']]]'
                Get-WinEvent @origem -Oldest -FilterXPath $filtro -ErrorAction SilentlyContinue |
                    ForEach-Object { $escrita.WriteLine(($_.ToXml() -replace '\s*[\r\n]+\s*', ' ')) }
            }
        }
    } finally { $escrita.Dispose() }
}

# Le a rede em partes, para o log poder girar durante uma sessao longa. Devolve a nova marca.
function Colher-Rede([hashtable]$log, [long]$marca, [int[]]$processos, [string]$destino) {
    if (!(Get-WinEvent @log -FilterXPath "*[System[EventRecordID=$marca]]" -MaxEvents 1 -ErrorAction SilentlyContinue)) { throw 'O log de Seguranca girou' }
    $ultima = (Get-WinEvent @log -MaxEvents 1).RecordId
    $ids = "*[System[EventRecordID > $marca and EventRecordID <= $ultima and (EventID=5154 or EventID=5155 or EventID=5156 or EventID=5157 or EventID=5158 or EventID=5159 or EventID=1101 or EventID=1102 or EventID=1104 or EventID=4719)]]"
    Exportar $log $ids $processos $destino -Rede
    return $ultima
}

function Rodada([bool]$falhar) {
    $antes = Ler-Politica
    $regrasAntes = @(Get-NetFirewallRule -PolicyStore PersistentStore).Count
    try {
        New-Item -ItemType Directory -Path $privada | Out-Null
        # Os metadados de outros programas ficam restritos a administradores ate serem apagados.
        icacls.exe $privada /inheritance:r /grant:r '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-18:(OI)(CI)F' | Out-Null
        if ($LASTEXITCODE) { throw 'Pasta privada aberta' }
        foreach ($programa in $programas) {
            $nome = Nome-Regra $programa
            New-NetFirewallRule -Name $nome -DisplayName $nome -Direction Outbound -Action Block -Profile Any -Program $programa | Out-Null
        }
        if ($antes -ne 3) { Definir-Politica 3 }
        $etl = Join-Path $privada 'arquivos.etl'
        # Criar, escrever, apagar, renomear e arquivo novo. Sem leitura nem conteudo.
        logman.exe create trace $sessao -ets -o $etl -p $arquivosKernel 0x1E80 0xff -bs 1024 -nb 64 256 -max 2048 | Out-Null
        if ($LASTEXITCODE) { throw 'Rastreio de arquivos indisponivel' }
        Start-Sleep -Seconds 2
        Confirmar-Bloqueio
        if ($falhar) { throw 'erro provocado' }
        $inicio = [DateTime]::UtcNow
        $marca = (Get-WinEvent -LogName Security -MaxEvents 1).RecordId
        Set-Content -LiteralPath (Join-Path $Pasta 'pronto') -Value 'ok'
        $fim = Join-Path $Pasta 'fim.txt'
        $limite = [DateTime]::UtcNow.AddSeconds($Prazo)
        $colheita = [DateTime]::UtcNow.AddSeconds(30)
        while (!(Test-Path -LiteralPath $fim)) {
            if ([DateTime]::UtcNow -gt $limite) { throw 'Prazo esgotado' }
            Start-Sleep -Milliseconds 250
            if ([DateTime]::UtcNow -ge $colheita) {
                $marca = Colher-Rede @{LogName='Security'} $marca @() (Join-Path $Pasta 'rede.xml')
                $colheita = [DateTime]::UtcNow.AddSeconds(30)
            }
        }
        Start-Sleep -Seconds 4
        Confirmar-Bloqueio
        if (!(Rastreio-Ativo)) { throw 'O rastreio parou antes do fim' }
        logman.exe stop $sessao -ets | Out-Null
        $processos = @(Get-Content -LiteralPath $fim | ForEach-Object {
            if ($_ -notmatch '^[1-9][0-9]{0,9}$') { throw 'PID invalido' }; [int]$_ })
        if (!$processos.Count -or $processos.Count -gt 200) { throw 'Lista de PIDs invalida' }
        $null = Colher-Rede @{LogName='Security'} $marca $processos (Join-Path $Pasta 'rede.xml')
        Exportar @{Path=$etl} '' $processos (Join-Path $Pasta 'arquivos.xml')
        # Pastas que o usuario comum nao le. Pelo nome, sem abrir relatorio algum.
        $wer = @(Get-ChildItem -LiteralPath "$env:ProgramData\Microsoft\Windows\WER" -Recurse -Force |
            Where-Object { $_.Name -match 'enuncy|audit_tests' -and $_.CreationTimeUtc -ge $inicio }).Count
        Anotar "relatorios de falha do Windows: $wer"
        # O resumo do Windows informa eventos perdidos.
        $resumo = Join-Path $privada 'resumo.txt'
        tracerpt.exe $etl -summary $resumo -o (Join-Path $privada 'nada.csv') -of CSV -y | Out-Null
        $perdidos = Select-String -LiteralPath $resumo -Pattern '(Lost|Perdidos|perdidos)\D*(\d+)\s*$' | Select-Object -First 1
        Anotar "eventos perdidos: $(if ($perdidos) { $perdidos.Matches[0].Groups[2].Value } else { 'ausente' })"
        Anotar "tamanho do rastreio: $((Get-Item $etl).Length)"
    } finally {
        if (Rastreio-Ativo) { logman.exe stop $sessao -ets | Out-Null }
        foreach ($programa in $programas) {
            Get-NetFirewallRule -Name (Nome-Regra $programa) -ErrorAction SilentlyContinue | Remove-NetFirewallRule
        }
        if ((Ler-Politica) -ne $antes) { Definir-Politica $antes }
        if (Test-Path -LiteralPath $privada) { Remove-Item -LiteralPath $privada -Recurse -Force }
        $sobra = @(Get-NetFirewallRule -PolicyStore PersistentStore | Where-Object Name -like "$sessao*").Count
        $limpo = !$sobra -and (Ler-Politica) -eq $antes -and !(Rastreio-Ativo) -and !(Test-Path -LiteralPath $privada) -and
            @(Get-NetFirewallRule -PolicyStore PersistentStore).Count -eq $regrasAntes
        Anotar "restaurado: $(if ($limpo) { 'sim' } else { 'nao' }), politica $antes, regras $regrasAntes"
    }
}

try {
    $log = Get-WinEvent -ListLog Security
    if (!$log.IsEnabled) { throw 'Log de Seguranca desligado' }
    try { Rodada $true } catch {
        if ($_.Exception.Message -ne 'erro provocado') { throw }
        Anotar 'erro provocado: recebido'
    }
    Rodada $false
    Anotar 'monitor: concluido'
} catch {
    Anotar "monitor: falha, linha $($_.InvocationInfo.ScriptLineNumber), $($_.Exception.Message)"
} finally {
    Set-Content -LiteralPath (Join-Path $Pasta 'encerrado') -Value 'ok'
}
