// Prova de E2 em janelas próprias, em área de trabalho e área de transferência separadas das da pessoa.
// Nenhuma tecla é enviada aqui. O caminho por teclado só existe no roteiro da tela.
#include "targets.hpp"

#include <algorithm>
#include <cstdio>
#include <shlobj.h>

#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

using namespace proof;

namespace {
constexpr int single_id = 101, multi_id = 102, rich_id = 103, secret_id = 104;
constexpr UINT hang_message = WM_APP + 4;
constexpr DWORD calm = 20;
const std::wstring samples[] = {L"Texto inventado", L"Ação, coração e três pães \xD83D\xDE00 fim", L"linha um\nlinha dois\n\nlinha quatro", L"trecho novo"};

// Janela com um campo simples, um de várias linhas, um com formatação e um de senha.
LRESULT CALLBACK host_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == hang_message) { Sleep(static_cast<DWORD>(w)); return 0; }
    if (message == WM_SETFOCUS) { SetFocus(GetDlgItem(window, static_cast<int>(GetWindowLongPtrW(window, GWLP_USERDATA)))); return 0; }
    if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(window, message, w, l);
}

struct Child {
    PROCESS_INFORMATION info{};
    HWND window{};
    explicit Child(const wchar_t* title) {
        wchar_t path[1024]{}, desk[256]{};
        GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        auto line = L"\"" + std::wstring(path) + L"\" fields single " + title;
        // A mesma área de trabalho deste processo, e não a que a pessoa está usando.
        wchar_t station[128]{};
        GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, station, sizeof(station), nullptr);
        GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr);
        auto where = std::wstring(station) + L"\\" + desk;
        STARTUPINFOW start{sizeof(start)};
        start.lpDesktop = where.data();
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &info)) return;
        for (const auto begin = Clock::now(); !window && since(begin) < 10000; Sleep(10))
            if (const auto found = FindWindowW(L"Enuncy.Prova.Campos", title); found && IsWindowVisible(found)) window = found;
    }
    ~Child() { TerminateProcess(info.hProcess, 0); WaitForSingleObject(info.hProcess, 5000); CloseHandle(info.hThread); CloseHandle(info.hProcess); }
    HWND item(int id) const { return GetDlgItem(window, id); }
};

