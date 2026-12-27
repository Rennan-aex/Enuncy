#include "fake_source.hpp"
#include "host.hpp"
#include <string>
#include <string_view>

namespace {
std::string_view scenario;
int additions, versions, removals;
bool present, invalid;
constexpr UINT restart = WM_APP + 50;
std::atomic<HWND> tray = nullptr;

UINT WINAPI register_message(LPCWSTR) {
    return scenario == "registration" ? 0 : restart;
}

BOOL WINAPI notify(DWORD action, PNOTIFYICONDATAW icon) {
    if (IsWindowVisible(icon->hWnd)) invalid = true;
    switch (action) {
    case NIM_DELETE:
        if (present) ++removals;
        present = false;
        return TRUE;
    case NIM_ADD:
        if (present) invalid = true;
        ++additions;
        if (scenario == "unavailable") return FALSE;
        present = true;
        if (scenario == "early_exit") SendMessageW(icon->hWnd, WM_CLOSE, 0, 0);
        return TRUE;
    case NIM_SETVERSION:
        if (!present || icon->uVersion != NOTIFYICON_VERSION_4) invalid = true;
        ++versions;
        if (scenario == "power") {
            if (!SendMessageW(icon->hWnd, WM_POWERBROADCAST, PBT_APMSUSPEND, 0) ||
                !SendMessageW(icon->hWnd, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0) ||
                !SendMessageW(icon->hWnd, WM_QUERYENDSESSION, 0, 0)) invalid = true;
            SendMessageW(icon->hWnd, WM_ENDSESSION, FALSE, 0);
            if (!present) invalid = true;
            PostMessageW(icon->hWnd, WM_ENDSESSION, TRUE, 0);
        } else if (scenario == "capture" || scenario == "indicator" || scenario == "preview" || scenario == "direct" ||
                   scenario == "resume" || scenario == "blind" || scenario == "margin") {
            tray = icon->hWnd;
        } else if (scenario == "recreate" && versions == 1) {
            present = false; // Explorer lost the icon.
            PostMessageW(icon->hWnd, restart, 0, 0);
            PostMessageW(icon->hWnd, restart, 0, 0);
        } else {
            PostMessageW(icon->hWnd, WM_CLOSE, 0, 0);
        }
        return TRUE;
    case NIM_SETFOCUS:
        return TRUE;
    default:
        invalid = true;
        return FALSE;
    }
}

// Modo com microfone usando a janela real e uma fonte falsa.
FakeDevice device;
std::atomic<bool> hidden = false;
std::atomic<int> recording = 0;
std::atomic<bool> paused = false;
std::atomic<int> previews = 0, unavailable = 0;
std::atomic<bool> resuming = false;
std::atomic<int> confirmations = 0;

HWND WINAPI foreground() { return reinterpret_cast<HWND>(42); }
BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }
BOOL WINAPI indicate(HWND window, LPCWSTR text) {
    if (hidden) return FALSE;
    if (wcsstr(text, L"MICROFONE") && wcsstr(text, L"Gravando") && wcsstr(text, L"Nível █")) ++recording;
    if (wcsstr(text, L"Gravando") && wcsstr(text, L"\nPrévia: prévia simulada")) ++previews;
    if (wcsstr(text, L"Gravando") && wcsstr(text, L"\nPrévia indisponível")) ++unavailable;
    // A prévia some ao pausar.
    if (!wcsstr(text, L"Gravando") && wcsstr(text, L"Prévia")) invalid = true;
    paused = wcsstr(text, L"| Pausa |") != nullptr;
    if (wcsstr(text, L"| Retomando microfone |")) resuming = true;
    if (const auto* count = wcsstr(text, L"Confirmações: ")) confirmations = _wtoi(count + 14);
    return SetWindowTextW(window, text);
}

template<class Check>
bool until(Check check) {
    for (int i = 0; i < 1000; ++i) {
        if (check()) return true;
        Sleep(5);
    }
    return false;
}

// Só a geração vigente do mapa aceita a mensagem interna de atalho.
void press(unsigned action) {
    // Do maior para o menor: a ação aceita avança a situação, e na ordem contrária o pedido seguinte também valeria.
    for (WPARAM generation = 32; generation-- > 0;)
        PostMessageW(tray, WM_APP + 2, generation << 8 | action, 42);
}

bool quiet() {
    const int attempts = device.attempts, reads = device.reads;
    Sleep(100);
    return attempts == device.attempts && reads == device.reads && device.closed();
}

