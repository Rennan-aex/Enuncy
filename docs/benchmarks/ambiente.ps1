# Inventario local sem identificadores pessoais. Requer uma GPU NVIDIA.
param([switch]$Consultar)
$ErrorActionPreference = 'Stop'
$cpu = Get-CimInstance Win32_Processor
$os = Get-CimInstance Win32_OperatingSystem
$ram = Get-CimInstance Win32_PhysicalMemory
$gpu = @(Get-CimInstance Win32_VideoController)
if ($gpu.Count -ne 1) { throw 'Conferir adaptadores' }
$disk = Get-Partition -DriveLetter C | Get-Disk
$mem = nvidia-smi --query-gpu=memory.total --format=csv,noheader,nounits
if ($LASTEXITCODE -or $mem -notmatch '^\d+$') { throw 'Conferir VRAM' }
$info = (nvidia-smi) -join ' '
if ($info -notmatch 'CUDA (?:UMD )?Version:\s*([\d.]+)') { throw 'Conferir driver' }
$cuda = $Matches[1]
$energia = powercfg /getactivescheme
if ($LASTEXITCODE) { throw 'Conferir energia' }
$dados = [ordered]@{
    cpu = $cpu.Name.Trim()
    nucleos = [int]$cpu.NumberOfCores
    windows = "$($os.Caption) $($os.Version) $($os.OSArchitecture)"
    ram = ($ram | ForEach-Object { "$($_.Capacity) B SMBIOS $($_.SMBIOSMemoryType) $($_.ConfiguredClockSpeed) MHz" }) -join ', '
    ram_bytes = [long]$os.TotalVisibleMemorySize * 1024
    disco = "$($disk.FriendlyName) $($disk.BusType)"
    gpu = $gpu[0].Name
    vram_bytes = [long]$mem * 1MB
    driver = $gpu[0].DriverVersion
    cuda = "driver suporta $cuda (sem motor)"
    energia = "$energia"
    python = (python -B -S --version)
    fundo = $null
    reinicio = $null
}
if ($Consultar) { return $dados }
$env:ENUNCY_INVENTARIO = $dados | ConvertTo-Json
try {
    python -B -S "$PSScriptRoot\coleta.py" ambiente
    if ($LASTEXITCODE) { throw 'Confira a raiz e preserve o inventario anterior' }
} finally {
    Remove-Item Env:ENUNCY_INVENTARIO
}
