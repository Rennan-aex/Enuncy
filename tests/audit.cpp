// Parte comum da auditoria de C10, sem elevação. Não abre fluxo de microfone nem lê amostras.
// Em --live, quem dita é a pessoa, com os botões dela. A bancada só mostra os passos e observa.
// Mostra só contagens e nunca o texto do indicador ou da voz sintética.
#include <winsock2.h>
#include <ws2tcpip.h>

#include "bench.hpp"

#include <audiopolicy.h>
#include <dbghelp.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <atomic>
#include <map>
#include <set>
#include <sstream>

namespace {
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::ClassicCom;

std::wstring self() {
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, 32768);
    return path;
}

// Sessões de entrada por dispositivo e PID. A troca de dispositivo só acorda a thread que refaz as inscrições.
class Ears {
    struct Shared {
        std::mutex lock;
        std::multiset<DWORD> created;
        int unknown = 0;
        HANDLE changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    };
    struct Created final : RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioSessionNotification> {
        std::shared_ptr<Shared> shared;
        explicit Created(std::shared_ptr<Shared> s) : shared(std::move(s)) {}
        HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl* session) override {
            ComPtr<IAudioSessionControl2> control;
            DWORD pid = 0;
            const bool known = session && SUCCEEDED(session->QueryInterface(IID_PPV_ARGS(&control))) &&
                control->GetProcessId(&pid) == S_OK && pid;
            std::lock_guard guard(shared->lock);
            if (known) shared->created.insert(pid);
            else ++shared->unknown;
            return S_OK;
        }
    };
    struct Devices final : RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMNotificationClient> {
        std::shared_ptr<Shared> shared;
        explicit Devices(std::shared_ptr<Shared> s) : shared(std::move(s)) {}
        HRESULT wake() { SetEvent(shared->changed); return S_OK; }
        HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return wake(); }
        HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return wake(); }
        HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return wake(); }
        HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return wake(); }
        HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
    };
    struct Input {
        ComPtr<IAudioSessionManager2> manager;
        ComPtr<IAudioSessionEnumerator> sessions;
        ComPtr<Created> notice;
    };
    std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();
    ComPtr<Devices> devices_;
    std::atomic<int> inputs_ = -1, renewals_ = 0;
    std::jthread thread_;

    static std::vector<Input> subscribe(IMMDeviceEnumerator* all, const std::shared_ptr<Shared>& shared, bool& ok) {
        std::vector<Input> inputs;
        ComPtr<IMMDeviceCollection> found;
        UINT count = 0;
        ok = SUCCEEDED(all->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &found)) && SUCCEEDED(found->GetCount(&count));
        for (UINT i = 0; ok && i < count; ++i) {
            ComPtr<IMMDevice> device;
            Input input;
            int existing = 0;
            input.notice = Microsoft::WRL::Make<Created>(shared);
            ok = SUCCEEDED(found->Item(i, &device)) &&
                SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &input.manager)) &&
                SUCCEEDED(input.manager->RegisterSessionNotification(input.notice.Get())) &&
                // Sem esta consulta o Windows não envia os avisos.
                SUCCEEDED(input.manager->GetSessionEnumerator(&input.sessions)) && SUCCEEDED(input.sessions->GetCount(&existing));
            if (ok) inputs.push_back(std::move(input));
        }
        return inputs;
    }
    static void leave(std::vector<Input>& inputs) {
        for (auto& input : inputs) input.manager->UnregisterSessionNotification(input.notice.Get());
        inputs.clear();
    }
public:
    Ears() {
        devices_ = Microsoft::WRL::Make<Devices>(shared_);
        thread_ = std::jthread([this](std::stop_token stop) {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            {
                ComPtr<IMMDeviceEnumerator> all;
                bool ok = SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))) &&
                    SUCCEEDED(all->RegisterEndpointNotificationCallback(devices_.Get()));
                std::vector<Input> inputs;
                if (ok) inputs = subscribe(all.Get(), shared_, ok);
                inputs_ = ok ? int(inputs.size()) : -2;
                while (ok && !stop.stop_requested()) {
                    if (WaitForSingleObject(shared_->changed, 50) != WAIT_OBJECT_0) continue;
                    // As novas entram antes de as antigas saírem, para não abrir uma lacuna.
                    auto fresh = subscribe(all.Get(), shared_, ok);
                    leave(inputs);
                    inputs = std::move(fresh);
                    inputs_ = ok ? int(inputs.size()) : -2;
                    ++renewals_;
                }
                leave(inputs);
                if (all) all->UnregisterEndpointNotificationCallback(devices_.Get());
            }
            CoUninitialize();
        });
        until([&] { return inputs_ != -1; });
    }
    int inputs() const { return inputs_; }
    int renewals() const { return renewals_; }
    int unknown() const { std::lock_guard guard(shared_->lock); return shared_->unknown; }
    std::size_t count(DWORD pid) const { std::lock_guard guard(shared_->lock); return shared_->created.count(pid); }
    // O mesmo aviso que o Windows daria numa troca de dispositivo.
    bool renew() {
        const int before = renewals_;
        devices_->OnDefaultDeviceChanged(eCapture, eConsole, nullptr);
        return until([&] { return renewals_ > before; }) && inputs_ > 0;
    }
};

