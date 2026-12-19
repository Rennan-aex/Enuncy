# Caminho real de planejamento PowerShell com monitor, GPU e arquivos simulados.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ambiente-a4.ps1"
$utf = [Text.UTF8Encoding]::new($false)
$destino = (New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) "a4-$([guid]::NewGuid())")).FullName
$pasta = $destino
$build = Join-Path $pasta 'diretorio com espacos'
$dados = @{}
$ordem = [Collections.Generic.List[string]]::new()
$recibos = [Collections.Generic.List[string]]::new()
Add-Type 'public class FundoA3 { public static void Iniciar(){} public static void Parar(){} }'
function nvidia-smi.exe { $global:LASTEXITCODE = 0; '6500' }
function Aguardar-RecursosA3 { 'VRAM livre 6500 MiB, RAM livre 6600000 KiB' }
function Salvar-LoteA3($fase, $nome) {
    if (!(Test-Path "$destino\$fase\$nome.json")) { throw 'Sem ambiente' }
    $recibos.Add($nome)
}
function Executar-A2($etapa, $argumentos) {
    $ordem.Add($etapa)
    if ($etapa -eq 'preparar') {
        if (!$argumentos.EndsWith('99 99 24 24 0')) { throw 'Camadas' }
        $json = @{serie=('a'*64); lotes=@('normal-grande-pausa-literal-0-p01','carga-cpu-incremental-turbo16-7')} | ConvertTo-Json
        [IO.File]::WriteAllText("$destino\fila.json",$json,$utf)
    }
}
Executar-CampanhaA4
if ($ordem.Count -ne 10 -or $ordem[9] -ne 'resumo' -or $recibos.Count -ne 2) { throw 'Fila' }
$erro = $false
try { $null = Recursos-A4 grande 99 } catch { $erro = $_.Exception.Message -like 'Margem*' }
if (!$erro) { throw 'Margem insuficiente aceita' }
Write-Host 'A4 simulada OK'
