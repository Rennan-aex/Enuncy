#include "destination.hpp"
#include "field.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>

namespace enuncy {
namespace {
using namespace field;
// Consultas presas ao mesmo tempo antes de parar de abrir threads.
constexpr int stuck_limit = 3;
constexpr DWORD naming = 2000;

} // namespace

struct Destinations::Desk {
    struct Job { Destination at; Barrier verdict; };
    struct Reply { Destination at; Barrier verdict; bool done; };
    std::mutex lock;
    std::condition_variable ready;
    std::optional<Job> job;
    std::deque<Reply> replies;
    // A janela cujo campo alguém espera, e a resposta. Quem desistiu muda o número.
    struct Place { HWND window; std::uint64_t number; };
    std::optional<Place> place;
    std::optional<RECT> spot;
    std::uint64_t places = 0;
    // A thread nasce ocupada, preparando a automação.
    bool stop = false, working = true;
    // Até quando a consulta em curso pode ir. Só conta depois que ela tem vez no processador.
    std::atomic<Id> due = 0;
    std::shared_ptr<std::atomic<int>> threads;
};

void Destinations::work(std::shared_ptr<Desk> desk, decltype(&GetForegroundWindow) front, DestinationLimits limits) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    // As posições vêm em pixels de verdade, em qualquer escala.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto api = com ? automation() : nullptr;
    std::map<std::wstring, std::wstring> names;

    for (;;) {
        std::unique_lock guard(desk->lock);
        desk->working = false;
        desk->ready.notify_all();
        desk->ready.wait(guard, [&] { return desk->stop || desk->job || desk->place; });
        if (desk->stop) break;
        if (const auto place = std::exchange(desk->place, std::nullopt)) {
            desk->working = true;
            guard.unlock();
            desk->due = GetTickCount64() + limits.query;
            const auto spot = front() == place->window ? spot_of(api.Get(), place->window) : std::nullopt;
            guard.lock();
            desk->due = 0;
            if (desk->places == place->number) desk->spot = spot.value_or(RECT{});
            continue;
        }
        auto [at, verdict] = *std::exchange(desk->job, std::nullopt);
        desk->working = true;
        guard.unlock();

        const bool first = !at.checked;
        // O nome vem do arquivo do programa, e um disco lento não é um programa travado.
        const auto respond = limits.respond + (first ? limits.patience : 0), query = limits.query + (first ? 2 * limits.patience : 0);
        desk->due = GetTickCount64() + naming + query;
        auto window = reach(at, &names);
        desk->due = GetTickCount64() + query;
        if (first) {
            // O nome aparece logo, mesmo que o programa não responda.
            const std::lock_guard again(desk->lock);
            desk->replies.push_back({at, verdict, false});
        }
        if (window == Barrier::none && !responds(IsWindow(at.focus) ? at.focus : at.window, respond)) window = Barrier::unresponsive;
        // O próprio Enuncy não é consultado, porque a resposta dependeria da thread da janela dele.
        if (window == Barrier::none && front() == at.window && at.process != GetCurrentProcessId()) {
            auto focus = focus_of(at.thread);
            auto target = focus ? focus : at.window;
            const auto still = [&] { return front() == at.window && focus_of(at.thread) == focus; };
            // Só no começo do ditado, ou na primeira vez na frente, o campo pode ser escolhido.
            // Depois disso, um campo reconhecido tarde pode já não ser o do ditado.
            // A exceção é o navegador que ainda não sabia responder: basta sair do campo e voltar.
            // Quando um menu fecha, a janela volta para a frente antes de devolver o cursor ao campo. Até a primeira consulta terminar, vale o campo que o receber.
            const bool waking = at.away || (first && at.focus == at.window);
            if (waking || at.dozing) at.focus = target;
            const bool choose = at.away || at.dozing || (first && at.focus == target);
            auto seen = look(api.Get(), at.window, target, at.field);
            const bool dozing = at.dozing || seen.dozing;
            // O cursor que volta no meio da olhada pede outra, porque aquela já não vale.
            const auto again = [&] {
                if (waking && target == at.window && front() == at.window && (!focus || !still())) return true;
                // Vale também para a consulta que falhou: ela é a única que escolhe o campo, e o Windows erra uma de vez em quando.
                return !seen.secret && !seen.editable && still();
            };
            for (const auto end = GetTickCount64() + limits.settle; (first || at.away) && choose && again() && GetTickCount64() < end;) {
                Sleep(25);
                if (waking && target == at.window) {
                    focus = focus_of(at.thread);
                    at.focus = target = focus ? focus : at.window;
                }
                seen = look(api.Get(), at.window, target, at.field);
            }
            at.secret = at.secret || seen.secret;
            // Trocar de janela no meio da consulta invalida o que ela viu.
            if (still()) {
                at.terminal = at.terminal || seen.terminal;
                if (choose && seen.editable) at.field = seen.id;
                if (choose) at.dozing = dozing && !seen.secret && !seen.editable;
                // Uma página recém-aberta pode demorar a dizer o endereço. O campo é o mesmo, então o site também é.
                if (seen.editable && seen.id == at.field && at.site.name.empty()) at.site = page_of(api.Get(), seen.element.Get());
                verdict = seen.secret ? Barrier::secret : at.field.empty() || !seen.ok ? Barrier::unsupported :
                    seen.id != at.field ? Barrier::changed : seen.editable ? Barrier::none : Barrier::unsupported;
                at.away = false;
                at.plain = at.plain || (seen.ok && !seen.secret && !seen.dozing);
            }
        }
        at.barrier = window == Barrier::none ? verdict : window;
        at.checked = true;

        guard.lock();
        desk->due = 0;
        desk->replies.push_back({std::move(at), verdict, true});
    }
    --*desk->threads;
    api.Reset();
    if (com) CoUninitialize();
}