// Todo processo do Job, com imagem e handle até a saída.
class Jobs {
public:
    struct Seen { std::string phase; DWORD pid; std::wstring image; HANDLE handle; };
private:
    HANDLE job_ = CreateJobObjectW(nullptr, nullptr);
    HANDLE port_ = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
    mutable std::mutex lock_;
    std::vector<Seen> seen_;
    std::string phase_;
    int unknown_ = 0;
    std::atomic<bool> empty_ = true;
    std::jthread thread_;
public:
    Jobs() {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limits, sizeof limits);
        JOBOBJECT_ASSOCIATE_COMPLETION_PORT port{job_, port_};
        SetInformationJobObject(job_, JobObjectAssociateCompletionPortInformation, &port, sizeof port);
        thread_ = std::jthread([this](std::stop_token stop) {
            while (!stop.stop_requested()) {
                DWORD message = 0;
                ULONG_PTR key = 0;
                OVERLAPPED* value = nullptr;
                if (!GetQueuedCompletionStatus(port_, &message, &key, &value, 50)) continue;
                const auto pid = static_cast<DWORD>(reinterpret_cast<ULONG_PTR>(value));
                if (message == JOB_OBJECT_MSG_ACTIVE_PROCESS_ZERO) empty_ = true;
                if (message != JOB_OBJECT_MSG_NEW_PROCESS) continue;
                empty_ = false;
                const auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
                wchar_t path[32768]{};
                DWORD size = 32768;
                std::lock_guard guard(lock_);
                if (!handle || !QueryFullProcessImageNameW(handle, 0, path, &size)) { ++unknown_; continue; }
                sampler->watch(handle);
                seen_.push_back({phase_, pid, path, handle});
            }
        });
    }
    // Encerra o que restar.
    ~Jobs() { CloseHandle(job_); }
    void phase(const char* name) { std::lock_guard guard(lock_); phase_ = name; }
    PROCESS_INFORMATION start(const std::wstring& program, const std::wstring& arguments) {
        auto command = L"\"" + program + L"\" " + arguments;
        STARTUPINFOW startup{sizeof startup};
        PROCESS_INFORMATION process{};
        // Só a saída padrão, para as contagens dos filhos.
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = startup.hStdError = GetStdHandle(STD_OUTPUT_HANDLE);
        SetHandleInformation(startup.hStdOutput, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        const auto folder = std::filesystem::path(program).parent_path().wstring();
        if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr,
                            folder.c_str(), &startup, &process)) return {};
        empty_ = false;
        if (!AssignProcessToJobObject(job_, process.hProcess)) TerminateProcess(process.hProcess, 90);
        ResumeThread(process.hThread);
        CloseHandle(process.hThread);
        return process;
    }
    std::optional<DWORD> finish(PROCESS_INFORMATION& process, DWORD limit_ms) {
        DWORD code = 0;
        const bool ended = process.hProcess && WaitForSingleObject(process.hProcess, limit_ms) == WAIT_OBJECT_0 &&
            GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hProcess);
        // Vale a porta vazia e cada handle sinalizado.
        const bool clean = until([&] { return empty_.load(); }, 5000) && until([&] {
            std::lock_guard guard(lock_);
            return std::all_of(seen_.begin(), seen_.end(), [](const Seen& s) { return WaitForSingleObject(s.handle, 0) == WAIT_OBJECT_0; });
        }, 5000);
        return ended && clean ? std::optional(code) : std::nullopt;
    }
    std::vector<Seen> seen() const { std::lock_guard guard(lock_); return seen_; }
    int unknown() const { std::lock_guard guard(lock_); return unknown_; }
};

// Uma tentativa de TCP para um endereço reservado a documentação, sem DNS nem conteúdo.
int connect_once() {
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data)) return 1;
    const auto socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(443);
    InetPtonW(AF_INET, L"192.0.2.1", &address.sin_addr);
    const bool refused = connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof address) == SOCKET_ERROR &&
        WSAGetLastError() == WSAEACCES;
    closesocket(socket);
    WSACleanup();
    return refused ? 0 : 1;
}

