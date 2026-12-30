#pragma once
// A janela do produto ligada ao rascunho de verdade, como o host faz, sem microfone nem motor real.
// Com voice, a fonte e o motor são falsos e o texto demora a chegar. Sem ele, cada pausa entrega "teste ".
#include "editor_window.hpp"
#include "fake_source.hpp"
#include "patient.hpp"

#include <atomic>
#include <cstdio>
#include <thread>
#include <UIAutomation.h>
#include <wrl/client.h>

namespace desk {
using namespace enuncy;
using Microsoft::WRL::ComPtr;

inline BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
inline BOOL WINAPI release_key(HWND, int) { return TRUE; }
inline Memory roomy() { return {4096, 2048}; }

inline void pump(int ms = 0) {
    const auto end = GetTickCount64() + ms;
    do {
        for (MSG msg{}; PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE);) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        if (ms) Sleep(1);
    } while (GetTickCount64() < end);
}

// A área de testes não tem janela da frente. Esta faz o papel dela.
inline HWND facing = nullptr;
inline HWND WINAPI front() { return facing; }
inline BOOL WINAPI raise(HWND window) { facing = window; SetFocus(window); return TRUE; }

// Um destino que responde o que o teste mandar, na atualização seguinte. Segurado, não responde.
struct Script : Target {
    Barrier check = Barrier::none, write = Barrier::none, undo = Barrier::none, recheck = Barrier::none;
    bool known = false;
    int undos = 0;
    bool undoable(Id) const override { return known; }
    bool intact = true, seen = true, hold = false;
    std::vector<std::string> written;
    std::vector<Id> ended;
    std::optional<Reply> ready;
    void ask(Step step, Order order) override {
        Reply reply{order.number, step};
        if (step == Step::check) reply.barrier = check;
        if (step == Step::write) {
            reply.barrier = write;
            reply.intact = write != Barrier::none && intact;
            if (!reply.intact) written.push_back(order.text);
        }
        if (step == Step::recheck) reply.barrier = recheck;
        if (step == Step::undo) { reply.barrier = undo; reply.intact = undo != Barrier::none && intact; ++undos; }
        if (step == Step::verify) reply.found = seen ? order.text : "";
        ready = std::move(reply);
    }
    void end(Id number) override { ended.push_back(number); ready.reset(); }
    std::optional<Reply> take() override { return hold ? std::nullopt : std::exchange(ready, std::nullopt); }
};

struct Desk {
    FakeDevice device;
    Shortcuts input;
    Composer composer;
    EditorWindow editor;
    Id now = 100, focus = 42;
    // Com destino, o relógio é o do computador, porque os prazos da entrega contam nele.
    bool ready = false, clocked = false;
    std::vector<Command> asked;

    // Completa a cena com o que o produto só terá nas próximas etapas.
    std::function<void(Scene&)> staged;

