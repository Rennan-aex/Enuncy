#include "insertion.hpp"
#include "field.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <system_error>
#include <thread>

namespace enuncy {
namespace {
using namespace field;
// Threads presas ao mesmo tempo antes de parar de abrir outras.
constexpr int stuck_limit = 3;
// Um campo maior que isto não é lido, e então o resultado fica sem conferência.
constexpr int longest = 1 << 20;
constexpr DWORD pace = 15;

// As quebras e os espaços de cada programa, igualados. Marcas invisíveis saem.
std::wstring plain(std::wstring_view text) {
    std::wstring result;
    result.reserve(text.size());
    for (const auto c : text) {
        if (c == L'\r' || c == L'\n' || c == L'\v' || c == L'\x2028' || c == L'\x2029') continue;
        if (c == L'\xA0') result += L' ';
        else if (c != L'\xFEFF' && c != L'\x200B' && c != L'\xFFFC') result += c;
    }
    return result;
}
// O texto como pode aparecer: sem as quebras, ou com um espaço no lugar de cada uma.
std::vector<std::wstring> shapes(std::wstring_view text) {
    std::vector<std::wstring> list{plain(text)};
    if (text.find(L'\n') != text.npos) {
        std::wstring spaced(text);
        std::ranges::replace(spaced, L'\n', L' ');
        list.push_back(plain(spaced));
    }
    return list;
}
std::size_t count(std::wstring_view all, std::wstring_view part) {
    std::size_t found = 0;
    for (auto at = all.find(part); !part.empty() && at != all.npos; at = all.find(part, at + part.size())) ++found;
    return found;
}

bool classic(HWND focus) {
    // Classes que atendem EM_REPLACESEL. O Bloco de Notas atual usa uma variação do Rich Edit.
    wchar_t type[16]{};
    GetClassNameW(focus, type, ARRAYSIZE(type));
    return !_wcsicmp(type, L"Edit") || !_wcsnicmp(type, L"RichEdit", 8);
}
// Só depois de saber que não é senha nem terminal.
std::optional<std::wstring> read(IUIAutomationElement* element, HWND focus, DWORD limit) {
    if (classic(focus)) {
        DWORD_PTR size = 0, got = 0;
        if (!SendMessageTimeoutW(focus, WM_GETTEXTLENGTH, 0, 0, SMTO_ABORTIFHUNG, limit, &size) || size >= longest) return {};
        std::wstring text(size + 1, L'\0');
        if (!SendMessageTimeoutW(focus, WM_GETTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()), SMTO_ABORTIFHUNG, limit, &got)) return {};
        text.resize(std::min<std::size_t>(got, size));
        return plain(text);
    }
    if (!element) return {};
    BSTR value = nullptr;
    ComPtr<IUIAutomationTextPattern> text;
    ComPtr<IUIAutomationTextRange> range;
    ComPtr<IUIAutomationValuePattern> plain_value;
    if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text))) && text) {
        if (FAILED(text->get_DocumentRange(&range)) || !range || FAILED(range->GetText(longest, &value))) return {};
    } else if (FAILED(element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&plain_value))) || !plain_value ||
               FAILED(plain_value->get_CurrentValue(&value))) return {};
    const std::wstring_view all(value ? value : L"", SysStringLen(value));
    auto result = all.size() < longest ? std::optional(plain(all)) : std::nullopt;
    SysFreeString(value);
    return result;
}
std::optional<std::wstring> selection(IUIAutomationElement* element) {
    ComPtr<IUIAutomationTextPattern> text;
    ComPtr<IUIAutomationTextRangeArray> ranges;
    ComPtr<IUIAutomationTextRange> range;
    int size = 0;
    BSTR value = nullptr;
    if (!element || FAILED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text))) || !text || FAILED(text->GetSelection(&ranges)) || !ranges ||
        FAILED(ranges->get_Length(&size)) || size != 1 || FAILED(ranges->GetElement(0, &range)) || !range || FAILED(range->GetText(longest, &value))) return {};
    auto result = plain({value ? value : L"", SysStringLen(value)});
    SysFreeString(value);
    return result;
}
} // namespace

