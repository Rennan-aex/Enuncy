#include "targets.hpp"

#include <algorithm>
#include <thread>

namespace proof {
namespace {
constexpr const wchar_t* marks[] = {L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard"};

std::wstring text_of(BSTR value) {
    std::wstring text = value ? std::wstring(value, SysStringLen(value)) : L"";
    SysFreeString(value);
    return text;
}
// Só o nome do site. O endereço completo não sai desta função.
std::wstring host_of(const std::wstring& address) {
    const auto start = address.find(L"://");
    if (start == std::wstring::npos) return {};
    if (address.starts_with(L"file:")) return L"arquivo local";
    const auto end = address.find_first_of(L"/?#", start + 3);
    auto host = address.substr(start + 3, end == std::wstring::npos ? end : end - start - 3);
    if (const auto user = host.rfind(L'@'); user != std::wstring::npos) host.erase(0, user + 1);
    return host;
}
DWORD level(HANDLE process) {
    HANDLE token{};
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return MAXDWORD;
    unsigned char data[128]{};
    DWORD size{}, result = MAXDWORD;
    if (GetTokenInformation(token, TokenIntegrityLevel, data, sizeof(data), &size)) {
        const auto sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(data)->Label.Sid;
        result = *GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1);
    }
    CloseHandle(token);
    return result;
}
bool process_of(Field& f) {
    f.thread = GetWindowThreadProcessId(f.window, &f.process);
    const auto process = f.thread ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, f.process) : nullptr;
    if (!process) return false;
    FILETIME made{}, end{}, kernel{}, user{};
    if (GetProcessTimes(process, &made, &end, &kernel, &user)) f.started = ULARGE_INTEGER{{made.dwLowDateTime, made.dwHighDateTime}}.QuadPart;
    wchar_t path[MAX_PATH * 4]{};
    DWORD size = ARRAYSIZE(path);
    if (QueryFullProcessImageNameW(process, 0, path, &size)) f.program = std::wstring_view(path, size).substr(std::wstring_view(path, size).rfind(L'\\') + 1);
    // Sem permissão para consultar o destino, o caso mais seguro é tratá-lo como protegido.
    f.elevated = level(process) > level(GetCurrentProcess());
    CloseHandle(process);
    return true;
}
struct Seen {
    bool ok{}, secret{}, text{}, value{}, read_only{};
    long type{};
    std::wstring element_class, framework, site;
    int documents{};
    std::vector<int> runtime;
    ComPtr<IUIAutomationElement> element;
};
std::vector<int> runtime_of(IUIAutomationElement* element) {
    SAFEARRAY* ids{};
    std::vector<int> result;
    if (FAILED(element->GetRuntimeId(&ids)) || !ids) return result;
    long low{}, high{-1};
    SafeArrayGetLBound(ids, 1, &low);
    SafeArrayGetUBound(ids, 1, &high);
    for (long i = low; i <= high; ++i) { int value{}; SafeArrayGetElement(ids, &i, &value); result.push_back(value); }
    SafeArrayDestroy(ids);
    return result;
}
Seen look(IUIAutomation* api, HWND focus, bool focused, bool deep) {
    Seen s;
    if (FAILED(focused ? api->GetFocusedElement(&s.element) : api->ElementFromHandle(focus, &s.element)) || !s.element) return s;
    BOOL flag{};
    // A senha vem primeiro. Nada mais é pedido a um campo assim.
    if (FAILED(s.element->get_CurrentIsPassword(&flag))) return s;
    s.ok = true;
    s.runtime = runtime_of(s.element.Get());
    s.element->get_CurrentControlType(reinterpret_cast<CONTROLTYPEID*>(&s.type));
    if ((s.secret = flag != FALSE) || !deep) return s;
    BSTR name{};
    if (SUCCEEDED(s.element->get_CurrentClassName(&name))) s.element_class = text_of(name);
    if (SUCCEEDED(s.element->get_CurrentFrameworkId(&(name = nullptr)))) s.framework = text_of(name);
    ComPtr<IUIAutomationTextPattern> text;
    ComPtr<IUIAutomationValuePattern> value;
    s.text = SUCCEEDED(s.element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text))) && text;
    s.value = SUCCEEDED(s.element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) && value;
    if (s.value && SUCCEEDED(value->get_CurrentIsReadOnly(&flag))) s.read_only = flag != FALSE;
    // O site é o do documento mais externo que tenha endereço.
    ComPtr<IUIAutomationTreeWalker> walker;
    api->get_ControlViewWalker(&walker);
    for (ComPtr<IUIAutomationElement> at = s.element; walker && at;) {
        CONTROLTYPEID type{};
        at->get_CurrentControlType(&type);
        if (type == UIA_DocumentControlTypeId) {
            ComPtr<IUIAutomationValuePattern> address;
            if (SUCCEEDED(at->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&address))) && address) {
                BSTR url{};
                if (SUCCEEDED(address->get_CurrentValue(&url)))
                    if (const auto host = host_of(text_of(url)); !host.empty()) { s.site = host; ++s.documents; }
            }
        }
        ComPtr<IUIAutomationElement> up;
        if (FAILED(walker->GetParentElement(at.Get(), &up))) break;
        at = up;
    }
    return s;
}
std::wstring window_text(HWND focus, DWORD limit, bool& ok) {
    limit *= patience;
    DWORD_PTR size{};
    ok = SendMessageTimeoutW(focus, WM_GETTEXTLENGTH, 0, 0, SMTO_ABORTIFHUNG, limit, &size) != 0;
    std::wstring text(size + 1, L'\0');
    DWORD_PTR got{};
    ok = ok && SendMessageTimeoutW(focus, WM_GETTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()), SMTO_ABORTIFHUNG, limit, &got);
    text.resize(ok ? std::min<std::size_t>(got, size) : 0);
    return text;
}
std::wstring without_breaks(std::wstring_view text, std::wstring_view with) {
    std::wstring result;
    for (const auto c : text) if (c == L'\n') result += with; else result += c;
    return result;
}
std::wstring single_breaks(std::wstring_view text) {
    std::wstring result;
    for (const auto c : text) if (c != L'\n' || result.empty() || result.back() != L'\n') result += c;
    return result;
}
} // namespace