bool matches() {
    const std::wstring text = L"um dois\ntrês\n\nquatro";
    CHECK(compare(text, text, L"") == Match::whole);
    CHECK(compare(L"", text, L"") == Match::lost && compare(L"ajuda", text, L"ajuda") == Match::lost);
    CHECK(compare(L"um dois três  quatro", text, L"") == Match::spaces);
    CHECK(compare(L"um doistrêsquatro", text, L"") == Match::removed);
    CHECK(compare(L"um dois\n\ntrês\n\n\n\nquatro", text, L"") == Match::doubled);
    CHECK(compare(L"um doistrês\nquatro", text, L"") == Match::breaks);
    CHECK(compare(L"um dois", text, L"") == Match::cut);
    CHECK(compare(text + text, text, L"") == Match::twice);
    CHECK(compare(L"um dois\ntr", text, L"") == Match::partial);
    CHECK(compare(L"outro", text, L"") == Match::other);
    CHECK(plain(L"a\r\nb\rc\xA0" L"d\xFEFF\r\n") == L"a\nb\nc d");
    return true;
}
// Vinte escritas diretas por campo, lidas por mensagem e pela automação.
bool writes() {
    patience = calm;
    Child child(L"Enuncy escrita");
    CHECK(child.window);
    Automation automation;
    for (const int id : {single_id, multi_id, rich_id}) {
        Field field;
        CHECK(identify(automation, child.window, child.item(id), field, false) == Refusal::none);
        CHECK(field.classic() && field.automation && !field.runtime.empty() && !field.elevated && field.program == L"targets_tests.exe");
        for (int i = 0; i < 20; ++i) {
            const auto& text = samples[i % 4];
            std::wstring expected = text;
            SetWindowTextW(field.focus, L"");
            DWORD_PTR unused{};
            CHECK(SendMessageTimeoutW(field.focus, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(i % 4 == 3 ? L"antes MEIO depois" : L""), SMTO_ABORTIFHUNG, 1000 * patience, &unused));
            if (i % 4 == 3) { SendMessageW(field.focus, EM_SETSEL, 6, 10); expected = L"antes trecho novo depois"; }
            CHECK(check(automation, field, false) == Refusal::none && proof::replace(field, text));
            const auto direct = proof::read(automation, field, true), other = proof::read(automation, field);
            CHECK(direct && other);
            // O campo simples do Windows guarda a quebra recebida por mensagem, embora mostre uma linha.
            CHECK(compare(*direct, expected, L"") == Match::whole);
            CHECK(compare(*other, expected, L"") == Match::whole);
        }
    }
    // Outro campo da mesma janela não é o mesmo destino.
    Field first, second;
    CHECK(identify(automation, child.window, child.item(single_id), first, false) == Refusal::none);
    CHECK(identify(automation, child.window, child.item(multi_id), second, false) == Refusal::none);
    CHECK(first.runtime != second.runtime);
    first.focus = second.focus;
    CHECK(check(automation, first, false) == Refusal::changed);
    return true;
}
bool secret() {
    patience = calm;
    Child child(L"Enuncy senha");
    CHECK(child.window);
    Automation automation;
    Field field;
    CHECK(identify(automation, child.window, child.item(secret_id), field, false) == Refusal::secret && field.secret);
    CHECK(!proof::read(automation, field) && !proof::read(automation, field, true) && !proof::replace(field, L"x"));
    CHECK(SendMessageW(child.item(secret_id), WM_GETTEXTLENGTH, 0, 0) == 6);
    return true;
}
bool closed() {
    patience = calm;
    Automation automation;
    Field field;
    HWND window{};
    {
        Child child(L"Enuncy fechada");
        CHECK(child.window);
        window = child.window;
        CHECK(identify(automation, window, child.item(single_id), field, false) == Refusal::none);
    }
    CHECK(check(automation, field, false) == Refusal::closed && !proof::read(automation, field, true));
    // Um identificador de janela que agora pertence a outro programa.
    Child other(L"Enuncy outra");
    CHECK(other.window);
    field.window = other.window;
    CHECK(check(automation, field, false) == Refusal::changed);
    return true;
}
// Um destino travado não segura a janela da prova.
bool hung() {
    patience = calm;
    Child child(L"Enuncy travada");
    CHECK(child.window);
    Automation automation;
    Field field;
    CHECK(identify(automation, child.window, child.item(multi_id), field, false) == Refusal::none);
    // Daqui em diante valem os prazos de verdade.
    patience = 1;
    PostMessageW(child.window, hang_message, 60000, 0);
    Sleep(100);
    auto start = Clock::now();
    CHECK(check(automation, field, false) == Refusal::silent && since(start) < 600);
    start = Clock::now();
    CHECK(!proof::read(automation, field, true, 300) && since(start) < 900);
    automation.longest_gap = 0;
    start = Clock::now();
    CHECK(!proof::read(automation, field, false, 400) && since(start) < 1000);
    CHECK(automation.longest_gap < 200);
    // A consulta seguinte, a uma janela sadia, não espera a que ficou presa.
    patience = calm;
    Child good(L"Enuncy sadia");
    Field fine;
    CHECK(good.window && identify(automation, good.window, good.item(multi_id), fine, false) == Refusal::none);
    std::printf("consultas abandonadas: %d\n", automation.abandoned);
    return true;
}

