"""Texto de referência do adaptador da A3 para cada PCM da pasta. Uso: reference_a3.py <motor> <modelo> <pasta>."""
import ctypes as ct
import os
import sys
from pathlib import Path


def main():
    base, model, folder = Path(sys.argv[1]).resolve(), sys.argv[2], Path(sys.argv[3])
    libraries = base / "cuda"
    os.add_dll_directory(str(libraries))
    ggml = ct.CDLL(str(libraries / "ggml.dll"))
    ct.CDLL(str(libraries / "ggml-cuda.dll"))
    ggml.ggml_backend_load_all_from_path.argtypes = [ct.c_char_p]
    ggml.ggml_backend_load_all_from_path.restype = None
    ggml.ggml_backend_load_all_from_path(os.fsencode(libraries))
    ggml.ggml_backend_dev_by_name.argtypes, ggml.ggml_backend_dev_by_name.restype = [ct.c_char_p], ct.c_void_p
    if not ggml.ggml_backend_dev_by_name(b"CUDA0"):
        sys.exit("CUDA indisponível")
    adapter = ct.CDLL(str(libraries / "a3.dll"))
    adapter.abrir.argtypes, adapter.abrir.restype = [ct.c_char_p, ct.c_int], ct.c_void_p
    emit = ct.CFUNCTYPE(None, ct.c_int, ct.c_int, ct.c_char_p)
    adapter.transcrever.argtypes = [ct.c_void_p, ct.c_void_p, ct.c_int, ct.c_char_p, emit]
    context = adapter.abrir(os.fsencode(base / model), 1)
    if not context:
        sys.exit("Modelo não carregou")
    for path in sorted(folder.glob("*.pcm")):
        audio, parts = path.read_bytes(), []
        if adapter.transcrever(context, audio, len(audio) // 2, os.fsencode(base / "vad.bin"),
                               emit(lambda _begin, _end, text: parts.append(text))):
            sys.exit(f"Falha em {path.name}")
        # Mesma normalização do adaptador novo, sem o espaço final.
        path.with_suffix(".a3").write_bytes(b"".join(parts).strip())


if __name__ == "__main__":
    main()
