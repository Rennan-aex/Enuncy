# Windows PowerShell 5.1. Alteracoes somente na copia da bancada.
param([string]$Raiz, [switch]$Verificar)
$ErrorActionPreference = 'Stop'
$origem = Split-Path $PSScriptRoot
$dir = (New-Item -ItemType Directory "$env:LOCALAPPDATA\Enuncy-A5-$([guid]::NewGuid())\docs\benchmarks").FullName
foreach ($sub in 'piloto','triagem') {
    Copy-Item "$origem\$sub" -Destination $dir -Recurse
}
Get-ChildItem $origem -File | Copy-Item -Destination $dir
Copy-Item "$PSScriptRoot\integracao.py","$PSScriptRoot\lotes5.ps1" -Destination $dir
function Adaptar-A5($nome,$antes,$depois) {
    $p = Join-Path $dir $nome
    $s = [IO.File]::ReadAllText($p)
    if ([regex]::Matches($s,[regex]::Escape($antes)).Count -ne 1) { throw "Versao divergente em $nome" }
    [IO.File]::WriteAllText($p,$s.Replace($antes,$depois))
}
Adaptar-A5 'piloto\iniciar.ps1' 'diagnostico-$canal' 'a5-$canal'
Adaptar-A5 'piloto\iniciar.ps1' '. "$PSScriptRoot\rapida.ps1"; Executar-Triagem' '. "$PSScriptRoot\lotes5.ps1"; Executar-A5'
# Uma unica janela WFP para os dois PIDs do mesmo executavel dedicado.
Adaptar-A5 monitor-v2.ps1 'Medir-EventosA2 $marca ([int]$numero)' @'
Medir-EventosA2 $marca ([int]$numero)
            if ($dupla) { Medir-EventosA2 $marca ([int]$auxiliar) }
'@
Adaptar-A5 monitor-v2.ps1 '$numero = Ler-MensagemA2' @'
$numero = Ler-MensagemA2
            $dupla = $dedicado -and $pedido -eq 'INICIAR' -and $numero -match '^([1-9][0-9]{0,8}),([1-9][0-9]{0,8})$'
            if ($dupla) {
                $numero = $Matches[1]
                $auxiliar = $Matches[2]
                if ($auxiliar -eq $numero) { throw 'PID repetido' }
            }
'@
Adaptar-A5 rodadas-v2.ps1 '$saida.WriteLine([string]$p.Id)' @'
$par = $etapa -like 'par-*'
    if ($par -and $stdout.Result -match '(?m)^REVISOR ([1-9][0-9]{0,8})\r?$') {
        $auxiliar = $Matches[1]
        Registrar-A2 "$etapa REVISOR $auxiliar"
        $saida.WriteLine("$($p.Id),$auxiliar")
    } else {
        $saida.WriteLine([string]$p.Id)
        if ($par) { throw 'Revisor ausente' }
    }
'@
Adaptar-A5 rodadas-v2.ps1 'if ($A3 -and $p.ExitCode -eq 42' @'
if ($par) { $null = Receber-A2 "^EVENTOS $auxiliar 0 0$" }
    if ($A3 -and $p.ExitCode -eq 42
'@
# A mesma consulta PDH fornece as tres linhas com marca comum.
Adaptar-A5 recursos.py 'for proc in (False, True):' @'
for alvo in ("sistema", "processo", "revisor"):
            proc = alvo != "sistema"
            if alvo == "revisor":
                if not hasattr(self, "auxiliar"):
                    continue
                nome = next((k for k, v in dados["pid"].items() if v == self.auxiliar), None)
                prefixo = f"pid_{self.auxiliar}_"
'@
Adaptar-A5 recursos.py 'alvo="processo" if proc else "sistema"' 'alvo=alvo'
& "$dir\preparar-a3.ps1" -Verificar
& "$dir\piloto\iniciar.ps1" -Raiz $Raiz -Diagnostico -Verificar:$Verificar
if (!$? -or $LASTEXITCODE) { exit 1 }
