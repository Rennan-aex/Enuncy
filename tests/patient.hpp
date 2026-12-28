#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>

// A automação do Windows desiste em 2 segundos de uma janela que ainda está desenhando, e o teste concluiria que falta um controle.
// O outro prazo é o de cada pedido. Mudar um destino grava o arquivo dentro dele, e um disco ocupado pode demorar.
// Os dois valem para o processo inteiro. O programa, no mesmo processo, põe 1 segundo para ler o campo de destino (src/field.cpp).
// Quem usa a automação com o programa aberto precisa repor os prazos antes de cada pedido.
inline HRESULT patient(IUIAutomation* api) {
    Microsoft::WRL::ComPtr<IUIAutomation2> limits;
    const auto known = api->QueryInterface(IID_PPV_ARGS(&limits));
    if (FAILED(known)) return known;
    const auto connected = limits->put_ConnectionTimeout(20000);
    return FAILED(connected) ? connected : limits->put_TransactionTimeout(20000);
}
