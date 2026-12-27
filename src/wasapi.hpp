#pragma once

#include "capture.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmreg.h>
#include <string>

namespace enuncy {
struct StreamPlan {
    WAVEFORMATEXTENSIBLE request;
    SourceFormat output;
    // O Windows converte taxa, canais ou codificação antes da entrega.
    bool converted;
};
StreamPlan plan_stream(const WAVEFORMATEX& mix);
CaptureError capture_error(HRESULT result);

// Dispositivo padrão de entrada no momento da abertura, em modo compartilhado. Com o identificador do Windows, só aquele
// microfone: se ele sumir, a abertura falha e nenhum outro é usado. Criar a fonte não acessa o microfone.
std::unique_ptr<CaptureSource> wasapi_source(const std::wstring& microphone = {});
// Os microfones ligados agora, sem abrir nenhum. chosen só serve para saber o nome dele se ele sumiu.
Microphones wasapi_microphones(const std::string& chosen);
// Carrega agora o que a primeira abertura carregaria. Só consulta a saída de som, sem fluxo e sem microfone.
void wasapi_warm();
} // namespace enuncy
