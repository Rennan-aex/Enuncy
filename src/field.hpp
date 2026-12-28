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
    // O programa ainda não sabe dizer onde está o cursor.
    bool dozing = false;
    std::vector<int> id;
    ComPtr<IUIAutomationElement> element;
};
// O campo com foco. Só a identidade e o tipo: o conteúdo nunca é pedido. known evita subir a árvore de um campo conhecido.
Seen look(IUIAutomation* api, HWND window, HWND focus, const std::vector<int>& known);

// Onde estão o campo com foco e o cursor dele. Só as posições. Vazio para uma senha ou sem campo de texto.
std::optional<RECT> spot_of(IUIAutomation* api, HWND window);

// O site em volta de um campo. Só os documentos de um navegador dizem o endereço, e dele fica só o nome do site.
Site page_of(IUIAutomation* api, IUIAutomationElement* element);

// Há uma lista de sugestões aberta junto do campo, como a de menções. Nela, Enter escolhe um item em vez de enviar.
// unknown: o programa não respondeu, ou algo impede de ver. Uma lista sem nenhum sinal de acessibilidade não é reconhecida.
enum class Listed { no, yes, unknown };
Listed listed(IUIAutomation* api, HWND window, const Seen& seen);
} // namespace enuncy::field