const char* name(Refusal r) {
    constexpr const char* names[] = {"pronto", "fechado", "mudou", "senha", "administrador", "sem resposta"};
    return names[static_cast<int>(r)];
}
const char* name(Path p) {
    constexpr const char* names[] = {"mensagem", "colar", "digitar"};
    return names[static_cast<int>(p)];
}
const char* name(Match m) {
    constexpr const char* names[] = {"inteira", "quebra virou espaco", "quebra removida", "quebra em dobro", "quebras lidas de outro jeito", "cortada na quebra",
                                     "duplicada", "parcial", "perdida", "diferente"};
    return names[static_cast<int>(m)];
}

struct Automation::State {
    std::mutex lock;
    std::condition_variable ready;
    std::deque<std::pair<Work, HANDLE>> queue;
    bool stop{};
};
bool Automation::run(Work work, DWORD limit) {
    limit *= patience;
    if (!state_) {
        state_ = std::make_shared<State>();
        std::thread([state = state_] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            ComPtr<IUIAutomation> api;
            if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&api)))) return;
            if (ComPtr<IUIAutomation2> limits; SUCCEEDED(api.As(&limits))) {
                limits->put_ConnectionTimeout(1000);
                limits->put_TransactionTimeout(1000);
                limits->put_AutoSetFocus(FALSE);
            }
            for (;;) {
                std::unique_lock guard(state->lock);
                state->ready.wait(guard, [&] { return state->stop || !state->queue.empty(); });
                if (state->stop) return;
                const auto [next, done] = std::move(state->queue.front());
                state->queue.pop_front();
                guard.unlock();
                next(api.Get());
                SetEvent(done);
                CloseHandle(done);
            }
        }).detach();
    }
    const auto done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE theirs{};
    DuplicateHandle(GetCurrentProcess(), done, GetCurrentProcess(), &theirs, 0, FALSE, DUPLICATE_SAME_ACCESS);
    { const std::lock_guard guard(state_->lock); state_->queue.emplace_back(std::move(work), theirs); }
    state_->ready.notify_one();
    const auto start = Clock::now();
    auto beat = start;
    bool ok = false;
    for (;;) {
        const auto left = static_cast<double>(limit) - since(start);
        const auto result = MsgWaitForMultipleObjects(1, &done, FALSE, left > 0 ? std::min<DWORD>(static_cast<DWORD>(left) + 1, 15) : 0, QS_ALLINPUT);
        longest_gap = std::max(longest_gap, since(beat));
        beat = Clock::now();
        pump();
        if (result == WAIT_OBJECT_0) { ok = true; break; }
        if (left <= 0) break;
    }
    CloseHandle(done);
    if (!ok) {
        { const std::lock_guard guard(state_->lock); state_->stop = true; }
        state_.reset();
        ++abandoned;
    }
    return ok;
}
Automation::~Automation() {
    if (!state_) return;
    { const std::lock_guard guard(state_->lock); state_->stop = true; }
    state_->ready.notify_one();
}

