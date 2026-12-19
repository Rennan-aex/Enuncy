# Windows PowerShell 5.1 comum. O monitor elevado nao recebe a raiz privada.
param([Parameter(Mandatory)][string]$Raiz, [switch]$Verificar, [switch]$A3, [switch]$A4)
if ($A3 -and $A4) { throw 'Uma etapa por vez' }
$dedicado = $A3 -or $A4
$ErrorActionPreference = 'Stop'
$usuario = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if ($usuario.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Use terminal comum' }
$python = (Get-Command python.exe).Source
$pasta = Join-Path $Raiz Tecnica
$canal = [guid]::NewGuid()
$trava = $null
$pipe = $null
$ok = $false
$restaurado = $false
$utf = [Text.UTF8Encoding]::new($false)
function Obter-RotasAtivasA2 {
    # Uma rota padrao pode permanecer na tabela depois de retirar o cabo.
    Get-NetRoute | Where-Object DestinationPrefix -in '0.0.0.0/0','::/0' | ForEach-Object {
        $link = @(Get-NetIPInterface -InterfaceIndex $_.InterfaceIndex -AddressFamily $_.AddressFamily)
        if ($link.Count -eq 1 -and $link[0].ConnectionState -eq 'Disconnected') { return }
        $placa = @(Get-NetAdapter -IncludeHidden | Where-Object InterfaceIndex -eq $_.InterfaceIndex)
        if ($placa.Count -ne 1 -or $placa[0].Status -notin 'Disabled','Disconnected') { $_ }
    }
}
function Confirmar-OfflineA2 {
    if (@(Get-NetAdapter -Physical | Where-Object Status -eq 'Up').Count -or
        @(Obter-RotasAtivasA2).Count) {
        throw 'Rede externa ativa'
    }
}
function Registrar-A2([string]$texto) {
    [IO.File]::AppendAllText($diario, "$(Get-Date -Format o) $texto" + [Environment]::NewLine, $utf)
}
function Receber-A2([string]$padrao) {
    $leitura = $entrada.ReadLineAsync()
    if (!$leitura.Wait(90000)) { throw 'Tempo do monitor esgotado' }
    $linha = $leitura.Result
    Registrar-A2 $linha
    if (!$linha -or $linha -notmatch $padrao) { throw "Monitor: $linha" }
    return $linha
}
function Executar-A2([string]$etapa, [string]$argumentos) {
    Write-Host "Executando $etapa..."
    if (!$dedicado) { Confirmar-OfflineA2 }
    if ($etapa -eq 'controle') { $saida.WriteLine('CONTROLE') }
    else { $saida.WriteLine('INICIAR') }
    $null = Receber-A2 '^PRONTO \d+$'
    $log = Join-Path $destino "$etapa.txt"
    $erro = Join-Path $destino "$etapa-erro.txt"
    $inicio = [Diagnostics.ProcessStartInfo]::new($python, "-E -s -B -S $argumentos")
    $inicio.WorkingDirectory = $PSScriptRoot
    $inicio.UseShellExecute = $false
    $inicio.CreateNoWindow = $true
    $inicio.RedirectStandardOutput = $true
    $inicio.RedirectStandardError = $true
    $relogio = [Diagnostics.Stopwatch]::StartNew()
    $p = [Diagnostics.Process]::Start($inicio)
    $stdout = $p.StandardOutput.ReadToEndAsync()
    $stderr = $p.StandardError.ReadToEndAsync()
    Registrar-A2 "$etapa PID $($p.Id)"
    $rede = $false
    while (!$p.WaitForExit(1000)) {
        if ($dedicado -and ($relogio.Elapsed.TotalSeconds -ge 540 -or $rede -or $monitor.HasExited)) {
            $p.Kill()
            Registrar-A2 'Interrompido por tempo, rede ou monitor'
            break
        }
        if ($dedicado) { continue }
        foreach ($adaptador in [Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces()) {
            if ($adaptador.OperationalStatus -eq 'Up' -and $adaptador.GetIPProperties().GatewayAddresses.Count) { $rede = $true }
        }
    }
    $p.WaitForExit()
    [IO.File]::WriteAllText($log, $stdout.Result, $utf)
    [IO.File]::WriteAllText($erro, $stderr.Result, $utf)
    Registrar-A2 "Saida $($p.ExitCode)"
    $saida.WriteLine([string]$p.Id)
    if ($etapa -eq 'controle') {
        $ip = (Get-Content -LiteralPath $log -Last 1)
        $bloqueio = Receber-A2 '^BLOQUEADO '
        if ($bloqueio -ne "BLOQUEADO $ip") { throw 'Destino do controle divergente' }
    }
    $eventos = Receber-A2 "^EVENTOS $($p.Id) \d+ \d+$"
    if (!$dedicado) { Confirmar-OfflineA2 }
    if ($A3 -and $p.ExitCode -eq 42 -and !$rede -and $eventos -match ' 0 0$' -and
        $etapa -match '^(triagem|normal|carga)-' -and
        (Get-Content -LiteralPath $log -First 1) -eq "PID $($p.Id)") {
        Registrar-A2 "$etapa FALHA_TRANSCRICAO"
        return $false
    }
    if ($rede -or $p.ExitCode -ne 0 -or (Get-Content -LiteralPath $log -First 1) -ne "PID $($p.Id)") {
        if ($A3 -and $etapa -like 'prova-*') {
            Write-Host "Diagnostico privado: $erro" -ForegroundColor Yellow
            if (Select-String -LiteralPath $erro -SimpleMatch 'CUDA indisponivel' -Quiet) {
                throw "Falha em $etapa. O motor nao reconheceu CUDA0. Nenhuma medicao iniciada."
            }
        }
        throw "Falha em $etapa. Confira o registro local."
    }
    if ($etapa -eq 'controle') {
        if ($eventos -notmatch ' 0 1$') { throw 'Controle sem bloqueio inequivoco' }
    } elseif ($eventos -notmatch ' 0 0$') { throw 'Atividade de rede detectada' }
    Registrar-A2 "$etapa OK"
    if ($A3 -and $etapa -match '^(triagem|normal|carga)-') { return $true }
}
function Registrar-AmbienteA2 {
    $os = Get-CimInstance Win32_OperatingSystem
    $cpu = (Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'").PercentProcessorTime
    if ($null -eq $cpu -or !$os.FreePhysicalMemory) { throw 'Carga de fundo indisponivel' }
    $dados.fundo = "Antes da rodada: CPU $cpu%, RAM livre $($os.FreePhysicalMemory) KiB, $(@(Get-Process).Count) processos"
    # A sonda e os testes ja foram executados neste boot.
    $dados.reinicio = $false
    $temp = Join-Path $destino 'inventario.tmp'
    [IO.File]::WriteAllText($temp, ($dados | ConvertTo-Json), $utf)
    [IO.File]::Replace($temp, $inventario, (Join-Path $destino "anterior-$rodada.json"))
}
try {
    if ($dedicado) {
        Add-Type -TypeDefinition @"
using System.Threading;
public static class FundoA3 {
    static volatile bool ativo;
    static Thread t;
    public static void Iniciar() {
        ativo = true;
        t = new Thread(() => { while (ativo) Thread.SpinWait(10000); });
        t.IsBackground = true;
        t.Start();
    }
    public static void Parar() {
        ativo = false;
        if (t != null) t.Join();
    }
}
"@
    }
    $trava = [IO.File]::Open((Join-Path $pasta 'janela.lock'),'Open','ReadWrite','None')
    if (!$dedicado -and (Get-Process python -ErrorAction SilentlyContinue)) { throw 'Feche outras instancias do Python' }
    $inventario = Join-Path $pasta 'ambiente.json'
    $anterior = Get-Content -LiteralPath $inventario -Raw -Encoding UTF8 | ConvertFrom-Json
    $dados = & "$PSScriptRoot\ambiente.ps1" -Consultar
    foreach ($k in $dados.Keys) {
        if ($k -notin 'fundo','reinicio' -and $dados[$k] -ne $anterior.$k) { throw "Inventario divergente em $k" }
    }
    $virtual = @(Get-NetIPAddress -InterfaceAlias 'vEthernet (Default Switch)' -AddressFamily IPv4 -AddressState Preferred)
    if ($virtual.Count -ne 1) { throw 'Confira a rede privada do Hyper-V' }
    $cidr = "$($virtual[0].IPAddress)/$($virtual[0].PrefixLength)"
    if ($dedicado) {
        $selo = Join-Path $pasta 'v2.lock'
        if (!(Get-Item -LiteralPath $selo).IsReadOnly) { throw 'Confira o selo da A2' }
        . "$PSScriptRoot\ambiente-a3.ps1"
        $python = Novo-PythonA3 $python $canal
        if ($A4) {
            . "$PSScriptRoot\ambiente-a4.ps1"
            $build = Preparar-A4
        } else {
            if (!$Verificar) { & "$PSScriptRoot\preparar-a3.ps1" -Verificar }
            $lotes = @(& $python -E -s -B -S "$PSScriptRoot\a3.py" plano)
            if ($LASTEXITCODE -or $lotes.Count -ne 20) { throw 'Matriz A3' }
        }
    }
    if ($Verificar) { $ok = $true; Write-Host 'Inventario e executor OK. Confira a memoria antes de iniciar.'; return }
    $destino = (New-Item -ItemType Directory -Path (Join-Path $pasta "auditoria-$canal")).FullName
    $diario = Join-Path $destino 'monitor.txt'
    Registrar-A2 'Preparacao'
    if ($dedicado) {
        Write-Host 'Mantenha a internet ligada. Aceite o UAC para bloquear apenas o executor dedicado.'
    } else {
        Write-Host 'Desconecte o cabo Ethernet e desligue o Wi-Fi. Mantenha as redes virtuais locais.'
        do {
            Read-Host 'Com o cabo fora do PC, pressione ENTER para verificar e depois aceite o UAC' | Out-Null
            Write-Host 'Verificando adaptadores e rotas...'
            $ativos = @(Get-NetAdapter -Physical | Where-Object Status -eq 'Up')
            $rotas = @(Obter-RotasAtivasA2)
            if ($ativos.Count -or $rotas.Count) {
                Write-Host "Ainda conectado. Adaptadores: $($ativos.Name) Rotas: $($rotas.InterfaceAlias)"
                Write-Host 'Aguarde alguns segundos e tente novamente. Para cancelar, feche agora.'
            }
        } while ($ativos.Count -or $rotas.Count)
        Write-Host 'Sem rota externa. Aguarde o pedido do UAC.'
        Confirmar-OfflineA2
    }
    $pipe = [IO.Pipes.NamedPipeServerStream]::new("Enuncy-A2-$canal",'InOut',1,'Byte','Asynchronous')
    $conexao = $pipe.BeginWaitForConnection($null,$null)
    $argsMonitor = "-NoProfile -NonInteractive -File ""$PSScriptRoot\monitor-v2.ps1"" -Canal $canal -Python ""$python"""
    $monitor = Start-Process -FilePath "$PSHOME\powershell.exe" -ArgumentList $argsMonitor -Verb RunAs -PassThru -WindowStyle Hidden
    if (!$conexao.AsyncWaitHandle.WaitOne(20000)) { throw 'Monitor nao iniciou' }
    $pipe.EndWaitForConnection($conexao)
    $entrada = [IO.StreamReader]::new($pipe)
    $saida = [IO.StreamWriter]::new($pipe)
    $saida.AutoFlush = $true
    $null = Receber-A2 '^WFP [0-3] '
    $null = Receber-A2 '^POLITICA OK$'
    try {
        Executar-A2 controle "controle-rede.py $cidr"
        Executar-A2 testes 'test_a2.py'
        Executar-A2 coleta 'test_coleta.py'
        Executar-A2 sonda 'executor.py sondar'
        if ($A4) {
            Add-Type -TypeDefinition @"
using System.Runtime.InteropServices;
public class EnergiaA4 {
    [DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint estado);
}
"@
            if (![EnergiaA4]::SetThreadExecutionState(2147483649)) { throw 'Energia' }
            try { Executar-CampanhaA4 }
            finally { $null = [EnergiaA4]::SetThreadExecutionState(2147483648) }
        } elseif ($A3) {
            Executar-A2 ausente 'a3.py ausente'
            Write-Host 'ATENCAO: testes de GPU comecam em 20 segundos. Prefira tarefas leves ate o fim.' -ForegroundColor Yellow
            try { [Console]::Beep(700,300) } catch { Write-Host 'Aviso sonoro indisponivel' }
            Start-Sleep -Seconds 20
            $null = Aguardar-RecursosA3 $true
            foreach ($motor in 'turbo8','turbo16','large','small','cpu') {
                Executar-A2 "prova-$motor" "a3.py prova $motor"
            }
            Copy-Item "$env:LOCALAPPDATA\Enuncy-A3\integridade.json" $destino
            $incompleta = $false
            $progresso = Abrir-ProgressoA3
            foreach ($fase in 'triagem','normal','carga') {
                New-Item -ItemType Directory -Path (Join-Path $destino $fase) | Out-Null
            }
            Executar-A2 retomar "retomar_a3.py ""$Raiz"" ""$destino"" ""$progresso"""
            $retomados = Get-Content -Raw (Join-Path $destino 'retomados.json') | ConvertFrom-Json
            Write-Host "Lotes recuperados: $(@($retomados.PSObject.Properties | ForEach-Object Name).Count)"
            foreach ($fundo in 'triagem','normal','carga') {
                if ($fundo -eq 'normal') {
                    Executar-A2 selecionar "resumo_a3.py ""$destino"" selecionar"
                    $lotes = @(Get-Content -LiteralPath (Join-Path $destino 'plano.txt'))
                    $formato = '^(turbo8|turbo16|small|large|cpu)-(integral|progressiva)-(sem|vad)-([0-2]-([1-9]|10)|[3-7]-0)$'
                    if ($lotes.Count -ne 210 -or ($lotes -notmatch $formato).Count -or
                        @($lotes | Sort-Object -Unique).Count -ne 210) { throw 'Plano invalido' }
                }
                Write-Host "Fase $fundo. Mantenha a GPU livre e evite tarefas pesadas." -ForegroundColor Yellow
                $serie = Join-Path $destino $fundo
                if ($fundo -eq 'carga') { [FundoA3]::Iniciar() }
                try {
                    if (!(Executar-FaseA3)) {
                        if ($fundo -eq 'triagem') { throw 'Triagem incompleta apos duas tentativas. Lotes aprovados salvos.' }
                        $incompleta = $true
                    }
                } finally { [FundoA3]::Parar() }
            }
            if ($incompleta) { throw 'Validacao incompleta. Confira as falhas preservadas.' }
            Executar-A2 resumo "resumo_a3.py ""$destino"""
        } else {
            $selo = Join-Path $pasta 'v2.lock'
            if (!(Test-Path -LiteralPath $selo)) {
                Executar-A2 congelar "executor.py v2 congelar ""$Raiz"""
                (Get-Item -LiteralPath $selo).IsReadOnly = $true
                Copy-Item -LiteralPath $selo -Destination $destino
            } else { throw 'Selo existente. Verifique a campanha antes de retomar.' }
            foreach ($rodada in 1,2) {
                Registrar-AmbienteA2
                Executar-A2 "rodada-$rodada" "executor.py v2 $rodada ""$Raiz"""
            }
        }
        $ok = $true
    } finally {
        $saida.WriteLine('FIM')
        $null = Receber-A2 '^RESTAURADO$'
        $restaurado = $true
        if ($ok -and $dedicado) {
            Rename-Item -LiteralPath (Join-Path $destino 'parcial.json') -NewName 'resumo.json'
        }
    }
} catch {
    if ($diario) { Registrar-A2 "Falha $($_.InvocationInfo.ScriptLineNumber) $($_.Exception.Message)" }
    Write-Host "Interrompido. $($_.Exception.Message)" -ForegroundColor Yellow
    $ok = $false
} finally {
    if ($pipe) { $pipe.Dispose() }
    if ($monitor) { $null = $monitor.WaitForExit(30000) }
    if ($trava) { $trava.Dispose() }
    if (!$Verificar) {
        if ($ok -and $restaurado) { Write-Host 'Rodadas concluidas.' -ForegroundColor Green }
        if ($monitor -and !$restaurado) { Write-Host 'Confira a restauracao do firewall e da auditoria.' }
        if ($A4) { Write-Host 'Confira o diario da A4.' }
        elseif ($A3 -or ($monitor -and !$restaurado)) { Read-Host 'Pressione Enter para fechar' | Out-Null }
        else { Read-Host 'Pode reconectar a internet. Pressione Enter para fechar' | Out-Null }
    }
}
if (!$ok) { exit 1 }