// Sessão de controle inativa em cada entrada. Nenhum fluxo é inicializado e nenhuma amostra é lida.
int quiet_sessions() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 100;
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDeviceCollection> found;
    UINT count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))) ||
        FAILED(all->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &found)) || FAILED(found->GetCount(&count))) return 100;
    std::vector<ComPtr<IAudioSessionControl>> sessions(count);
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IAudioSessionManager> manager;
        GUID id{};
        AudioSessionState state{};
        if (FAILED(CoCreateGuid(&id)) || FAILED(found->Item(i, &device)) ||
            FAILED(device->Activate(__uuidof(IAudioSessionManager), CLSCTX_ALL, nullptr, &manager)) ||
            FAILED(manager->GetAudioSessionControl(&id, 0, &sessions[i])) || FAILED(sessions[i]->GetState(&state)) ||
            state != AudioSessionStateInactive) return 100;
    }
    Sleep(500);
    return int(count);
}

int write_once(const wchar_t* path) {
    const auto file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return 1;
    const std::vector<char> content(12345, 'x');
    DWORD written = 0;
    const bool ok = WriteFile(file, content.data(), DWORD(content.size()), &written, nullptr) && written == content.size();
    CloseHandle(file);
    return ok ? 0 : 1;
}

// Despejo próprio com a voz e o texto sintéticos na memória. Prova que a busca por conteúdo os encontraria.
int dump(const std::filesystem::path& folder, const wchar_t* path) {
    const auto audio = load_pcm(folder / "cotidiano.pcm");
    const auto text = load_file(folder / "cotidiano.a3");
    const auto file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE || audio.empty() || text.empty()) return 1;
    const bool ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpWithFullMemory, nullptr, nullptr, nullptr);
    CloseHandle(file);
    return ok ? 0 : 1;
}

// Falha de acesso num processo desta bancada, com o que houver na memória dele.
bool shatter(HANDLE process) {
    const auto thread = CreateRemoteThread(process, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(std::uintptr_t{16}),
                                           nullptr, 0, nullptr);
    if (thread) CloseHandle(thread);
    return thread != nullptr;
}

// Ditado sintético pela fila do programa, com o auxiliar verdadeiro.
bool voice() {
    CHECK(references({"curto", "cotidiano"}));
    return true;
}
// O auxiliar cai com voz e texto na memória. O áudio fica e a repetição entrega o texto.
bool broken_voice() {
    const auto first = made();
    Bench bench;
    CHECK(bench.speak(Action::start, "longo", 10) && bench.pause() && made() == first + 1);
    bench.rest(300);
    CHECK(bench.received.empty() && shatter(child(first).process));
    CHECK(bench.settle() && bench.input.retained());
    DWORD code = 0;
    CHECK(until(exited) && GetExitCodeProcess(child(first).process, &code) && code == STATUS_ACCESS_VIOLATION);
    bench.press(Action::pause);
    CHECK(bench.settle() && !bench.input.retained() && !bench.input.draft().original.empty());
    return true;
}
int speech(const wchar_t* folder, const wchar_t* sounds, bool broken) {
    engine = folder;
    helper = L"enuncy_whisper.exe";
    for (const auto name : {L"ENUNCY_ENGINE_DIR", L"ENUNCY_MODEL", L"ENUNCY_VAD"}) SetEnvironmentVariableW(name, nullptr);
    // As mesmas proteções do modo local, herdadas pelo auxiliar.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    for (const auto name : {"curto", "cotidiano", "longo"}) cut(sounds, name, name, 0, 0);
    arm(0);
    const bool ok = (broken ? broken_voice() : voice()) && until(exited) && !together;
    std::fflush(stdout);
    return ok ? 0 : 1;
}

struct Windows { DWORD pid; HWND host = nullptr, indicator = nullptr, menu = nullptr; };
Windows windows(DWORD pid) {
    Windows result{pid};
    EnumWindows([](HWND window, LPARAM value) -> BOOL {
        auto& found = *reinterpret_cast<Windows*>(value);
        DWORD owner = 0;
        GetWindowThreadProcessId(window, &owner);
        if (owner != found.pid) return TRUE;
        wchar_t name[64]{};
        GetClassNameW(window, name, 64);
        if (!std::wcscmp(name, L"Enuncy.Host")) found.host = window;
        if (!std::wcscmp(name, L"Enuncy.Editor")) found.indicator = window;
        if (!std::wcscmp(name, L"#32768")) found.menu = window;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&result));
    return result;
}
// Classifica o estado e descarta o texto.
bool shows(DWORD pid, const wchar_t* state) {
    const auto indicator = windows(pid).indicator;
    wchar_t text[2048]{};
    if (!indicator || !InternalGetWindowText(indicator, text, 2048)) return false;
    const std::wstring_view shown(text);
    return shown.starts_with(L"Enuncy LOCAL | Turbo |") && shown.find(state) != shown.npos;
}

PROCESS_INFORMATION open_local(Jobs& jobs, const std::filesystem::path& program, const std::wstring& folder) {
    return jobs.start(program.wstring(), L"--local \"" + folder + L"\"");
}

