// Destino do ditado com janelas de outro processo, em área de trabalho separada da pessoa. Nada é escrito nelas.
#include "destination.hpp"
#include "field.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string_view>

#include <wrl/implements.h>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
constexpr int first = 101, second = 102, secret = 103, button = 104, fixed = 105;
// Partes de uma página do Firefox: o campo, a lista, uma sugestão dela, outro campo e a janela que ainda não sabe do cursor.
constexpr int combo = 106, choices = 107, option = 108, combo2 = 109, blank = 110;
// Pedidos do teste à janela: foco, trocar a aba, liberar a escrita e segurar a automação.
constexpr UINT focus = WM_APP + 1, tab = WM_APP + 3, release = WM_APP + 4, hold = WM_APP + 5, popup = WM_APP + 6, tie = WM_APP + 7, deafen = WM_APP + 8;
constexpr wchar_t title[] = L"Título particular";

LRESULT CALLBACK slow(HWND window, UINT message, WPARAM w, LPARAM l) {
    // Responde às mensagens comuns, mas não à automação.
    if (message == WM_GETOBJECT) Sleep(10000);
    return CallWindowProcW(reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window, GWLP_USERDATA)), window, message, w, l);
}
// Quantos campos dizem que controlam a lista.
int ties = 0;
// A consulta ao campo falha, como o Windows faz de vez em quando.
bool deaf = false;
struct Piece : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IRawElementProviderSimple, IValueProvider> {
    HWND window;
    int id;
    explicit Piece(HWND at) : window(at), id(GetDlgCtrlID(at)) {}
    bool edits() const { return id == combo || id == combo2; }
    STDMETHODIMP get_ProviderOptions(ProviderOptions* out) override { *out = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading); return S_OK; }
    STDMETHODIMP GetPatternProvider(PATTERNID pattern, IUnknown** out) override {
        *out = pattern == UIA_ValuePatternId && edits() ? static_cast<IUnknown*>(static_cast<IValueProvider*>(this)) : nullptr;
        if (*out) AddRef();
        return S_OK;
    }
    STDMETHODIMP GetPropertyValue(PROPERTYID property, VARIANT* out) override {
        out->vt = VT_EMPTY;
        if (deaf && property == UIA_IsPasswordPropertyId) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto text = [&](const wchar_t* words) { out->vt = VT_BSTR; out->bstrVal = SysAllocString(words); };
        if (property == UIA_FrameworkIdPropertyId) text(L"Gecko");
        else if (property == UIA_ControlTypePropertyId) {
            out->vt = VT_I4;
            out->lVal = edits() ? UIA_ComboBoxControlTypeId : id == choices ? UIA_ListControlTypeId : id == option ? UIA_ListItemControlTypeId : UIA_WindowControlTypeId;
        } else if (property == UIA_AriaRolePropertyId) text(edits() ? L"combobox" : id == choices ? L"listbox" : id == option ? L"option" : L"");
        else if (property == UIA_ControllerForPropertyId && (id == combo && ties > 0 || id == combo2 && ties > 1)) {
            const auto list = Microsoft::WRL::Make<Piece>(GetDlgItem(GetParent(window), choices));
            LONG at = 0;
            out->vt = VT_ARRAY | VT_UNKNOWN;
            out->parray = SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
            return SafeArrayPutElement(out->parray, &at, static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(list.Get())));
        }
        return S_OK;
    }
    STDMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** out) override { return UiaHostProviderFromHwnd(window, out); }
    STDMETHODIMP SetValue(LPCWSTR) override { return E_NOTIMPL; }
    STDMETHODIMP get_Value(BSTR* out) override { *out = SysAllocString(L"particular"); return S_OK; }
    STDMETHODIMP get_IsReadOnly(BOOL* out) override { *out = FALSE; return S_OK; }
};
LRESULT CALLBACK piece(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_GETOBJECT && static_cast<long>(l) == static_cast<long>(UiaRootObjectId))
        return UiaReturnRawElementProvider(window, w, l, Microsoft::WRL::Make<Piece>(window).Get());
    return DefWindowProcW(window, message, w, l);
}
HWND field(HWND window, const wchar_t* kind, int id, DWORD style, const wchar_t* text) {
    return CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 10, (id - 100) * 40, 400, 30, window,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
}
LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    // A sugestão fica dentro da lista.
    const auto item = GetDlgItem(w == option ? GetDlgItem(window, choices) : window, static_cast<int>(w));
    switch (message) {
    case tie: ties = static_cast<int>(w); return 1;
    case deafen: deaf = w != 0; return 1;
    case focus: SetFocus(item); return GetFocus() == item;
    case tab: DestroyWindow(item); SetFocus(field(window, L"EDIT", static_cast<int>(w), ES_AUTOHSCROLL, L"outra aba")); return 1;
    case release: SendMessageW(item, EM_SETREADONLY, FALSE, 0); return 1;
    case hold: SetWindowLongPtrW(item, GWLP_USERDATA, SetWindowLongPtrW(item, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(slow))); return 1;
    // Uma janela pequena por cima: perto do campo, longe dele, ou uma dica, que não toma teclas.
    case popup: {
        static HWND over;
        if (over) DestroyWindow(std::exchange(over, nullptr));
        if (!w) return 1;
        // Só o nome importa. A dica do Windows escolhe o próprio tamanho.
        constexpr wchar_t tip[] = L"tooltips_class32";
        WNDCLASSW kind{};
        kind.lpfnWndProc = DefWindowProcW;
        kind.hInstance = GetModuleHandleW(nullptr);
        kind.lpszClassName = tip;
        RegisterClassW(&kind);
        RECT r{};
        GetWindowRect(GetFocus(), &r);
        over = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, w == 3 ? tip : L"STATIC", L"", WS_POPUP, r.left, w == 2 ? r.bottom + 400 : r.bottom + 4, 200, 90, window, nullptr, kind.hInstance, nullptr);
        SetWindowPos(over, HWND_TOPMOST, 0, 0, 200, 90, SWP_NOMOVE | SWP_NOACTIVATE | (l ? 0 : SWP_SHOWWINDOW));
        return 1;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}
