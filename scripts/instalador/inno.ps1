<#
Prepara o Inno Setup que monta o instalador do Enuncy, em uma pasta só dele, sem administrador e fora da lista de programas.
Só baixa com -Baixar. Serve para quem compila: o programa e o instalador nunca chamam este script.

  powershell -ExecutionPolicy Bypass -File scripts\instalador\inno.ps1 -Destino D:\inno -Baixar
  powershell -ExecutionPolicy Bypass -File scripts\instalador\inno.ps1 -Destino D:\inno -Arquivo D:\baixados\innosetup-7.1.1-x64.exe

-Destino   Onde fica o Inno Setup. Precisa ser uma pasta nova ou vazia.
-Arquivo   O instalador oficial, já baixado.
-Baixar    Baixa da publicação do autor.
#>
param(
    [Parameter(Mandatory = $true)][string]$Destino,
    [string]$Arquivo = '',
    [switch]$Baixar
)
Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
$nome = 'innosetup-7.1.1-x64.exe'
$tamanho = 14336568
$soma = '8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0'
$origem = "https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/$nome"

$pasta = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destino).TrimEnd('\')
if ((Test-Path -LiteralPath $pasta) -and (Get-ChildItem -LiteralPath $pasta -Force | Select-Object -First 1)) { throw "A pasta não está vazia: $pasta" }
if (!$Arquivo) {
    if (!$Baixar) { throw 'Informe -Arquivo, com o instalador já baixado, ou -Baixar.' }
    $Arquivo = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N') + '-' + $nome)
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest -UseBasicParsing -Uri $origem -OutFile $Arquivo
}
$item = Get-Item -LiteralPath $Arquivo
if ($item.Length -ne $tamanho) { throw "Tamanho inesperado, $($item.Length) bytes: $Arquivo" }
if ((Get-FileHash -LiteralPath $Arquivo -Algorithm SHA256).Hash -ne $soma) { throw "SHA-256 inesperado: $Arquivo" }
$assinatura = Get-AuthenticodeSignature -LiteralPath $Arquivo
if ($assinatura.Status -ne 'Valid' -or $assinatura.SignerCertificate.Subject -notmatch 'Pyrsys B\.V\.') { throw "Assinatura inesperada: $($assinatura.Status)" }

$feito = Start-Process -FilePath $item.FullName -Wait -PassThru -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/PORTABLE=1', "/DIR=`"$pasta`""
$programa = Join-Path $pasta 'ISCC.exe'
if ($feito.ExitCode -or !(Test-Path -LiteralPath $programa)) { throw "O Inno Setup não ficou pronto. Código $($feito.ExitCode)." }
Write-Output "Inno Setup 7.1.1 em $pasta"
