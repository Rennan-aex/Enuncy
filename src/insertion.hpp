#pragma once
// Escreve o texto no destino do ditado, confere se ele chegou, devolve a área de transferência e, a pedido, aperta a tecla que envia.
// Também tira de lá o último texto conferido, se ele ainda estiver igual e no mesmo lugar.
// Só envia o texto que conferiu, no mesmo campo e no mesmo site, e nunca tenta de novo.
#include "clipboard.hpp"
#include "delivery.hpp"
#include "destination.hpp"

#include <deque>
#include <functional>

namespace enuncy {
// Trocados nos testes, que rodam em uma área sem janela da frente nem teclado.
struct Hands {
    decltype(&GetForegroundWindow) front = GetForegroundWindow;
    decltype(&SetForegroundWindow) raise = SetForegroundWindow;
    decltype(&GetAsyncKeyState) key = GetAsyncKeyState;
    decltype(&SendInput) send = SendInput;
    // Copiar a pedido da pessoa. Os testes não mexem na área dela.
    decltype(&copy_text) copy = copy_text;
    decltype(&paste_text) paste = paste_text;
};

// Medidos em E2, com folga.
struct InsertionLimits {
    // O destino vir para a frente, e a pessoa soltar as teclas.
    DWORD front = 1000, release = 1000;
    DWORD respond = 200, identify = 500, write = 1000;
    // O destino pegar o texto da área de transferência.
    DWORD take = 1000;
    // O texto aparecer na leitura, e a espera pela segunda leitura.
    DWORD verify = 1500, settle = 250;
    // Sem sinal de que o destino leu, a área volta mesmo assim depois disto.
    DWORD lend = 10000;
    // O Windows Terminal lê sem se identificar. A área espera isto, para o caso de o leitor ter sido outro programa.
    DWORD nameless = 1000;
    // Uma inserção logo depois de outra espera a área voltar.
    DWORD queue = 2500;
};

// Diz se o texto entrou uma vez, comparando o campo inteiro antes e depois. Só as quebras de linha podem mudar.
// chosen é o trecho que estava selecionado. Sem saber dele, vale qualquer trecho, desde que o texto apareça uma vez a mais.
bool arrived(std::wstring_view before, std::wstring_view after, std::wstring_view text, const std::optional<std::wstring>& chosen);

// Chamado só na thread da janela, que nunca espera. Outra thread, que nasce com este objeto, fala com o destino.
class Insertion : public Target {
public:
    // wake é chamado em outra thread quando há resposta.
    Insertion(Hands hands, InsertionLimits limits, std::function<void()> wake);
    ~Insertion() override;
    Insertion(const Insertion&) = delete;
    Insertion& operator=(const Insertion&) = delete;

    // O destino memorizado de um ditado, e a janela do editor.
    std::function<const Destination*(Id serial)> where;
    std::function<HWND()> editor;

    void ask(Step step, Order order) override;
    void end(Id order) override;
    std::optional<Reply> take() override;
    // Falso se o texto entrou sobre uma seleção, porque apagar não devolveria o que estava nela.
    bool undoable(Id serial) const override { return trace_ && trace_->serial == serial; }
    void forget() override { trace_.reset(); }
    // Devolve a área de transferência quando for seguro.
    void tend(Id now_ms);
    // A área ainda está emprestada.
    bool lending() const { return kept_ != nullptr; }
    // Threads presas a um programa que não respondeu.
    int abandoned() const { return abandoned_; }

private:
    // Onde ficou o último texto conferido, contado do começo do campo. Só o trecho é guardado, e nada do que está em volta.
    struct Trace {
        Id serial = 0;
        std::size_t at = 0;
        // Como o campo mostra o trecho, com as quebras de linha dele.
        std::wstring part;
    };
    struct Desk;
    struct Work;
    static void work(std::shared_ptr<Desk> desk, Hands hands, InsertionLimits limits, std::function<void()> wake);
    void hire();
    void abandon();
    void dispatch(Step step, const Order& order);
    void reply(Id order, Step step, Barrier barrier, bool intact = false);
    void copy(Step step, const Order& order);

    Hands hands_;
    InsertionLimits limits_;
    std::function<void()> wake_;
    std::shared_ptr<Desk> desk_;
    int abandoned_ = 0;
    std::deque<Reply> ready_;
    // O pedido que ainda espera a primeira consulta do destino.
    std::optional<Order> waiting_;
    Id waiting_ms_ = 0;
    bool raised_ = false;
    Id current_ = 0;
    std::optional<Trace> trace_;

    // O caminho escolhido em check.
    bool paste_ = false;
    std::shared_ptr<Kept> found_;
    Board board_;
    // O que devolver, para quem o texto foi oferecido e desde quando.
    std::shared_ptr<Kept> kept_;
    HWND borrower_{};
    DWORD borrower_process_ = 0;
    Id lent_ms_ = 0, lent_order_ = 0;
    bool confirmed_ = false;
    // Quando perguntar de novo ao destino, e quantas vezes seguidas ele atendeu.
    Id probe_ms_ = 0;
    int answered_ = 0;
};
} // namespace enuncy