// Uma janela comum, com título e um campo só, para os roteiros na tela em uso. Ela vai para a frente e devolve o foco ao campo, como a de qualquer programa.
int stage() {
    WNDCLASSW type{};
    type.lpfnWndProc = [](HWND window, UINT message, WPARAM w, LPARAM l) -> LRESULT {
        const auto item = GetDlgItem(window, first);
        if (message == WM_SETFOCUS || message == focus) { SetFocus(item); return GetFocus() == item; }
        if (message == WM_SIZE) { MoveWindow(item, 8, 8, LOWORD(l) - 16, HIWORD(l) - 16, TRUE); return 0; }
        if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
        return DefWindowProcW(window, message, w, l);
    };
    type.hInstance = GetModuleHandleW(nullptr);
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    type.lpszClassName = L"Enuncy.Teste.Campo";
    RegisterClassW(&type);
    const auto window = CreateWindowExW(0, type.lpszClassName, L"Campo de teste", WS_OVERLAPPEDWINDOW, 40, 40, 560, 260, nullptr, nullptr, type.hInstance, nullptr);
    field(window, L"EDIT", first, ES_MULTILINE | ES_AUTOVSCROLL, L"");
    ShowWindow(window, SW_SHOWNOACTIVATE);
    std::printf("%llu\n", static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(window)));
    std::fflush(stdout);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    return 0;
}
int fields() {
    WNDCLASSW type{};
    type.lpfnWndProc = procedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Enuncy.Teste.Destino";
    RegisterClassW(&type);
    const auto window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName, title, WS_POPUP, 0, 0, 440, 260, nullptr, nullptr, type.hInstance, nullptr);
    field(window, L"EDIT", first, ES_AUTOHSCROLL, L"conteúdo particular");
    field(window, L"EDIT", second, ES_MULTILINE, L"");
    field(window, L"EDIT", secret, ES_PASSWORD, L"segredo");
    field(window, L"BUTTON", button, 0, L"ação");
    field(window, L"EDIT", fixed, ES_READONLY | ES_AUTOHSCROLL, L"");
    type.lpfnWndProc = piece;
    type.lpszClassName = L"Enuncy.Teste.Pagina";
    RegisterClassW(&type);
    for (const int id : {combo, choices, combo2, blank}) field(window, type.lpszClassName, id, 0, L"");
    field(GetDlgItem(window, choices), type.lpszClassName, option, 0, L"");
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    // A primeira linha da saída é o número da janela.
    std::printf("%llu\n", static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(window)));
    std::fflush(stdout);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    return 0;
}

