# Compilar o iniciador local. A janela permanece aberta ao final.
$ErrorActionPreference = 'Stop'
$desktop = [Environment]::GetFolderPath('Desktop')
$exe = Join-Path $desktop 'Enuncy A5.exe'
if ((Test-Path $exe) -or $desktop -match 'OneDrive|Dropbox|Google Drive') { throw 'Confira o destino' }
$painel = (Join-Path $PSScriptRoot 'painel.ps1').Replace('"','""')
Add-Type -OutputAssembly $exe -OutputType ConsoleApplication -TypeDefinition @"
using System.Diagnostics;
class EnuncyA5 {
    public static int Main() {
        var cmd = new ProcessStartInfo(@"$PSHOME\powershell.exe", @"-NoProfile -File ""$painel""");
        cmd.UseShellExecute = false;
        using (var p = Process.Start(cmd)) {
            p.WaitForExit();
            return p.ExitCode;
        }
    }
}
"@
Start-Process -FilePath $exe -WindowStyle Normal
