#include "destination.hpp"

#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>

namespace enuncy {
namespace {
using Microsoft::WRL::ComPtr;
// Consultas presas ao mesmo tempo antes de parar de abrir threads.
constexpr int stuck_limit = 3;
constexpr DWORD naming = 2000;

DWORD level(HANDLE process) {
    HANDLE token{};
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return MAXDWORD;
    alignas(TOKEN_MANDATORY_LABEL) unsigned char data[128]{};
    DWORD size = 0, result = MAXDWORD;
    if (GetTokenInformation(token, TokenIntegrityLevel, data, sizeof(data), &size)) {
        const auto sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(data)->Label.Sid;
        result = *GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1);
    }
    CloseHandle(token);
    return result;
}

std::wstring describe(const std::wstring& path) {
    DWORD unused = 0;
    std::vector<BYTE> data(GetFileVersionInfoSizeW(path.c_str(), &unused));
    struct Language { WORD language, page; }* languages = nullptr;
    UINT length = 0;
    if (!data.empty() && GetFileVersionInfoW(path.c_str(), 0, static_cast<DWORD>(data.size()), data.data()) &&
        VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&languages), &length) && length >= sizeof(Language)) {
        wchar_t key[64]{};
        swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", languages->language, languages->page);
        wchar_t* name = nullptr;
        if (VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&name), &length) && length > 1 && *name) return name;
    }
    return std::filesystem::path(path).stem().wstring();
}

HWND focus_of(DWORD thread) {
    GUITHREADINFO info{sizeof(info)};
    return GetGUIThreadInfo(thread, &info) ? info.hwndFocus : nullptr;
}
bool responds(HWND window, DWORD limit) {
    DWORD_PTR unused = 0;
    return SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, limit, &unused) != 0;
}

struct Seen {
    bool ok = false, secret = false, editable = false;
    std::vector<int> id;
};
std::vector<int> identity(IUIAutomationElement* element) {
    SAFEARRAY* ids{};
    std::vector<int> result;
    if (FAILED(element->GetRuntimeId(&ids)) || !ids) return result;
    long low = 0, high = -1;
    SafeArrayGetLBound(ids, 1, &low);
    SafeArrayGetUBound(ids, 1, &high);
    for (long i = low; i <= high; ++i) { int value = 0; SafeArrayGetElement(ids, &i, &value); result.push_back(value); }
    SafeArrayDestroy(ids);
    return result;
}
// O foco do Windows pode já estar em outra janela.
bool belongs(IUIAutomation* api, ComPtr<IUIAutomationElement> element, HWND window) {
    ComPtr<IUIAutomationTreeWalker> walker;
    if (FAILED(api->get_RawViewWalker(&walker))) return false;
    while (element) {
        UIA_HWND handle{};
        if (SUCCEEDED(element->get_CurrentNativeWindowHandle(&handle)) && handle)
            return GetAncestor(static_cast<HWND>(handle), GA_ROOT) == window;
        ComPtr<IUIAutomationElement> up;
        if (FAILED(walker->GetParentElement(element.Get(), &up))) return false;
        element = up;
    }
    return false;
}
// O campo com foco. Só a identidade e o tipo: o conteúdo nunca é pedido.
Seen look(IUIAutomation* api, const Destination& at, HWND focus) {
    Seen seen;
    wchar_t type[16]{};
    GetClassNameW(focus, type, ARRAYSIZE(type));
    if (_wcsicmp(type, L"Edit") == 0 && GetWindowLongW(focus, GWL_STYLE) & ES_PASSWORD) {
        seen.ok = seen.secret = true;
        return seen;
    }
    if (!api) return seen;
    ComPtr<IUIAutomationElement> element;
    if (FAILED(api->GetFocusedElement(&element)) || !element ||
        (((seen.id = identity(element.Get())) != at.field || seen.id.empty()) && !belongs(api, element, at.window))) {
        element.Reset();
        if (FAILED(api->ElementFromHandle(focus, &element)) || !element) return seen;
        seen.id = identity(element.Get());
    }
    BOOL flag = FALSE;
    // A senha vem primeiro. Nada mais é pedido a um campo assim.
    if (FAILED(element->get_CurrentIsPassword(&flag))) return seen;
    seen.ok = true;
    if ((seen.secret = flag != FALSE)) return seen;
    ComPtr<IUIAutomationTextPattern> text;
    ComPtr<IUIAutomationValuePattern> value;
    const bool has_text = SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text))) && text;
    const bool has_value = SUCCEEDED(element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) && value;
    const bool fixed = has_value && SUCCEEDED(value->get_CurrentIsReadOnly(&flag)) && flag;
    seen.editable = (has_text || has_value) && !fixed && !seen.id.empty();
    return seen;
}
} // namespace

struct Destinations::Desk {
    struct Job { Destination at; Barrier verdict; bool away; };
    struct Reply { Destination at; Barrier verdict; bool away; bool done; };
    std::mutex lock;
    std::condition_variable ready;
    std::optional<Job> job;
    std::deque<Reply> replies;
    // A thread nasce ocupada, preparando a automação.
    bool stop = false, working = true;
    // Até quando a consulta em curso pode ir. Só conta depois que ela tem vez no processador.
    std::atomic<Id> due = 0;
    std::shared_ptr<std::atomic<int>> threads;
};