struct Child {
    PROCESS_INFORMATION info{};
    HWND window{};
    Child() {
        wchar_t path[1024]{}, station[128]{}, desk[128]{};
        GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        auto line = L"\"" + std::wstring(path) + L"\" fields";
        GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, station, sizeof(station), nullptr);
        GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr);
        auto where = std::wstring(station) + L"\\" + desk;
        SECURITY_ATTRIBUTES shared{sizeof(shared), nullptr, TRUE};
        HANDLE read{}, write{};
        CreatePipe(&read, &write, &shared, 0);
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW start{sizeof(start)};
        start.lpDesktop = where.data();
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = start.hStdError = write;
        const bool ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &start, &info);
        CloseHandle(write);
        char text[32]{};
        DWORD size = 0;
        if (ok && ReadFile(read, text, sizeof(text) - 1, &size, nullptr)) window = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(std::strtoull(text, nullptr, 10)));
        CloseHandle(read);
    }
    ~Child() { end(); CloseHandle(info.hThread); CloseHandle(info.hProcess); }
    void end() { TerminateProcess(info.hProcess, 0); WaitForSingleObject(info.hProcess, 5000); }
    // Um programa travado não atende a janela.
    void freeze(bool on) const { if (on) SuspendThread(info.hThread); else ResumeThread(info.hThread); }
    bool ask(UINT message, WPARAM value) const { return SendMessageW(window, message, value, 0) == 1; }
    HWND item(int id) const { return GetDlgItem(window, id); }
};

std::atomic<HWND> facing = nullptr;
HWND WINAPI front() { return facing; }

struct Bench {
    // Folga para um computador ocupado. Os prazos do produto são conferidos em limits.
    Destinations all{front, {2000, 300, 10000, 0, 20}};
    Id shown = 1;
    // A maior espera de quem chama.
    double longest = 0;
    Bench() = default;
    explicit Bench(DestinationLimits limits) : all(front, limits) {}
    void step() {
        LARGE_INTEGER a, b, unit;
        QueryPerformanceFrequency(&unit);
        QueryPerformanceCounter(&a);
        all.poll(shown, GetTickCount64());
        QueryPerformanceCounter(&b);
        longest = std::max(longest, 1000. * (b.QuadPart - a.QuadPart) / unit.QuadPart);
    }
    const Destination& at(Id serial = 1) const { return *all.find(serial); }
    bool until(const std::function<bool()>& check, DWORD limit = 15000) {
        for (const auto end = GetTickCount64() + limit; !check(); Sleep(2)) { if (GetTickCount64() > end) return false; step(); }
        return true;
    }
    bool settles(Barrier barrier, Id serial = 1) { return until([&] { return at(serial).checked && at(serial).barrier == barrier; }); }
    // Duas conferências inteiras depois, o resultado é o mesmo.
    bool stays(Barrier barrier, Id serial = 1) {
        for (const auto end = GetTickCount64() + 300; GetTickCount64() < end; Sleep(2)) { step(); if (at(serial).barrier != barrier) return false; }
        return true;
    }
};

