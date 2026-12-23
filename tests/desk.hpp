#pragma once
// A janela do produto ligada ao rascunho de verdade, como o host faz, sem microfone nem motor real.
// Com voice, a fonte e o motor são falsos e o texto demora a chegar. Sem ele, cada pausa entrega "teste ".
#include "editor_window.hpp"
#include "fake_source.hpp"

#include <cstdio>

namespace desk {
using namespace enuncy;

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

struct Desk {
    FakeDevice device;
    Shortcuts input;
    Composer composer;
    EditorWindow editor;
    Id now = 100;
    bool ready = false;
    std::vector<Command> asked;

    // Completa a cena com o que o produto só terá nas próximas etapas.
    std::function<void(Scene&)> staged;

    explicit Desk(bool voice = false, EditorWindow::Options options = {false, 96, front, raise}, const Look& look = {}) : input({bind_key, release_key}, roomy) {
        if (voice) {
            input.use_source(device.factory());
            input.use_workers(false, true);
            input.use_preview(false);
        }
        input.enable(nullptr, {});
        ready = editor.create(look, options);
        editor.ask = [this](Command command, unsigned) {
            asked.push_back(command);
            if (command == Command::undo) input.undo();
            else if (command == Command::redo) input.redo();
            else press(command == Command::confirm ? Action::confirm : Action::pause);
            show();
        };
        editor.edit = [this](Range range, std::wstring_view text, bool typed) {
            if (!input.replace(range, text, typed)) return false;
            show();
            return true;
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
        input.execute(action, 42, now);
        show();
    }
    template<class Check> bool wait(Check check, Id limit = 20000) {
        const auto end = GetTickCount64() + limit;
        while (!check()) {
            if (GetTickCount64() > end) return false;
            input.poll(42);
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
            if (!wait([&] { return !input.busy() && input.editable(); })) return false;
        } else {
            press(Action::start);
            press(Action::pause);
        }
        input.replace({0, kept().size()}, text, false);
        show();
        pump(700);
        return kept() == text && shown() == text;
    }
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
} // namespace desk