void Destinations::work(std::shared_ptr<Desk> desk, decltype(&GetForegroundWindow) front, DestinationLimits limits) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    ComPtr<IUIAutomation> api;
    if (com && SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&api)))) {
        if (ComPtr<IUIAutomation2> bounds; SUCCEEDED(api.As(&bounds))) {
            bounds->put_ConnectionTimeout(1000);
            bounds->put_TransactionTimeout(1000);
            bounds->put_AutoSetFocus(FALSE);
        }
        // A primeira consulta carrega DLLs. Melhor agora do que durante a abertura do microfone.
        ComPtr<IUIAutomationElement> root;
        int unused = 0;
        if (SUCCEEDED(api->GetRootElement(&root)) && root) root->get_CurrentProcessId(&unused);
    }
    std::map<std::wstring, std::wstring> names;

    const auto reach = [&](Destination& at) {
        DWORD process = 0;
        const auto thread = GetWindowThreadProcessId(at.window, &process);
        if (!thread) return Barrier::closed;
        if (process != at.process || thread != at.thread) return Barrier::changed;
        const auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
        // Sem permissão até para consultar, o mais seguro é tratar como protegido.
        if (!handle) return IsWindow(at.window) ? Barrier::elevated : Barrier::closed;
        FILETIME made{}, end{}, kernel{}, user{};
        Id started = 0;
        if (GetProcessTimes(handle, &made, &end, &kernel, &user)) started = ULARGE_INTEGER{{made.dwLowDateTime, made.dwHighDateTime}}.QuadPart;
        if (at.name.empty()) {
            std::wstring path(32768, L'\0');
            auto size = static_cast<DWORD>(path.size());
            if (QueryFullProcessImageNameW(handle, 0, path.data(), &size)) {
                path.resize(size);
                auto& name = names[path];
                if (name.empty()) name = describe(path);
                at.name = name;
            }
        }
        const bool above = level(handle) > level(GetCurrentProcess());
        CloseHandle(handle);
        if (at.started && at.started != started) return Barrier::changed;
        at.started = started;
        return above ? Barrier::elevated : Barrier::none;
    };

    for (;;) {
        std::unique_lock guard(desk->lock);
        desk->working = false;
        desk->ready.notify_all();
        desk->ready.wait(guard, [&] { return desk->stop || desk->job; });
        if (desk->stop) break;
        auto [at, verdict, away] = *std::exchange(desk->job, std::nullopt);
        desk->working = true;
        guard.unlock();

        const bool first = !at.checked;
        // O nome vem do arquivo do programa, e um disco lento não é um programa travado.
        const auto respond = limits.respond + (first ? limits.patience : 0), query = limits.query + (first ? 2 * limits.patience : 0);
        desk->due = GetTickCount64() + naming + query;
        auto window = reach(at);
        desk->due = GetTickCount64() + query;
        if (first) {
            // O nome aparece logo, mesmo que o programa não responda.
            const std::lock_guard again(desk->lock);
            desk->replies.push_back({at, verdict, away, false});
        }
        if (window == Barrier::none && !responds(IsWindow(at.focus) ? at.focus : at.window, respond)) window = Barrier::unresponsive;
        // O próprio Enuncy não é consultado, porque a resposta dependeria da thread da janela dele.
        if (window == Barrier::none && front() == at.window && at.process != GetCurrentProcessId()) {
            const auto focus = focus_of(at.thread);
            const auto target = focus ? focus : at.window;
            const auto still = [&] { return front() == at.window && focus_of(at.thread) == focus; };
            // Só no começo do ditado, ou na primeira vez na frente, o campo pode ser escolhido.
            // Depois disso, um campo reconhecido tarde pode já não ser o do ditado.
            if (away) at.focus = target;
            const bool choose = away || (first && at.focus == target);
            auto seen = look(api.Get(), at, target);
            for (const auto end = GetTickCount64() + limits.settle; choose && seen.ok && !seen.secret && !seen.editable && still() && GetTickCount64() < end;) {
                Sleep(25);
                seen = look(api.Get(), at, target);
            }
            // Trocar de janela no meio da consulta invalida o que ela viu.
            if (still()) {
                if (choose && seen.editable) at.field = seen.id;
                verdict = seen.secret ? Barrier::secret : at.field.empty() || !seen.ok ? Barrier::unsupported :
                    seen.id != at.field ? Barrier::changed : seen.editable ? Barrier::none : Barrier::unsupported;
                away = false;
            }
        }
        at.barrier = window == Barrier::none ? verdict : window;
        at.checked = true;

        guard.lock();
        desk->due = 0;
        desk->replies.push_back({std::move(at), verdict, away, true});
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
        else record.away = true;
    }
    record.ticket = ++tickets_;
    record.next_ms = 0;
    if (!record.at.thread) {
        // O instante do comando. Estas duas perguntas não esperam o outro programa.
        record.at.thread = GetWindowThreadProcessId(window, &record.at.process);
        const auto focus = focus_of(record.at.thread);
        record.at.focus = focus ? focus : window;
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
                record.away = reply.away;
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
    { const std::lock_guard guard(desk_->lock); desk_->job = Desk::Job{next->at, next->verdict, next->away}; }
    desk_->ready.notify_all();
}
} // namespace enuncy