// Onde o campo está, para a janela abrir perto dele. Nada do conteúdo é lido, e quem pergunta não espera mais que o prazo.
bool spot() {
    Child child;
    CHECK(child.window && child.ask(focus, first));
    facing = child.window;
    Bench bench;
    const auto real = [&](int id) { RECT r{}; GetWindowRect(child.item(id), &r); return r; };
    auto found = bench.all.locate(child.window, 5000);
    const auto where = real(first);
    CHECK(found && EqualRect(&*found, &where));
    // A janela andou.
    SetWindowPos(child.window, nullptr, 240, 170, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    found = bench.all.locate(child.window, 5000);
    const auto moved = real(first);
    CHECK(found && EqualRect(&*found, &moved) && !EqualRect(&where, &moved));
    // Senha, botão e campo só de leitura não são lugar de texto. Vale a posição fixa.
    for (const int id : {secret, button, fixed}) {
        CHECK(child.ask(focus, id));
        found = bench.all.locate(child.window, 5000);
        CHECK(found && IsRectEmpty(&*found));
    }
    // Outra janela na frente, ou nenhuma.
    CHECK(child.ask(focus, first) && !bench.all.locate(nullptr, 100));
    facing = nullptr;
    CHECK(!bench.all.locate(child.window, 100));
    facing = child.window;
    // Um programa que segura a automação não atrasa o microfone além do prazo, e a resposta velha não vale depois.
    CHECK(child.ask(hold, first));
    const auto before = GetTickCount64();
    CHECK(!bench.all.locate(child.window, 150) && GetTickCount64() - before < 1500);
    return true;
}

bool same() {
    Child child;
    CHECK(child.window && child.ask(focus, first));
    facing = child.window;
    Bench bench;
    bench.all.follow(1, child.window);
    // O programa também já é conhecido. A ação escolhida para ele não pode esperar a consulta.
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    CHECK(!bench.at().checked && bench.at().program == std::filesystem::path(self).stem());
    CHECK(!bench.at().checked && bench.at().window == child.window && bench.at().focus == child.item(first) && bench.at().process == child.info.dwProcessId);
    CHECK(bench.settles(Barrier::none) && !bench.at().field.empty() && bench.at().started);
    // O nome é o do programa. O título e o conteúdo não aparecem em lugar nenhum.
    CHECK(bench.at().name == L"destination_tests");
    // Cursor, seleção e texto novo no mesmo campo não são outro destino.
    const auto kept = bench.at().field;
    SendMessageW(child.item(first), EM_SETSEL, 3, 9);
    CHECK(bench.stays(Barrier::none));
    SendMessageW(child.item(first), EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L"novo"));
    CHECK(bench.stays(Barrier::none) && bench.at().field == kept);
    // Outro campo da mesma janela é. A volta ao primeiro também é reconhecida.
    CHECK(child.ask(focus, second) && bench.settles(Barrier::changed));
    CHECK(child.ask(focus, secret) && bench.settles(Barrier::secret));
    CHECK(child.ask(focus, first) && bench.settles(Barrier::none) && bench.at().field == kept);
    // Com outra janela na frente, vale o que já se sabia.
    CHECK(child.ask(focus, second) && bench.settles(Barrier::changed) && child.ask(focus, first) && bench.settles(Barrier::none));
    facing = nullptr;
    CHECK(child.ask(focus, second) && bench.stays(Barrier::none));
    // Outra aba troca o campo por um igual, no mesmo lugar.
    CHECK(child.ask(focus, first));
    facing = child.window;
    CHECK(bench.stays(Barrier::none) && child.ask(tab, first) && bench.settles(Barrier::changed));
    return true;
}
bool refused() {
    Child child;
    CHECK(child.window && child.ask(focus, secret));
    facing = child.window;
    Bench bench;
    bench.all.follow(1, child.window);
    CHECK(bench.settles(Barrier::secret) && bench.at().field.empty() && bench.at().name == L"destination_tests");
    // Sem um campo reconhecido, só a janela é o destino. Um campo que apareça depois não é escolhido sozinho.
    CHECK(child.ask(focus, button));
    bench.all.follow(1, child.window, true);
    CHECK(bench.settles(Barrier::unsupported) && bench.at().field.empty());
    CHECK(child.ask(focus, first) && bench.stays(Barrier::unsupported) && bench.at().field.empty());
    // Um campo que não aceita texto não serve.
    CHECK(child.ask(focus, fixed));
    bench.all.follow(1, child.window, true);
    CHECK(bench.settles(Barrier::unsupported) && bench.at().field.empty());
    // Começar a falar em outro campo vale para o campo novo.
    CHECK(child.ask(focus, second));
    bench.all.follow(1, child.window, true);
    CHECK(bench.settles(Barrier::none) && bench.at().focus == child.item(second));
    return true;
}
// Quando o menu da bandeja fecha, a janela da pessoa volta para a frente e só depois devolve o cursor ao campo.
bool waking() {
    Child child;
    CHECK(child.window);
    facing = child.window;
    // Folga para o computador ocupado nos casos em que o campo volta. Sem campo, vale o prazo do produto.
    Bench roomy({2000, 5000, 20000, 0, 20}), usual;
    for (Id serial = 1; serial <= 3; ++serial) {
        auto& bench = serial == 3 ? usual : roomy;
        bench.shown = serial;
        child.ask(focus, 0);
        bench.all.follow(serial, child.window, true);
        CHECK(!bench.at(serial).checked && bench.at(serial).focus == child.window);
        // O campo volta antes da consulta, durante ela, e nunca.
        if (serial == 1) CHECK(child.ask(focus, first));
        bench.step();
        if (serial == 2) { Sleep(60); CHECK(child.ask(focus, first)); }
        if (serial == 3) {
            // Sem cursor em lugar nenhum, continua sem campo, e um que apareça depois não é escolhido sozinho.
            CHECK(bench.settles(Barrier::unsupported, serial) && child.ask(focus, first) && bench.stays(Barrier::unsupported, serial) && bench.at(serial).field.empty());
        } else CHECK(bench.settles(Barrier::none, serial) && !bench.at(serial).field.empty() && bench.at(serial).focus == child.item(first));
    }
    return true;
}
// Uma consulta que falha logo no começo não deixa o ditado inteiro sem campo.
bool missed() {
    Child child;
    CHECK(child.window && child.ask(focus, combo) && child.ask(deafen, 1));
    facing = child.window;
    Bench bench({2000, 5000, 20000, 0, 20}), usual;
    bench.all.follow(1, child.window);
    CHECK(bench.until([&] { return !bench.at().name.empty(); }));
    for (int i = 0; i < 50; ++i) { bench.step(); Sleep(2); }
    CHECK(!bench.at().checked && child.ask(deafen, 0) && bench.settles(Barrier::none) && !bench.at().field.empty());
    // Se nunca responde, continua sem campo, e a pessoa copia.
    CHECK(child.ask(deafen, 1));
    usual.all.follow(1, child.window);
    CHECK(usual.settles(Barrier::unsupported) && usual.at().field.empty());
    return true;
}
// O navegador recém-ligado mostra o campo um pouco depois.
bool late() {
    Child child;
    CHECK(child.window && child.ask(focus, fixed));
    facing = child.window;
    Bench bench({2000, 5000, 20000, 0, 20});
    bench.all.follow(1, child.window);
    CHECK(bench.until([&] { return !bench.at().name.empty(); }));
    for (int i = 0; i < 50; ++i) { bench.step(); Sleep(2); }
    CHECK(!bench.at().checked && child.ask(release, fixed) && bench.settles(Barrier::none) && !bench.at().field.empty());
    return missed();
}
bool closed() {
    Child child, other;
    CHECK(child.window && other.window && child.ask(focus, first) && other.ask(focus, first));
    facing = child.window;
    Bench bench;
    for (const Id serial : {1, 2, 3}) { bench.all.follow(serial, child.window); CHECK(bench.settles(Barrier::none, serial)); }
    // O Windows deu o número desta janela, ou deste processo, a outro programa.
    auto& reused = const_cast<Destination&>(bench.at(2));
    reused.window = other.window;
    facing = other.window;
    bench.shown = 2;
    CHECK(bench.settles(Barrier::changed, 2) && bench.at(2).name == L"destination_tests");
    facing = child.window;
    ++const_cast<Destination&>(bench.at(3)).started;
    bench.shown = 3;
    CHECK(bench.settles(Barrier::changed, 3));
    bench.shown = 1;
    CHECK(bench.settles(Barrier::none));
    child.end();
    CHECK(bench.settles(Barrier::closed) && bench.at().name == L"destination_tests");
    // Um destino que já nem existe no começo.
    bench.all.follow(4, child.window);
    CHECK(bench.at(4).checked && bench.at(4).barrier == Barrier::closed);
    return true;
}
bool hung() {
    Child child;
    CHECK(child.window && child.ask(focus, first));
    facing = child.window;
    Bench bench({200, 300, 10000, 5000, 20});
    // Uma parada curta logo no começo não perde o campo. As seguintes já são avisadas em 200 ms.
    child.freeze(true);
    bench.all.follow(1, child.window);
    for (const auto end = GetTickCount64() + 600; GetTickCount64() < end; Sleep(2)) bench.step();
    CHECK(!bench.at().checked && !bench.at().name.empty());
    child.freeze(false);
    CHECK(bench.settles(Barrier::none) && !bench.at().field.empty());
    child.freeze(true);
    CHECK(bench.settles(Barrier::unresponsive));
    // O nome aparece mesmo para um programa que já estava travado.
    bench.all.follow(2, child.window);
    CHECK(bench.settles(Barrier::unresponsive, 2) && bench.at(2).name == L"destination_tests");
    child.freeze(false);
    // Quando ele volta, o campo memorizado continua valendo, e o que não foi visto não é inventado.
    CHECK(bench.settles(Barrier::none) && !bench.all.abandoned());
    bench.shown = 2;
    CHECK(bench.settles(Barrier::unsupported, 2));
    std::printf("maior espera de quem chama: %.2f ms\n", bench.longest);
    return true;
}
// Atende às mensagens, mas prende a automação. A consulta fica para trás, e a seguinte não espera por ela.
bool stuck() {
    Child child, good;
    CHECK(child.window && good.window && child.ask(hold, first) && child.ask(focus, first) && good.ask(focus, first));
    facing = child.window;
    Bench bench({200, 300, 300, 0, 100000});
    bench.all.follow(1, child.window);
    CHECK(bench.settles(Barrier::unresponsive) && bench.all.abandoned() == 1 && bench.at().name == L"destination_tests");
    facing = good.window;
    bench.all.follow(2, good.window);
    CHECK(bench.until([&] { return bench.at(2).checked; }) && bench.at(2).name == L"destination_tests");
    CHECK(bench.at().barrier == Barrier::unresponsive);
    std::printf("maior espera de quem chama: %.2f ms\n", bench.longest);
    return true;
}
// Cada rascunho mantém o seu, mesmo na mesma janela.
bool drafts() {
    Child child, other;
    CHECK(child.window && other.window && child.ask(focus, first) && other.ask(focus, first));
    facing = child.window;
    Bench bench;
    bench.all.follow(1, child.window);
    CHECK(bench.settles(Barrier::none) && child.ask(focus, second));
    bench.all.follow(2, child.window);
    CHECK(bench.settles(Barrier::none, 2) && bench.at(1).field != bench.at(2).field);
    CHECK(bench.settles(Barrier::changed, 1));
    bench.shown = 2;
    CHECK(bench.settles(Barrier::none, 2));
    // Voltar a um rascunho não troca o destino dele.
    const auto kept = bench.at(1).field;
    bench.all.follow(1, child.window);
    CHECK(bench.at(1).field == kept);
    // Com o editor na frente, um rascunho novo segue para onde o anterior ia.
    facing = nullptr;
    bench.all.follow(3, child.window);
    CHECK(bench.at(3).field == kept && bench.at(3).checked);
    // Sem anterior, o campo só é escolhido quando a janela vem para a frente.
    bench.all.follow(4, other.window);
    bench.shown = 4;
    CHECK(bench.settles(Barrier::unsupported, 4) && bench.at(4).field.empty());
    facing = other.window;
    CHECK(bench.settles(Barrier::none, 4) && !bench.at(4).field.empty());
    bench.all.keep({2, 4});
    CHECK(!bench.all.find(1) && bench.all.find(2) && !bench.all.find(3) && bench.all.find(4));
    // Uma resposta que chega depois de o ditado sair não volta a guardá-lo.
    bench.all.follow(5, other.window);
    bench.step();
    bench.all.keep({4});
    bench.shown = 4;
    for (int i = 0; i < 100; ++i) { bench.step(); Sleep(2); }
    CHECK(!bench.all.find(5) && bench.at(4).barrier == Barrier::none);
    return true;
}
// Este processo desce de nível. A janela comum passa a ser, para ele, a de um administrador.
bool elevated() {
    Child child;
    CHECK(child.window && child.ask(focus, first));
    HANDLE token{};
    CHECK(OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_DEFAULT | TOKEN_QUERY, &token));
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_MANDATORY_LABEL_AUTHORITY;
    TOKEN_MANDATORY_LABEL label{};
    label.Label.Attributes = SE_GROUP_INTEGRITY;
    CHECK(AllocateAndInitializeSid(&authority, 1, SECURITY_MANDATORY_LOW_RID, 0, 0, 0, 0, 0, 0, 0, &label.Label.Sid));
    CHECK(SetTokenInformation(token, TokenIntegrityLevel, &label, sizeof(label) + GetLengthSid(label.Label.Sid)));
    FreeSid(label.Label.Sid);
    CloseHandle(token);
    facing = child.window;
    Bench bench;
    bench.all.follow(1, child.window);
    CHECK(bench.settles(Barrier::elevated) && bench.at().field.empty() && bench.at().name == L"destination_tests");
    CHECK(bench.stays(Barrier::elevated));
    return true;
}

