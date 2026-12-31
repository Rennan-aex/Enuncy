<#
Monta a pasta dos motores do Enuncy, com cada arquivo conferido por SHA-256, ou só confere uma pasta pronta.
Só baixa com -Baixar. O programa nunca chama este script.

  powershell -ExecutionPolicy Bypass -File scripts\motores\montar.ps1 -Destino D:\motores -Origem D:\baixados
  powershell -ExecutionPolicy Bypass -File scripts\motores\montar.ps1 -Destino D:\motores -Baixar D:\baixados -Revisor
  powershell -ExecutionPolicy Bypass -File scripts\motores\montar.ps1 -Destino D:\motores -Conferir

-Destino   A pasta motores. Recebe fala, licencas e, com -Revisor, revisor.
-Origem    Pastas que já têm os arquivos, soltos ou nos pacotes oficiais, separadas por ponto e vírgula. Só são lidas.
-Baixar    Pasta onde guardar o que faltar, baixado das origens oficiais.
-Revisor   Inclui o Qwen, que é opcional. Sem isto, só o Whisper.
-Conferir  Não copia nem baixa nada.
-Lista     Só para os testes: outra lista de arquivos.
#>
param(
    [Parameter(Mandatory = $true)][string]$Destino,
    [string]$Origem = '',
    [string]$Baixar = '',
    [switch]$Revisor,
    [switch]$Conferir,
    [string]$Lista = ''
)
Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem

function Completo([string]$caminho) { $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($caminho).TrimEnd('\') }
function Atalho($item) { [bool]($item.Attributes -band [IO.FileAttributes]::ReparsePoint) }
function Item([string]$caminho) { Get-Item -LiteralPath $caminho -Force -ErrorAction SilentlyContinue }
function Hexa([byte[]]$bytes) { [BitConverter]::ToString($bytes).Replace('-', '').ToLowerInvariant() }

# Lê até o fim e devolve o SHA-256. Com $para, também copia.
function Passar([IO.Stream]$de, $para) {
    $conta = New-Object Security.Cryptography.SHA256CryptoServiceProvider
    try {
        $bloco = New-Object byte[] (4MB)
        while (($lidos = $de.Read($bloco, 0, $bloco.Length)) -gt 0) {
            [void]$conta.TransformBlock($bloco, 0, $lidos, $null, 0)
            if ($para) { $para.Write($bloco, 0, $lidos) }
        }
        [void]$conta.TransformFinalBlock($bloco, 0, 0)
        Hexa $conta.Hash
    } finally { $conta.Dispose() }
}
function Resumo([string]$caminho) {
    $arquivo = [IO.File]::Open($caminho, 'Open', 'Read', 'Read')
    try { Passar $arquivo $null } finally { $arquivo.Dispose() }
}
function Texto([string]$caminho) { [IO.File]::ReadAllText($caminho).Replace("`r", '') }

$dados = Get-Content -LiteralPath $(if ($Lista) { $Lista } else { Join-Path $PSScriptRoot 'arquivos.json' }) -Raw -Encoding UTF8 | ConvertFrom-Json
$Destino = Completo $Destino
$motores = @('fala')
if ($Revisor -or ($Conferir -and (Test-Path -LiteralPath (Join-Path $Destino 'revisor')))) { $motores += 'revisor' }

# O que está na pasta e não deveria, ou é um atalho para outro lugar. Não abre nenhum arquivo.
function Sobras([bool]$montando) {
    $raiz = Item $Destino
    if (!$raiz) { return }
    if ((Atalho $raiz) -or !$raiz.PSIsContainer) { return "atalho, ou não é uma pasta: $Destino" }
    # Ao montar só o Whisper, um Qwen que já estava lá continua.
    $daqui = if ($montando) { @('fala', 'revisor') } else { $motores }
    $pastas = @('licencas') + $daqui
    $certos = @($daqui | ForEach-Object { "licencas/$_.txt" })
    foreach ($motor in $daqui) {
        foreach ($um in $dados.$motor) {
            $certos += "$motor/$($um.nome)"
            if ($um.nome.Contains('/')) { $pastas += "$motor/$($um.nome.Split('/')[0])" }
        }
    }
    $fila = New-Object Collections.Generic.Queue[string]
    $fila.Enqueue('')
    while ($fila.Count) {
        $aqui = $fila.Dequeue()
        foreach ($item in Get-ChildItem -LiteralPath (Join-Path $Destino $aqui) -Force) {
            $nome = ($aqui + '/' + $item.Name).TrimStart('/')
            if (Atalho $item) { "atalho para outro lugar: $nome" }
            elseif ($item.PSIsContainer) { if ($pastas -contains $nome) { $fila.Enqueue($nome) } else { "a mais: $nome" } }
            # O resto de uma montagem interrompida é deste script.
            elseif ($certos -notcontains $nome -and !($montando -and $nome.EndsWith('.parte') -and $certos -contains $nome.Substring(0, $nome.Length - 6))) { "a mais: $nome" }
        }
    }
}

# Vazio se o arquivo é o esperado. Senão, o que há de errado.
function Defeito([string]$nome, $um) {
    $item = Item (Join-Path $Destino $nome)
    if (!$item) { return "falta: $nome" }
    if ($item.Length -ne $um.bytes) { return "cortado, ou com outro tamanho: $nome" }
    if ((Resumo $item.FullName) -ne $um.sha256) { return "trocado: $nome" }
}

function Recusar([string]$titulo, $problemas) {
    Write-Host $titulo
    $problemas | ForEach-Object { Write-Host "  $_" }
    exit 1
}

# Os arquivos das pastas de origem, sem seguir atalhos.
function Procurar([string[]]$pastas) {
    $fila = New-Object Collections.Generic.Queue[string]
    foreach ($pasta in $pastas) {
        if (!(Test-Path -LiteralPath $pasta -PathType Container)) { Recusar 'Pasta de origem não encontrada:' $pasta }
        $fila.Enqueue($pasta)
    }
    while ($fila.Count) {
        foreach ($item in Get-ChildItem -LiteralPath $fila.Dequeue() -Force -ErrorAction SilentlyContinue) {
            if (Atalho $item) { $script:atalhos += $item.FullName }
            elseif (!$item.PSIsContainer) { $item }
            # O destino pode estar dentro da origem.
            elseif ($item.FullName -ne $Destino) { $fila.Enqueue($item.FullName) }
        }
    }
}

# Copia de $de para o lugar, e só troca o que estava lá se o conteúdo for o esperado.
function Trazer([IO.Stream]$de, [string]$nome, $um) {
    $para = Join-Path $Destino $nome
    [void][IO.Directory]::CreateDirectory((Split-Path $para))
    $parte = "$para.parte"
    try {
        $saida = [IO.File]::Open($parte, 'Create', 'Write', 'None')
        try { $achado = Passar $de $saida } finally { $saida.Dispose() }
        if ($achado -ne $um.sha256) { return $false }
        if (Test-Path -LiteralPath $para) { [IO.File]::Delete($para) }
        [IO.File]::Move($parte, $para)
        return $true
    } finally { if (Test-Path -LiteralPath $parte) { [IO.File]::Delete($parte) } }
}

# Verdadeiro se o arquivo saiu de algum destes. O nome não importa, só o conteúdo.
function Achar($arquivos, [string]$nome, $um) {
    $folha = $um.nome.Split('/')[-1]
    $soltos = @($arquivos | Where-Object { $_.Length -eq $um.bytes } | Sort-Object { $_.Name -ne $folha })
    foreach ($solto in $soltos) {
        $de = [IO.File]::Open($solto.FullName, 'Open', 'Read', 'Read')
        try { if (Trazer $de $nome $um) { return $true } } finally { $de.Dispose() }
        $script:errados += "trocado: $($solto.FullName)"
    }
    if ($um.PSObject.Properties['dentro']) {
        $pacote = $dados.origens | Where-Object { $_.nome -eq $um.origem }
        foreach ($zip in @($arquivos | Where-Object { $_.Length -eq $pacote.bytes })) {
            try { $aberto = [IO.Compression.ZipFile]::OpenRead($zip.FullName) } catch { $script:errados += "trocado: $($zip.FullName)"; continue }
            try {
                $entrada = $aberto.GetEntry($um.dentro)
                if ($entrada) {
                    $de = $entrada.Open()
                    try { if (Trazer $de $nome $um) { return $true } } finally { $de.Dispose() }
                }
                $script:errados += "trocado: $($zip.FullName)"
            } catch [IO.InvalidDataException] { $script:errados += "trocado: $($zip.FullName)" } finally { $aberto.Dispose() }
        }
        foreach ($zip in @($arquivos | Where-Object { $_.Name -eq $pacote.nome -and $_.Length -ne $pacote.bytes })) { $script:errados += "cortado, ou com outro tamanho: $($zip.FullName)" }
    }
    foreach ($outro in @($arquivos | Where-Object { $_.Name -eq $folha -and $_.Length -ne $um.bytes })) { $script:errados += "cortado, ou com outro tamanho: $($outro.FullName)" }
    foreach ($outro in @($script:atalhos | Where-Object { (Split-Path $_ -Leaf) -eq $folha })) { $script:errados += "atalho para outro lugar: $outro" }
    return $false
}

function Espaco([string]$pasta, [long]$bytes) {
    $livre = (New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($pasta))).AvailableFreeSpace
    if ($livre -lt $bytes + 100MB) { Recusar 'Falta espaço no disco:' ('{0:n1} GB para {1}, e há {2:n1} GB livres' -f ($bytes / 1GB), $pasta, ($livre / 1GB)) }
}

# Um arquivo oficial inteiro, conferido. Continua de onde parou.
function Buscar($origem, [string]$pasta) {
    $para = Join-Path $pasta $origem.nome
    if ((Test-Path -LiteralPath $para) -and (Item $para).Length -eq $origem.bytes -and (Resumo $para) -eq $origem.sha256) { return }
    Write-Host ('Baixando {0}, {1:n1} GB, de {2}' -f $origem.nome, ($origem.bytes / 1GB), $origem.url)
    $parte = "$para.parte"
    if (!(Test-Path -LiteralPath $parte) -or (Item $parte).Length -ne $origem.bytes) {
        # O teste usa arquivos locais. A lista oficial só aceita https.
        $modo = if ($Lista) { '=https,file' } else { '=https' }
        & "$env:SystemRoot\System32\curl.exe" -fL --proto $modo --proto-redir '=https' --connect-timeout 45 --speed-limit 1024 --speed-time 180 --retry 5 -C - -o $parte $origem.url
        if ($LASTEXITCODE) { Recusar 'Não deu para baixar. Rode de novo para continuar de onde parou:' $origem.url }
    }
    if ((Resumo $parte) -ne $origem.sha256) {
        [IO.File]::Delete($parte)
        Recusar 'O arquivo baixado não é o esperado, e foi apagado:' $origem.nome
    }
    if (Test-Path -LiteralPath $para) { [IO.File]::Delete($para) }
    [IO.File]::Move($parte, $para)
}

$script:atalhos = @()
$script:errados = @()
# Os que já estavam certos ao começar. Não são lidos duas vezes.
$lidos = @{}
$sobras = @(Sobras (!$Conferir))
if ($sobras) { Recusar 'A pasta não foi aceita, e nada mudou nela:' $sobras }

if (!$Conferir) {
    $falta = @()
    foreach ($motor in $motores) {
        foreach ($um in $dados.$motor) {
            $nome = "$motor/$($um.nome)"
            if (Defeito $nome $um) { $falta += @{ nome = $nome; um = $um } } else { $lidos[$nome] = $true }
        }
    }
    if ($falta) {
        [long]$bytes = 0
        $falta | ForEach-Object { $bytes += $_.um.bytes }
        Espaco $Destino $bytes
        if ($Origem) {
            $arquivos = @(Procurar @($Origem.Split(';') | Where-Object { $_ } | ForEach-Object { Completo $_ }))
            $falta = @($falta | Where-Object { Write-Host "Montando $($_.nome)"; !(Achar $arquivos $_.nome $_.um) })
        }
        if ($falta -and $Baixar) {
            $Baixar = Completo $Baixar
            [void][IO.Directory]::CreateDirectory($Baixar)
            $nomes = @($falta | ForEach-Object { $_.um.origem } | Select-Object -Unique)
            $origens = @($dados.origens | Where-Object { $nomes -contains $_.nome })
            [long]$bytes = 0
            $origens | ForEach-Object { $bytes += $_.bytes }
            Espaco $Baixar $bytes
            $origens | ForEach-Object { Buscar $_ $Baixar }
            $arquivos = @(Procurar @($Baixar))
            $falta = @($falta | Where-Object { Write-Host "Montando $($_.nome)"; !(Achar $arquivos $_.nome $_.um) })
        }
        if ($falta) {
            $avisos = @($falta | ForEach-Object { "falta: $($_.nome)" }) + @($script:errados | Select-Object -Unique)
            $nomes = @($falta | ForEach-Object { $_.um.origem } | Select-Object -Unique)
            $avisos += 'origens oficiais, para baixar à mão ou com -Baixar <pasta>:'
            $avisos += @($dados.origens | Where-Object { $nomes -contains $_.nome } | ForEach-Object { $_.url })
            Recusar 'Não deu para completar a pasta:' $avisos
        }
    }
    [void][IO.Directory]::CreateDirectory((Join-Path $Destino 'licencas'))
    foreach ($motor in $motores) { [IO.File]::Copy((Join-Path $PSScriptRoot "$motor.txt"), (Join-Path $Destino "licencas\$motor.txt"), $true) }
    # Um resto de antes, de um arquivo que já está certo.
    Get-ChildItem -LiteralPath $Destino -Recurse -Force -Filter '*.parte' | ForEach-Object { [IO.File]::Delete($_.FullName) }
}

# A palavra final é sempre da leitura do que ficou na pasta.
if (!(Test-Path -LiteralPath $Destino)) { Recusar 'Pasta não encontrada:' $Destino }
$problemas = @(Sobras (!$Conferir))
$contados = 0
foreach ($motor in $motores) {
    foreach ($um in $dados.$motor) {
        $defeito = if (!$lidos.ContainsKey("$motor/$($um.nome)")) { Defeito "$motor/$($um.nome)" $um }
        if ($defeito) { $problemas += $defeito } else { $contados++ }
    }
    $licenca = Join-Path $Destino "licencas\$motor.txt"
    if (!(Test-Path -LiteralPath $licenca)) { $problemas += "falta: licencas/$motor.txt" }
    elseif ((Texto $licenca) -ne (Texto (Join-Path $PSScriptRoot "$motor.txt"))) { $problemas += "trocado: licencas/$motor.txt" }
}
if ($problemas) { Recusar 'A pasta não foi aceita:' $problemas }
Write-Host "Pronto. $contados arquivos conferidos em $($motores -join ' e '): $Destino"
if (!$Conferir) { Write-Host "Não mova nem apague essa pasta. O instalador do Enuncy vai ao lado dela, em: $(Split-Path -Parent $Destino)" }
exit 0