bool drive() {
    enum { start, pause, confirm, cancel };
    if (!until([] { return tray != nullptr; }) || !quiet() || device.attempts) return false;
    // Abrir e fechar o menu não acessa a fonte.
    PostMessageW(tray, WM_APP + 1, 0, MAKELPARAM(NIN_SELECT, 1));
    PostMessageW(tray, WM_CANCELMODE, 0, 0);
    if (!quiet() || device.attempts) return false;
    press(start);
    if (!until([] { return recording > 0; })) return false;
    if (scenario == "preview" || scenario == "direct") {
        const bool shown = scenario == "preview";
        // O modo direto recebe o dobro do áudio que a primeira prévia exige.
        if (shown ? !until([] { return previews > 0; }) : !until([] { return device.reads > 400; })) return false;
        press(pause);
        return until([] { return device.closes == 1 && paused; }) && (previews > 0) == shown;
    }
    if (scenario == "margin") {
        // A folga real nunca cobre a prévia deste perfil. A gravação e o texto seguem sem ela.
        if (!until([] { return unavailable > 0 && device.reads > 400; }) || previews) return false;
        press(pause);
        return until([] { return device.closes == 1 && paused; }) && !previews;
    }
    if (scenario == "resume" || scenario == "blind") {
        // A retomada chega enquanto a fonte anterior ainda fecha.
        device.hold_close = true;
        press(pause);
        press(pause);
        if (!until([] { return resuming.load(); }) || device.attempts != 1) return false;
        if (scenario == "blind") {
            // Sem indicador, a retomada adiada não abre a fonte.
            hidden = true;
            Sleep(100);
            device.hold_close = false;
            return until([] { return device.closes == 1; }) && quiet() && device.attempts == 1;
        }
        device.hold_close = false;
        recording = 0;
        if (!until([] { return device.opens == 2 && recording > 0; }) || device.closes != 1) return false;
        for (int i = 0; i < 10; ++i) press(confirm);
        if (!until([] { return confirmations == 1; })) return false;
        for (int i = 0; i < 10; ++i) press(confirm);
        return quiet() && device.opens == 2 && confirmations == 1;
    }
    if (scenario == "indicator") {
        hidden = true;
        if (!until([] { return device.closes == 1; }) || !quiet()) return false;
        // Sem indicador, retomar não abre a fonte.
        press(pause);
        if (!quiet() || device.attempts != 1) return false;
        hidden = false;
        return quiet() && device.attempts == 1;
    }
    press(pause);
    // Retomar exige que o auxiliar fictício entregue o trecho.
    if (!until([] { return device.closes == 1 && paused; }) || !quiet()) return false;
    press(pause);
    if (!until([] { return device.opens == 2; })) return false;
    PostMessageW(tray, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
    PostMessageW(tray, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    if (!until([] { return device.closes == 2; }) || !quiet()) return false;
    press(cancel);
    press(start);
    // Sai com a captura em andamento.
    return until([] { return device.opens == 3; });
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    scenario = argv[1];
    auto name = L"Local\\Enuncy.Test." + std::to_wstring(GetCurrentProcessId());
    enuncy::Shell shell{name.c_str(), register_message, notify};
    HANDLE existing = nullptr;
    if (scenario == "duplicate") {
        existing = CreateMutexW(nullptr, FALSE, shell.instance);
        if (!existing) return 1;
    }
    const bool capture = scenario == "capture" || scenario == "indicator" || scenario == "preview" || scenario == "direct" ||
        scenario == "resume" || scenario == "blind" || scenario == "margin";
    bool driven = true;
    std::thread driver;
    if (capture) {
        device.flowing = true;
        shell.mode = enuncy::Mode::test;
        shell.source = device.factory();
        shell.foreground = foreground;
        shell.indicate = indicate;
        shell.bind = bind_key;
        shell.release = release_key;
        shell.mouse = false;
        shell.preview = scenario != "direct";
        if (scenario == "margin") shell.speech.profile.preview.ram = ~enuncy::Id{0};
        driver = std::thread([&] {
            driven = drive();
            PostMessageW(tray, WM_CLOSE, 0, 0);
        });
    }
    const int result = enuncy::run_host(shell);
    if (driver.joinable()) driver.join();
    if (existing) CloseHandle(existing);
    if (invalid || present || OpenMutexW(SYNCHRONIZE, FALSE, shell.instance)) return 1;
    if (capture) {
        const int reads = device.reads;
        Sleep(50);
        return result != 0 || !driven || !device.closed() || device.violations || reads != device.reads;
    }
    if (scenario == "power") return result != 0 || additions != 1 || removals != 1;
    if (scenario == "duplicate") return result != 0 || additions != 0;
    if (scenario == "registration") return result != 1 || additions != 0;
    if (scenario == "unavailable") return result != 1 || additions != 1 || versions != 0;
    if (scenario == "early_exit") return result != 0 || removals != 1 || versions != 0;
    if (scenario == "recreate") return result != 0 || additions != 3 || versions != 3 || removals != 2;
    return 1;
}