// Sem ditado: abrir, menu, suspensão e retorno simulados, completar o tempo e sair.
bool dry(Jobs& jobs, const std::filesystem::path& program, const std::wstring& folder, int seconds) {
    const auto before = jobs.seen().size();
    const auto end = Clock::now() + std::chrono::seconds(seconds);
    auto process = open_local(jobs, program, folder);
    const auto pid = process.dwProcessId;
    CHECK(process.hProcess && until([&] { return shows(pid, L"| Repouso |"); }));
    const auto host = windows(pid).host;
    CHECK(host && PostMessageW(host, WM_APP + 1, MAKEWPARAM(200, 200), MAKELPARAM(WM_CONTEXTMENU, 1)));
    CHECK(until([&] { return windows(pid).menu != nullptr; }, 5000));
    Sleep(500);
    PostMessageW(host, WM_CANCELMODE, 0, 0);
    CHECK(until([&] { const auto menu = windows(pid).menu; return !menu || !IsWindowVisible(menu); }, 5000));
    PostMessageW(host, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
    CHECK(until([&] { return shows(pid, L"| Atalhos suspensos |"); }, 5000));
    PostMessageW(host, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    CHECK(until([&] { return shows(pid, L"| Repouso |"); }, 5000));
    while (Clock::now() < end) {
        CHECK(shows(pid, L"| Repouso |"));
        Sleep(200);
    }
    PostMessageW(host, WM_CLOSE, 0, 0);
    CHECK(jobs.finish(process, 10000) == DWORD{0});
    CHECK(jobs.seen().size() == before + 1);
    return true;
}
bool broken_host(Jobs& jobs, const std::filesystem::path& program, const std::wstring& folder) {
    auto process = open_local(jobs, program, folder);
    CHECK(process.hProcess && until([&] { return shows(process.dwProcessId, L"| Repouso |"); }));
    CHECK(shatter(process.hProcess));
    const auto code = jobs.finish(process, 20000);
    CHECK(code && *code == static_cast<DWORD>(STATUS_ACCESS_VIOLATION));
    return true;
}

// Só o estado, a duração e o contador. O texto ditado é apagado sem ser classificado.
struct Glance { std::wstring state; unsigned tenths = 0, confirmations = 0; };
std::optional<Glance> glance(HWND indicator) {
    wchar_t text[2048]{};
    Glance result;
    bool ok = false;
    if (indicator && InternalGetWindowText(indicator, text, 2048)) {
        const std::wstring_view all(text), mark = L"\nMICROFONE | ";
        const auto begin = all.find(mark);
        const auto line = begin == all.npos ? std::wstring_view{} : all.substr(begin + mark.size(), all.find(L'\n', begin + 1) - begin - mark.size());
        const auto end = line.find(L" | ");
        const auto count = line.rfind(L": ");
        unsigned minutes = 0, seconds = 0, tenths = 0;
        if (end != line.npos && count != line.npos && line.size() < 256) {
            const std::wstring rest(line.substr(end + 3)), number(line.substr(count + 2));
            ok = swscanf_s(rest.c_str(), L"%u:%u,%u", &minutes, &seconds, &tenths) == 3 && swscanf_s(number.c_str(), L"%u", &result.confirmations) == 1;
            result.state = line.substr(0, end);
            result.tenths = minutes * 600 + seconds * 10 + tenths;
        }
    }
    SecureZeroMemory(text, sizeof text);
    return ok ? std::optional(result) : std::nullopt;
}
bool opened(const std::wstring& state) {
    for (const auto name : {L"Abrindo microfone", L"Gravando", L"Retomando microfone", L"Finalizando captura", L"Fechando microfone"})
        if (state.starts_with(name)) return true;
    return false;
}

struct Step { std::string kind; int seconds = 0; std::wstring text; };
std::vector<Step> script(const std::filesystem::path& path) {
    std::vector<Step> steps;
    const auto bytes = load_file(path);
    std::istringstream file(std::string(bytes.begin(), bytes.end()));
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto first = line.find('\t'), second = line.find('\t', first + 1);
        if (first == line.npos || second == line.npos) return {};
        const auto text = line.substr(second + 1);
        std::wstring wide(text.size(), L'\0');
        wide.resize(MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), wide.data(), int(wide.size())));
        std::wstring shown;
        for (const auto c : wide) { if (c == L'¶') shown += L"\r\n"; else shown += c; }
        steps.push_back({line.substr(0, first), std::stoi(line.substr(first + 1)), shown});
    }
    return steps;
}

// Compara, a cada 50 ms, o que o Windows diz da entrada com o que o indicador mostra.
class Watch {
public:
    struct Tally {
        int openings = 0, alone = 0, unseen = 0, hidden = 0, foreign = 0, moved = 0, blind = 0;
        Clock::duration open{}, gap{};
        unsigned confirmations = 0;
        std::map<std::wstring, int> states;
        std::vector<long long> waits;
    };
private:
    Jobs& jobs_;
    DWORD pid_;
    mutable std::mutex lock_;
    Tally tally_;
    std::optional<Clock::time_point> pressed_;
    std::atomic<bool> drop_ = false;
    std::atomic<int> dropped_ = 0;
    std::jthread thread_;