bool Field::classic() const {
    // Classes que atendem EM_REPLACESEL. O Bloco de Notas atual usa uma variação do Rich Edit.
    return _wcsicmp(window_class.c_str(), L"Edit") == 0 || _wcsnicmp(window_class.c_str(), L"RichEdit", 8) == 0;
}
bool responds(HWND window, DWORD limit) {
    limit *= patience;
    DWORD_PTR result{};
    return SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, limit, &result) != 0;
}

Refusal identify(Automation& automation, HWND window, HWND focus, Field& f, bool focused) {
    f = {};
    f.window = window;
    f.focus = focus ? focus : window;
    if (!IsWindow(window) || !process_of(f)) return Refusal::closed;
    if (f.elevated) return Refusal::elevated;
    wchar_t type[128]{};
    GetClassNameW(f.focus, type, ARRAYSIZE(type));
    f.window_class = type;
    if (_wcsicmp(type, L"Edit") == 0 && GetWindowLongW(f.focus, GWL_STYLE) & ES_PASSWORD) { f.secret = true; return Refusal::secret; }
    if (!responds(f.focus)) return Refusal::silent;
    const auto seen = automation.ask<Seen>([focus = f.focus, focused](IUIAutomation* api) { return look(api, focus, focused, true); }, 2000);
    if (!seen) return Refusal::silent;
    f.automation = seen->ok;
    f.secret = seen->secret;
    f.text = seen->text;
    f.value = seen->value;
    f.read_only = seen->read_only;
    f.type = seen->type;
    f.element_class = seen->element_class;
    f.framework = seen->framework;
    f.site = seen->site;
    f.documents = seen->documents;
    f.runtime = seen->runtime;
    f.element = seen->element;
    return f.secret ? Refusal::secret : Refusal::none;
}
Refusal check(Automation& automation, const Field& f, bool focused) {
    Field now;
    now.window = f.window;
    if (!IsWindow(f.window) || !process_of(now)) return Refusal::closed;
    if (now.process != f.process || now.started != f.started) return Refusal::changed;
    if (focused && GetForegroundWindow() != f.window) return Refusal::changed;
    if (now.elevated) return Refusal::elevated;
    if (!responds(f.focus)) return Refusal::silent;
    if (!f.automation) return Refusal::none;
    const auto seen = automation.ask<Seen>([focus = f.focus, focused](IUIAutomation* api) { return look(api, focus, focused, false); }, 1000);
    if (!seen) return Refusal::silent;
    if (seen->secret) return Refusal::secret;
    return seen->ok && seen->runtime == f.runtime ? Refusal::none : Refusal::changed;
}
std::optional<std::wstring> read(Automation& automation, const Field& f, bool direct, DWORD limit) {
    if (f.secret || f.elevated) return {};
    if (direct) {
        if (!f.classic()) return {};
        bool ok{};
        const auto text = window_text(f.focus, limit, ok);
        return ok ? std::optional(plain(text)) : std::nullopt;
    }
    if (!f.element || (!f.text && !f.value)) return {};
    const auto seen = automation.ask<std::pair<bool, std::wstring>>([element = f.element, use_text = f.text](IUIAutomation*) {
        BSTR value{};
        if (use_text) {
            ComPtr<IUIAutomationTextPattern> pattern;
            ComPtr<IUIAutomationTextRange> range;
            if (FAILED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern))) || !pattern ||
                FAILED(pattern->get_DocumentRange(&range)) || !range || FAILED(range->GetText(65536, &value))) return std::pair(false, std::wstring());
        } else {
            ComPtr<IUIAutomationValuePattern> pattern;
            if (FAILED(element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&pattern))) || !pattern ||
                FAILED(pattern->get_CurrentValue(&value))) return std::pair(false, std::wstring());
        }
        return std::pair(true, text_of(value));
    }, limit);
    return seen && seen->first ? std::optional(plain(seen->second)) : std::nullopt;
}
bool replace(const Field& f, std::wstring_view text, DWORD limit) {
    limit *= patience;
    if (f.secret || f.elevated || !f.classic()) return false;
    std::wstring value;
    for (const auto c : text) { if (c == L'\n') value += L'\r'; value += c; }
    DWORD_PTR result{};
    return SendMessageTimeoutW(f.focus, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(value.c_str()), SMTO_ABORTIFHUNG, limit, &result) != 0;
}