    explicit Desk(bool voice = false, EditorWindow::Options options = {false, 96, front, raise}, const Look& look = {}, bool drafts = false) : input({bind_key, release_key}, roomy) {
        if (voice) {
            input.use_source(device.factory());
            input.use_workers(false, true);
            input.use_preview(false);
        }
        // Como no modo local, com vários rascunhos e a reabertura do último ditado.
        if (drafts) input.use_drafts(true);
        input.enable(nullptr, {});
        // No tamanho pedido, sem mudar sozinha. Isso é de small_app.hpp.
        auto own = look;
        own.as_left = true;
        ready = editor.create(own, options);
        editor.ask = [this](Command command, unsigned) {
            asked.push_back(command);
            if (command == Command::rules) { input.use_rules(!*input.rules()); editor.review(*input.rules()); }
            else if (command == Command::voice) { input.use_commands(*input.commands() ? std::nullopt : std::optional(Phrases::standard())); editor.voice(*input.commands()); }
            else if (command == Command::undo) input.undo();
            else if (command == Command::redo) input.redo();
            else if (command != Command::copy) press(command == Command::confirm ? Action::confirm : Action::pause);
            show();
        };
        editor.edit = [this](Range range, std::wstring_view text, bool typed) {
            if (!input.replace(range, text, typed)) return false;
            show();
            return true;
        };
        editor.manage = [this](Command command, Id id, unsigned generation) {
            asked.push_back(command);
            if (command == Command::reopen) {
                if (id == input.closed()) input.reopen();
            } else if (command == Command::withdraw) input.withdraw(id);
            else if (generation != input.generation()) return;
            else if (command == Command::add) input.add_draft(focus);
            else if (command == Command::move) input.move(focus);
            else if (command == Command::restore) input.restore(id);
            else if (command == Command::open) input.open_draft(id);
            else input.drop_draft(id);
            show();
        };
        editor.pick = [this](Range range) { input.select(range); };
    }
    void show() {
        auto scene = composer.compose(input);
        if (staged) staged(scene);
        editor.show(scene);
    }
    void press(Action action) {
        now += 10 + (input.capture() ? input.capture()->view().samples / 16 : 0);
        if (clocked) now = (std::max)(now, Id(GetTickCount64()));
        input.execute(action, focus, now);
        show();
    }
    template<class Check> bool wait(Check check, Id limit = 20000) {
        const auto end = GetTickCount64() + limit;
        while (!check()) {
            if (GetTickCount64() > end) return false;
            input.poll(focus);
            show();
            pump();
            Sleep(1);
        }
        return true;
    }
    // Fala curta, com o texto ainda por chegar.
    bool speak(Action action, int packets = 100) {
        for (int i = 0; i < packets; ++i) device.feed(1, {.1f + .0005f * static_cast<float>(i)});
        press(action);
        return wait([&] { return device.drained() && input.capture()->view().samples >= std::uint64_t(packets - 4) * 160; });
    }
    // Começa um ditado e troca o texto por um conhecido.
    bool begin(std::wstring_view text) {
        if (input.capture()) {
            if (!speak(Action::start)) return false;
            press(Action::pause);
            if (!wait([&] { return !input.busy() && stopped(); })) return false;
        } else {
            press(Action::start);
            press(Action::pause);
        }
        input.replace({0, kept().size()}, text, false);
        show();
        pump(700);
        return kept() == text && shown() == text;
    }
    // A gravação terminou de fechar. O texto dela ainda pode estar a caminho.
    bool stopped() const { return input.draft().phase != Phase::dictating; }
    void move(POINT p) { SendMessageW(editor.window(), WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y)); }
    const std::wstring& kept() const { return input.draft().document.text(); }
    const std::wstring& shown() { return editor.text().text(); }
    Range at() const { return input.draft().document.selection(); }
    void select(LONG begin, LONG end) {
        editor.text().send(EM_SETSEL, begin, end);
        PostMessageW(editor.window(), WM_KEYUP, VK_SHIFT, 0);
        pump();
    }
    void letters(std::wstring_view text) {
        for (const auto c : text) PostMessageW(editor.window(), WM_CHAR, c, 1);
        pump();
    }
    // Alt com uma letra, com o Alt junto: é ao soltar que o Windows abriria o menu da janela e tomaria as próximas teclas.
    void chord(WORD code) {
        const auto scan = [](WORD key) { return static_cast<LPARAM>(MapVirtualKeyW(key, MAPVK_VK_TO_VSC)) << 16; };
        PostMessageW(editor.window(), WM_SYSKEYDOWN, VK_MENU, 1 | scan(VK_MENU) | 1 << 29);
        PostMessageW(editor.window(), WM_SYSKEYDOWN, code, 1 | scan(code) | 1 << 29);
        PostMessageW(editor.window(), WM_SYSKEYUP, code, 1 | scan(code) | 1 << 29 | 0xC0000000);
        PostMessageW(editor.window(), WM_KEYUP, VK_MENU, 1 | scan(VK_MENU) | 0xC0000000);
        pump();
    }
    // Uma tecla de verdade, traduzida pelo Windows no mapa em uso.
    void key(WORD code, bool shift = false, bool control = false, bool alt = false) {
        BYTE state[256]{};
        state[VK_SHIFT] = shift ? 0x80 : 0;
        state[VK_CONTROL] = control ? 0x80 : 0;
        state[VK_MENU] = alt ? 0x80 : 0;
        SetKeyboardState(state);
        const auto scan = static_cast<LPARAM>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
        PostMessageW(editor.window(), WM_KEYDOWN, code, 1 | scan << 16);
        pump();
        PostMessageW(editor.window(), WM_KEYUP, code, 1 | scan << 16 | 0xC0000000);
        pump();
        ZeroMemory(state, sizeof(state));
        SetKeyboardState(state);
    }
};