// Uma sugestão marcada toma o foco da automação, mas o campo é o mesmo. Vale para começar e para continuar o ditado.
bool suggested() {
    Child child;
    // A automação só acha campos de uma janela à vista. Esta fica na área separada.
    ShowWindow(child.window, SW_SHOWNOACTIVATE);
    CHECK(child.window && child.ask(tie, 1) && child.ask(focus, combo));
    facing = child.window;
    Bench bench;
    bench.all.follow(1, child.window);
    CHECK(bench.settles(Barrier::none) && !bench.at().field.empty());
    const auto kept = bench.at().field;
    CHECK(child.ask(focus, option) && bench.stays(Barrier::none) && bench.at().field == kept);
    bench.all.follow(1, child.window, true);
    CHECK(bench.settles(Barrier::none) && bench.at().field == kept);
    // Outro campo continua sendo outro. A lista também, sem ninguém que diga controlá-la, ou com dois.
    CHECK(child.ask(focus, combo2) && bench.settles(Barrier::changed));
    for (const int count : {0, 2}) {
        CHECK(child.ask(focus, combo) && bench.settles(Barrier::none));
        CHECK(child.ask(tie, count) && child.ask(focus, option) && bench.settles(Barrier::changed));
        // Nem para começar um ditado ali.
        bench.all.follow(2, child.window, true);
        bench.shown = 2;
        CHECK(bench.settles(Barrier::unsupported, 2) && bench.at(2).field.empty());
        bench.shown = 1;
    }
    return true;
}
// O Firefox recém-aberto responde com a janela inteira. Sair do campo e voltar, no mesmo ditado, basta.
bool dozing() {
    Child child;
    CHECK(child.window && child.ask(focus, blank));
    facing = child.window;
    Bench bench;
    bench.all.follow(1, child.window);
    CHECK(bench.settles(Barrier::unsupported) && bench.at().dozing && bench.at().field.empty() && bench.stays(Barrier::unsupported));
    // O navegador acorda com o foco fora de um campo. Ainda espera.
    CHECK(child.ask(focus, button) && bench.stays(Barrier::unsupported) && bench.at().dozing);
    CHECK(child.ask(focus, combo) && bench.settles(Barrier::none) && !bench.at().field.empty() && !bench.at().dozing);
    // Dali em diante, o campo não muda mais sozinho.
    const auto kept = bench.at().field;
    CHECK(child.ask(focus, combo2) && bench.settles(Barrier::changed) && bench.at().field == kept);
    // Uma senha nunca é escolhida.
    CHECK(child.ask(focus, blank));
    bench.all.follow(1, child.window, true);
    CHECK(bench.settles(Barrier::unsupported) && child.ask(focus, secret) && bench.settles(Barrier::secret) && bench.at().field.empty());
    return true;
}
// Uma lista em janela própria, por cima do campo, tomaria o Enter.
bool list() {
    Child child;
    ShowWindow(child.window, SW_SHOWNOACTIVATE);
    CHECK(child.window && IsWindowVisible(child.window) && child.ask(focus, first) && SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    const auto api = field::automation();
    CHECK(api);
    const auto now = [&] { return field::listed(api.Get(), child.window, field::look(api.Get(), child.window, child.item(first), {})); };
    using enum field::Listed;
    CHECK(now() == no && field::page_of(api.Get(), field::look(api.Get(), child.window, child.item(first), {}).element.Get()) == Site{});
    CHECK(child.ask(popup, 1) && now() == yes && now() == yes);
    CHECK(child.ask(popup, 2) && now() == no && child.ask(popup, 3) && now() == no);
    CHECK(SendMessageW(child.window, popup, 1, 1) == 1 && now() == no);
    CHECK(child.ask(popup, 1) && now() == yes && child.ask(popup, 0) && now() == no);
    // Sem o campo, não há como dizer que não existe lista.
    CHECK(field::listed(api.Get(), child.window, {}) == unknown && field::listed(nullptr, child.window, {}) == unknown);
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"fields") return fields();
    if (argc == 2 && std::wstring_view(argv[1]) == L"stage") return stage();
    if (argc == 2) {
        // Todas as threads precisam nascer na área separada, inclusive a da consulta. Por isso é outro processo.
        const auto name = L"Enuncy.Destino." + std::to_wstring(GetCurrentProcessId());
        const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        if (!desktop) return 3;
        wchar_t path[1024]{}, station[128]{};
        GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, station, sizeof(station), nullptr);
        auto line = L"\"" + std::wstring(path) + L"\" run " + argv[1], where = std::wstring(station) + L"\\" + name;
        STARTUPINFOW start{sizeof(start)};
        start.lpDesktop = where.data();
        PROCESS_INFORMATION info{};
        // Se este processo for encerrado, o outro sai junto.
        const auto job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &start, &info)) return 3;
        AssignProcessToJobObject(job, info.hProcess);
        ResumeThread(info.hThread);
        WaitForSingleObject(info.hProcess, INFINITE);
        DWORD code = 3;
        GetExitCodeProcess(info.hProcess, &code);
        return static_cast<int>(code);
    }
    if (argc != 3) return 2;
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {{L"same", same}, {L"refused", refused}, {L"late", late}, {L"waking", waking}, {L"closed", closed},
        {L"hung", hung}, {L"stuck", stuck}, {L"drafts", drafts}, {L"elevated", elevated}, {L"list", list}, {L"suggested", suggested}, {L"dozing", dozing}, {L"spot", spot}};
    for (const auto& [key, scenario] : scenarios) if (key == argv[2]) {
        const bool ok = scenario();
        std::fflush(stdout);
        // Uma consulta presa a um programa travado não pode segurar a saída.
        TerminateProcess(GetCurrentProcess(), ok ? 0 : 1);
    }
    return 2;
}
