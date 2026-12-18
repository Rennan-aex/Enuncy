# Requer a base privada criada por preparar.ps1 e FFmpeg local.
$ErrorActionPreference = 'Stop'
$base = 'C:\Enuncy-Privado'
$r = Join-Path $base 'v2'
$desktop = [Environment]::GetFolderPath('Desktop')
$link = Join-Path $desktop 'Enuncy A2.lnk'
$acl = Get-Acl -LiteralPath $base
$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
if (!$acl.AreAccessRulesProtected -or $acl.Access.Count -ne 2 -or
    $acl.GetAccessRules($true,$true,[Security.Principal.SecurityIdentifier]).Where({
        $_.IdentityReference.Value -notin @($sid,'S-1-5-18') -or $_.AccessControlType -ne 'Allow'
    }).Count -or ((Get-Item $base).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'ACL' }
if ($desktop -match 'OneDrive|Dropbox|Google Drive' -or (Test-Path $link) -or (Test-Path $r)) {
    throw 'Confira desktop e destinos'
}
$python = (Get-Command pythonw.exe).Source
Get-Command ffmpeg.exe | Out-Null
New-Item -ItemType Directory -Path $r | Out-Null
foreach ($nome in 'Tecnica','Gravacoes','Importar','Roteiros') {
    New-Item -ItemType Directory -Path "$r\$nome" | Out-Null
}
$n = 0
Get-Content "$PSScriptRoot\pessoal.txt" -Encoding UTF8 | ForEach-Object {
    $n++
    $_.Replace('|', [Environment]::NewLine) | Set-Content ("$r\Roteiros\p{0:00}.txt" -f $n) -Encoding UTF8
}
Copy-Item "$PSScriptRoot\pessoal.md" "$r\Leia primeiro.txt"
$anterior = $env:ENUNCY_V1
try {
    $env:ENUNCY_V1 = "$r\Tecnica"
    & "$PSScriptRoot\ambiente.ps1"
} finally {
    $env:ENUNCY_V1 = $anterior
}
$atalho = (New-Object -ComObject WScript.Shell).CreateShortcut("$r\Gravar.lnk")
$atalho.TargetPath = $python
$atalho.WorkingDirectory = "$env:SystemRoot\System32"
$atalho.Arguments = "-E -s -B -S `"$PSScriptRoot\janela.py`" `"$r`""
$atalho.Save()
Copy-Item "$r\Gravar.lnk" $link