std::wstring plain(std::wstring_view text) {
    std::wstring result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        if (c == L'\r') { result += L'\n'; if (i + 1 < text.size() && text[i + 1] == L'\n') ++i; }
        else if (c == L'\v' || c == L'\x2028' || c == L'\x2029') result += L'\n';
        else if (c == L'\xA0') result += L' ';
        else if (c != L'\xFEFF' && c != L'\x200B' && c != L'\xFFFC') result += c;
    }
    while (!result.empty() && result.back() == L'\n') result.pop_back();
    return result;
}
Match compare(std::wstring_view seen, std::wstring_view expected, std::wstring_view before) {
    if (seen == expected) return Match::whole;
    if (seen == before) return Match::lost;
    if (seen == without_breaks(expected, L" ")) return Match::spaces;
    if (seen == without_breaks(expected, L"")) return Match::removed;
    if (single_breaks(seen) == single_breaks(expected)) return Match::doubled;
    // Todas as palavras na ordem, com outras quebras. Alguns editores não informam onde a linha termina.
    if (without_breaks(seen, L"") == without_breaks(expected, L"")) return Match::breaks;
    if (const auto end = expected.find(L'\n'); end != std::wstring_view::npos && seen == expected.substr(0, end)) return Match::cut;
    if (const auto first = seen.find(expected); first != std::wstring_view::npos && seen.find(expected, first + expected.size()) != std::wstring_view::npos)
        return Match::twice;
    if (!seen.empty() && seen.size() < expected.size() && expected.find(seen) != std::wstring_view::npos) return Match::partial;
    return Match::other;
}

void pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
}
Board::Board() {
    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Enuncy.Prova.Area";
    RegisterClassW(&type);
    window_ = CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, this);
}
Board::~Board() { DestroyWindow(window_); }
LRESULT CALLBACK Board::proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* board = reinterpret_cast<Board*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (board && message == WM_RENDERFORMAT && w == CF_UNICODETEXT) {
        const auto size = (board->text_.size() + 1) * sizeof(wchar_t);
        const auto memory = GlobalAlloc(GMEM_MOVEABLE, size);
        if (memory) {
            memcpy(GlobalLock(memory), board->text_.c_str(), size);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
        }
        if (!board->taken_) {
            board->taken_ = true;
            board->taken_at_ = Clock::now();
            if (const auto reader = GetOpenClipboardWindow()) GetWindowThreadProcessId(reader, &board->reader_);
        }
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}
namespace {
bool open_board(HWND owner) {
    for (int i = 0; i < 20; ++i) { if (OpenClipboard(owner)) return true; Sleep(10); }
    return false;
}
std::wstring format_name(UINT format) {
    wchar_t text[128]{};
    if (format >= 0xC000 && GetClipboardFormatNameW(format, text, ARRAYSIZE(text))) return text;
    return L"formato " + std::to_wstring(format);
}
bool is_mark(UINT format) {
    for (const auto* mark : marks) if (format == RegisterClipboardFormatW(mark)) return true;
    return false;
}
} // namespace
Kept Board::keep() {
    Kept kept;
    const auto start = Clock::now();
    if (!(kept.open = open_board(window_))) return kept;
    std::vector<UINT> formats;
    for (UINT f = EnumClipboardFormats(0); f; f = EnumClipboardFormats(f)) formats.push_back(f);
    const auto has = [&](UINT f) { return std::find(formats.begin(), formats.end(), f) != formats.end(); };
    // O Windows recria estes a partir de outro formato presente.
    const auto made = [&](UINT f) {
        const auto before = [&](UINT other) { return std::find(formats.begin(), formats.end(), other) < std::find(formats.begin(), formats.end(), f); };
        return ((f == CF_TEXT || f == CF_OEMTEXT) && has(CF_UNICODETEXT) && before(CF_UNICODETEXT)) || (f == CF_BITMAP && (has(CF_DIB) || has(CF_DIBV5))) ||
               (f == CF_DIB && has(CF_DIBV5) && before(CF_DIBV5)) || (f == CF_DIBV5 && has(CF_DIB) && before(CF_DIB)) || f == CF_PALETTE ||
               (f == CF_METAFILEPICT && has(CF_ENHMETAFILE));
    };
    for (const auto f : formats) {
        if (made(f) || is_mark(f)) continue;
        const auto named = format_name(f);
        // Ponteiros internos do OLE, sem sentido fora do programa de origem.
        if (named == L"DataObject" || named == L"Ole Private Data") continue;
        if (f == CF_BITMAP || f == CF_METAFILEPICT || (f >= CF_OWNERDISPLAY && f <= CF_DSPENHMETAFILE) || (f >= CF_PRIVATEFIRST && f <= CF_GDIOBJLAST)) {
            kept.lost.push_back(named);
            continue;
        }
        const auto data = GetClipboardData(f);
        if (!data) { kept.lost.push_back(named); continue; }
        Kept::Item item{f, {}, nullptr};
        if (f == CF_ENHMETAFILE) item.picture = CopyEnhMetaFileW(static_cast<HENHMETAFILE>(data), nullptr);
        else if (const auto* bytes = static_cast<const unsigned char*>(GlobalLock(data))) {
            item.data.assign(bytes, bytes + GlobalSize(data));
            GlobalUnlock(data);
        } else { kept.lost.push_back(named); continue; }
        kept.items.push_back(std::move(item));
    }
    CloseClipboard();
    kept.ms = since(start);
    return kept;
}
bool Board::offer(std::wstring text) {
    text_.clear();
    for (const auto c : text) { if (c == L'\n') text_ += L'\r'; text_ += c; }
    taken_ = false;
    reader_ = 0;
    if (!open_board(window_)) return false;
    bool ok = EmptyClipboard() != FALSE;
    for (const auto* mark : marks) {
        const auto memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD));
        if (!SetClipboardData(RegisterClipboardFormatW(mark), memory)) { GlobalFree(memory); ok = false; }
    }
    if (ok) SetClipboardData(CF_UNICODETEXT, nullptr);
    CloseClipboard();
    return ok;
}
bool Board::give_back(const Kept& kept) {
    if (GetClipboardOwner() != window_ || !open_board(window_)) return false;
    bool ok = EmptyClipboard() != FALSE;
    const auto put = [&](UINT format, const void* data, std::size_t size) {
        const auto memory = GlobalAlloc(GMEM_MOVEABLE, size);
        if (!memory) { ok = false; return; }
        if (size) { memcpy(GlobalLock(memory), data, size); GlobalUnlock(memory); }
        if (!SetClipboardData(format, memory)) { GlobalFree(memory); ok = false; }
    };
    const DWORD no = 0;
    if (!kept.items.empty()) for (const auto* mark : marks) put(RegisterClipboardFormatW(mark), &no, sizeof(no));
    for (const auto& item : kept.items) {
        if (item.format == CF_ENHMETAFILE) {
            const auto copy = CopyEnhMetaFileW(item.picture, nullptr);
            if (!SetClipboardData(CF_ENHMETAFILE, copy)) { DeleteEnhMetaFile(copy); ok = false; }
        } else put(item.format, item.data.data(), item.data.size());
    }
    CloseClipboard();
    return ok;
}
bool Board::same(const Kept& a, const Kept& b) {
    if (a.items.size() != b.items.size()) return false;
    for (std::size_t i = 0; i < a.items.size(); ++i) {
        const auto &x = a.items[i], &y = b.items[i];
        // O bloco devolvido pode ser maior por alinhamento, nunca menor nem diferente.
        if (x.format != y.format || x.data.size() > y.data.size() || !std::equal(x.data.begin(), x.data.end(), y.data.begin())) return false;
        if (x.format == CF_ENHMETAFILE && GetEnhMetaFileBits(x.picture, 0, nullptr) != GetEnhMetaFileBits(y.picture, 0, nullptr)) return false;
    }
    return true;
}
} // namespace proof
