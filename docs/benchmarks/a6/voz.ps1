# Windows PowerShell 5.1. Somente a frase fixa, sem microfone ou corpus.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$voz = New-Object System.Speech.Synthesis.SpeechSynthesizer
$pcm = New-Object IO.MemoryStream
try {
    $voz.SelectVoice('Microsoft Maria Desktop')
    $formato = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(16000,16,1)
    $voz.SetOutputToAudioStream($pcm,$formato)
    $voz.Speak('Hoje vamos testar a primeira palavra. Guarde o rascunho e aguarde cinco minutos.')
    $voz.SetOutputToNull()
    if ($pcm.Length -lt 32000) { throw 'Audio insuficiente' }
    $arquivo = Join-Path $PSScriptRoot 'controle.tmp'
    $saida = [IO.File]::Open($arquivo,'CreateNew','Write','None')
    try { $pcm.WriteTo($saida) } finally { $saida.Dispose() }
    Get-FileHash -LiteralPath $arquivo | Select-Object -ExpandProperty Hash
} finally {
    $voz.Dispose()
    $pcm.Dispose()
}