bool arrived(std::wstring_view before_raw, std::wstring_view after_raw, std::wstring_view text, const std::optional<std::wstring>& chosen_raw) {
    const auto before = plain(before_raw), after = plain(after_raw), chosen = plain(chosen_raw.value_or(L""));
    // Sem mudança, nada prova que o texto novo é o que está ali.
    if (before == after) return false;
    const auto same = [](std::wstring_view a, std::wstring_view b) { return static_cast<std::size_t>(std::ranges::mismatch(a, b).in1 - a.begin()); };
    for (const auto& part : shapes(text)) {
        if (part.empty()) continue;
        const bool more = count(after, part) > count(before, part);
        // Um campo vazio pode informar o texto de ajuda dele, que some ao escrever.
        if (more && after == part) return true;
        if (after.size() < part.size() || (chosen_raw && after.size() + chosen.size() != before.size() + part.size()) || (!chosen_raw && !more)) continue;
        // O começo e o fim continuam iguais, e entre eles está só o texto.
        const auto rest = after.size() - part.size();
        if (rest > before.size()) continue;
        const auto head = same(before, after);
        const auto tail = same(std::wstring(before.rbegin(), before.rend()), std::wstring(after.rbegin(), after.rend()));
        for (auto at = rest > tail ? rest - tail : 0; at <= std::min(head, rest); ++at)
            if (!after.compare(at, part.size(), part) && (!chosen_raw || !before.compare(at, chosen.size(), chosen))) return true;
    }
    return false;
}

struct Insertion::Desk {
    struct Job { Step step; Order order; Destination at; bool raised; std::shared_ptr<Board::Loan> loan; };
    struct Answer { Reply reply; bool paste = false; std::shared_ptr<Kept> kept{}; };
    std::mutex lock;
    std::condition_variable ready;
    std::optional<Job> job;
    std::deque<Answer> answers;
    bool stop = false, working = true;
    // Os pedidos até este terminaram. Nada deles pode mais ser escrito.
    std::atomic<Id> ended = 0;
    std::shared_ptr<std::atomic<int>> threads;
};

// O que a thread lembra entre os passos de um pedido.
struct Insertion::Work {
    Desk& desk;
    Hands hands;
    InsertionLimits limits;
    IUIAutomation* api;
    Id order = 0;
    HWND focus{};
    bool message = false;
    ComPtr<IUIAutomationElement> element{};
    std::optional<std::wstring> before{}, chosen{};

    bool over() const { return desk.ended >= order; }
    bool held() const {
        return std::ranges::any_of(std::initializer_list<int>{VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN}, [&](int key) { return hands.key(key) < 0; });
    }
    template<class Check> bool until(DWORD limit, Check check) const {
        for (const auto end = GetTickCount64() + limit; !check(); Sleep(pace)) if (over() || GetTickCount64() >= end) return false;
        return true;
    }
    // Janela, processo e campo de agora. Nunca vale o que se sabia antes.
    Barrier confirm(const Destination& at, Seen& seen) {
        focus = focus_of(at.thread);
        if (!focus) focus = at.window;
        seen = look(api, at.window, focus, at.field);
        if (hands.front() != at.window) return Barrier::changed;
        if (seen.secret) return Barrier::secret;
        if (!seen.ok) return Barrier::unsupported;
        return seen.id != at.field ? Barrier::changed : seen.editable ? Barrier::none : Barrier::unsupported;
    }

    Barrier check(Desk::Job& job, Desk::Answer& answer) {
        auto& at = job.at;
        const auto front = [&] { return hands.front() == at.window; };
        if (!front() && (!job.raised || !until(limits.front, front))) return job.raised ? Barrier::behind : Barrier::changed;
        if (!until(limits.release, [&] { return !held(); })) return Barrier::held;
        if (const auto far_away = reach(at); far_away != Barrier::none) return far_away;
        // Perguntar ao próprio Enuncy dependeria da thread da janela dele.
        if (at.process == GetCurrentProcessId()) return Barrier::unsupported;
        if (at.field.empty()) return at.barrier == Barrier::secret ? Barrier::secret : Barrier::unsupported;
        const auto now = focus_of(at.thread);
        if (!responds(now ? now : at.window, limits.respond)) return Barrier::unresponsive;
        Seen seen;
        auto barrier = Barrier::unsupported;
        // O foco volta ao campo um instante depois da janela. Uma senha não espera.
        until(limits.identify, [&] { return (barrier = confirm(at, seen)) == Barrier::none || barrier == Barrier::secret; });
        if (barrier != Barrier::none) return barrier;
        if ((at.terminal || seen.terminal) && job.order.text.find('\n') != std::string::npos) return Barrier::breaks;
        answer.paste = !(message = classic(focus));
        if (message) return Barrier::none;
        answer.kept = std::make_shared<Kept>(keep_clipboard());
        return answer.kept->whole ? Barrier::none : Barrier::clipboard;
    }

