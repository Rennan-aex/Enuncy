#include "clipboard.hpp"

#include <algorithm>

namespace enuncy {
namespace {
// Outro programa pode estar lendo por um instante.
class Opened {
public:
    explicit Opened(HWND owner, int again = 5) {
        while (!(open_ = OpenClipboard(owner) != FALSE) && again--) Sleep(10);
    }
    ~Opened() { if (open_) CloseClipboard(); }
    Opened(const Opened&) = delete;
    Opened& operator=(const Opened&) = delete;
    explicit operator bool() const { return open_; }

private:
    bool open_ = false;
};

constexpr const wchar_t* marks[]{L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard"};
// Guardar mais do que isto pesaria na memória e na espera.
constexpr std::size_t most = 256u << 20;

std::wstring windows_breaks(std::wstring_view text) {
    std::wstring value;
    value.reserve(text.size() + 1);
    for (const auto c : text) {
        if (c == L'\n') value += L'\r';
        value += c;
    }
    return value;
}

bool put(UINT format, const void* data, std::size_t size) {
    const auto memory = format ? GlobalAlloc(GMEM_MOVEABLE, std::max<std::size_t>(size, 1)) : nullptr;
    if (!memory) return false;
    if (auto* to = GlobalLock(memory)) {
        memcpy(to, data, size);
        GlobalUnlock(memory);
        if (SetClipboardData(format, memory)) return true;
    }
    GlobalFree(memory);
    return false;
}
// O Windows deixa o conteúdo fora do histórico e da nuvem. As marcas vêm antes dele.
bool mark() {
    const DWORD no = 0;
    return std::ranges::all_of(marks, [&](const wchar_t* name) { return put(RegisterClipboardFormatW(name), &no, sizeof(no)); });
}
bool marked(UINT format) {
    return std::ranges::any_of(marks, [&](const wchar_t* name) { return format == RegisterClipboardFormatW(name); });
}
} // namespace

bool copy_text(HWND owner, std::wstring_view text) {
    if (text.empty()) return false;
    const auto value = windows_breaks(text);
    const Opened clipboard(owner);
    if (!clipboard || !EmptyClipboard()) return false;
    // Sem as marcas, o texto não é copiado.
    return mark() && put(CF_UNICODETEXT, value.c_str(), (value.size() + 1) * sizeof(wchar_t));
}

std::optional<std::wstring> paste_text(HWND owner) {
    const Opened clipboard(owner);
    if (!clipboard) return {};
    const auto memory = GetClipboardData(CF_UNICODETEXT);
    const auto* data = memory ? static_cast<const wchar_t*>(GlobalLock(memory)) : nullptr;
    if (!data) return {};
    // O texto de outro programa pode vir sem o zero final.
    std::wstring value(data, wcsnlen(data, GlobalSize(memory) / sizeof(wchar_t)));
    GlobalUnlock(memory);
    return value;
}

Kept keep_clipboard() {
    Kept kept;
    const Opened clipboard(nullptr);
    if (!clipboard) return kept;
    kept.sequence = GetClipboardSequenceNumber();
    std::vector<UINT> formats;
    for (UINT f = EnumClipboardFormats(0); f; f = EnumClipboardFormats(f)) formats.push_back(f);
    const auto place = [&](UINT f) { return std::ranges::find(formats, f) - formats.begin(); };
    const auto has = [&](UINT f) { return std::ranges::find(formats, f) != formats.end(); };
    // O Windows recria estes a partir de outro formato presente.
    const auto made = [&](UINT f) {
        return ((f == CF_TEXT || f == CF_OEMTEXT) && has(CF_UNICODETEXT) && place(CF_UNICODETEXT) < place(f)) || (f == CF_BITMAP && (has(CF_DIB) || has(CF_DIBV5))) ||
            (f == CF_DIB && has(CF_DIBV5) && place(CF_DIBV5) < place(f)) || (f == CF_DIBV5 && has(CF_DIB) && place(CF_DIB) < place(f)) ||
            f == CF_PALETTE || (f == CF_METAFILEPICT && has(CF_ENHMETAFILE));
    };
    std::size_t total = 0;
    for (const auto f : formats) {
        if (made(f) || marked(f)) continue;
        wchar_t name[64]{};
        // Ponteiros internos do OLE, sem sentido fora do programa de origem.
        if (f >= 0xC000 && GetClipboardFormatNameW(f, name, ARRAYSIZE(name)) && (!wcscmp(name, L"DataObject") || !wcscmp(name, L"Ole Private Data"))) continue;
        // Objetos de tela e formatos privados morrem com quem copiou.
        if (f == CF_BITMAP || f == CF_METAFILEPICT || (f >= CF_OWNERDISPLAY && f <= CF_DSPENHMETAFILE) || (f >= CF_PRIVATEFIRST && f <= CF_GDIOBJLAST)) return kept;
        const auto data = GetClipboardData(f);
        if (!data) return kept;
        Kept::Item item{f, {}, {}};
        if (f == CF_ENHMETAFILE) {
            item.picture = {CopyEnhMetaFileW(static_cast<HENHMETAFILE>(data), nullptr), [](HENHMETAFILE picture) { if (picture) DeleteEnhMetaFile(picture); }};
            if (!item.picture) return kept;
        } else {
            const auto size = GlobalSize(data);
            const auto* bytes = static_cast<const unsigned char*>(GlobalLock(data));
            if (!bytes || (total += size) > most) { if (bytes) GlobalUnlock(data); return kept; }
            item.data.assign(bytes, bytes + size);
            GlobalUnlock(data);
        }
        kept.items.push_back(std::move(item));
    }
    kept.whole = true;
    return kept;
}
bool same_content(const Kept& a, const Kept& b) {
    return a.whole && b.whole && std::ranges::equal(a.items, b.items, [](const Kept::Item& x, const Kept::Item& y) {
        // O bloco devolvido pode ser maior por alinhamento, nunca menor nem diferente.
        if (x.format != y.format || x.data.size() > y.data.size() || !std::equal(x.data.begin(), x.data.end(), y.data.begin())) return false;
        return x.format != CF_ENHMETAFILE || GetEnhMetaFileBits(x.picture.get(), 0, nullptr) == GetEnhMetaFileBits(y.picture.get(), 0, nullptr);
    });
}

Board::Board() {
    WNDCLASSW type{};
    type.lpfnWndProc = route;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Enuncy.Area";
    RegisterClassW(&type);
    window_ = CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, this);
}
Board::~Board() { if (window_) DestroyWindow(window_); }

LRESULT CALLBACK Board::route(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    const auto* board = reinterpret_cast<const Board*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!board || message != WM_RENDERFORMAT) return DefWindowProcW(window, message, w, l);
    if (w != CF_UNICODETEXT || !board->loan_) return 0;
    // Quem pediu já abriu a área.
    put(CF_UNICODETEXT, board->text_.c_str(), (board->text_.size() + 1) * sizeof(wchar_t));
    DWORD reader = 0;
    if (const auto from = GetOpenClipboardWindow()) GetWindowThreadProcessId(from, &reader);
    board->loan_->reader = reader;
    board->loan_->early = !board->loan_->pasted;
    board->loan_->taken_ms = GetTickCount64();
    board->loan_->taken = true;
    return 0;
}

bool Board::offer(std::wstring_view text, DWORD sequence) {
    const Opened clipboard(window_);
    if (!window_ || !clipboard || GetClipboardSequenceNumber() != sequence || !EmptyClipboard()) return false;
    text_ = windows_breaks(text);
    loan_ = std::make_shared<Loan>();
    if (!mark()) return false;
    SetClipboardData(CF_UNICODETEXT, nullptr);
    return true;
}

bool Board::give_back(const Kept& kept) {
    // Quem chama tenta de novo. Um programa travado com a área aberta não segura a janela.
    const Opened clipboard(window_, 0);
    if (!clipboard) return false;
    // O que a pessoa copiou nesse intervalo prevalece.
    if (!owns() || !EmptyClipboard()) return true;
    text_.clear();
    if (!kept.items.empty()) mark();
    for (const auto& item : kept.items) {
        if (item.format != CF_ENHMETAFILE) put(item.format, item.data.data(), item.data.size());
        else if (const auto copy = CopyEnhMetaFileW(item.picture.get(), nullptr); copy && !SetClipboardData(CF_ENHMETAFILE, copy)) DeleteEnhMetaFile(copy);
    }
    return true;
}
} // namespace enuncy
