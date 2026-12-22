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
        if (!read_bytes(in, &h, sizeof h)) return error();
        if (produced && engine == Engine::review && h.kind == Kind::start) {
            task = {h.id, h.draft, h.revision, h.begin, h.end, engine};
            if (!h.matches(task) || h.size || !h.id || h.end < h.begin ||
                !send(out, Kind::ready, task)) return error();
            produced = false;
            continue;
        }
        if (!h.matches(task)) return error();
        if (!h.size && (h.kind == Kind::cancel || (produced && h.kind == Kind::release)))
            return send(out, Kind::shutdown, task) ? 0 : 1;
        if (produced || h.kind != Kind::task || (engine == Engine::speech) != (h.size == 0))
            return error();
        std::string text(h.size, '\0');
        if (!read_bytes(in, text.data(), static_cast<DWORD>(h.size))) return error();
        if constexpr (engine == Engine::speech) {
            if (!send(out, Kind::result, task, "teste ")) return 1;
        } else {
            // A parcial fica privada até a última unidade.
            std::string result;
            for (char unit : text) {
                DWORD available{};
                if (!PeekNamedPipe(in, nullptr, 0, nullptr, &available, nullptr)) return 1;
                if (available >= sizeof(Header)) {
                    if (!read_bytes(in, &h, sizeof h) || !h.matches(task) ||
                        h.kind != Kind::cancel || h.size) return error();
                    return send(out, Kind::shutdown, task) ? 0 : 1;
                }
                result += unit;
#ifdef REVIEW_BARRIER
                if (result.size() == 1) {
                    auto partial = header(Kind::result, task, text.size());
                    if (!write_bytes(out, &partial, sizeof partial)) return 1;
                    do {
                        if (!PeekNamedPipe(in, nullptr, 0, nullptr, &available, nullptr)) return 1;
                        Sleep(1);
                    } while (!available);
                }
#endif
            }
            if (result.back() == ' ') result.back() = '.';
            if (!send(out, Kind::result, task, result)) return 1;
        }
        produced = true;
    }
}
