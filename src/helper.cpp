#include "protocol.hpp"

using namespace enuncy;
using namespace enuncy::ipc;

int main() {
    const auto in = GetStdHandle(STD_INPUT_HANDLE);
    const auto out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(in) != FILE_TYPE_PIPE || GetFileType(out) != FILE_TYPE_PIPE) return 1;
#ifdef REVIEW_HELPER
    constexpr auto engine = Engine::review;
#else
    constexpr auto engine = Engine::speech;
#endif
    Header h{};
    if (!read_bytes(in, &h, sizeof h)) return 1;
    Task task{h.id, h.draft, h.revision, h.begin, h.end, engine};
    auto error = [&] {
        send(out, Kind::error, task);
        return 1;
    };
    if (!h.matches(task) || h.kind != Kind::start || h.size || h.end < h.begin ||
        !h.id || !send(out, Kind::ready, task)) return error();

    bool produced = false;
    for (;;) {
        if (!read_bytes(in, &h, sizeof h) || !h.matches(task)) return error();
        if (!h.size && (h.kind == Kind::cancel || (produced && h.kind == Kind::release)))
            return send(out, Kind::shutdown, task) ? 0 : 1;
        if (produced || h.kind != Kind::task || (engine == Engine::speech) != (h.size == 0))
            return error();
        std::string text(h.size, '\0');
        if (!read_bytes(in, text.data(), static_cast<DWORD>(h.size))) return error();
        if constexpr (engine == Engine::speech) text = "teste ";
        else if (text.back() == ' ') text.back() = '.';
        if (!send(out, Kind::result, task, text)) return 1;
        produced = true;
    }
}
