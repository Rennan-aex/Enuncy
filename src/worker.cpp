#include "worker.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <vector>

namespace enuncy {
#ifdef WORKER_TEST
extern std::wstring fixture;
void observe(HANDLE process);
void before_payload();
// Mutável só nos testes. Quem não mede este prazo dá folga a um computador lento.
Id release_ms = 3000;
Id goodbye_ms = 200;
#endif
namespace {
using namespace ipc;

#ifndef WORKER_TEST
// Prazo do recibo e da saída, contado depois de o host guardar o resultado.
constexpr Id release_ms = 3000;
// Quanto o host espera um auxiliar cancelado ou dispensado sair sozinho, antes de encerrá-lo.
constexpr Id goodbye_ms = 200;
#endif
// Envio de uma janela e espera pela interrupção na pausa. Depois disso, outro processo assume.
constexpr Id preview_grace_ms = 1000;
// Um motor mais lento que isto não serve para prévia.
constexpr Id preview_ms = 15000;

struct Handle {
    HANDLE value{};
    Handle() = default;
    Handle(const Handle&) = delete;
    void close() {
        if (value) CloseHandle(value);
        value = nullptr;
    }
    ~Handle() { close(); }
};

struct Attributes {
    std::vector<unsigned char> bytes;
    LPPROC_THREAD_ATTRIBUTE_LIST list{};
    bool init() {
        SIZE_T size{};
        InitializeProcThreadAttributeList(nullptr, 2, 0, &size);
        bytes.resize(size);
        auto ptr = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(bytes.data());
        if (!InitializeProcThreadAttributeList(ptr, 2, 0, &size)) return false;
        list = ptr;
        return true;
    }
    ~Attributes() { if (list) DeleteProcThreadAttributeList(list); }
};

// Barras no fim dobram para não escapar a aspa. Um caminho do Windows não contém aspas.
std::wstring quoted(const std::wstring& argument) {
    const auto last = argument.find_last_not_of(L'\\');
    const auto slashes = argument.size() - (last == argument.npos ? 0 : last + 1);
    return L"\"" + argument + std::wstring(slashes, L'\\') + L"\"";
}

struct Child {
    Handle job, process, input, output;

    ~Child() {
        job.close();
        if (process.value) WaitForSingleObject(process.value, 1000);
    }

    bool launch([[maybe_unused]] Engine engine, const Helper& helper) {
        wchar_t path[32768];
        const auto length = GetModuleFileNameW(nullptr, path, 32768);
        if (!length || length >= 32768) return false;
        const auto dir = std::filesystem::path(path).parent_path();
        auto exe = dir / helper.executable;
        std::wstring args;
        for (const auto& argument : helper.arguments) args += L" " + quoted(argument);
#ifdef WORKER_TEST
        // Um auxiliar com argumentos já foi escolhido pelo teste.
        if (engine == Engine::review && !helper.arguments.empty()) {}
        else if (fixture == L"missing") exe = dir / L"missing-directory" / L"absent.exe";
        else if (fixture == L"partial") exe = dir / L"review_barrier.exe";
        else if (fixture == L"detect") exe = dir / L"speech_detect.exe";
        else if (fixture == L"engine") exe = dir / L"speech_engine.exe";
        else if (fixture == L"measured") exe = dir / L"speech_measured.exe";
        else if (fixture == L"whisper") exe = dir / L"speech_whisper.exe";
        else if (fixture == L"real") exe = dir / L"enuncy_whisper.exe";
        else if (fixture == L"timed") exe = dir / L"whisper_measured.exe";
        else if (fixture == L"exact") exe = dir / L"speech_exact.exe";
        else if (!fixture.empty() && (fixture != L"ignore" || engine == Engine::review)) {
            exe = path;
            args = L" --fixture " + fixture;
        }
#endif
        auto command = L"\"" + exe.wstring() + L"\"" + args;
        job.value = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job.value || !SetInformationJobObject(job.value, JobObjectExtendedLimitInformation,
                                                   &info, sizeof info)) return false;

