"""Confere tamanho e SHA-256 dos arquivos do motor ou do revisor na pasta informada. Só lê, sem rede."""
import hashlib
import sys
from pathlib import Path

# whisper.cpp b5907 com CUDA 12.4, Turbo FP16, Large v3 Q8_0 e Silero 6.2.0. Manter igual a src/whisper_files.cpp.
FILES = {
    "cuda/ggml-base.dll": (698880, "b54a7ed111effca72ed1b9b06b826a246441539f05c54077c2358d32201ac25c"),
    "cuda/ggml.dll": (60416, "2f78d9b76139cec82e8b6e039e5e79167bd3f51382fd69032969b8b0d701fffe"),
    "cuda/whisper.dll": (1313792, "c7d9775804955884e1a12bb2cdefb92d66150e5ddd15fee9d665737cc380c842"),
    "cuda/ggml-cpu-haswell.dll": (984576, "8204e9a317921f307ae72bf66a7b1551fb67c9bcfa3e771f7fbfcffe97c6859c"),
    "cuda/cudart64_12.dll": (553984, "d28e42265da7462162a54da6b7a99ea4fa2caf8139d862bb500db875d0b32dfc"),
    "cuda/cublasLt64_12.dll": (473551360, "2a896460bef60ed57ef32b0875812f355a6984e671d638bb632f5e8c1d7a831f"),
    "cuda/cublas64_12.dll": (100033536, "e40202fe4223c1cd2d2dce7beec59e1ed61c7801bd827309183be9b50e358f4c"),
    "cuda/ggml-cuda.dll": (681573376, "8d3577a656c3cee098d59f607feb979f88b92512a7c07d58c928db40a92fcdff"),
    "ggml-large-v3-turbo.bin": (1624555275, "1fc70f774d38eb169993ac391eea357ef47c88757ef72ee5943879b7e8e2bc69"),
    "ggml-large-v3-q8_0.bin": (1656538283, "24bc434f372355688ab9a623077a63e5361a1c41f4d8d648977e39f9b060f09e"),
    "vad.bin": (885098, "2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987"),
}

# llama.cpp b13519 com CUDA 12.4 e Qwen3-4B-Instruct-2507 Q4_K_M. Manter igual a src/llama_files.cpp.
REVIEWER = {
    "cuda/libomp.dll": (856064, "1e4222f195d84e7355109d778e751dfe3c085e42c947f7fe3d7853181329dd40"),
    "cuda/ggml-base.dll": (889856, "675276aeb266fc0768d94d559f29894e0a2a6862b846f6aac1c22f6055ad15ed"),
    "cuda/ggml.dll": (78848, "741c356b22f30b262fdff8bcd27302f9434b8cd5954f5e6a8288c9bfc60b3358"),
    "cuda/llama.dll": (4687872, "2e89ab62819efcbd75fc9523ac7ac513168576184694bc8ddf3d843f18471de2"),
    "cuda/ggml-cpu-haswell.dll": (1553920, "cf756fdbb954519d47cb1a0ea98f5815e05663e83cab09780137355e3c80be8c"),
    "cuda/cudart64_12.dll": (553984, "d28e42265da7462162a54da6b7a99ea4fa2caf8139d862bb500db875d0b32dfc"),
    "cuda/cublasLt64_12.dll": (473551360, "2a896460bef60ed57ef32b0875812f355a6984e671d638bb632f5e8c1d7a831f"),
    "cuda/cublas64_12.dll": (100033536, "e40202fe4223c1cd2d2dce7beec59e1ed61c7801bd827309183be9b50e358f4c"),
    "cuda/ggml-cuda.dll": (835443712, "e59b978aea61defcd20d6f777eaf6e6adcf836a93df7a406357423e1b96056f1"),
    "Qwen3-4B-Instruct-2507-Q4_K_M.gguf": (2497281120, "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597"),
}


def main():
    arguments = sys.argv[1:]
    files = REVIEWER if "--revisor" in arguments else FILES
    if files is REVIEWER:
        arguments.remove("--revisor")
    if len(arguments) != 1:
        sys.exit("Uso: python scripts/check_engine.py [--revisor] <pasta>")
    root = Path(arguments[0])
    for name, (size, digest) in files.items():
        path = root / name
        if not path.is_file() or path.stat().st_size != size:
            sys.exit(f"Ausente ou com outro tamanho: {name}")
        with path.open("rb") as file:
            if hashlib.file_digest(file, "sha256").hexdigest() != digest:
                sys.exit(f"Hash divergente: {name}")
    print(f"{len(files)} arquivos {'do revisor' if files is REVIEWER else 'do motor'} conferidos.")


if __name__ == "__main__":
    main()
