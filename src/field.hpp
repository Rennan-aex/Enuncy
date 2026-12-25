#pragma once
// O que se pergunta a outro programa sobre a janela e o campo dele. Chamar fora da thread da janela, porque pode demorar.
#include "destination.hpp"

#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>

#include <map>

namespace enuncy::field {
using Microsoft::WRL::ComPtr;

// Já carregada, com prazos e sem mexer no foco. Vazia sem automação.
ComPtr<IUIAutomation> automation();
HWND focus_of(DWORD thread);
bool responds(HWND window, DWORD limit);
// Confere processo, thread, início e nível, e completa o nome. names guarda os já lidos do disco.
Barrier reach(Destination& at, std::map<std::wstring, std::wstring>* names = nullptr);

// Arquivo do programa, sem pasta nem extensão. Só pergunta ao Windows, sem esperar o programa nem o disco.
std::wstring program_of(DWORD process);

struct Seen {
    bool ok = false, secret = false, editable = false, terminal = false;
    std::vector<int> id;
    ComPtr<IUIAutomationElement> element;
};
// O campo com foco. Só a identidade e o tipo: o conteúdo nunca é pedido. known evita subir a árvore de um campo conhecido.
Seen look(IUIAutomation* api, HWND window, HWND focus, const std::vector<int>& known);
} // namespace enuncy::field
