#Requires -RunAsAdministrator
# Somente politica WFP, firewall e eventos. Nunca executa comandos recebidos.
param([Parameter(Mandatory)][guid]$Canal, [Parameter(Mandatory)][string]$Python)
$ErrorActionPreference = 'Stop'
$categoria = '{0CCE9226-69AE-11D9-BED3-505054503030}'
$nome = "Enuncy-A2-$Canal"
$programa = (Get-Item -LiteralPath $Python).FullName
if ($programa -notmatch '^[A-Za-z]:\\.+\\python\.exe$') { throw 'Python local invalido' }
$dedicado = $programa.EndsWith("\Enuncy-A3\motor-$Canal\python.exe", [StringComparison]::OrdinalIgnoreCase)
$pipe = [IO.Pipes.NamedPipeClientStream]::new('.', $nome, 'InOut', 'Asynchronous', 'Identification')
$pipe.Connect(15000)
$entrada = [IO.StreamReader]::new($pipe)
$saida = [IO.StreamWriter]::new($pipe)
$saida.AutoFlush = $true

function Ler-PoliticaA2 {
    $estado = auditpol.exe /get "/subcategory:$categoria" /r
    $linha = @($estado | Where-Object { $_ -match [regex]::Escape($categoria) })
    if ($LASTEXITCODE -or $linha.Count -ne 1) { throw 'Politica WFP ilegivel' }
    if ($linha[0] -match ',"?([0123])"?\s*$') { return [int]$Matches[1] }
    # Algumas versoes de auditpol /r omitem o valor numerico.
    $campos = $linha[0].Split(',')
    if ($campos.Count -ne 6 -or $campos[3].Trim('"') -ne $categoria) { throw 'Formato WFP desconhecido' }
    switch -Regex ($campos[4].Trim('" ')) {
        '^(Sem Auditoria|No Auditing)$' { return 0 }
        '^(Sucesso|Success|\u00caxito)$' { return 1 }
        '^(Falha|Failure)$' { return 2 }
        '^(Sucesso e Falha|\u00caxito e Falha|Success and Failure)$' { return 3 }
        default { throw "Estado WFP desconhecido: $($campos[4])" }
    }
}
function Definir-PoliticaA2([int]$valor) {
    $s = @('disable','enable')[$valor -band 1]
    $f = @('disable','enable')[($valor -band 2) / 2]
    auditpol.exe /set "/subcategory:$categoria" "/success:$s" "/failure:$f" | Out-Null
    if ($LASTEXITCODE -or (Ler-PoliticaA2) -ne $valor) { throw 'Falha ao configurar WFP' }
}
function Confirmar-BloqueioA2 {
    $perfis = @(Get-NetFirewallProfile -PolicyStore ActiveStore)
    $regra = Get-NetFirewallRule -Name $nome -PolicyStore ActiveStore
    if ((Ler-PoliticaA2) -ne 3 -or $perfis.Count -ne 3 -or
        $perfis.Where({$_.Enabled -ne 'True'}).Count -or
        $regra.Enabled -ne 'True' -or $regra.Action -ne 'Block' -or
        $regra.Direction -ne 'Outbound' -or $regra.Profile -ne 'Any' -or
        ($regra | Get-NetFirewallApplicationFilter).Program -ne $programa) {
        throw 'Bloqueio ou auditoria inativos'
    }
}
function Ler-MensagemA2 {
    $leitura = $entrada.ReadLineAsync()
    if (!$leitura.Wait(600000) -or !$leitura.Result) { throw 'Canal encerrado' }
    return $leitura.Result
}
function Medir-EventosA2([long]$marca, [int]$processo) {
    Start-Sleep -Seconds 3
    Confirmar-BloqueioA2
    $null = Get-WinEvent -LogName Security -FilterXPath "*[System[EventRecordID=$marca]]" -MaxEvents 1
    $filtro = "*[System[EventRecordID > $marca and (EventID=5156 or EventID=5157 or EventID=1102 or EventID=1101 or EventID=1104 or EventID=4719)]]"
    $sim = 0
    $nao = 0
    try {
        Get-WinEvent -LogName Security -FilterXPath $filtro | ForEach-Object {
            if ($_.Id -notin 5156,5157) { throw 'Auditoria incompleta ou alterada' }
            $dados = ([xml]$_.ToXml()).Event.EventData.Data
            $idEvento = ($dados | Where-Object Name -eq 'ProcessID').'#text'
            if (!$idEvento) { throw 'Evento sem PID' }
            if ([long]$idEvento -eq $processo) {
                $app = ($dados | Where-Object Name -eq 'Application').'#text'
                if (!$app -or !$app.ToLowerInvariant().EndsWith($programa.Substring(2).ToLowerInvariant())) {
                    throw 'Executavel divergente'
                }
                if ($_.Id -eq 5157) {
                    $nao++
                    if ($pedido -eq 'CONTROLE') {
                        $ip = ($dados | Where-Object Name -eq 'DestAddress').'#text'
                        if (($dados | Where-Object Name -eq 'Direction').'#text' -ne '%%14593' -or
                            ($dados | Where-Object Name -eq 'Protocol').'#text' -ne '17' -or
                            ($dados | Where-Object Name -eq 'DestPort').'#text' -ne '9' -or
                            $ip -notmatch '^\d+\.\d+\.\d+\.\d+$') { throw 'Controle divergente' }
                        $saida.WriteLine("BLOQUEADO $ip")
                    }
                } else { $sim++ }
            }
        }
    } catch {
        if ($_.FullyQualifiedErrorId -notlike 'NoMatchingEventsFound*') { throw }
    }
    $saida.WriteLine("EVENTOS $processo $sim $nao")
}

