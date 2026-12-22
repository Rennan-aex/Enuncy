#include "worker.hpp"
#include "protocol.hpp"
#include <map>
#include "scheduler.hpp"
#include "host.hpp"
#include <cstdio>

using namespace enuncy;
using namespace enuncy::ipc;
#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (false)

namespace enuncy {
std::wstring fixture;
HANDLE observed{}, report{}, barrier{};
std::stop_source cancel;
int payloads{};

void observe(HANDLE process) {
    if (observed) CloseHandle(observed);
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &observed,
                    SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, 0);
}

void before_payload() {
    if (barrier && ++payloads == 2) SetEvent(barrier);
    if (fixture == L"cancel" || fixture == L"partial") cancel.request_stop();
    if (report) {
        const DWORD pid = GetProcessId(observed);
        write_bytes(report, &pid, sizeof pid);
    }
}
}

namespace {
bool exited() {
    return observed && WaitForSingleObject(observed, 0) == WAIT_OBJECT_0;
}

constexpr UINT restart = WM_APP + 50;
UINT WINAPI taskbar(LPCWSTR) { return restart; }
Scheduler* pending{};
Session* dictation{};
Id started{};
bool responsive{};

BOOL WINAPI notify(DWORD action, PNOTIFYICONDATAW icon) {
    if (action != NIM_SETVERSION) return TRUE;
    if (!started) {
        started = GetTickCount64();
        dictation->cancel();
        pending->sync(*dictation);
        return PostMessageW(icon->hWnd, restart, 0, 0);
    }
    responsive = !pending->poll(*dictation) && !exited();
    return PostMessageW(icon->hWnd, WM_CLOSE, 0, 0);
}

int faulty(std::wstring mode) {
    auto in = GetStdHandle(STD_INPUT_HANDLE);
    auto out = GetStdHandle(STD_OUTPUT_HANDLE);
    Header h{};
    CHECK(read_bytes(in, &h, sizeof h));
    h.kind = Kind::ready;
    CHECK(write_bytes(out, &h, sizeof h));
    CHECK(read_bytes(in, &h, sizeof h));
    CHECK(h.kind == Kind::task && h.size <= limit);
    std::string input(h.size, ' ');
    CHECK(read_bytes(in, input.data(), static_cast<DWORD>(h.size)));
    if (mode == L"disconnect") return 1;

    h.kind = Kind::result;
    h.size = 4;
    if (mode == L"version") ++h.protocol;
    if (mode == L"stale") ++h.revision;
    if (mode == L"excess") h.size = limit + 1;
    if (mode == L"error") {
        h.kind = Kind::error;
        h.size = 0;
    }
    CHECK(write_bytes(out, &h, sizeof h));
    if (mode == L"ignore") {
        CHECK(read_bytes(in, &h, sizeof h) && h.kind == Kind::cancel);
        Sleep(30000);
    }
    if (mode == L"hang") Sleep(30000);
    if (mode == L"cancel") {
        CHECK(read_bytes(in, &h, sizeof h));
        return h.kind == Kind::cancel ? 0 : 1;
    }
    if (h.size) CHECK(write_bytes(out, "abcd", mode == L"truncated" ? 2 : 4));
    if (mode == L"shutdown") CHECK(read_bytes(in, &h, sizeof h));
    return 1;
}

int kill_host() {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE reader{}, writer{};
    CHECK(CreatePipe(&reader, &writer, &sa, 0));
    CHECK(SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0));
    wchar_t path[32768];
    CHECK(GetModuleFileNameW(nullptr, path, 32768));
    auto command = L"\"" + std::wstring(path) + L"\" host " +
        std::to_wstring(reinterpret_cast<Id>(writer));
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(path, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                         nullptr, nullptr, &startup, &pi));
    CloseHandle(writer);
    CloseHandle(pi.hThread);
    DWORD pid{};
    const bool reported = read_bytes(reader, &pid, sizeof pid);
    CloseHandle(reader);
    auto child = reported ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
    const bool alive = child && WaitForSingleObject(child, 0) == WAIT_TIMEOUT;
    CHECK(TerminateProcess(pi.hProcess, 42));
    CHECK(WaitForSingleObject(pi.hProcess, 3000) == WAIT_OBJECT_0);
    CloseHandle(pi.hProcess);
    CHECK(alive && WaitForSingleObject(child, 3000) == WAIT_OBJECT_0);
    CloseHandle(child);
    return 0;
}
}

