#include "protocol.hpp"

using namespace enuncy;
using namespace enuncy::ipc;

namespace {
bool accepted(const Header& h, const Task& task) {
    return h.matches(task) && h.kind == Kind::start && !h.size && h.id && h.end >= h.begin;
}

#ifdef REVIEW_HELPER
constexpr auto engine = Engine::review;

int serve(HANDLE in, HANDLE out, Task task) {
    Header h{};
    auto error = [&] {
        send(out, Kind::error, task);
        return 1;
    };
    bool produced = false;
    for (;;) {
        if (!read_bytes(in, &h, sizeof h)) return error();
        if (produced && h.kind == Kind::start) {
            task = {h.id, h.draft, h.revision, h.begin, h.end, engine};
            if (!accepted(h, task) || !send(out, Kind::ready, task)) return error();
            produced = false;
            continue;
        }
        if (!h.matches(task)) return error();
        if (!h.size && (h.kind == Kind::cancel || (produced && h.kind == Kind::release)))
            return send(out, Kind::shutdown, task) ? 0 : 1;
        if (produced || h.kind != Kind::task || !h.size) return error();
        std::string text(h.size, '\0');
        if (!read_bytes(in, text.data(), static_cast<DWORD>(h.size))) return error();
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
        produced = true;
    }
}
#else
constexpr auto engine = Engine::speech;

// Motor fictício. Texto vazio indica falha.
std::string transcribe(const std::vector<std::int16_t>& audio) {
#ifdef SPEECH_EXACT
    // Confere cada amostra do padrão de teste. Um acento cruza cada fronteira do texto.
    for (std::size_t i = 0; i < audio.size(); ++i)
        if (audio[i] != static_cast<std::int16_t>(i % 32768)) return {};
    std::string text = "a";
    while (text.size() < 8193) text += "\xC3\xA9";
    return text;
#else
    (void)audio;
    return "teste ";
#endif
}

int serve(HANDLE in, HANDLE out, Task task) {
    Header h{};
    std::string body;
    std::vector<std::int16_t> audio;
    Totals received;
    Id previews = 0;
    bool last = false;
    auto error = [&] {
        send(out, Kind::error, task);
        return 1;
    };
    auto next = [&] {
        if (!read_bytes(in, &h, sizeof h) || !h.matches(task)) return false;
        body.resize(h.size);
        return !h.size || read_bytes(in, body.data(), static_cast<DWORD>(h.size));
    };
    for (;;) {
        if (!next()) return error();
        if (h.kind == Kind::cancel && !h.size) return send(out, Kind::shutdown, task) ? 0 : 1;
        if (h.kind == Kind::task) break;
        const auto data = h.kind == Kind::block ? numbered(body, received.count) : std::nullopt;
        if (!data || last || data->size() > block_bytes || data->size() % sizeof(std::int16_t) ||
            received.bytes + data->size() > audio_limit) return error();
        last = data->size() < block_bytes;
        received.add(*data);
        const auto offset = audio.size();
        audio.resize(offset + data->size() / sizeof(std::int16_t));
        std::memcpy(audio.data() + offset, data->data(), data->size());
        // Uma prévia fictícia a cada seis segundos de áudio.
        if (received.count % 50 == 0 && !send(out, Kind::partial, task, "teste", previews++)) return 1;
    }
    if (read_totals(body) != received) return error();
    const auto text = transcribe(audio);
    if (text.empty()) return error();
    const auto sent = totals(text, part_bytes);
    if (!send(out, Kind::result, task, bytes_of(sent))) return 1;
    for (Id i = 0; i < sent.count; ++i)
        if (!send(out, Kind::part, task, std::string_view(text).substr(i * part_bytes, part_bytes), i)) return 1;
    // Só sai após o recibo dos mesmos totais.
    if (!next()) return error();
    const bool stopped = h.kind == Kind::cancel && !h.size;
    if (!stopped && (h.kind != Kind::receipt || read_totals(body) != sent)) return error();
    return send(out, Kind::shutdown, task) ? 0 : 1;
}
#endif
} // namespace

int main() {
    const auto in = GetStdHandle(STD_INPUT_HANDLE);
    const auto out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(in) != FILE_TYPE_PIPE || GetFileType(out) != FILE_TYPE_PIPE) return 1;
    Header h{};
    if (!read_bytes(in, &h, sizeof h)) return 1;
    const Task task{h.id, h.draft, h.revision, h.begin, h.end, engine};
    if (!accepted(h, task) || !send(out, Kind::ready, task)) {
        send(out, Kind::error, task);
        return 1;
    }
    return serve(in, out, task);
}
