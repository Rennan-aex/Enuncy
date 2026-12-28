#pragma once
#include "session.hpp"
#include "site.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace enuncy {
// Onde um ditado começou. Nada do que está escrito no outro programa é lido, nem o título da janela.
struct Destination {
    HWND window{}, focus{};
    DWORD process = 0, thread = 0;
    // Início do processo. O Windows reaproveita números de janela e de processo.
    std::uint64_t started = 0;
    // Nome do programa, como o Gerenciador de Tarefas mostra.
    std::wstring name;
    // Arquivo do programa, sem pasta nem extensão. Diz como ele trata textos longos e qual ação a pessoa escolheu para ele.
    std::wstring program;
    // Uma quebra de linha ali poderia executar um comando.
    bool terminal = false;
    // Site da página em que o campo está. Só o nome: o resto do endereço é descartado na leitura.
    Site site{};
    // Identidade do campo para a automação. Vazia quando só a janela foi reconhecida.
    std::vector<int> field;
    // O navegador ainda não disse onde está o cursor. Até dizer, um campo que apareça ainda vale para este ditado.
    bool dozing = false;
    // Falso enquanto a primeira consulta não termina.
    bool checked = false;
    // Por que o texto não poderia ser escrito agora. Só vale depois de checked.
    Barrier barrier = Barrier::none;
    // O campo com o cursor já foi consultado e não era de senha. Ou era, em algum momento, e isso não se esquece.
    bool plain = false, secret = false;
    // A janela ainda não esteve na frente, então nenhum campo foi escolhido.
    bool away = false;
};

struct DestinationLimits {
    // O programa responde. Vencido, está travado.
    DWORD respond = 200;
    // Um navegador que acabou de ligar a acessibilidade mostra o campo um pouco depois.
    DWORD settle = 300;
    // Prazo de uma consulta inteira, contado de quando ela começa.
    DWORD query = 700;
    // Folga da primeira consulta. Só ela pode escolher o campo, e uma parada curta do computador não deve perdê-lo.
    DWORD patience = 2000;
    // Intervalo entre as conferências do rascunho atual.
    DWORD again = 1000;
};

// Memoriza o destino de cada ditado e confere se ele ainda é o mesmo.
// Quem chama nunca espera: a consulta roda em outra thread, que nasce com este objeto e não no início do ditado.
class Destinations {
public:
    explicit Destinations(decltype(&GetForegroundWindow) front = GetForegroundWindow, DestinationLimits limits = {});
    ~Destinations();
    Destinations(const Destinations&) = delete;
    Destinations& operator=(const Destinations&) = delete;

    // Garante o destino do ditado serial. fresh diz que ele começou a ser falado agora, e o campo de agora vale.
    void follow(Id serial, HWND window, bool fresh = false);
    // O ditado vai para outro lugar. O próximo follow escolhe de novo.
    void forget(Id serial) { records_.erase(serial); }
    // Esquece os destinos dos ditados que não existem mais.
    void keep(const std::vector<Id>& serials);
    // A entrega acabou de ver que não dá para escrever. Vale até a próxima conferência.
    void report(Id serial, Barrier barrier);
    // Recolhe respostas, encerra uma consulta vencida e começa a próxima. Só o atual é conferido de novo.
    void poll(Id current, Id now_ms);
    bool busy() const;
    const Destination* find(Id serial) const;
    // Consultas que passaram do prazo e ficaram para trás.
    int abandoned() const { return abandoned_; }
    // Onde fica o campo desta janela agora. Espera no máximo o prazo, porque o microfone vem depois. Vazio se não deu tempo.
    std::optional<RECT> locate(HWND window, DWORD limit);

private:
    struct Desk;
    struct Record {
        Destination at;
        // Identifica a consulta. Muda com o destino, para uma resposta antiga não valer.
        Id ticket = 0;
        // O que se sabia do campo na última vez em que ele pôde ser consultado.
        Barrier verdict = Barrier::unsupported;
        Id next_ms = 0;
    };
    void hire();
    static void work(std::shared_ptr<Desk> desk, decltype(&GetForegroundWindow) front, DestinationLimits limits);

    decltype(&GetForegroundWindow) front_;
    DestinationLimits limits_;
    std::map<Id, Record> records_;
    std::shared_ptr<Desk> desk_;
    // Número da consulta em curso. Zero sem consulta.
    Id asked_ = 0;
    Id last_ = 0, tickets_ = 0;
    int abandoned_ = 0;
};
} // namespace enuncy
