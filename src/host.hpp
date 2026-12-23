#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include "capture.hpp"
#include "resources.hpp"

#include <filesystem>

namespace enuncy {
struct Shell {
    const wchar_t* instance = L"Local\\Enuncy.Host";
    decltype(&RegisterWindowMessageW) register_message = RegisterWindowMessageW;
    decltype(&Shell_NotifyIconW) notify = Shell_NotifyIconW;
    bool test_profile = false;
    // Presente só no modo local explícito com microfone.
    SourceFactory source = {};
    // Prévia durante a fala. Falso deixa só a transcrição integral.
    bool preview = true;
    decltype(&GetForegroundWindow) foreground = GetForegroundWindow;
    decltype(&SetWindowTextW) indicate = SetWindowTextW;
    decltype(&RegisterHotKey) bind = RegisterHotKey;
    decltype(&UnregisterHotKey) release = UnregisterHotKey;
    bool mouse = true;
    Memory (*memory)() = available_memory;
    // Auxiliar de fala e estimativa de memória. Com um motor real, é o modo local explícito.
    SpeechSetup speech{};
    // Tema, posição e tamanho da janela do editor. Vazio guarda só em memória.
    std::filesystem::path look{};
};

class Preferences;
int run_host(Shell shell = {}, Preferences* preferences = nullptr);
} // namespace enuncy