Destinations::Destinations(decltype(&GetForegroundWindow) front, DestinationLimits limits) : front_(front), limits_(limits) { hire(); }

Destinations::~Destinations() {
    if (!desk_) return;
    std::unique_lock guard(desk_->lock);
    desk_->stop = true;
    desk_->ready.notify_all();
    // Um programa travado não segura a saída.
    desk_->ready.wait_for(guard, std::chrono::milliseconds(limits_.query), [&] { return !desk_->working; });
}

void Destinations::hire() {
    static const auto threads = std::make_shared<std::atomic<int>>(0);
    if (desk_ || *threads >= stuck_limit) return;
    auto desk = std::make_shared<Desk>();
    desk->threads = threads;
    ++*threads;
    try {
        std::thread(work, desk, front_, limits_).detach();
        desk_ = std::move(desk);
    } catch (const std::system_error&) { --*threads; }
}

void Destinations::follow(Id serial, HWND window, bool fresh) {
    if (!serial || !window) return;
    const auto known = records_.find(serial);
    const bool front = front_() == window;
    const auto before = std::exchange(last_, serial);
    if (known != records_.end() && known->second.at.window == window && !(fresh && front)) return;
    Record record;
    record.at.window = window;
    if (!front) {
        // O editor está na frente. Um rascunho novo segue para onde o anterior ia.
        const auto from = records_.find(before);
        if (from != records_.end() && from->second.at.window == window) record = from->second;
        else record.at.away = true;
    }
    record.ticket = ++tickets_;
    record.next_ms = 0;
    if (!record.at.thread) {
        // O instante do comando. Estas perguntas não esperam o outro programa.
        record.at.thread = GetWindowThreadProcessId(window, &record.at.process);
        const auto focus = focus_of(record.at.thread);
        record.at.focus = focus ? focus : window;
        // Já no começo, porque a escolha feita para este programa vale até para uma confirmação muito rápida.
        record.at.program = program_of(record.at.process);
        if (!record.at.thread) {
            record.at.checked = true;
            record.at.barrier = Barrier::closed;
        }
    }
    records_[serial] = std::move(record);
}

void Destinations::keep(const std::vector<Id>& serials) {
    std::erase_if(records_, [&](const auto& r) { return std::find(serials.begin(), serials.end(), r.first) == serials.end(); });
}

void Destinations::report(Id serial, Barrier barrier) {
    const auto it = records_.find(serial);
    if (it == records_.end()) return;
    it->second.at.barrier = barrier;
    it->second.next_ms = GetTickCount64() + limits_.again;
}

std::optional<RECT> Destinations::locate(HWND window, DWORD limit) {
    if (!desk_ || !window || front_() != window) return {};
    std::unique_lock guard(desk_->lock);
    desk_->place = Desk::Place{window, ++desk_->places};
    desk_->spot.reset();
    desk_->ready.notify_all();
    desk_->ready.wait_for(guard, std::chrono::milliseconds(limit), [&] { return desk_->spot.has_value(); });
    desk_->place.reset();
    ++desk_->places;
    return std::exchange(desk_->spot, std::nullopt);
}

bool Destinations::busy() const {
    return asked_ || std::any_of(records_.begin(), records_.end(), [](const auto& r) { return !r.second.at.checked; });
}

const Destination* Destinations::find(Id serial) const {
    const auto it = records_.find(serial);
    return it == records_.end() ? nullptr : &it->second.at;
}

void Destinations::poll(Id current, Id now) {
    const auto asked = std::find_if(records_.begin(), records_.end(), [&](const auto& r) { return r.second.ticket == asked_; });
    if (desk_ && asked_) {
        std::deque<Desk::Reply> replies;
        { const std::lock_guard guard(desk_->lock); replies.swap(desk_->replies); }
        for (auto& reply : replies) {
            if (asked != records_.end()) {
                auto& record = asked->second;
                record.at = std::move(reply.at);
                record.verdict = reply.verdict;
                record.next_ms = now + limits_.again;
            }
            if (reply.done) asked_ = 0;
        }
        const Id due = desk_->due;
        if (asked_ && due && GetTickCount64() > due) {
            // A thread presa termina sozinha quando o outro programa responder.
            { const std::lock_guard guard(desk_->lock); desk_->stop = true; }
            desk_.reset();
            asked_ = 0;
            ++abandoned_;
            if (asked != records_.end()) {
                asked->second.at.checked = true;
                asked->second.at.barrier = Barrier::unresponsive;
                asked->second.next_ms = now + limits_.again;
            }
        }
    }
    hire();
    if (asked_ || !desk_) return;
    Record* next = nullptr;
    for (auto& [serial, record] : records_)
        if (!record.at.checked ? !next || next->at.checked || record.ticket < next->ticket :
            !next && serial == current && record.next_ms <= now) next = &record;
    if (!next) return;
    asked_ = next->ticket;
    { const std::lock_guard guard(desk_->lock); desk_->job = Desk::Job{next->at, next->verdict}; }
    desk_->ready.notify_all();
}
} // namespace enuncy
