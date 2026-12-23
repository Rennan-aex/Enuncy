#include "clipboard.hpp"

namespace enuncy {
namespace {
// Outro programa pode estar lendo por um instante.
class Opened {
public:
    explicit Opened(HWND owner) {
        for (int tries = 0; !(open_ = OpenClipboard(owner) != FALSE) && tries < 5; ++tries) Sleep(10);
    }
    ~Opened() { if (open_) CloseClipboard(); }
    Opened(const Opened&) = delete;
    Opened& operator=(const Opened&) = delete;
    explicit operator bool() const { return open_; }

private:
    bool open_ = false;
};

bool put(UINT format, const void* data, std::size_t size) {
    const auto memory = format ? GlobalAlloc(GMEM_MOVEABLE, size) : nullptr;
    if (!memory) return false;
    if (auto* to = GlobalLock(memory)) {
        memcpy(to, data, size);
        GlobalUnlock(memory);
        if (SetClipboardData(format, memory)) return true;
    }
    GlobalFree(memory);
    return false;
}
} // namespace

bool copy_text(HWND owner, std::wstring_view text) {
    if (text.empty()) return false;
    std::wstring value;
    value.reserve(text.size() + 1);
    for (const auto c : text) {
        if (c == L'\n') value += L'\r';
        value += c;
    }
    const Opened clipboard(owner);
    if (!clipboard || !EmptyClipboard()) return false;
    // As marcas vêm antes do texto. Sem elas, o texto não é copiado.
    const DWORD no = 0;
    for (const auto* mark : {L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard"})
        if (!put(RegisterClipboardFormatW(mark), &no, sizeof(no))) return false;
    return put(CF_UNICODETEXT, value.c_str(), (value.size() + 1) * sizeof(wchar_t));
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
} // namespace enuncy
