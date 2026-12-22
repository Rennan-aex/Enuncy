# Windows PowerShell 5.1. Gera PCM mono de 16 kHz e 16 bits com a voz local, sem microfone nem rede.
param([Parameter(Mandatory)][string]$Pasta)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$casos = [ordered]@{
    curto = 'Agora salve o texto.'
    cotidiano = 'Hoje vamos testar a primeira palavra. Guarde o rascunho e aguarde cinco minutos.'
    longo = @'
Bom dia. Este é um ditado longo para medir a transcrição. Primeiro, a equipe revisou o plano da semana e separou três tarefas.
A primeira tarefa é conferir os números do relatório. O total foi de quarenta e dois itens, não de cinquenta.
A segunda tarefa é responder à mensagem da Marina. Ela perguntou se a reunião continua na quinta-feira, às nove e meia da manhã.
A terceira tarefa é organizar os arquivos do projeto. Não apague nada antes de fazer uma cópia.
Depois do almoço, vamos testar o programa em dois computadores. Um deles tem placa de vídeo e o outro não tem.
Se o teste falhar, anote o horário, o nome do arquivo e a mensagem de erro. Não tente repetir sem anotar.
No fim do dia, escreva um resumo curto. Diga o que funcionou, o que não funcionou e o que ainda falta fazer.
Também precisamos escolher uma data para a próxima entrega. A sugestão é dia vinte de janeiro, mas ainda não está confirmada.
Por último, lembre de desligar o computador e guardar os cabos na caixa azul. Obrigado e até amanhã.
'@
}
New-Item -ItemType Directory -Force -Path $Pasta | Out-Null
foreach ($nome in $casos.Keys) {
    $voz = New-Object System.Speech.Synthesis.SpeechSynthesizer
    $pcm = New-Object IO.MemoryStream
    try {
        $voz.SelectVoice('Microsoft Maria Desktop')
        $voz.SetOutputToAudioStream($pcm, (New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(16000, 16, 1)))
        $voz.Speak($casos[$nome])
        $voz.SetOutputToNull()
        if ($pcm.Length -lt 16000) { throw 'Audio insuficiente' }
        [IO.File]::WriteAllBytes((Join-Path $Pasta "$nome.pcm"), $pcm.ToArray())
        '{0} {1:N2} s' -f $nome, ($pcm.Length / 32000)
    } finally {
        $voz.Dispose()
        $pcm.Dispose()
    }
}