    Barrier write(Desk::Job& job, bool& intact) {
        intact = true;
        const auto& at = job.at;
        Seen seen;
        if (const auto barrier = confirm(at, seen); barrier != Barrier::none) return barrier;
        element = seen.element;
        before.reset();
        chosen.reset();
        if (!at.terminal && !seen.terminal) {
            before = read(element.Get(), focus, limits.write);
            chosen = selection(element.Get());
        }
        const auto text = widen(job.order.text);
        const auto field = focus;
        // Tudo de novo depois da leitura. Daqui até escrever sobram microssegundos.
        if (const auto barrier = confirm(at, seen); barrier != Barrier::none) return barrier;
        if (field != focus || classic(focus) != message) return Barrier::changed;
        if (const auto far_away = reach(job.at); far_away != Barrier::none) return far_away;
        if (held()) return Barrier::held;
        if (hands.front() != at.window || focus_of(at.thread) != focus) return Barrier::changed;
        // Primeiro anuncia, depois confere. Assim a área nunca volta com uma colagem a caminho.
        if (!message) job.loan->pasted = true;
        if (over()) {
            if (!message) job.loan->pasted = false;
            return Barrier::cancelled;
        }
        if (message) {
            intact = false;
            std::wstring value;
            for (const auto c : text) { if (c == L'\n') value += L'\r'; value += c; }
            DWORD_PTR unused = 0;
            return SendMessageTimeoutW(focus, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(value.c_str()), SMTO_ABORTIFHUNG, limits.write, &unused) ?
                Barrier::none : Barrier::unresponsive;
        }
        INPUT keys[4]{};
        for (int i = 0; i < 4; ++i) {
            const WORD code = i == 0 || i == 3 ? VK_CONTROL : 'V';
            keys[i].type = INPUT_KEYBOARD;
            keys[i].ki = {code, static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC)), i > 1 ? KEYEVENTF_KEYUP : 0u, 0, 0};
        }
        const auto sent = hands.send(4, keys, sizeof(INPUT));
        if (sent) {
            intact = false;
            return sent == 4 ? Barrier::none : Barrier::unresponsive;
        }
        job.loan->pasted = false;
        return Barrier::unresponsive;
    }

    // Verdadeiro só quando o campo mostra o texto uma vez a mais.
    bool verify(const Desk::Job& job) {
        const auto text = widen(job.order.text);
        if (before) {
            for (const auto end = GetTickCount64() + limits.verify; GetTickCount64() < end && !over(); Sleep(pace)) {
                const auto after = read(element.Get(), focus, limits.respond);
                if (!after || !arrived(*before, *after, text, chosen)) continue;
                Sleep(limits.settle);
                // A pessoa pode ter continuado a escrever. O que não pode é o texto aparecer outra vez, ou sumir.
                const auto later = read(element.Get(), focus, limits.respond);
                return later && std::ranges::any_of(shapes(text), [&](const std::wstring& part) {
                    const auto times = count(*after, part);
                    return times && times == count(*later, part);
                });
            }
            return false;
        }
        // Sem leitura, resta esperar o destino pegar o texto, para a área poder voltar.
        if (job.loan && until(limits.take, [&] { return job.loan->taken.load(); })) Sleep(limits.settle);
        return false;
    }
};

