#pragma once
#include "session.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace enuncy::ipc {
constexpr Id version = 1, limit = 4096;
enum class Kind : Id { start = 1, ready, task, result, error, cancel, release, shutdown };

// Windows x64, little endian. Uma tarefa por vez em cada par de pipes.
struct Header {
    Id protocol;
    Kind kind;
    Id size, id, draft, revision, begin, end, engine;

    bool matches(const Task& t) const {
        return protocol == version && size <= limit && id == t.id && draft == t.draft &&
            revision == t.version && begin == t.begin_ms && end == t.end_ms &&
            engine == static_cast<Id>(t.engine);
    }
};
static_assert(sizeof(Header) == 72);

inline Header header(Kind kind, const Task& t, Id size = 0) {
    return {version, kind, size, t.id, t.draft, t.version, t.begin_ms, t.end_ms,
            static_cast<Id>(t.engine)};
}

inline bool write_bytes(HANDLE pipe, const void* data, DWORD size) {
    DWORD written{};
    return WriteFile(pipe, data, size, &written, nullptr) && written == size;
}

inline bool send(HANDLE pipe, Kind kind, const Task& task, const std::string& text = {}) {
    const auto h = header(kind, task, text.size());
    return text.size() <= limit && write_bytes(pipe, &h, sizeof h) &&
        (text.empty() || write_bytes(pipe, text.data(), static_cast<DWORD>(text.size())));
}

inline bool read_bytes(HANDLE pipe, void* data, DWORD size) {
    auto p = static_cast<char*>(data);
    while (size) {
        DWORD n{};
        if (!ReadFile(pipe, p, size, &n, nullptr) || !n) return false;
        p += n;
        size -= n;
    }
    return true;
}
} // namespace enuncy::ipc
