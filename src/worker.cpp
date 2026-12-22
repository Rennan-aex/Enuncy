#include "worker.hpp"
#include "protocol.hpp"
#include <filesystem>
#include <vector>

namespace enuncy {
#ifdef WORKER_TEST
extern std::wstring fixture;
void observe(HANDLE process);
void before_payload();
#endif
namespace {
using namespace ipc;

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

struct Child {
    Handle job, process, input, output;

    ~Child() {
        job.close();
        if (process.value) WaitForSingleObject(process.value, 1000);
    }

    bool launch(Engine engine) {
        wchar_t path[32768];
        const auto length = GetModuleFileNameW(nullptr, path, 32768);
        if (!length || length >= 32768) return false;
        const auto dir = std::filesystem::path(path).parent_path();
        auto exe = dir / (engine == Engine::speech ? L"enuncy_speech.exe" : L"enuncy_review.exe");
        std::wstring args;
#ifdef WORKER_TEST
        if (fixture == L"missing") exe = dir / L"missing-directory" / L"absent.exe";
        else if (fixture == L"partial") exe = dir / L"review_barrier.exe";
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

        // Uma única tarefa e dois controles cabem juntos mesmo se o filho parar de ler.
        Handle reader, writer;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        if (!CreatePipe(&reader.value, &input.value, &sa, 65536) ||
            !CreatePipe(&output.value, &writer.value, &sa, 65536) ||
            !SetHandleInformation(input.value, HANDLE_FLAG_INHERIT, 0) ||
            !SetHandleInformation(output.value, HANDLE_FLAG_INHERIT, 0)) return false;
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
};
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
    Header h{};
    DWORD code{};
    return send(child->input.value, Kind::release, child->last) &&
        child->receive(&h, sizeof h, GetTickCount64() + 200, {}) == Failure::none &&
        h.matches(child->last) && h.kind == Kind::shutdown && !h.size &&
        WaitForSingleObject(child->process.value, 200) == WAIT_OBJECT_0 &&
        GetExitCodeProcess(child->process.value, &code) && !code;
}

static Response execute(Child& child, Task task, const std::string& input,
                        std::stop_token stop, unsigned timeout_ms, bool retain) {
    using namespace ipc;
    if (input.size() > limit || (task.engine == Engine::speech) != input.empty())
        return {Failure::protocol};
    if (stop.stop_requested()) return {Failure::cancelled};
    if (!child.process.value && !child.launch(task.engine)) return {Failure::launch};
    const auto deadline = GetTickCount64() + timeout_ms;
    Response response{Failure::none};
    auto expect = [&](Kind kind) {
        Header h{};
        auto failure = child.receive(&h, sizeof h, deadline, stop);
        if (failure != Failure::none) return failure;
        if (!h.matches(task)) return Failure::protocol;
        if (h.kind == Kind::error && !h.size) return Failure::engine;
        if (h.kind != kind || (kind == Kind::result) != (h.size != 0)) return Failure::protocol;
        if (!h.size) return Failure::none;
#ifdef WORKER_TEST
        before_payload();
#endif
        std::string text(h.size, '\0');
        failure = child.receive(text.data(), static_cast<DWORD>(h.size), deadline, stop);
        if (failure == Failure::none) {
            if (text.find_first_not_of(" \t\r\n\f\v") == std::string::npos) return Failure::protocol;
            response.text = std::move(text);
        }
        return failure;
    };
    auto exchange = [&](Kind request, Kind reply, const std::string& data = {}) {
        if (!send(child.input.value, request, task, data)) return Failure::disconnected;
        return expect(reply);
    };
    auto failure = exchange(Kind::start, Kind::ready);
    if (failure == Failure::none) failure = exchange(Kind::task, Kind::result, input);
    if (failure != Failure::none) {
        if (failure == Failure::cancelled) {
            send(child.input.value, Kind::cancel, task);
            WaitForSingleObject(child.process.value, 200);
        }
        return {failure};
    }
    if (retain) return response;
    // O bruto já está no host. Preservá-lo mesmo se o encerramento falhar.
    failure = exchange(Kind::release, Kind::shutdown);
    DWORD code{};
    const auto now = GetTickCount64();
    if (failure != Failure::none || now >= deadline ||
        WaitForSingleObject(child.process.value, static_cast<DWORD>(deadline - now)) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(child.process.value, &code) || code != 0)
        response.failure = Failure::shutdown;
    return response;
}

Response run_worker(Task task, const std::string& input, std::stop_token stop, unsigned timeout_ms) {
    Child child;
    return execute(child, task, input, stop, timeout_ms, false);
}

Response Reviewer::run(Task task, const std::string& input, std::stop_token stop, unsigned timeout_ms) {
    if (task.engine != Engine::review) return {Failure::protocol};
    if (!pid()) state_ = std::make_shared<State>();
    auto response = execute(*state_, task, input, stop, timeout_ms, true);
    if (response.failure == Failure::none) state_->last = task;
    else state_.reset();
    return response;
}
} // namespace enuncy
