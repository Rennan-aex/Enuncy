#pragma once
#include "audio_queue.hpp"
#include "engine.hpp"
#include "session.hpp"
#include <algorithm>
#include <cstring>
#include <string_view>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace enuncy::ipc {
// O limite vale para o corpo. O cabeçalho mantém o tamanho da v1 para reconhecer versões.
constexpr Id version = 5, limit = 4096, text_limit = 1024 * 1024;
// Na fala, task encerra o áudio com totais e result anuncia os totais do texto.
// silence repete os totais do áudio examinado. undetected indica falha do detector.
// whole substitui task e dispensa o detector. refused leva o motivo do motor.
// Antes de start, window leva blocos de uma janela e preview encerra com totais.
// Cada preview recebe um glimpse, vazio se não houver texto. cancel interrompe a inferência.
enum class Kind : Id {
    start = 1, ready, task, result, error, cancel, release, shutdown,
    block, partial, part, receipt, silence, undetected, whole, refused,
    window, preview, glimpse
};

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

// block, partial e part começam com um número sequencial desde zero.
constexpr std::size_t part_bytes = limit - sizeof(Id);
// Seis quadros PCM de 20 ms. Só o último bloco pode ser menor.
constexpr std::size_t block_bytes = 6 * sizeof(Pcm);
static_assert(block_bytes <= part_bytes);
constexpr std::size_t audio_limit = segment_limit * sizeof(std::int16_t);
// Seis segundos de áudio, menos que o canal de ida.
constexpr std::size_t window_limit = 6 * sample_rate * sizeof(std::int16_t);

struct Totals {
    Id count = 0, bytes = 0, digest = 14695981039346656037ULL;
    bool operator==(const Totals&) const = default;

    // FNV-1a detecta erro de montagem. Não protege contra adulteração.
    void add(std::string_view data) {
        ++count;
        bytes += data.size();
        for (const unsigned char c : data) digest = (digest ^ c) * 1099511628211ULL;
    }
};
static_assert(sizeof(Totals) == 24);

inline Totals totals(std::string_view data, std::size_t piece) {
    Totals result;
    for (std::size_t at = 0; at < data.size(); at += piece) result.add(data.substr(at, piece));
    return result;
}

template<class T>
std::string_view bytes_of(const T& value) {
    return {reinterpret_cast<const char*>(&value), sizeof value};
}

// Exige o número esperado e algum conteúdo.
inline std::optional<std::string_view> numbered(std::string_view body, Id expected) {
    Id sequence{};
    if (body.size() <= sizeof sequence) return {};
    std::memcpy(&sequence, body.data(), sizeof sequence);
    if (sequence != expected) return {};
    return body.substr(sizeof sequence);
}

inline std::optional<Totals> read_totals(std::string_view body) {
    Totals result;
    if (body.size() != sizeof result) return {};
    std::memcpy(&result, body.data(), sizeof result);
    return result;
}

// Só os motivos com tratamento próprio. Falha geral do motor usa error. O tamanho só vale para o revisor.
inline std::optional<EngineStatus> read_refusal(std::string_view body, bool review = false) {
    EngineStatus reason{};
    if (body.size() != sizeof reason) return {};
    std::memcpy(&reason, body.data(), sizeof reason);
    if (reason != EngineStatus::missing && reason != EngineStatus::memory && reason != EngineStatus::device &&
        !(review && reason == EngineStatus::length)) return {};
    return reason;
}

inline Header header(Kind kind, const Task& t, Id size = 0) {
    return {version, kind, size, t.id, t.draft, t.version, t.begin_ms, t.end_ms,
            static_cast<Id>(t.engine)};
}

// Uma mensagem inteira em um único buffer.
struct Message {
    std::array<char, sizeof(Header) + limit> bytes;
    DWORD size = 0;

    bool build(Kind kind, const Task& task, std::string_view body = {}, std::optional<Id> sequence = {}) {
        const auto total = body.size() + (sequence ? sizeof(Id) : 0);
        if (total > limit) return false;
        size = 0;
        const auto append = [&](std::string_view data) {
            std::copy(data.begin(), data.end(), bytes.begin() + size);
            size += static_cast<DWORD>(data.size());
        };
        append(bytes_of(header(kind, task, total)));
        if (sequence) append(bytes_of(*sequence));
        append(body);
        return true;
    }
};

inline bool write_bytes(HANDLE pipe, const void* data, DWORD size) {
    DWORD written{};
    return WriteFile(pipe, data, size, &written, nullptr) && written == size;
}

// Escrita bloqueante, só para o auxiliar. O job do host limita a espera.
inline bool send(HANDLE pipe, Kind kind, const Task& task, std::string_view body = {},
                 std::optional<Id> sequence = {}) {
    Message message;
    return message.build(kind, task, body, sequence) &&
        write_bytes(pipe, message.bytes.data(), message.size);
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