// O que um leitor de tela recebe da janela, por um cliente de verdade em outra thread. press aciona o botão com esse nome.
struct Seen { std::wstring name; int type = 0; bool enabled = false, focus = false, invoke = false; int chosen = -1, open = -1; };
inline std::vector<Seen> read(HWND window, const wchar_t* press) {
    const auto desktop = GetThreadDesktop(GetCurrentThreadId());
    std::vector<Seen> list;
    std::atomic<bool> done = false;
    std::thread client([&] {
        SetThreadDesktop(desktop);
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            ComPtr<IUIAutomation> automation;
            ComPtr<IUIAutomationElement> root;
            ComPtr<IUIAutomationTreeWalker> walker;
            if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))) && SUCCEEDED(patient(automation.Get())) &&
                SUCCEEDED(automation->ElementFromHandle(window, &root)) && SUCCEEDED(automation->get_RawViewWalker(&walker))) {
                ComPtr<IUIAutomationElement> at;
                walker->GetFirstChildElement(root.Get(), &at);
                while (at && list.size() < 40) {
                    Seen seen;
                    BSTR name = nullptr;
                    BOOL enabled = FALSE, focused = FALSE;
                    if (SUCCEEDED(at->get_CurrentName(&name)) && name) seen.name = name;
                    SysFreeString(name);
                    at->get_CurrentControlType(&seen.type);
                    at->get_CurrentIsEnabled(&enabled);
                    at->get_CurrentHasKeyboardFocus(&focused);
                    ComPtr<IUIAutomationInvokePattern> invoke;
                    at->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke));
                    // Só em uma opção e em um botão que abre algo. Negativo nos outros.
                    ComPtr<IUIAutomationSelectionItemPattern> option;
                    ComPtr<IUIAutomationExpandCollapsePattern> fold;
                    BOOL chosen = FALSE;
                    ExpandCollapseState state{};
                    if (SUCCEEDED(at->GetCurrentPatternAs(UIA_SelectionItemPatternId, IID_PPV_ARGS(&option))) && option && SUCCEEDED(option->get_CurrentIsSelected(&chosen))) seen.chosen = chosen;
                    if (SUCCEEDED(at->GetCurrentPatternAs(UIA_ExpandCollapsePatternId, IID_PPV_ARGS(&fold))) && fold && SUCCEEDED(fold->get_CurrentExpandCollapseState(&state))) seen.open = state;
                    seen.enabled = enabled != FALSE;
                    seen.focus = focused != FALSE;
                    seen.invoke = invoke != nullptr;
                    if (press && invoke && seen.name == press) invoke->Invoke();
                    list.push_back(seen);
                    ComPtr<IUIAutomationElement> next;
                    walker->GetNextSiblingElement(at.Get(), &next);
                    at = next;
                }
            }
        }
        CoUninitialize();
        done = true;
    });
    // Cada pergunta do cliente chega como mensagem. Dormir entre elas somaria segundos.
    while (!done) { pump(); MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT); }
    client.join();
    pump(50);
    return list;
}
// Desligado leva * e o foco leva <.
inline std::wstring names(const std::vector<Seen>& list) {
    std::wstring all;
    for (const auto& s : list) all += s.name + (s.enabled ? L"" : L"*") + (s.focus ? L"<" : L"") + L"|";
    return all;
}
} // namespace desk