        Handle reader, writer;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        if (!CreatePipe(&reader.value, &input.value, &sa, 262144) ||
            !CreatePipe(&output.value, &writer.value, &sa, 65536) ||
            !SetHandleInformation(input.value, HANDLE_FLAG_INHERIT, 0) ||
            !SetHandleInformation(output.value, HANDLE_FLAG_INHERIT, 0)) return false;
        // Só a escrita do host deixa de bloquear. O filho mantém a leitura normal.
        DWORD mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
        if (!SetNamedPipeHandleState(input.value, &mode, nullptr, nullptr)) return false;
        HANDLE inherited[]{reader.value, writer.value};
        Attributes attrs;
        if (!attrs.init() ||
            !UpdateProcThreadAttribute(attrs.list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                       inherited, sizeof inherited, nullptr, nullptr) ||
            !UpdateProcThreadAttribute(attrs.list, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                       &job.value, sizeof(HANDLE), nullptr, nullptr)) return false;
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof startup;
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = reader.value;
        startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = writer.value;
        startup.lpAttributeList = attrs.list;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
                EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, dir.c_str(),
                &startup.StartupInfo, &pi)) return false;
        CloseHandle(pi.hThread);
        process.value = pi.hProcess;
#ifdef WORKER_TEST
        observe(process.value);
#endif
        return true;
    }

    // Só este leitor consome o pipe. Nunca chamar ReadFile antes de haver bytes suficientes.
    Failure receive(void* data, DWORD size, Id deadline, std::stop_token stop) {
        for (;;) {
            if (stop.stop_requested()) return Failure::cancelled;
            if (GetTickCount64() >= deadline) return Failure::timeout;
            DWORD available{};
            if (!PeekNamedPipe(output.value, nullptr, 0, nullptr, &available, nullptr))
                return Failure::disconnected;
            if (available >= size)
                return read_bytes(output.value, data, size) ? Failure::none : Failure::disconnected;
            if (WaitForSingleObject(process.value, 5) != WAIT_TIMEOUT) {
                // O último pacote pode ter chegado entre Peek e a saída.
                if (!PeekNamedPipe(output.value, nullptr, 0, nullptr, &available, nullptr) ||
                    available < size) return Failure::disconnected;
            }
        }
    }

    // Com o pipe cheio, a escrita devolve zero bytes e a espera fica com o host.
    Failure transmit(const char* data, DWORD size, Id deadline, std::stop_token stop, bool& whole) {
        whole = true;
        for (unsigned idle = 0; size;) {
            if (stop.stop_requested()) return Failure::cancelled;
            if (GetTickCount64() >= deadline) return Failure::timeout;
            DWORD written{};
            if (!WriteFile(input.value, data, size, &written, nullptr)) return Failure::disconnected;
            if (written) {
                data += written;
                size -= written;
                whole = !size;
                idle = 0;
            } else if (++idle < 64) {
                SwitchToThread();
            } else if (WaitForSingleObject(process.value, 1) != WAIT_TIMEOUT) {
                return Failure::disconnected;
            }
        }
        return Failure::none;
    }

    bool waiting() const {
        DWORD available{};
        return PeekNamedPipe(output.value, nullptr, 0, nullptr, &available, nullptr) &&
            available >= sizeof(Header);
    }
};

Failure refused(EngineStatus reason) {
    return reason == EngineStatus::missing ? Failure::missing : reason == EngineStatus::memory ? Failure::memory :
        reason == EngineStatus::length ? Failure::length : Failure::device;
}

bool valid_text(const std::string& text) {
    return text.find_first_not_of(" \t\r\n\f\v") != std::string::npos &&
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                            static_cast<int>(text.size()), nullptr, 0) > 0;
}