void Insertion::work(std::shared_ptr<Desk> desk, Hands hands, InsertionLimits limits, std::function<void()> wake) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    {
        const auto api = com ? automation() : nullptr;
        Work at{*desk, hands, limits, api.Get()};
        for (;;) {
            std::unique_lock guard(desk->lock);
            desk->working = false;
            desk->ready.notify_all();
            desk->ready.wait(guard, [&] { return desk->stop || desk->job; });
            if (desk->stop) break;
            auto job = *std::exchange(desk->job, std::nullopt);
            desk->working = true;
            guard.unlock();

            at.order = job.order.number;
            Desk::Answer answer{{at.order, job.step}};
            if (job.step == Step::check) answer.reply.barrier = at.check(job, answer);
            else if (job.step == Step::write) answer.reply.barrier = at.write(job, answer.reply.intact);
            else if (at.verify(job)) answer.reply.found = job.order.text;

            guard.lock();
            desk->answers.push_back(std::move(answer));
            desk->working = false;
            const bool stopped = desk->stop;
            guard.unlock();
            if (wake && !stopped) wake();
        }
    }
    --*desk->threads;
    if (com) CoUninitialize();
}

Insertion::Insertion(Hands hands, InsertionLimits limits, std::function<void()> wake) : hands_(hands), limits_(limits), wake_(std::move(wake)) { hire(); }

Insertion::~Insertion() {
    if (desk_) {
        desk_->ended = ~Id{0};
        std::unique_lock guard(desk_->lock);
        desk_->stop = true;
        desk_->ready.notify_all();
        // Um programa travado não segura a saída.
        desk_->ready.wait_for(guard, std::chrono::milliseconds(limits_.identify), [&] { return !desk_->working; });
    }
    // Ao sair, a área volta mesmo sem sinal de leitura.
    for (int tries = 0; kept_ && !board_.give_back(*kept_) && tries < 20; ++tries) Sleep(10);
}

void Insertion::hire() {
    static const auto threads = std::make_shared<std::atomic<int>>(0);
    if (desk_ || *threads >= stuck_limit) return;
    auto desk = std::make_shared<Desk>();
    desk->threads = threads;
    ++*threads;
    try {
        std::thread(work, desk, hands_, limits_, wake_).detach();
        desk_ = std::move(desk);
    } catch (const std::system_error&) { --*threads; }
}
void Insertion::abandon() {
    // Ela termina sozinha quando o outro programa responder, sem escrever nada.
    desk_->ended = ~Id{0};
    {
        const std::lock_guard guard(desk_->lock);
        desk_->stop = true;
        desk_->ready.notify_all();
    }
    desk_.reset();
    ++abandoned_;
}

void Insertion::reply(Id order, Step step, Barrier barrier, bool intact) { ready_.push_back({order, step, barrier, {}, intact}); }

void Insertion::dispatch(Step step, const Order& order) {
    const auto* at = where ? where(order.serial) : nullptr;
    if (!at) return reply(order.number, step, Barrier::changed, step == Step::write);
    if (desk_) {
        std::unique_lock guard(desk_->lock);
        const bool stuck = desk_->working && desk_->ended;
        guard.unlock();
        // Ainda presa a um pedido que já terminou.
        if (stuck && step == Step::check) abandon();
    }
    hire();
    if (!desk_) return reply(order.number, step, Barrier::unresponsive, step == Step::write);
    {
        const std::lock_guard guard(desk_->lock);
        desk_->job = Desk::Job{step, order, *at, raised_, paste_ ? board_.loan() : nullptr};
    }
    desk_->ready.notify_all();
}

// Copiar vale na hora e não depende do destino.
void Insertion::copy(Step step, const Order& order) {
    const auto text = widen(order.text);
    const auto owner = editor ? editor() : nullptr;
    if (step == Step::check) return reply(order.number, step, Barrier::none);
    if (step == Step::write) return reply(order.number, step, hands_.copy(owner, text) ? Barrier::none : Barrier::clipboard, true);
    auto now = hands_.paste(owner).value_or(L"");
    std::erase(now, L'\r');
    ready_.push_back({order.number, step, Barrier::none, now == text ? order.text : std::string{}});
}

