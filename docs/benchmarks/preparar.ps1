# Executar uma vez como o usuario da coleta, sem elevacao.
$ErrorActionPreference = 'Stop'
$base = 'C:\Enuncy-Privado'
$raiz = Join-Path $base 'v1'
if (Test-Path -LiteralPath $base) { throw 'Destino ocupado. Nenhuma alteracao.' }
if ([Environment]::GetEnvironmentVariable('ENUNCY_V1','User') -or $env:ENUNCY_V1) {
    throw 'ENUNCY_V1 ja definida.'
}
$volume = [IO.DriveInfo]::new('C:\')
if ($volume.DriveType -ne 'Fixed' -or $volume.DriveFormat -ne 'NTFS') { throw 'Disco' }
$usuario = [Security.Principal.WindowsIdentity]::GetCurrent().User
$sistema = [Security.Principal.SecurityIdentifier]::new('S-1-5-18')
$acl = [Security.AccessControl.DirectorySecurity]::new()
$acl.SetAccessRuleProtection($true,$false)
foreach ($sid in @($usuario,$sistema)) {
    $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
        $sid,'FullControl','ContainerInherit,ObjectInherit','None','Allow'))
}
New-Item -ItemType Directory -Path $base | Out-Null
Set-Acl -LiteralPath $base -AclObject $acl
$efetiva = Get-Acl -LiteralPath $base
if (!$efetiva.AreAccessRulesProtected -or $efetiva.Access.Count -ne 2 -or
    $efetiva.GetAccessRules($true,$true,[Security.Principal.SecurityIdentifier]).Where({
        $_.IdentityReference -notin @($usuario,$sistema) -or $_.AccessControlType -ne 'Allow'
    }).Count) { throw 'Conferir ACL' }
foreach ($nome in 'contatos','documentos','v1','v1\pcm','v1\revisoes','v1\entrada') {
    New-Item -ItemType Directory -Path (Join-Path $base $nome) | Out-Null
}
Copy-Item -LiteralPath "$PSScriptRoot\consentimento.md" -Destination "$base\documentos"
[Environment]::SetEnvironmentVariable('ENUNCY_V1',$raiz,'User')
$env:ENUNCY_V1 = $raiz
python -B -S "$PSScriptRoot\coleta.py" iniciar
if ($LASTEXITCODE) { throw 'Falha na preparacao dos formularios' }