// Troca de mensagens de uma tarefa, com um único prazo para leitura e escrita.
struct Link {
    Child& child;
    const Task& task;
    Id deadline;
    std::stop_token stop;
    // Falso se a última mensagem ficou pela metade.
    bool whole = true;
    Header h{};
    std::string body{};

    Failure send(Kind kind, std::string_view data = {}, std::optional<Id> sequence = {}) {
        Message message;
        if (!message.build(kind, task, data, sequence)) return Failure::protocol;
        const auto failure = child.transmit(message.bytes.data(), message.size, deadline, stop, whole);
        if (failure != Failure::disconnected) return failure;
        // O filho pode ter explicado o motivo antes de sair.
        deadline = (std::min)(deadline, GetTickCount64() + 200);
        while (child.waiting())
            if (const auto reason = receive({Kind::partial}); reason != Failure::none)
                return reason == Failure::engine ? reason : failure;
        return failure;
    }

    // Só aloca o corpo depois de validar tamanho e tipo.
    Failure receive(std::initializer_list<Kind> expected) {
        body.clear();
        auto failure = child.receive(&h, sizeof h, deadline, stop);
        if (failure != Failure::none) return failure;
        if (!h.matches(task)) return Failure::protocol;
        if (h.kind == Kind::error && !h.size) return Failure::engine;
        if (std::find(expected.begin(), expected.end(), h.kind) == expected.end()) return Failure::protocol;
        if (!h.size) return Failure::none;
#ifdef WORKER_TEST
        if (h.kind == Kind::result) before_payload();
#endif
        body.resize(h.size);
        return child.receive(body.data(), static_cast<DWORD>(h.size), deadline, stop);
    }

    Failure control(Kind request, Kind reply, std::string_view data = {}) {
        auto failure = send(request, data);
        if (failure == Failure::none) failure = receive({reply});
        return failure == Failure::none && !body.empty() ? Failure::protocol : failure;
    }
};

Failure revise(Link& link, const std::string& input, Response& response) {
    auto failure = link.send(Kind::task, input);
    if (failure == Failure::none) failure = link.receive({Kind::result, Kind::refused});
    if (failure != Failure::none) return failure;
    if (link.h.kind == Kind::refused) {
        const auto reason = read_refusal(link.body, true);
        return reason ? refused(*reason) : Failure::protocol;
    }
    if (!valid_text(link.body)) return Failure::protocol;
    response.text = std::move(link.body);
    return Failure::none;
}

Failure transcribe(Link& link, std::string_view pcm, Totals& expected, Response& response) {
    Id previews = 0;
    const auto preview = [&] {
        const auto text = numbered(link.body, previews);
        if (!text) return Failure::protocol;
        std::string copy(*text);
        if (!valid_text(copy)) return Failure::protocol;
        response.preview = std::move(copy);
        ++previews;
        return Failure::none;
    };
    auto failure = Failure::none;
    Totals sent;
    for (std::size_t at = 0; at < pcm.size(); at += block_bytes) {
        // Prévias não podem encher o canal de volta durante o envio.
        while (link.child.waiting()) {
            failure = link.receive({Kind::partial});
            if (failure == Failure::none) failure = preview();
            if (failure != Failure::none) return failure;
        }
        const auto data = pcm.substr(at, block_bytes);
        failure = link.send(Kind::block, data, sent.count);
        if (failure != Failure::none) return failure;
        sent.add(data);
    }
    failure = link.send(link.task.whole ? Kind::whole : Kind::task, bytes_of(sent));
    if (failure != Failure::none) return failure;
    for (;;) {
        failure = link.receive({Kind::result, Kind::partial, Kind::silence, Kind::undetected, Kind::refused});
        if (failure != Failure::none) return failure;
        if (link.h.kind == Kind::refused) {
            const auto reason = read_refusal(link.body);
            return reason ? refused(*reason) : Failure::protocol;
        }
        if (link.h.kind == Kind::undetected)
            return link.body.empty() ? Failure::detector : Failure::protocol;
        if (link.h.kind == Kind::silence) {
            // Só vale se o detector examinou todo o áudio enviado.
            if (pcm.empty() || read_totals(link.body) != sent) return Failure::protocol;
            expected = sent;
            response.preview.clear();
            response.silent = true;
            return Failure::none;
        }
        if (link.h.kind == Kind::result) break;
        failure = preview();
        if (failure != Failure::none) return failure;
    }

    const auto announced = read_totals(link.body);
    if (!announced || !announced->bytes || announced->bytes > text_limit ||
        announced->count != (announced->bytes + part_bytes - 1) / part_bytes) return Failure::protocol;
    expected = *announced;
    std::string text;
    text.reserve(static_cast<std::size_t>(expected.bytes));
    Totals received;
    while (received.count < expected.count) {
        failure = link.receive({Kind::part});
        if (failure != Failure::none) return failure;
        const auto data = numbered(link.body, received.count);
        if (!data || data->size() != (std::min<Id>)(part_bytes, expected.bytes - received.bytes))
            return Failure::protocol;
        received.add(*data);
        text.append(*data);
    }
    if (received != expected || !valid_text(text)) return Failure::protocol;
    response.text = std::move(text);
    return Failure::none;
}
} // namespace