bool put(UINT format, const void* data, std::size_t size) {
    const auto memory = GlobalAlloc(GMEM_MOVEABLE, size);
    memcpy(GlobalLock(memory), data, size);
    GlobalUnlock(memory);
    return SetClipboardData(format, memory) != nullptr;
}
std::optional<std::wstring> clipped() {
    if (!OpenClipboard(nullptr)) return {};
    const auto data = GetClipboardData(CF_UNICODETEXT);
    std::optional<std::wstring> text;
    if (data) { text = static_cast<const wchar_t*>(GlobalLock(data)); GlobalUnlock(data); }
    CloseClipboard();
    return text;
}
bool clipboard() {
    Board board;
    const auto round = [&](const char* what, const std::function<bool()>& fill, std::size_t formats) {
        CHECK(OpenClipboard(nullptr) && EmptyClipboard());
        const bool filled = fill();
        CloseClipboard();
        CHECK(filled);
        const auto kept = board.keep();
        CHECK(kept.open && kept.lost.empty() && kept.items.size() == formats);
        CHECK(board.offer(L"texto\ninventado"));
        CHECK(clipped() == L"texto\r\ninventado" && board.taken());
        CHECK(board.give_back(kept) && Board::same(kept, board.keep()));
        std::printf("%s: %zu formatos, guardar %.2f ms\n", what, formats, kept.ms);
        return true;
    };
    const wchar_t text[] = L"o que a pessoa copiou";
    const char html[] = "Version:0.9\r\nStartHTML:00\r\n<b>negrito</b>", rtf[] = "{\\rtf1 {\\b negrito}}";
    CHECK(round("vazia", [] { return true; }, 0));
    CHECK(round("texto", [&] { return put(CF_UNICODETEXT, text, sizeof(text)); }, 2)); // O Windows acrescenta o idioma do texto.
    CHECK(round("formatado", [&] {
        return put(RegisterClipboardFormatW(L"HTML Format"), html, sizeof(html)) && put(RegisterClipboardFormatW(L"Rich Text Format"), rtf, sizeof(rtf)) &&
               put(CF_UNICODETEXT, text, sizeof(text));
    }, 4));
    std::vector<unsigned char> image(sizeof(BITMAPINFOHEADER) + 64 * 64 * 4, 0x5A);
    *reinterpret_cast<BITMAPINFOHEADER*>(image.data()) = {sizeof(BITMAPINFOHEADER), 64, 64, 1, 32, BI_RGB, 64 * 64 * 4, 0, 0, 0, 0};
    CHECK(round("imagem", [&] { return put(CF_DIB, image.data(), image.size()); }, 1));
    struct { DROPFILES head; wchar_t names[64]; } files{{sizeof(DROPFILES), {}, FALSE, TRUE}, L"C:\\inventado\\um.txt\0C:\\inventado\\dois.txt\0"};
    const DWORD effect = DROPEFFECT_COPY;
    CHECK(round("arquivos", [&] { return put(CF_HDROP, &files, sizeof(files)) && put(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT), &effect, sizeof(effect)); }, 2));

    // O que depende do programa de origem não pode ser copiado, e a prova avisa antes de usar a área.
    CHECK(OpenClipboard(nullptr) && EmptyClipboard() && put(CF_PRIVATEFIRST, text, sizeof(text)));
    CloseClipboard();
    CHECK(board.keep().lost.size() == 1);

    // O que a pessoa copiou no meio do caminho prevalece.
    const auto kept = board.keep();
    CHECK(board.offer(L"texto"));
    CHECK(OpenClipboard(nullptr) && EmptyClipboard() && put(CF_UNICODETEXT, text, sizeof(text)));
    CloseClipboard();
    CHECK(!board.give_back(kept) && clipped() == text);
    return true;
}
bool isolated(int argc, wchar_t** argv) {
    // Área de transferência própria: nesta estação, nada alcança a da pessoa.
    if (std::wstring_view(argv[1]) == L"clipboard") {
        // A estação é a mesma dos testes de inserção.
        WaitForSingleObject(CreateMutexW(nullptr, FALSE, L"Local\\Enuncy.D5.Area"), INFINITE);
        const auto station = CreateWindowStationW(nullptr, 0, GENERIC_ALL, nullptr);
        CHECK(station && SetProcessWindowStation(station));
    }
    const auto name = L"Enuncy.Destinos." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    CHECK(desktop && SetThreadDesktop(desktop));
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {
        {L"matches", matches}, {L"writes", writes}, {L"secret", secret}, {L"closed", closed}, {L"hung", hung}, {L"clipboard", clipboard}};
    for (const auto& [key, scenario] : scenarios) if (argc == 2 && key == argv[1]) return scenario();
    std::puts("cenario desconhecido");
    return false;
}
} // namespace

int proof::fields(int argc, wchar_t** argv) {
    // fields <campo com foco> <título>
    LoadLibraryW(L"Msftedit.dll");
    WNDCLASSW type{};
    type.lpfnWndProc = host_proc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Enuncy.Prova.Campos";
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&type);
    std::wstring title;
    for (int i = 3; i < argc; ++i) title += (i > 3 ? L" " : L"") + std::wstring(argv[i]);
    const auto window = CreateWindowExW(0, type.lpszClassName, title.c_str(), WS_OVERLAPPEDWINDOW, 120, 120, 640, 420, nullptr, nullptr, type.hInstance, nullptr);
    const auto add = [&](const wchar_t* kind, int id, DWORD style, int y, int height, const wchar_t* text) {
        const auto item = CreateWindowExW(WS_EX_CLIENTEDGE, kind, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 12, y, 600, height, window,
                                          reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), type.hInstance, nullptr);
        SendMessageW(item, EM_SETLIMITTEXT, 0, 0);
    };
    add(L"EDIT", single_id, ES_AUTOHSCROLL, 12, 28, L"");
    add(L"EDIT", multi_id, ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, 52, 120, L"");
    add(L"RICHEDIT50W", rich_id, ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, 184, 120, L"");
    add(L"EDIT", secret_id, ES_PASSWORD | ES_AUTOHSCROLL, 316, 28, L"segred");
    const std::wstring_view which = argc > 2 ? argv[2] : L"single";
    SetWindowLongPtrW(window, GWLP_USERDATA, which == L"multi" ? multi_id : which == L"rich" ? rich_id : which == L"secret" ? secret_id : single_id);
    ShowWindow(window, SW_SHOW);
    if (which == L"hang") SetTimer(window, 1, 4000, [](HWND, UINT, UINT_PTR, DWORD) { Sleep(30000); });
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    if (std::wstring_view(argv[1]) == L"fields") return fields(argc, argv);
    if (std::wstring_view(argv[1]).starts_with(L"live-")) return live(argc, argv);
    const bool ok = isolated(argc, argv);
    std::fflush(stdout);
    // Uma consulta presa a um programa travado não pode segurar a saída.
    TerminateProcess(GetCurrentProcess(), ok ? 0 : 1);
}
