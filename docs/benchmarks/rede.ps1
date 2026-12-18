#Requires -RunAsAdministrator
# PowerShell elevado apenas para firewall e eventos. Nao executa Python.
param([Parameter(Mandatory)][string]$Python)
$ErrorActionPreference = 'Stop'
$programa = (Get-Item -LiteralPath $Python).FullName
if ($programa -notmatch '^[A-Za-z]:\\.+\\python\.exe$') { throw 'Confira o executavel local' }
$nome = 'Enuncy-A2-' + [guid]::NewGuid()
function Confirmar-AuditoriaA2 {
    $categoria = '{0CCE9226-69AE-11D9-BED3-505054503030}'
    $estado = auditpol /get "/subcategory:$categoria" /r
    if ($LASTEXITCODE -or !($estado -match ',"?3"?\s*$')) {
        throw 'Exija auditoria de conexoes WFP para sucesso e falha.'
    }
    $perfis = @(Get-NetFirewallProfile -PolicyStore ActiveStore)
    if ($perfis.Count -ne 3 -or $perfis.Where({$_.Enabled -ne 'True'}).Count) {
        throw 'Confira os perfis de firewall.'
    }
    $regra = Get-NetFirewallRule -Name $nome -PolicyStore ActiveStore
    if ($regra.Enabled -ne 'True' -or $regra.Action -ne 'Block' -or
        $regra.Direction -ne 'Outbound' -or $regra.Profile -ne 'Any' -or
        ($regra | Get-NetFirewallApplicationFilter).Program -ne $programa) {
        throw 'Regra inativa ou divergente.'
    }
}
$marca = (Get-WinEvent -LogName Security -MaxEvents 1).RecordId
Write-Host "Regra temporaria $nome para $programa"
New-NetFirewallRule -Name $nome -DisplayName $nome -Direction Outbound -Action Block -Profile Any -Program $programa | Out-Null
try {
    Confirmar-AuditoriaA2
    $processo = Read-Host 'Execute UM comando no terminal comum. Depois de terminar, informe o PID exibido'
    if ($processo -notmatch '^[1-9][0-9]*$') { throw 'PID ausente' }
    Start-Sleep -Seconds 3
    Confirmar-AuditoriaA2
    if (!(Get-WinEvent -LogName Security -FilterXPath "*[System[EventRecordID=$marca]]" -MaxEvents 1)) {
        throw 'Janela de auditoria incompleta.'
    }
    $filtro = "*[System[EventRecordID > $marca and (EventID=5156 or EventID=5157 or EventID=1102 or EventID=1101 or EventID=4719)]]"
    $ocorrencias = 0
    try {
        Get-WinEvent -LogName Security -FilterXPath $filtro | ForEach-Object {
            if ($_.Id -notin 5156,5157) { throw 'Auditoria alterada ou incompleta.' }
            $dados = ([xml]$_.ToXml()).Event.EventData.Data
            $identificador = ($dados | Where-Object Name -eq 'ProcessID').'#text'
            if (!$identificador) { throw 'Evento sem PID.' }
            if ([long]$identificador -eq [long]$processo) { $ocorrencias++ }
        }
    } catch {
        if ($_.FullyQualifiedErrorId -notlike 'NoMatchingEventsFound*') { throw }
    }
    Write-Host "Eventos 5156/5157 para o PID informado: $ocorrencias"
    if ($ocorrencias) { throw 'Conexao observada. Invalidar a rodada.' }
} finally {
    Remove-NetFirewallRule -Name $nome
}