struct Reviewer::State : Child {
    Task last{};
};

unsigned long Reviewer::pid() const {
    return state_ && WaitForSingleObject(state_->process.value, 0) == WAIT_TIMEOUT
        ? GetProcessId(state_->process.value) : 0;
}

bool Reviewer::release() {
    auto child = std::move(state_);
    if (!child) return true;
    DWORD code{};
    Link link{*child, child->last, GetTickCount64() + goodbye_ms, {}};
    return link.control(Kind::release, Kind::shutdown) == Failure::none &&
        WaitForSingleObject(child->process.value, static_cast<DWORD>(goodbye_ms)) == WAIT_OBJECT_0 &&
        GetExitCodeProcess(child->process.value, &code) && !code;
}

static Response execute(Child& child, Task task, const std::string& input, std::stop_token stop,
                        unsigned timeout_ms, bool retain, const Audio& audio, const Helper& helper) {
    const bool speech = task.engine == Engine::speech;
    if (speech != input.empty() ||
        (audio && (!speech || audio->size() > segment_limit))) return {Failure::protocol};
    if (input.size() > limit) return {Failure::length};
    if (stop.stop_requested()) return {Failure::cancelled};
    if (!child.process.value && !child.launch(task.engine, helper)) return {Failure::launch};
    Link link{child, task, GetTickCount64() + timeout_ms, stop};
    Response response{Failure::none};
    Totals expected;
    auto failure = link.control(Kind::start, Kind::ready);
    if (failure == Failure::none) {
        std::string_view pcm;
        if (audio) pcm = {reinterpret_cast<const char*>(audio->data()), audio->size() * sizeof(std::int16_t)};
        failure = speech ? transcribe(link, pcm, expected, response) : revise(link, input, response);
    }
    if (failure != Failure::none) {
        // No meio de uma mensagem, só o fechamento do job encerra o filho.
        if (failure == Failure::cancelled && link.whole) {
            Link last{child, task, GetTickCount64() + goodbye_ms, {}};
            last.send(Kind::cancel);
            WaitForSingleObject(child.process.value, static_cast<DWORD>(goodbye_ms));
        }
        return {failure};
    }
    if (retain) return response;
    // O bruto ou a ausência de voz já está no host. Preservar mesmo se o recibo ou o encerramento falhar.
    // Um motor que demora a sair não atrasa o texto já validado.
    link.deadline = GetTickCount64() + release_ms;
    failure = speech ? link.control(Kind::receipt, Kind::shutdown, bytes_of(expected))
                     : link.control(Kind::release, Kind::shutdown);
    DWORD code{};
    const auto now = GetTickCount64();
    if (failure != Failure::none || now >= link.deadline ||
        WaitForSingleObject(child.process.value, static_cast<DWORD>(link.deadline - now)) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(child.process.value, &code) || code != 0)
        response.failure = Failure::shutdown;
    return response;
}

