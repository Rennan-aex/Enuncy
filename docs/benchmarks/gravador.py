"""Captura explícita WinMM. O mapper do Windows negocia a conversão do dispositivo."""
import ctypes as ct
import io
import time
import wave

from validar import exigir


class Formato(ct.Structure):
    _pack_ = 1
    _fields_ = [("tipo", ct.c_ushort), ("canais", ct.c_ushort), ("hz", ct.c_uint32),
                ("taxa", ct.c_uint32), ("bloco", ct.c_ushort), ("bits", ct.c_ushort),
                ("extra", ct.c_ushort)]


class Cabecalho(ct.Structure):
    _fields_ = [("dados", ct.c_void_p), ("limite", ct.c_uint32), ("total", ct.c_uint32),
                ("usuario", ct.c_size_t), ("flags", ct.c_uint32), ("loops", ct.c_uint32),
                ("proximo", ct.c_void_p), ("reserva", ct.c_size_t)]


def capturar(segundos):
    import msvcrt
    api = ct.WinDLL("winmm")
    handle = ct.c_void_p()
    formato = Formato(1, 1, 16000, 32000, 2, 16, 0)
    buf = ct.create_string_buffer(32000 * segundos)
    cab = Cabecalho(ct.addressof(buf), len(buf))
    args = handle, ct.byref(cab), ct.sizeof(cab)
    exigir(api.waveInOpen(ct.byref(handle), -1, ct.byref(formato), 0, 0, 0) == 0,
           "dispositivo")
    try:
        exigir(api.waveInPrepareHeader(*args) == 0, "buffer")
        try:
            exigir(api.waveInAddBuffer(*args) == 0 and api.waveInStart(handle) == 0, "inicio")
            print("Gravando. Enter encerra. Ctrl+C descarta.", flush=True)
            limite = time.monotonic() + segundos
            while time.monotonic() < limite:
                if msvcrt.kbhit() and msvcrt.getwch() == "\r":
                    break
                time.sleep(.005)
            else:
                raise ValueError("tempo esgotado")
        finally:
            exigir(api.waveInReset(handle) == 0, "parada")
            exigir(api.waveInUnprepareHeader(*args) == 0, "liberacao")
    finally:
        api.waveInClose(handle)
    exigir(0 < cab.total < len(buf), "vazio ou limite atingido")
    return buf.raw[:cab.total]


def converter(dados):
    """WAV PCM inteiro mono/estéreo em 16 kHz para s16le mono, sem normalizar."""
    with wave.open(io.BytesIO(dados), "rb") as f:
        canais, largura, hz, n, codec, _ = f.getparams()
        exigir(codec == "NONE" and canais in (1, 2) and hz == 16000
               and largura in (1, 2, 3, 4) and 0 < n <= 180 * hz, "origem")
        bruto = f.readframes(n)
        passo = canais * largura
        exigir(len(bruto) == n * passo, "truncado")
    if passo == 2 and canais == 1:
        return bruto

    def valor(i):
        if largura == 1:
            return (bruto[i] - 128) << 8
        return int.from_bytes(bruto[i:i+largura], "little", signed=True) >> (8*(largura-2))

    pcm = bytearray()
    for i in range(0, len(bruto), passo):
        v = valor(i) if canais == 1 else (valor(i) + valor(i+largura)) // 2
        pcm.extend(v.to_bytes(2, "little", signed=True))
    return bytes(pcm)


def ouvir(pcm):
    import winsound
    buf = io.BytesIO()
    with wave.open(buf, "wb") as f:
        f.setparams((1, 2, 16000, 0, "NONE", ""))
        f.writeframes(pcm)
    winsound.PlaySound(buf.getvalue(), winsound.SND_MEMORY)
