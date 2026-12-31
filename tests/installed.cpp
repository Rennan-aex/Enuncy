// Fica no lugar de enuncy.exe nos testes do instalador. Responde ao pedido de fechar como o programa e apaga os dados com o código dele,
// mas só na pasta que o teste diz. Sem essa pasta, não faz nada.
// installed --open texto|vazio|mudo   abre uma janela que ninguém vê, até ser fechada
// installed --erase-data              o pedido do desinstalador
#include "host.hpp"
#include "removal.hpp"

#include <string_view>

using namespace enuncy;
using namespace std::literals;

namespace {
std::wstring_view state;

LRESULT CALLBACK answer(HWND window, UINT message, WPARAM w, LPARAM l) {
    static const auto leave = RegisterWindowMessageW(leave_message);
    if (message == leave) {
        if (state == L"mudo") return 0;
        if (state == L"texto") return static_cast<LRESULT>(Leave::staying);
        if (w == 1) PostMessageW(window, WM_CLOSE, 0, 0);
        return static_cast<LRESULT>(Leave::leaving);
    }
    if (message == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcW(window, message, w, l);
}
std::wstring variable(const wchar_t* name) {
    wchar_t text[1024]{};
    const auto size = GetEnvironmentVariableW(name, text, 1024);
    return size && size < 1024 ? std::wstring(text, size) : std::wstring{};
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR line, int) {
    const std::wstring_view asked = line;
    const auto data = variable(L"ENUNCY_INSTALLED_DATA"), name = variable(L"ENUNCY_INSTALLED_NAME");
    if (data.empty() || name.empty()) return 90;
    if (asked == L"--erase-data") return static_cast<int>(erase_own_data(data, name.c_str()));
    if (!asked.starts_with(L"--open ")) return 91;
    state = asked.substr(7);
    const auto held = CreateMutexW(nullptr, FALSE, name.c_str());
    WNDCLASSW kind{};
    kind.lpfnWndProc = answer;
    kind.hInstance = instance;
    kind.lpszClassName = L"Enuncy.Host";
    if (!held || !RegisterClassW(&kind) || !CreateWindowExW(0, kind.lpszClassName, L"teste", 0, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr)) return 92;
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
    CloseHandle(held);
    return 0;
}