function Restaurar-AnteriorA3 {
    # A descricao da propria regra persistente guarda o estado anterior ao bloqueio.
    $base = Split-Path (Split-Path $programa)
    $anteriores = @(Get-NetFirewallRule -PolicyStore PersistentStore -Name 'Enuncy-A2-*' -ErrorAction SilentlyContinue |
        Where-Object { $_.Description -match '^Enuncy A3 WFP [0-3]$' })
    foreach ($regra in $anteriores) {
        if ($regra.Name -notmatch '^Enuncy-A2-([a-f0-9-]{36})$') { throw 'Identificador residual' }
        $id = [guid]$Matches[1]
        $exe = Join-Path $base "motor-$id\python.exe"
        if (($regra | Get-NetFirewallApplicationFilter).Program -ne $exe -or
            $regra.Direction -ne 'Outbound' -or $regra.Action -ne 'Block' -or
            (Get-Process python -ErrorAction SilentlyContinue | Where-Object Path -eq $exe)) {
            throw 'Confira o monitor anterior'
        }
        $anterior = [int]$regra.Description.Substring('Enuncy A3 WFP '.Length)
        $atual = Ler-PoliticaA2
        if ($atual -ne $anterior) {
            if ($atual -ne 3) { throw 'Politica alterada externamente' }
            Definir-PoliticaA2 $anterior
        }
        Remove-NetFirewallRule -Name $regra.Name -PolicyStore PersistentStore
    }
}

$alterar = $false
$criada = $false
try {
    try {
        $log = Get-WinEvent -ListLog Security
        if (!$log.IsEnabled -or $log.LogMode -ne 'Circular') { throw 'Verifique retencao do Security' }
        if ($dedicado) { Restaurar-AnteriorA3 }
        $antes = Ler-PoliticaA2
        $saida.WriteLine("WFP $antes $($log.MaximumSizeInBytes) $nome")
        $descricao = if ($dedicado) { "Enuncy A3 WFP $antes" } else { "Enuncy A2" }
        New-NetFirewallRule -Name $nome -DisplayName $nome -Description $descricao -Direction Outbound -Action Block -Profile Any -Program $programa | Out-Null
        $criada = $true
        $alterar = $antes -ne 3
        if ($alterar) { Definir-PoliticaA2 3 }
        $saida.WriteLine('POLITICA OK')
        Start-Sleep -Seconds 2
        while ($true) {
            $pedido = Ler-MensagemA2
            if ($pedido -eq 'FIM') { break }
            if ($pedido -notin 'INICIAR','CONTROLE') { throw 'Pedido invalido' }
            Confirmar-BloqueioA2
            $marca = (Get-WinEvent -LogName Security -MaxEvents 1).RecordId
            $saida.WriteLine("PRONTO $marca")
            $numero = Ler-MensagemA2
            if ($numero -notmatch '^[1-9][0-9]{0,8}$') { throw 'PID invalido' }
            Medir-EventosA2 $marca ([int]$numero)
        }
    } finally {
        if ($criada) {
            if ($dedicado) {
                while (Get-Process python -ErrorAction SilentlyContinue | Where-Object Path -eq $programa) {
                    Start-Sleep -Seconds 1
                }
            }
            if ($dedicado -and $alterar) { Definir-PoliticaA2 $antes }
            try { Remove-NetFirewallRule -Name $nome }
            finally { if (!$dedicado -and $alterar) { Definir-PoliticaA2 $antes } }
            if (Get-NetFirewallRule -PolicyStore ActiveStore -Name $nome -ErrorAction SilentlyContinue) {
                throw 'Regra residual'
            }
        }
    }
    $saida.WriteLine('RESTAURADO')
} catch {
    $saida.WriteLine("ERRO $($_.InvocationInfo.ScriptLineNumber) $($_.Exception.Message)")
    exit 1
} finally {
    $pipe.Dispose()
}