    // Sessões ativas do programa e de outros processos do Job. Falso quando a consulta falha.
    bool active(IMMDeviceEnumerator* all, bool& ours, bool& foreign) const {
        ours = foreign = false;
        ComPtr<IMMDeviceCollection> found;
        UINT count = 0;
        if (FAILED(all->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &found)) || FAILED(found->GetCount(&count))) return false;
        std::set<DWORD> known;
        for (const auto& process : jobs_.seen()) known.insert(process.pid);
        for (UINT i = 0; i < count; ++i) {
            ComPtr<IMMDevice> device;
            ComPtr<IAudioSessionManager2> manager;
            ComPtr<IAudioSessionEnumerator> sessions;
            int total = 0;
            if (FAILED(found->Item(i, &device)) || FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager)) ||
                FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&total))) return false;
            for (int j = 0; j < total; ++j) {
                ComPtr<IAudioSessionControl> session;
                ComPtr<IAudioSessionControl2> control;
                AudioSessionState state{};
                DWORD owner = 0;
                if (FAILED(sessions->GetSession(j, &session)) || FAILED(session.As(&control)) || FAILED(session->GetState(&state)) ||
                    FAILED(control->GetProcessId(&owner)) || state != AudioSessionStateActive) continue;
                if (owner == pid_) ours = true;
                else if (known.contains(owner)) foreign = true;
            }
        }
        return true;
    }
    // Derruba o motor durante a transcrição, uma vez, quando o passo pede.
    void drop() {
        const auto seen = jobs_.seen();
        for (auto it = seen.rbegin(); it != seen.rend(); ++it) {
            if (!it->image.ends_with(L"\\enuncy_whisper.exe") || WaitForSingleObject(it->handle, 0) != WAIT_TIMEOUT) continue;
            const auto process = OpenProcess(PROCESS_TERMINATE, FALSE, it->pid);
            if (process && TerminateProcess(process, 91)) { drop_ = false; ++dropped_; }
            if (process) CloseHandle(process);
            return;
        }
    }
    void run(std::stop_token stop) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            ComPtr<IMMDeviceEnumerator> all;
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all));
            bool was = false, unseen = false, hidden = false;
            unsigned last = 0;
            auto previous = Clock::now(), agreed = previous, closed = previous;
            std::optional<Clock::time_point> working;
            HWND indicator = nullptr;
            while (!stop.stop_requested()) {
                Sleep(50);
                bool ours = false, foreign = false;
                if (!IsWindow(indicator)) indicator = windows(pid_).indicator;
                const bool heard = all && active(all.Get(), ours, foreign);
                const auto seen = glance(indicator);
                const auto now = Clock::now();
                {
                    std::lock_guard guard(lock_);
                    auto& t = tally_;
                    t.gap = (std::max)(t.gap, now - previous);
                    if (!heard || !seen) { ++t.blind; previous = now; continue; }
                    const bool shown = opened(seen->state);
                    if (ours) t.open += now - previous;
                    if (ours && !was) {
                        ++t.openings;
                        if (!pressed_ || now - *pressed_ > std::chrono::seconds(3)) ++t.alone;
                    }
                    if (foreign) ++t.foreign;
                    if (ours == shown) { agreed = now; unseen = hidden = false; }
                    // Uma ocorrência por divergência que dure mais que a troca de estado.
                    else if (now - agreed > std::chrono::milliseconds(500)) {
                        if (ours && !unseen) { ++t.unseen; unseen = true; }
                        if (!ours && seen->state.starts_with(L"Gravando") && !hidden) { ++t.hidden; hidden = true; }
                    }
                    if (shown || ours) closed = now;
                    else if (now - closed > std::chrono::milliseconds(500) && seen->tenths > last) ++t.moved;
                    last = seen->tenths;
                    if (seen->state.starts_with(L"Processando")) { if (!working) working = now; }
                    else {
                        if (working && seen->state == L"Pausa")
                            t.waits.push_back(std::chrono::duration_cast<std::chrono::milliseconds>(now - *working).count());
                        working.reset();
                    }
                    ++t.states[seen->state];
                    t.confirmations = (std::max)(t.confirmations, seen->confirmations);
                    was = ours;
                }
                previous = now;
                if (drop_ && seen->state.starts_with(L"Processando")) drop();
            }
        }
        CoUninitialize();
    }
public:
    Watch(Jobs& jobs, DWORD pid) : jobs_(jobs), pid_(pid), thread_([this](std::stop_token stop) { run(stop); }) {}
    void press() { std::lock_guard guard(lock_); pressed_ = Clock::now(); }
    void arm(bool value) { drop_ = value; }
    int dropped() const { return dropped_; }
    Tally tally() const { std::lock_guard guard(lock_); return tally_; }
    void stop() { thread_.request_stop(); if (thread_.joinable()) thread_.join(); }
};

