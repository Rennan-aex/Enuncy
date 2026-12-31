#include "scene.hpp"
#include "shortcuts.hpp"
#include <windows.h>
#include <psapi.h>
#include <cstdio>

using namespace enuncy;
#define CHECK(x) do { if (!(x)) { std::printf("erro %d\n", __LINE__); return 1; } } while(false)

namespace enuncy {
std::wstring fixture;
extern Id goodbye_ms;
HANDLE observed{};
void observe(HANDLE child) {
    if (observed) CloseHandle(observed);
    DuplicateHandle(GetCurrentProcess(), child, GetCurrentProcess(), &observed, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
}
void before_payload() {}
}

namespace {
BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

int shortcuts(const std::string& mode) {
    const bool suspend = mode == "suspend";
    Shortcuts input({bind_key, release_key}, [] { return Memory{4096, 2048}; });
    Settings settings;
    settings.idle_seconds = mode == "timer" ? 300 : -1;
    input.enable(nullptr, settings);
    input.use_workers(true);
    auto drain = [&] {
        while (input.busy()) {
            input.poll(1);
            Sleep(1);
        }
        input.maintain(100);
    };
    CHECK(!input.maintain(0) && !observed && !input.busy());
    input.execute(Action::start, 1, 0);
    input.execute(Action::pause, 1, 10);
    drain();
    CHECK(observed && WaitForSingleObject(observed, 0) == WAIT_TIMEOUT);
    if (mode == "timer") {
        CHECK(input.maintain(299100) && WaitForSingleObject(observed, 0) == WAIT_TIMEOUT);
        CHECK(input.maintain(300100));
        CHECK(WaitForSingleObject(observed, 3000) == WAIT_OBJECT_0);
        while (input.maintain(301100)) Sleep(1);
        CHECK(!input.busy() && !input.confirmations());
        input.execute(Action::confirm, 1, 302000);
        CHECK(input.confirmations() == 1);
        CloseHandle(observed);
        return 0;
    }
    HANDLE resident{};
    CHECK(DuplicateHandle(GetCurrentProcess(), observed, GetCurrentProcess(), &resident,
                          SYNCHRONIZE, FALSE, 0));
    input.execute(Action::pause, 1, 20);
    if (suspend) {
        input.execute(Action::confirm, 1, 25);
        CHECK(input.busy());
        input.suspend();
        CHECK(!input.mouse(1, false, false));
    } else {
        input.unload();
        input.maintain(200);
        CHECK(WaitForSingleObject(observed, 0) == WAIT_TIMEOUT);
        input.execute(Action::cancel, 1, 30);
    }
    drain();
    input.maintain(300);
    CHECK(WaitForSingleObject(resident, 3000) == WAIT_OBJECT_0);
    CloseHandle(resident);
    if (suspend) {
        input.wake();
        input.wake();
        CHECK(input.mouse(2, false, false) == Action::confirm);
        CHECK(!input.busy() && input.confirmations() == 0);
        input.execute(Action::confirm, 1, 40);
        CHECK(input.confirmations() == 1);
    }
    input.disable();
    CloseHandle(observed);
    return 0;
}

std::string number(std::optional<Id> value) {
    return value ? std::to_string(*value) : "ND";
}

Id sample(const char* phase, HANDLE process, std::optional<Id>* video = nullptr) {
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(process, &counters, sizeof counters)) return 0;
    auto pid = GetProcessId(process);
    auto gpu = dedicated_usage(pid);
    if (video) *video = gpu;
    auto free = available_memory();
    std::printf("%llu %s pid=%lu ws=%.3f peak=%.3f gpu=%s free=%s/%s\n",
        GetTickCount64(), phase, pid, counters.WorkingSetSize / 1048576.,
        counters.PeakWorkingSetSize / 1048576., number(gpu).c_str(),
        number(free.ram).c_str(), number(free.vram).c_str());
    std::fflush(stdout);
    return counters.WorkingSetSize;
}

int cycle(bool real) {
    // Aqui importa que o revisor saia sozinho. Um computador lento passa dos 200 ms do produto.
    if (!real) goodbye_ms = 5000;
    auto host = GetCurrentProcess();
    std::optional<Id> gpu_base, gpu_after;
    auto base = sample("base", host, &gpu_base);
    CHECK(base);
    Reviewer reviewer;
    Session session(false, true);
    session.focus_changed(1);
    session.start(0);
    auto finish = [&]() -> int {
        auto speech = *session.current().task;
        auto raw = run_worker(speech, "");
        CHECK(raw.failure == Failure::none && raw.text == "teste ");
        CHECK(observed && WaitForSingleObject(observed, 0) == WAIT_OBJECT_0);
        std::printf("speech %lu exited\n", GetProcessId(observed));
        session.complete(speech, raw.text);
        auto task = *session.current().task;
        auto result = reviewer.run(task, raw.text, {}, 5000);
        CHECK(result.failure == Failure::none && result.text == "teste.");
        session.complete(task, result.text);
        return 0;
    };
    session.frame(true);
    session.pause(10);
    CHECK(!finish());
    auto pid = reviewer.pid();
    HANDLE first{};
    CHECK(pid && DuplicateHandle(GetCurrentProcess(), observed, GetCurrentProcess(), &first,
                                 0, FALSE, DUPLICATE_SAME_ACCESS));
    CHECK(sample("loaded", host) && sample("review", first));
    Idle idle;
    Id start = GetTickCount64();
    CHECK(!idle.release(start, 300, false, true));
    if (real) Sleep(299000);
    session.resume(20);
    session.frame(true);
    session.pause(30);
    if (real) Sleep(1100);
    auto boundary = real ? GetTickCount64() : start + 300000;
    CHECK(boundary >= start + 300000 && session.current().task);
    CHECK(!idle.release(boundary, 300, session.current().task.has_value(), reviewer.pid() != 0));
    std::printf("pending %llu ms\n", boundary - start);
    CHECK(!finish() && reviewer.pid() == pid && WaitForSingleObject(first, 0) == WAIT_TIMEOUT);
    CHECK(sample("reuse", host) && sample("review", first));
    start = GetTickCount64();
    CHECK(!idle.release(start, 300, false, true));
    if (real) Sleep(300100);
    auto end = real ? GetTickCount64() : start + 300000;
    CHECK(idle.release(end, 300, false, reviewer.pid() != 0));
    CHECK(reviewer.release() && WaitForSingleObject(first, 0) == WAIT_OBJECT_0);
    CloseHandle(first);
    std::printf("idle %llu ms review %lu exited\n", end - start, pid);
    CHECK(sample("released", host));
    if (real) Sleep(30100);
    auto after = sample("after", host, &gpu_after);
    if (gpu_base && gpu_after) CHECK(*gpu_after <= *gpu_base + 256);
    CHECK(after && after <= base + 256ULL * 1048576);
    session.resume(40);
    session.frame(true);
    session.pause(50);
    CHECK(!finish() && session.current().original == "teste teste teste ");
    CHECK(sample("reload", host) && sample("review", observed));
    CHECK(reviewer.release() && WaitForSingleObject(observed, 0) == WAIT_OBJECT_0);
    std::printf("review %lu exited\n", GetProcessId(observed));
    CloseHandle(observed);
    return 0;
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    std::string mode = argv[1];
    if (mode == "manual" || mode == "suspend" || mode == "timer") return shortcuts(mode);
    if (mode == "idle") {
        Idle idle;
        CHECK(!idle.release(0, 300, false, true));
        CHECK(!idle.release(299000, 300, false, true));
        CHECK(idle.release(300000, 300, false, true));
        CHECK(!idle.release(301000, 300, false, false));
        CHECK(!idle.release(302000, 2, false, true));
        CHECK(!idle.release(304000, 2, true, true));
        CHECK(!idle.release(305000, 2, false, true));
        CHECK(!idle.release(306999, 2, false, true));
        CHECK(idle.release(307000, 2, false, true));
        CHECK(idle.release(308000, 0, false, true));
        CHECK(!idle.release(309000, -1, false, true));
        CHECK(!idle.release(999999999, -1, false, true));
        idle.request();
        CHECK(!idle.release(1000000000, -1, true, true));
        CHECK(idle.release(1000000001, -1, false, true));
        return 0;
    }
    if (mode == "margin") {
        CHECK(margin({2064, 1032}, 16, 8) == Margin::sufficient);
        CHECK(margin({2063, 1032}, 16, 8) == Margin::insufficient);
        CHECK(margin({2064, 1031}, 16, 8) == Margin::insufficient);
        CHECK(margin({1, 0}, 16, 8) == Margin::insufficient);
        CHECK(margin({{}, 1032}, 16, 8) == Margin::unknown);
        CHECK(margin({2064, {}}, 16, 8) == Margin::unknown);
        return 0;
    }
    if (mode == "computer") {
        CHECK(judge({}) == Lack::none && judge({true, true, 52833}) == Lack::none && judge({true, true, 61088}) == Lack::none);
        CHECK(judge({true, true, 52832}) == Lack::driver && judge({true, true, 0}) == Lack::driver);
        CHECK(judge({true, false, {}}) == Lack::card && judge({false, false, 0}) == Lack::processor);
        CHECK(driver_number(15, 2833) == 52833 && driver_number(16, 1088) == 61088 && driver_number(13, 7633) == 37633);
        // Um notebook: a placa do processador vem primeiro, e o Windows põe a dele no fim.
        constexpr Adapter intel{0x8086, false, 128 << 20}, small{nvidia_vendor, false, 4ull << 30}, big{nvidia_vendor, false, 8ull << 30},
            amd{0x1002, false, 16ull << 30}, basic{0x1414, true, 0};
        const auto card = [](std::initializer_list<Adapter> all) { return speech_card({all.begin(), all.size()}); };
        CHECK(card({intel, big, basic}) == 1u && card({small, big}) == 1u && card({big, small}) == 0u && card({amd, small}) == 1u);
        CHECK(card({basic, intel}) == 1u && card({intel, amd}) == 0u && !card({basic}) && !card({}));
        // O que esta máquina diz não importa, só que a leitura termina.
        const auto here = this_computer();
        std::printf("avx2=%d nvidia=%d driver=%u\n", here.avx2, here.nvidia, here.driver.value_or(1));
        // As frases dizem os mesmos números do perfil medido.
        const auto need = [](Id most, Id floor) {
            const auto tenths = ((most + floor) * 10 + 512) / 1024;
            return std::to_wstring(tenths / 10) + L"," + std::to_wstring(tenths % 10) + L" GB";
        };
        CHECK(explain(Lack::ram)->body.find(need(*turbo_profile.speech.ram, ram_floor)) != std::wstring::npos);
        CHECK(explain(Lack::vram)->body.find(need(*turbo_profile.speech.vram, vram_floor)) != std::wstring::npos);
        CHECK(!explain(Lack::none));
        return 0;
    }
    if (mode == "refusal") {
        Shortcuts input({bind_key, release_key}, [] { return Memory{2063, {}}; });
        input.enable(nullptr, {});
        input.use_workers(true);
        input.execute(Action::start, 1, 0);
        input.execute(Action::confirm, 1, 1);
        while (input.busy()) {
            input.poll(1);
            Sleep(1);
        }
        CHECK(!input.confirmations() && !observed);
        CHECK(std::wstring_view(input.status()).starts_with(L"Sem margem"));
        input.disable();
        Resources low([] { return Memory{2064, 1023}; });
        Session session(false, true);
        session.focus_changed(1);
        session.start(0);
        session.frame(true);
        session.pause(1);
        session.complete(*session.current().task, "texto ");
        auto review = *session.current().task;
        CHECK(low.run(review, "texto ", {}, 5000).failure == Failure::resources);
        session.complete(review, std::nullopt);
        session.resume(2);
        session.frame(true);
        session.confirm(3);
        auto speech = *session.current().task;
        CHECK(low.run(speech, "", {}, 5000).failure == Failure::resources);
        CHECK(!session.complete(speech, std::nullopt));
        CHECK(!observed && session.current().editable == "texto ");
        return 0;
    }
    if (mode == "real" || mode == "reuse") return cycle(mode == "real");
    return 1;
}
