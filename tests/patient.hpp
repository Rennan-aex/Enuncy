#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>

// A automação do Windows desiste em 2 segundos de uma janela que ainda está desenhando, e o teste concluiria que falta um controle.
inline HRESULT patient(IUIAutomation* api) {
    Microsoft::WRL::ComPtr<IUIAutomation2> limits;
    const auto known = api->QueryInterface(IID_PPV_ARGS(&limits));
    return SUCCEEDED(known) ? limits->put_ConnectionTimeout(20000) : known;
}