int wmain(int argc, wchar_t** argv) {
    CHECK(argc >= 2);
    const std::wstring mode = argv[1];
    if (argc == 3 && mode == L"--fixture") return faulty(argv[2]);
    if (mode == L"death") return kill_host();
    Session session(false, true);
    session.focus_changed(7);
    session.start(10);
    session.frame(true);
    session.pause(20);
    auto speech = *session.current().task;
    if (mode == L"host" && argc == 3) {
        report = reinterpret_cast<HANDLE>(std::stoull(argv[2]));
        fixture = L"hang";
        run_worker(speech, "", {}, 10000);
        return 1;
    }
    if (mode == L"ignore") {
        Scheduler scheduler;
        fixture = mode;
        barrier = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        while (!scheduler.poll(session)) Sleep(1);
        CHECK(WaitForSingleObject(barrier, 3000) == WAIT_OBJECT_0);
        pending = &scheduler;
        dictation = &session;
        auto name = L"Local\\Enuncy.Priority." + std::to_wstring(GetCurrentProcessId());
        CHECK(run_host({name.c_str(), taskbar, notify}) == 0 && responsive);
        while (scheduler.busy()) {
            CHECK(!scheduler.poll(session));
            Sleep(1);
        }
        const auto elapsed = GetTickCount64() - started;
        std::printf("cancelamento %llu ms\n", elapsed);
        CHECK(exited() && elapsed >= 170 && elapsed < 2000);
        CHECK(session.current().suggestion.empty() && session.current().original == "teste ");
        CloseHandle(barrier);
        CloseHandle(observed);
        return 0;
    }
    if (mode == L"timing") {
        Scheduler scheduler;
        scheduler.sync(session);
        int count = 0;
        while (scheduler.busy()) {
            if (auto done = scheduler.poll(session)) {
                CHECK(done->response.failure == Failure::none);
                using namespace std::chrono;
                std::printf("motor %d fila %lld us execucao %lld us\n", int(done->task.engine),
                    duration_cast<microseconds>(done->queue).count(),
                    duration_cast<microseconds>(done->execution).count());
                ++count;
            }
            Sleep(1);
        }
        CHECK(count == 2 && exited() && session.current().suggestion == "teste.");
        CloseHandle(observed);
        return 0;
    }
    auto raw = run_worker(speech, "");
    CHECK(raw.failure == Failure::none && raw.text == "teste " && exited());
    CHECK(!session.complete(speech, raw.text));
    CHECK(session.current().phase == Phase::reviewing && exited());
    auto review = *session.current().task;
    if (mode == L"flow") {
        auto result = run_worker(review, raw.text);
        CHECK(result.failure == Failure::none && exited());
        CHECK(!session.complete(review, result.text));
        CHECK(session.current().suggestion == "teste." && session.current().editable == raw.text);
        CHECK(run_worker(review, std::string(limit, 'x')).text.size() == limit);
        CHECK(run_worker(review, std::string(limit + 1, 'x')).failure == Failure::protocol);
    } else {
        const std::map<std::wstring, Failure> expected{
            {L"partial", Failure::cancelled}, {L"missing", Failure::launch}, {L"version", Failure::protocol},
            {L"truncated", Failure::disconnected}, {L"excess", Failure::protocol},
            {L"disconnect", Failure::disconnected}, {L"hang", Failure::timeout},
            {L"stale", Failure::protocol}, {L"cancel", Failure::cancelled},
            {L"error", Failure::engine}, {L"shutdown", Failure::shutdown}};
        fixture = mode;
        auto result = run_worker(review, raw.text, cancel.get_token(), mode == L"hang" ? 300 : 5000);
        CHECK(result.failure == expected.at(mode) && exited());
        if (mode == L"cancel" || mode == L"partial") {
            DWORD code{};
            CHECK(GetExitCodeProcess(observed, &code) && code == 0);
        }
        CHECK(result.text == (mode == L"shutdown" ? "abcd" : ""));
        CHECK(!session.complete(review, std::nullopt));
        CHECK(session.current().original == raw.text && session.current().editable == raw.text);
        fixture.clear();
        session.resume(30);
        session.frame(true);
        session.pause(40);
        auto retry = *session.current().task;
        auto next = run_worker(retry, "");
        CHECK(next.failure == Failure::none && exited());
        CHECK(!session.complete(retry, next.text));
        CHECK(session.current().original == "teste teste ");
        CHECK(run_worker(*session.current().task, next.text).failure == Failure::none && exited());
    }
    CloseHandle(observed);
    return 0;
}