Response run_worker(Task task, const std::string& input, std::stop_token stop, unsigned timeout_ms,
                    const Audio& audio) {
    Child child;
    const Helper helper = task.engine == Engine::speech ? static_cast<Helper>(SpeechHelper{}) : ReviewHelper{};
    return execute(child, task, input, stop, timeout_ms, false, audio, helper);
}

struct Transcriber::State : Child {};

bool Transcriber::launch(const SpeechHelper& helper) {
    auto state = std::make_shared<State>();
    if (state->launch(Engine::speech, helper)) state_ = std::move(state);
    return state_ != nullptr;
}

Failure Transcriber::preview(const PreviewWindow& window, std::stop_token pause, std::stop_token drop,
                             std::string& text) {
    text.clear();
    if (!state_ || !window.audio || window.audio->empty() ||
        window.audio->size() * sizeof(std::int16_t) > window_limit) return Failure::protocol;
    auto& child = *state_;
    const auto& key = window.key;
    // O cabeçalho leva a sequência no lugar da tarefa, que só existe após a pausa.
    const Task task{key.sequence, key.draft, key.version, key.begin_ms, key.begin_ms, Engine::speech};
    Link link{child, task, GetTickCount64() + preview_grace_ms, drop};
    const std::string_view pcm{reinterpret_cast<const char*>(window.audio->data()),
                               window.audio->size() * sizeof(std::int16_t)};
    Totals sent;
    for (std::size_t at = 0; at < pcm.size(); at += block_bytes) {
        const auto data = pcm.substr(at, block_bytes);
        const auto failure = link.send(Kind::window, data, sent.count);
        if (failure != Failure::none) return failure;
        sent.add(data);
    }
    auto failure = link.send(Kind::preview, bytes_of(sent));
    if (failure != Failure::none) return failure;

    link.deadline = GetTickCount64() + preview_ms;
    bool interrupted = false;
    while (!child.waiting()) {
        if (drop.stop_requested()) return Failure::cancelled;
        if (GetTickCount64() >= link.deadline) return Failure::timeout;
        if (pause.stop_requested() && !interrupted) {
            interrupted = true;
            link.deadline = GetTickCount64() + preview_grace_ms;
            failure = link.send(Kind::cancel);
            if (failure != Failure::none) return failure;
        }
        if (WaitForSingleObject(child.process.value, 5) != WAIT_TIMEOUT && !child.waiting())
            return Failure::disconnected;
    }
    // A resposta interrompida também é lida, para deixar o canal limpo.
    link.deadline = GetTickCount64() + preview_grace_ms;
    failure = link.receive({Kind::glimpse});
    if (failure != Failure::none || link.body.empty()) return failure;
    if (!valid_text(link.body)) return Failure::protocol;
    text = std::move(link.body);
    return Failure::none;
}

Response Transcriber::run(Task task, std::stop_token stop, unsigned timeout_ms, const Audio& audio) {
    const auto state = std::move(state_);
    if (!state || task.engine != Engine::speech) return {Failure::protocol};
    return execute(*state, task, {}, stop, timeout_ms, false, audio, {});
}

Response Reviewer::run(Task task, const std::string& input, std::stop_token stop, unsigned timeout_ms, const ReviewHelper& helper) {
    if (task.engine != Engine::review) return {Failure::protocol};
    if (!pid()) state_ = std::make_shared<State>();
    auto response = execute(*state_, task, input, stop, timeout_ms, true, {}, helper);
    if (response.failure == Failure::none) state_->last = task;
    else state_.reset();
    return response;
}
} // namespace enuncy
