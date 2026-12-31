#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include "capture.hpp"
#include "destination.hpp"
#include "insertion.hpp"
#include "resources.hpp"
#include "sound.hpp"
#include "vault.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

namespace enuncy {
struct Scene;
class FolderCheck;
// tray só guarda preferências e atalhos. test liga os auxiliares fictícios. local é o de uso, com a janela do editor.
bool desk_reachable();
enum class Mode { tray, test, local };
// O instalador pergunta por esta mensagem se o programa pode fechar para ser trocado. Com wParam 1, ele fecha se puder.
constexpr wchar_t leave_message[] = L"Enuncy.Leave";
enum class Leave { staying = 1, leaving = 2 };
// Abrir o programa de novo mostra os painéis do que já está aberto. O nome inclui o da instância, para só ela atender.
std::wstring show_message(const wchar_t* instance);
struct Shell {
    const wchar_t* instance = L"Local\\Enuncy.Host";
    decltype(&RegisterWindowMessageW) register_message = RegisterWindowMessageW;
    decltype(&Shell_NotifyIconW) notify = Shell_NotifyIconW;
    Mode mode = Mode::tray;
    // Presente só no modo local e no teste com microfone.
    SourceFactory source = {};
    SourceWarmth warm = {};
    // Quanto o teste de nível pode durar.
    std::chrono::milliseconds testing = std::chrono::seconds(10);
    // A fonte de outro microfone, para a escolha valer sem reiniciar. Vazio mantém source.
    std::function<SourceFactory(const std::string& microphone)> sources = {};
    // Os microfones ligados, sem abrir nenhum. Roda em outra thread.
    MicrophoneList microphones = {};
    // Falso com a tela bloqueada ou em um pedido de administrador. Aí o soltar de uma tecla não chega aqui.
    bool (*reachable)() = desk_reachable;
    // Prévia durante a fala, quando não há preferências. Falso deixa só a transcrição integral.
    bool preview = true;
    decltype(&GetForegroundWindow) foreground = GetForegroundWindow;
    decltype(&SetWindowTextW) indicate = SetWindowTextW;
    decltype(&RegisterHotKey) bind = RegisterHotKey;
    decltype(&UnregisterHotKey) release = UnregisterHotKey;
    bool mouse = true;
    Memory (*memory)() = available_memory;
    // Auxiliar de fala e estimativa de memória. Com um motor real, é o modo local.
    SpeechSetup speech{};
    // Conferência das pastas guardadas. Vazia para uma pasta pedida por argumento, que não é guardada.
    std::shared_ptr<FolderCheck> engine{}, reviewer{};
    // O revisor foi pedido por argumento. Vence o modo de revisão guardado.
    bool insist = false;
    // Primeira abertura: mostra as boas-vindas. Quem decide é wWinMain.
    bool greet = false;
    // Por onde saem os três sons, e quem mede a memória do computador. Vazios, nada toca e a página não mostra barras.
    SoundOutput sound = {};
    std::function<Burden()> burden = {};
    // Prazos da consulta ao destino. Os testes dão folga, para um computador ocupado não parecer um programa travado.
    DestinationLimits aiming = {};
    // Janela da frente, teclas e prazos de quem escreve no destino. A janela da frente é a de foreground.
    Hands hands = {};
    InsertionLimits inserting = {};
    // Tema, posição e tamanho da janela do editor. Vazio guarda só em memória.
    std::filesystem::path look{};
    // Ação escolhida para cada programa. Vazio guarda só em memória.
    std::filesystem::path profiles{};
    // Frases dos comandos de voz. Só os painéis gravam. Vazio ou ausente usa as do programa.
    std::filesystem::path phrases{};
    // Os termos do dicionário. Vazio, eles só valem até o programa fechar.
    std::filesystem::path words{};
    // Pasta de settings.json, para a pessoa abrir quando ele não for entendido. É também onde fica o que ela mandou guardar.
    std::filesystem::path directory{};
    // Relógio e chave do que é cifrado. Só os testes mudam.
    VaultSetup vault{};
    // Pastas pedidas por argumento, só para os painéis dizerem quais são.
    std::filesystem::path engine_given{}, reviewer_given{};
    // Escolher uma pasta e mostrar uma pasta. Vazios usam as janelas do Windows.
    std::function<std::optional<std::filesystem::path>(HWND)> pick{};
    std::function<void(const std::filesystem::path&)> browse{};
    // Escolher um arquivo de importação, e onde salvar um arquivo com este nome. Vazios usam as janelas do Windows.
    std::function<std::optional<std::filesystem::path>(HWND)> open_file{};
    std::function<std::optional<std::filesystem::path>(HWND, const std::wstring& name)> save_file{};
    // Onde essas janelas do Windows começam. Vazio é a pasta Documentos.
    std::filesystem::path files{};
    // Só nos testes, para ver ou completar a cena antes de ela aparecer.
    std::function<void(Scene&)> staged{};
};

class Preferences;
int run_host(Shell shell = {}, Preferences* preferences = nullptr);
} // namespace enuncy