// Os passos na tela, um campo vazio que deve continuar vazio e as respostas da pessoa.
struct Guide {
    Watch* watcher = nullptr;
    HWND window = nullptr, label = nullptr, field = nullptr, buttons[4]{};
    std::vector<Step> steps;
    std::size_t at = 0;
    std::vector<std::string> answers;
    std::vector<int> changes;
    int edits = 0, browsed = 0;
    Clock::time_point since = Clock::now();
};
Guide* guide = nullptr;
constexpr const char* reading[] = {"igual", "erro leve", "erro grave", "pulado"};
constexpr const char* working[] = {"funcionou", "não funcionou", "", "pulado"};

LRESULT CALLBACK count_button(int code, WPARAM w, LPARAM l) {
    // Só o instante do Mouse 4, para saber se cada abertura veio da pessoa.
    if (code == HC_ACTION && w == WM_XBUTTONDOWN && guide && HIWORD(reinterpret_cast<MSLLHOOKSTRUCT*>(l)->mouseData) == XBUTTON1)
        guide->watcher->press();
    return CallNextHookEx(nullptr, code, w, l);
}
void present() {
    auto& g = *guide;
    g.since = Clock::now();
    const bool last = g.at == g.steps.size();
    const auto kind = last ? std::string{} : g.steps[g.at].kind;
    g.watcher->arm(kind == "queda");
    const auto title = last ? std::wstring(L"Fim. Saia do Enuncy pelo ícone perto do relógio, na opção Sair. Esta janela fecha sozinha.") :
        L"Passo " + std::to_wstring(g.at + 1) + L" de " + std::to_wstring(g.steps.size()) + L"\r\n\r\n" + g.steps[g.at].text;
    SetWindowTextW(g.label, title.c_str());
    const wchar_t* read[] = {L"Igual", L"Erro leve", L"Erro grave", L"Pular"};
    const wchar_t* test[] = {L"Funcionou", L"Não funcionou", L"", L"Pular"};
    for (int i = 0; i < 4; ++i) {
        const auto text = (kind == "leitura" ? read : test)[i];
        SetWindowTextW(g.buttons[i], text);
        ShowWindow(g.buttons[i], !last && kind != "espera" && *text ? SW_SHOW : SW_HIDE);
    }
    SetFocus(g.field);
}
void answer(int index) {
    auto& g = *guide;
    if (g.at == g.steps.size()) return;
    g.answers.push_back((g.steps[g.at].kind == "leitura" ? reading : working)[index]);
    g.changes.push_back(g.edits);
    ++g.at;
    present();
}
LRESULT CALLBACK guide_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (guide && message == WM_COMMAND) {
        if (HIWORD(w) == EN_CHANGE && LOWORD(w) == 20) ++guide->edits;
        if (HIWORD(w) == BN_CLICKED && LOWORD(w) >= 10 && LOWORD(w) < 14) answer(LOWORD(w) - 10);
        return 0;
    }
    if (message == WM_CLOSE) { ShowWindow(window, SW_MINIMIZE); return 0; }
    return DefWindowProcW(window, message, w, l);
}
bool build(Guide& g) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = guide_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"Enuncy.Guide";
    if (!RegisterClassW(&wc)) return false;
    // Logo abaixo do indicador.
    g.window = CreateWindowExW(0, wc.lpszClassName, L"Enuncy — roteiro do teste", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                               20, 250, 900, 520, nullptr, nullptr, wc.hInstance, nullptr);
    const auto font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g.label = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_NOPREFIX, 20, 16, 845, 310, g.window, nullptr, wc.hInstance, nullptr);
    g.field = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE, 20, 335, 845, 60, g.window,
                              reinterpret_cast<HMENU>(20), wc.hInstance, nullptr);
    for (int i = 0; i < 4; ++i) {
        g.buttons[i] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD, 20 + i * 215, 412, 200, 48, g.window,
                                       reinterpret_cast<HMENU>(std::intptr_t{10 + i}), wc.hInstance, nullptr);
        SendMessageW(g.buttons[i], WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
    SendMessageW(g.label, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    SendMessageW(g.field, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return g.window && g.label && g.field && g.buttons[3];
}

// Ditado com a pessoa. O ensaio passa os passos sozinho, não aperta atalho e sai.
bool live(Jobs& jobs, const std::filesystem::path& program, const std::wstring& folder, const std::filesystem::path& path, bool rehearsal) {
    Guide g;
    g.steps = script(path);
    CHECK(!g.steps.empty());
    auto process = open_local(jobs, program, folder);
    const auto pid = process.dwProcessId;
    CHECK(process.hProcess && until([&] { return shows(pid, L"| Repouso |"); }));
    Watch watcher(jobs, pid);
    g.watcher = &watcher;
    guide = &g;
    CHECK(build(g));
    // Instalado depois do programa, por isso vê o botão antes dele e o repassa.
    const auto hook = SetWindowsHookExW(WH_MOUSE_LL, count_button, GetModuleHandleW(nullptr), 0);
    CHECK(hook);
    present();
    ShowWindow(g.window, rehearsal ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
    if (!rehearsal) SetForegroundWindow(g.window);
    const auto limit = Clock::now() + std::chrono::minutes(rehearsal ? 2 : 35);
    bool closing = false;
    MSG message{};
    while (WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT) {
        MsgWaitForMultipleObjects(1, &process.hProcess, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_XBUTTONDOWN && g.at < g.steps.size() && g.steps[g.at].kind == "navegar") ++g.browsed;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        const auto spent = Clock::now() - g.since;
        const bool last = g.at == g.steps.size();
        if (!last && g.steps[g.at].kind == "espera") {
            if (spent >= std::chrono::seconds(rehearsal ? 3 : g.steps[g.at].seconds)) answer(0);
        } else if (!last && rehearsal && spent > std::chrono::milliseconds(300)) answer(3);
        if (!closing && ((last && rehearsal) || Clock::now() > limit)) {
            closing = true;
            if (!rehearsal) std::puts("prazo esgotado");
            PostMessageW(windows(pid).host, WM_CLOSE, 0, 0);
        }
    }
    watcher.stop();
    UnhookWindowsHookEx(hook);
    const auto left = GetWindowTextLengthW(g.field);
    guide = nullptr;
    DestroyWindow(g.window);
    const auto code = jobs.finish(process, 10000);

    const auto t = watcher.tally();
    for (std::size_t i = 0; i < g.answers.size(); ++i) std::printf("passo %zu (%s): %s, alterações no campo %d\n", i + 1,
        g.steps[i].kind.c_str(), g.answers[i].c_str(), g.changes[i] - (i ? g.changes[i - 1] : 0));
    std::printf("passos respondidos %zu de %zu, botões comuns recebidos %d, confirmações %u, motor derrubado %d\n", g.answers.size(), g.steps.size(),
        g.browsed, t.confirmations, watcher.dropped());
    std::printf("microfone: aberturas %d, sem Mouse 4 antes %d, aberto %.1f s, aberto sem indicador %d, indicador sem sessão %d, "
                "em outro processo %d, duração andando fechada %d\n", t.openings, t.alone, std::chrono::duration<double>(t.open).count(),
        t.unseen, t.hidden, t.foreign, t.moved);
    std::printf("amostras sem leitura %d, maior intervalo %lld ms, campo externo: alterações %d, caracteres %d\n", t.blind,
        std::chrono::duration_cast<std::chrono::milliseconds>(t.gap).count(), g.edits, left);
    std::printf("da pausa ao texto (ms):");
    for (const auto wait : t.waits) std::printf(" %lld", wait);
    std::printf("\nestados vistos:\n");
    for (const auto& [state, times] : t.states) {
        char text[512]{};
        WideCharToMultiByte(CP_UTF8, 0, state.c_str(), -1, text, 512, nullptr, nullptr);
        std::printf("  %s (%d)\n", text, times);
    }
    CHECK(code == DWORD{0});
    CHECK(rehearsal ? !t.openings : t.openings > 0);
    CHECK(!t.alone && !t.unseen && !t.hidden && !t.foreign && !t.moved && !g.edits && !left);
    return true;
}

bool controls(Jobs& jobs, Ears& ears, const std::filesystem::path& output, const char* moment, bool blocked) {
    const auto file = output / (std::string("controle-") + moment + ".bin");
    PROCESS_INFORMATION process{};
    std::optional<DWORD> network;
    if (blocked) {
        process = jobs.start(self(), L"--connect");
        network = jobs.finish(process, 30000);
    }
    process = jobs.start(self(), L"--write \"" + file.wstring() + L"\"");
    const auto write = jobs.finish(process, 30000);
    const auto inputs = ears.inputs();
    process = jobs.start(self(), L"--sessions");
    const auto pid = process.dwProcessId;
    const auto sessions = jobs.finish(process, 30000);
    const bool heard = until([&] { return ears.count(pid) == std::size_t(inputs); }, 3000);
    std::printf("controle %s: conexão %s, escrita %s, sessões avisadas %zu de %d\n", moment,
        !blocked ? "não testada" : network == DWORD{0} ? "recusada" : "inválida", write == DWORD{0} ? "feita" : "inválida", ears.count(pid), inputs);
    CHECK((!blocked || network == DWORD{0}) && write == DWORD{0} && inputs > 0 && sessions == DWORD(inputs) && heard);
    return true;
}

// Criação e saída em unidades de 100 ns. O Windows reaproveita PIDs, então só vale evento desse intervalo.
std::string lifetime(HANDLE process) {
    FILETIME created{}, ended{}, kernel{}, user{};
    if (!GetProcessTimes(process, &created, &ended, &kernel, &user)) return "0\t0";
    const auto value = [](FILETIME time) { return std::to_string(ULARGE_INTEGER{{time.dwLowDateTime, time.dwHighDateTime}}.QuadPart); };
    return value(created) + '\t' + value(ended);
}

bool audit(const std::filesystem::path& output, const std::wstring& folder, const std::wstring& sounds, int seconds, bool blocked, bool dictated,
           bool rehearsal) {
    const auto program = std::filesystem::path(self()).replace_filename(L"enuncy.exe");
    Ears ears;
    Jobs jobs;
    jobs.phase("controle");
    bool ok = controls(jobs, ears, output, "antes", blocked);
    if (dictated) {
        jobs.phase("ditado");
        ok = ok && live(jobs, program, folder, sounds, rehearsal);
        std::printf("ditado: %s\n", ok ? "concluído" : "reprovado");
    } else {
    jobs.phase("ensaio seco");
    ok = ok && dry(jobs, program, folder, seconds);
    std::printf("ensaio seco: %s\n", ok ? "concluído" : "reprovado");
    jobs.phase("voz");
    if (ok) {
        auto process = jobs.start(self(), L"--voice \"" + folder + L"\" \"" + sounds + L"\"");
        ok = jobs.finish(process, 120000) == DWORD{0};
        std::printf("voz sintética: %s\n", ok ? "concluída" : "reprovada");
    }
    jobs.phase("falha");
    if (ok) {
        ok = broken_host(jobs, program, folder);
        auto process = jobs.start(self(), L"--broken \"" + folder + L"\" \"" + sounds + L"\"");
        ok = jobs.finish(process, 120000) == DWORD{0} && ok;
        std::printf("falhas provocadas: %s\n", ok ? "concluídas" : "reprovadas");
    }
    }
    jobs.phase("controle");
    // A renovação das inscrições vale se o controle seguinte ainda for avisado.
    ok = ears.renew() && controls(jobs, ears, output, "depois", blocked) && ok;
    Sleep(1000);

    const auto samples = sampler->samples();
    const auto seen = jobs.seen();
    std::ofstream list(output / "processos.txt");
    bool used = false;
    for (const auto& process : seen) {
        Id dedicated = 0;
        double gpu = 0;
        for (const auto& sample : samples)
            if (const auto it = sample.processes.find(process.pid); it != sample.processes.end()) {
                dedicated = (std::max)(dedicated, it->second.dedicated.value_or(0));
                gpu = (std::max)(gpu, it->second.gpu.value_or(0));
            }
        const auto name = std::filesystem::path(process.image).filename().string();
        list << process.phase << '\t' << process.pid << '\t' << name << '\t' << ears.count(process.pid) << '\t' << dedicated / mib << '\t'
             << gpu << '\t' << lifetime(process.handle) << '\n';
        if (name == "enuncy.exe") ok = ok && !dedicated && gpu == 0;
        // O motor derrubado na carga pode não ter chegado à placa.
        if (name == "enuncy_whisper.exe") ok = ok && (dictated || dedicated), used = used || dedicated;
        // Com ditado, só o programa pode ter sessão de entrada.
        if (name.starts_with("enuncy")) ok = ok && (dictated && !rehearsal && name == "enuncy.exe") == (ears.count(process.pid) > 0);
    }
    std::printf("processos %zu, não identificados %d, entradas %d, avisos sem PID %d, renovações %d\n", seen.size(), jobs.unknown(),
        ears.inputs(), ears.unknown(), ears.renewals());
    return ok && (used || rehearsal) && list.good() && !jobs.unknown() && !ears.unknown();
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const std::wstring_view mode = argc > 1 ? argv[1] : L"";
    if (mode == L"--connect" && argc == 2) return connect_once();
    if (mode == L"--sessions" && argc == 2) return quiet_sessions();
    if (mode == L"--write" && argc == 3) return write_once(argv[2]);
    if (mode == L"--dump" && argc == 4) return dump(argv[2], argv[3]);
    if ((mode == L"--voice" || mode == L"--broken") && argc == 4) return speech(argv[2], argv[3], mode == L"--broken");
    // Sem o bloqueio do monitor, o controle de rede não roda, para nada sair do computador.
    const bool blocked = argc == 7 && std::wstring_view(argv[6]) == L"--blocked";
    // Em --live e --rehearse, o quarto argumento é o roteiro, e os segundos não valem.
    const bool rehearsal = mode == L"--rehearse", dictated = mode == L"--live" || rehearsal;
    if ((mode != L"--audit" && !dictated) || (argc != 6 && !blocked)) return 2;
    const auto seconds = _wtoi(argv[5]);
    if (seconds < 5 || seconds > 600) return 2;
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
    Sampler sampling;
    sampler = &sampling;
    const bool ok = audit(argv[2], argv[3], argv[4], seconds, blocked, dictated, rehearsal);
    sampler = nullptr;
    std::printf("%s\n", ok ? "aprovado" : "reprovado");
    return ok ? 0 : 1;
}
