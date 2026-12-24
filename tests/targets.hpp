#pragma once
// Prova técnica de E2, fora do produto: escrever em outro programa e conferir se o texto chegou.
// O que é lido do destino fica só em memória. Os registros têm contagens e tempos, nunca texto lido.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <uiautomation.h>
#include <wrl/client.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace proof {
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
// Multiplica os prazos. Só muda nos testes que não medem tempo, para um computador ocupado não parecer um programa travado.
inline DWORD patience = 1;
inline double since(Clock::time_point start) { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }

enum class Refusal { none, closed, changed, secret, elevated, silent };
enum class Path { message, paste, type };
const char* name(Refusal);
const char* name(Path);

// As consultas rodam em outra thread. Vencido o prazo, a thread é abandonada e quem pediu segue respondendo.
class Automation {
public:
    using Work = std::function<void(IUIAutomation*)>;
    ~Automation();
    bool run(Work work, DWORD limit);
    template<class T> std::optional<T> ask(std::function<T(IUIAutomation*)> work, DWORD limit = 1000) {
        // O resultado pertence também à consulta, que pode terminar depois do prazo.
        const auto value = std::make_shared<T>();
        if (!run([value, work = std::move(work)](IUIAutomation* api) { *value = work(api); }, limit)) return {};
        return *value;
    }
    double longest_gap{}; // Maior intervalo sem atender a janela, em ms.
    int abandoned{};

private:
    struct State;
    std::shared_ptr<State> state_;
};

struct Field {
    HWND window{}, focus{};
    DWORD process{}, thread{};
    ULONGLONG started{};
    std::wstring program, window_class;
    bool elevated{}, secret{}, automation{}, text{}, value{}, read_only{};
    long type{};
    std::wstring element_class, framework, site;
    int documents{};
    std::vector<int> runtime;
    ComPtr<IUIAutomationElement> element;
    bool classic() const;
    // Um navegador que acabou de ligar a acessibilidade mostra só a janela ou a página. Aí nem a senha é reconhecida.
    bool editable() const { return (text || value) && !read_only; }
};

// Só identifica. Nunca lê o conteúdo. Um campo de senha volta marcado, e as leituras o recusam.
Refusal identify(Automation&, HWND window, HWND focus, Field&, bool focused = true);
Refusal check(Automation&, const Field&, bool focused = true);
std::optional<std::wstring> read(Automation&, const Field&, bool direct = false, DWORD limit = 1000);
bool responds(HWND window, DWORD limit = 200);

enum class Match { whole, spaces, removed, doubled, breaks, cut, twice, partial, lost, other };
const char* name(Match);
// Compara sem mostrar o texto. As quebras do Windows e o espaço rígido são igualados antes.
Match compare(std::wstring_view seen, std::wstring_view expected, std::wstring_view before);
std::wstring plain(std::wstring_view);

// Conteúdo da área de transferência copiado para a memória.
struct Kept {
    struct Item { UINT format; std::vector<unsigned char> data; HENHMETAFILE picture{}; };
    std::vector<Item> items;
    std::vector<std::wstring> lost;
    double ms{};
    bool open = false;
};
class Board {
public:
    Board();
    ~Board();
    Kept keep();
    // O texto só é entregue quando alguém pede. Assim se sabe quando o destino leu.
    bool offer(std::wstring text);
    bool taken() const { return taken_; }
    Clock::time_point taken_at() const { return taken_at_; }
    DWORD reader() const { return reader_; }
    // Falso se outra pessoa ou programa copiou algo nesse intervalo. Nesse caso nada é alterado.
    bool give_back(const Kept&);
    static bool same(const Kept&, const Kept&);
    HWND window() const { return window_; }

private:
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    HWND window_{};
    std::wstring text_;
    bool taken_{};
    DWORD reader_{};
    Clock::time_point taken_at_{};
};
void pump();
// Escreve em campos clássicos sem teclado e sem área de transferência.
bool replace(const Field&, std::wstring_view text, DWORD limit = 1000);

int fields(int argc, wchar_t** argv);
int live(int argc, wchar_t** argv);
} // namespace proof