void Insertion::ask(Step step, Order order) {
    if (order.act == Act::copy) return copy(step, order);
    if (step == Step::check) {
        current_ = order.number;
        paste_ = false;
        found_.reset();
        tend(GetTickCount64());
        const auto* at = where ? where(order.serial) : nullptr;
        raised_ = at && editor && hands_.front() == editor() && at->window != editor();
        // Uma janela minimizada não é restaurada sem a pessoa pedir.
        if (raised_ && !IsIconic(at->window)) hands_.raise(at->window);
        waiting_ = std::move(order);
        waiting_ms_ = GetTickCount64();
        return;
    }
    if (step == Step::write && paste_) {
        const auto* at = where ? where(order.serial) : nullptr;
        if (!at || !found_) return reply(order.number, step, at ? Barrier::clipboard : Barrier::changed, true);
        const bool offered = board_.offer(widen(order.text), found_->sequence);
        // offer pode ter esvaziado a área antes de falhar. Nesse caso ela também precisa voltar.
        if (offered || board_.owns()) {
            kept_ = std::move(found_);
            borrower_ = at->window;
            borrower_process_ = at->process;
            lent_ms_ = GetTickCount64();
            lent_order_ = order.number;
            confirmed_ = false;
            probe_ms_ = 0;
            answered_ = 0;
        }
        if (!offered) return reply(order.number, step, Barrier::clipboard, true);
    }
    // Enviar é de outra etapa.
    if (step == Step::recheck || step == Step::send) return reply(order.number, step, Barrier::unsupported);
    dispatch(step, order);
}

void Insertion::end(Id order) {
    if (waiting_ && waiting_->number == order) waiting_.reset();
    if (desk_) desk_->ended = std::max<Id>(desk_->ended, order);
    if (current_ == order) current_ = 0;
    tend(GetTickCount64());
}

std::optional<Reply> Insertion::take() {
    if (waiting_) {
        // Confirmar logo depois de começar pode chegar antes da primeira consulta.
        const auto* at = where ? where(waiting_->serial) : nullptr;
        // O destino anterior ainda pode pedir o texto dele.
        if (kept_ && GetTickCount64() >= waiting_ms_ + limits_.queue) reply(std::exchange(waiting_, std::nullopt)->number, Step::check, Barrier::unresponsive);
        else if (!kept_ && (!at || at->checked)) dispatch(Step::check, *std::exchange(waiting_, std::nullopt));
    }
    if (desk_) {
        std::deque<Desk::Answer> answers;
        { const std::lock_guard guard(desk_->lock); answers.swap(desk_->answers); }
        for (auto& answer : answers) {
            if (answer.reply.order != current_) continue;
            if (answer.reply.step == Step::check) {
                paste_ = answer.paste;
                found_ = std::move(answer.kept);
            }
            if (answer.reply.step == Step::verify && !answer.reply.found.empty()) confirmed_ = true;
            ready_.push_back(std::move(answer.reply));
        }
    }
    if (ready_.empty()) return {};
    auto first = std::move(ready_.front());
    ready_.pop_front();
    return first;
}

void Insertion::tend(Id now) {
    if (!kept_) return;
    if (!board_.owns()) {
        // Alguém copiou outra coisa. Isso vale mais do que o que estava antes.
        kept_.reset();
        return;
    }
    if (current_ == lent_order_) return;
    const auto& loan = *board_.loan();
    const bool read_by = loan.taken && loan.reader == borrower_process_ && now >= loan.taken_ms + limits_.settle;
    // Sem saber quem leu, só vale se o destino já atendeu o que recebeu antes, e a tecla de colar entre isso.
    bool nameless = loan.pasted && loan.taken && !loan.early && !loan.reader && now >= loan.taken_ms + limits_.nameless;
    if (nameless && now >= probe_ms_) {
        // Uma pergunta passa na frente das teclas. Por isso ele precisa atender duas, com tempo entre elas.
        probe_ms_ = now + limits_.settle;
        answered_ = responds(borrower_, 20) ? answered_ + 1 : 0;
    }
    nameless = nameless && answered_ > 1;
    // Um programa travado ainda vai pedir o texto quando voltar.
    const bool late = now >= lent_ms_ + limits_.lend && !(IsWindow(borrower_) && IsHungAppWindow(borrower_));
    if ((!loan.pasted || confirmed_ || read_by || nameless || late) && board_.give_back(*kept_)) kept_.reset();
}
} // namespace enuncy
