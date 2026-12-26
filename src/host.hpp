#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include "capture.hpp"
#include "destination.hpp"
#include "insertion.hpp"
#include "resources.hpp"

#include <filesystem>
#include <functional>

namespace enuncy {
struct Scene;
struct Shell {
    const wchar_t* instance = L"Local\\Enuncy.Host";
    decltype(&RegisterWindowMessageW) register_message = RegisterWindowMessageW;
    decltype(&Shell_NotifyIconW) notify = Shell_NotifyIconW;
    bool test_profile = false;
    // Presente só no modo local explícito com microfone.
    SourceFactory source = {};
    SourceWarmth warm = {};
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
    // Prazos da consulta ao destino. Os testes dão folga, para um computador ocupado não parecer um programa travado.
    DestinationLimits aiming = {};
    // Janela da frente, teclas e prazos de quem escreve no destino. A janela da frente é a de foreground.
    Hands hands = {};
    InsertionLimits inserting = {};
    // Tema, posição e tamanho da janela do editor. Vazio guarda só em memória.
    std::filesystem::path look{};
    // Ação escolhida para cada programa. Vazio guarda só em memória.
    std::filesystem::path profiles{};
    // Frases dos comandos de voz. Só é lido. Vazio ou ausente usa as do programa.
    std::filesystem::path phrases{};
    // Só nos testes, para ver ou completar a cena antes de ela aparecer.
    std::function<void(Scene&)> staged{};
};

class Preferences;
int run_host(Shell shell = {}, Preferences* preferences = nullptr);
} // namespace enuncy
