#include "fake_source.hpp"
#include "shortcuts.hpp"

#include <algorithm>
#include <cstdio>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
std::mutex watch;
std::vector<HANDLE> children;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::lock_guard lock(watch);
    children.push_back(copy);
}
void before_payload() {}
}

namespace {
// Números fictícios, escolhidos só para separar cada limite. Não estimam modelos reais.
constexpr MemoryProfile fiction{{1000, 500}, {100, 50}, {300, 200}};
constexpr Memory room(Id ram, Id vram) { return {ram_floor + ram, vram_floor + vram}; }
constexpr Memory plenty = room(5000, 5000);

std::mutex gauge;
Memory free_memory = plenty;
// Memória simulada devolvida quando o revisor sai.
Memory reviewer_use{0, 0};
std::vector<std::size_t> reviewers;

bool alive(std::size_t index) {
    std::lock_guard lock(watch);
    return index < children.size() && WaitForSingleObject(children[index], 0) == WAIT_TIMEOUT;
}
Memory probe() {
    std::lock_guard lock(gauge);
    auto result = free_memory;
    if (std::any_of(reviewers.begin(), reviewers.end(), alive)) {
        *result.ram -= *reviewer_use.ram;
        *result.vram -= *reviewer_use.vram;
    }
    return result;
}
void set_free(Memory memory) {
    std::lock_guard lock(gauge);
    free_memory = memory;
}
// A partir daqui, o processo index é o revisor e ocupa a memória prevista.
void resident(std::size_t index, const Estimate& use = fiction.review) {
    std::lock_guard lock(gauge);
    reviewers = {index};
    reviewer_use = {*use.ram, *use.vram};
}

std::size_t launches() {
    std::lock_guard lock(watch);
    return children.size();
}
bool exited() {
    std::lock_guard lock(watch);
    return std::all_of(children.begin(), children.end(),
        [](HANDLE child) { return WaitForSingleObject(child, 0) == WAIT_OBJECT_0; });
}
template<class Check>
bool until(Check check, Id limit_ms = 8000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

// Atalhos, fonte falsa, relógio falso e processos fictícios reais.
struct Rig {
    FakeDevice device;
    Shortcuts input;
    Id now = 1000;

    explicit Rig(bool review = false, bool previews = false, MemoryProfile profile = fiction)
        : input({bind_key, release_key}, probe, profile) {
        input.use_source(device.factory());
        input.use_workers(review, true);
        input.use_preview(previews);
        input.enable(nullptr, {});
    }
    void press(Action action, Id after = 10) { input.execute(action, 42, now += after); }
    bool status(std::wstring_view text) const { return text == input.status(); }
    bool wait(std::wstring_view text) { return until([&] { input.poll(42); return status(text); }); }
    bool settle(std::wstring_view text) {
        return until([&] { input.poll(42); return !input.busy() && status(text); });
    }
    bool hear(int packets) {
        const auto before = input.capture()->view().samples;
        device.feed(packets);
        return until([&] {
            input.poll(42);
            return device.drained() && input.capture()->view().samples + 640 >= before + std::uint64_t(packets) * 160;
        });
    }
    bool speak(Action action, int packets = 20) {
        press(action);
        return hear(packets);
    }
    bool clean() { return until(exited) && device.closed() && !device.violations; }
};
constexpr auto refused = L"Sem margem de memória — repita ou descarte o trecho";
constexpr auto direct = L"Pausa — sem memória para a revisão";

// Regras da estimativa, sem processo.
int profile() {
    const auto check = [](Memory free, Estimate need) { return margin(free, need.ram, need.vram); };
    using enum Margin;
    CHECK(check(room(1000, 500), fiction.speech) == sufficient);
    CHECK(check(room(999, 500), fiction.speech) == insufficient);
    CHECK(check(room(1000, 499), fiction.speech) == insufficient);
    // Ausência nunca vale zero. Uma falta conhecida prevalece sobre ela.
    CHECK(check({{}, 9000}, fiction.speech) == unknown && check({9000, {}}, fiction.speech) == unknown);
    CHECK(check(plenty, {{}, 0}) == unknown && check(plenty, {0, {}}) == unknown);
    CHECK(check({1, {}}, fiction.speech) == insufficient && check({{}, 1}, fiction.speech) == insufficient);
    const auto both = fiction.speech + fiction.preview;
    CHECK(both.ram == Id{1100} && both.vram == Id{550});
    const auto partial = fiction.speech + Estimate{{}, 1};
    CHECK(!partial.ram && partial.vram == Id{501});
    CHECK((Estimate{~Id{0}, 1} + Estimate{5, 1}).ram == ~Id{0});

    // Cada recusa ocorre antes de qualquer processo.
    const auto run = [](Memory free, MemoryProfile use) {
        set_free(free);
        Resources resources(probe, use);
        return resources.run({1, 1, 1, 0, 10, Engine::speech}, "", {}, 5000).failure;
    };
    CHECK(run(room(999, 500), fiction) == Failure::resources);
    CHECK(run(room(1000, 499), fiction) == Failure::resources);
    // Motor em GPU sem contador, ou perfil não medido, não tem margem demonstrada.
    CHECK(run({ram_floor + 1000, {}}, fiction) == Failure::resources);
    CHECK(run({{}, vram_floor + 500}, fiction) == Failure::resources);
    CHECK(run(plenty, {{{}, 500}, {0, 0}, {0, 0}}) == Failure::resources);
    CHECK(run(plenty, {{1000, {}}, {0, 0}, {0, 0}}) == Failure::resources && !launches());
    CHECK(run(room(1000, 500), fiction) == Failure::none && launches() == 1);
    // Só o motor em CPU dispensa o contador de GPU.
    CHECK(run({ram_floor + 16, {}}, simulated_profile) == Failure::none && launches() == 2 && exited());
    return 0;
}

// A prévia é a primeira a sair quando só cabe a fala.
int preview() {
    set_free(room(1100, 550));
    {
        Rig rig(false, true);
        CHECK(rig.speak(Action::start, 250));
        CHECK(until([&] {
            rig.device.feed(200);
            return until([&] { rig.input.poll(42); return !rig.input.preview().text().empty(); }, 200);
        }));
        CHECK(!rig.input.preview().failed());
        rig.press(Action::pause);
        CHECK(rig.settle(L"Pausa") && launches() == 1 && rig.clean());
    }
    const MemoryProfile unmeasured{fiction.speech, {{}, {}}, fiction.review};
    std::size_t expected = 1;
    for (const bool measured : {true, false}) {
        set_free(measured ? room(1099, 550) : plenty);
        Rig rig(false, true, measured ? fiction : unmeasured);
        CHECK(rig.speak(Action::start, 250));
        // O auxiliar já carrega para a fala e o aviso aparece durante a gravação.
        CHECK(until([&] { rig.input.poll(42); return rig.input.preview().failed(); }) && rig.status(L"Gravando"));
        CHECK(until([&] { return launches() == expected + 1; }) && rig.hear(250));
        CHECK(rig.input.preview().text().empty());
        rig.press(Action::confirm);
        CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1);
        CHECK(launches() == ++expected && rig.clean());
    }
    return 0;
}

// A revisão dispensada não bloqueia o texto direto nem a confirmação.
int review() {
    // O revisor pede mais que a fala neste perfil.
    constexpr MemoryProfile heavy{{100, 100}, {0, 0}, {300, 200}};
    set_free(room(299, 200));
    Rig rig(true, false, heavy);
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(direct) && rig.input.draft().original == "teste " && launches() == 1);
    CHECK(!rig.input.retained() && rig.input.draft().suggestion.empty());
    // Mouse 5 com a revisão pendente confirma uma vez o mesmo texto.
    CHECK(rig.speak(Action::pause) && rig.status(L"Gravando"));
    for (int i = 0; i < 10; ++i) rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && launches() == 2);
    // Com folga, volta a revisar, e o aviso some.
    set_free(room(300, 200));
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && rig.input.draft().suggestion == "teste." && launches() == 4);
    rig.input.disable();
    CHECK(rig.clean());

    // A dispensa é só da revisão esperada. Uma antiga ou de fala não muda nada.
    Session session(false, true);
    session.focus_changed(7);
    session.start(0);
    session.frame(true);
    session.pause(1);
    const auto speech = *session.current().task;
    session.waive(speech);
    CHECK(session.expects(speech));
    session.complete(speech, "um ");
    auto old = *session.current().task;
    ++old.id;
    session.waive(old);
    CHECK(session.current().phase == Phase::reviewing);
    session.waive(*session.current().task);
    CHECK(session.current().phase == Phase::editing);
    CHECK(session.confirm(2)->text == "um ");
    return 0;
}

// O revisor residente sai para a fala caber.
int yield() {
    set_free(room(1200, 600));
    Rig rig(true);
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 2 && alive(1));
    resident(1);
    // Restam 900 de RAM. A fala pede 1000 e só cabe sem o revisor.
    CHECK(rig.speak(Action::pause) && until([&] { return launches() == 3; }) && !alive(1));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 4 && alive(3));
    CHECK(rig.input.draft().original == "teste teste ");
    // Com folga para os dois, ele permanece.
    resident(3);
    set_free(room(1300, 700));
    CHECK(rig.speak(Action::pause) && until([&] { return launches() == 5; }) && alive(3));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 5 && alive(3));
    rig.input.disable();
    CHECK(rig.clean());
    return 0;
}

// Os perfis medidos do Turbo e do Qwen, com auxiliares fictícios e a folga da placa simulada.
int pair() {
    MemoryProfile real = turbo_profile;
    real.review = qwen_review;
    const auto speech = *real.speech.vram, review = *real.review.vram;
    const auto card = [](Id vram) { return Memory{ram_floor + 8192, vram_floor + vram}; };
    // Picos medidos em D9 com os dois na placa. O perfil nunca promete menos.
    CHECK(speech >= 1918 && review >= 3140 && *real.review.ram >= 2878 && *(real.speech + real.preview).ram >= 573);
    set_free(card(speech + review));
    Rig rig(true, false, real);
    const auto dictate = [&](Action action, std::wstring_view end) {
        if (!rig.speak(action)) return false;
        rig.press(Action::pause);
        return rig.settle(end);
    };
    CHECK(dictate(Action::start, L"Pausa") && launches() == 2 && alive(1));
    // No limite exato, o revisor fica e atende a fala seguinte.
    resident(1, real.review);
    CHECK(dictate(Action::pause, L"Pausa") && launches() == 3 && alive(1));
    // Um MiB a menos, e ele sai para a fala. Outro carrega depois do texto direto.
    set_free(card(speech + review - 1));
    CHECK(rig.speak(Action::pause) && until([&] { return launches() == 4; }) && !alive(1));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 5 && alive(4));
    // Sem folga nem para ele sozinho, o ditado segue só com o texto direto.
    resident(4, real.review);
    set_free(card(review - 1));
    CHECK(dictate(Action::pause, direct) && launches() == 6 && !alive(4));
    CHECK(rig.input.draft().original == "teste teste teste teste " && !rig.input.retained());
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1);
    rig.input.disable();
    CHECK(rig.clean());
    return 0;
}

// Uma revisão em carga já reservou a memória, embora a consulta ainda não a mostre.
int pending() {
    set_free(room(1200, 600));
    reviewers.clear();
    fixture = L"partial";
    Resources resources(probe, fiction);
    std::stop_source stop;
    auto running = std::async(std::launch::async, [&] {
        return resources.run({1, 1, 1, 0, 10, Engine::review}, "texto ", stop.get_token(), 5000).failure;
    });
    // O auxiliar de barreira fica parado no meio da revisão.
    CHECK(until([] { return launches() == 1; }));
    fixture.clear();
    auto speech = std::async(std::launch::async, [&] {
        return resources.run({2, 2, 1, 0, 10, Engine::speech}, "", {}, 5000).failure;
    });
    // Sem a promessa, a fala teria partido com 1200 livres e a revisão ainda crescendo.
    CHECK(speech.wait_for(std::chrono::milliseconds(300)) == std::future_status::timeout && launches() == 1);
    CHECK(alive(0) && !resources.maintain(0, 300, true) && resources.maintain(0, 300, false));
    stop.request_stop();
    CHECK(running.get() == Failure::cancelled && speech.get() == Failure::none && launches() == 2 && exited());
    // As promessas terminam com os processos. A mesma folga volta a servir.
    for (int i = 0; i < 3; ++i)
        CHECK(resources.run({3, 1, 1, 0, 10, Engine::speech}, "", {}, 5000).failure == Failure::none);
    CHECK(launches() == 5 && exited());
    return 0;
}

// Dois trechos sobrepostos recusados. O áudio fica e volta na ordem.
int overlap() {
    set_free(room(999, 500));
    fixture = L"detect";
    Rig rig(false, true);
    CHECK(rig.speak(Action::start, 20));
    rig.press(Action::pause);
    rig.press(Action::pause);
    CHECK(rig.wait(L"Gravando — confira o trecho anterior") && rig.hear(30));
    for (int i = 0; i < 10; ++i) rig.press(Action::confirm);
    CHECK(rig.settle(refused) && rig.input.retained() && !rig.input.confirmations());
    CHECK(!launches() && rig.input.draft().original.empty());
    // Repetir ainda sem margem conserva os dois outra vez.
    rig.press(Action::pause);
    CHECK(rig.settle(refused) && rig.input.retained() && !launches());
    // Suspender e voltar também.
    rig.input.suspend();
    rig.input.wake();
    CHECK(rig.status(refused) && rig.input.retained());
    set_free(room(1000, 500));
    const auto opened = rig.device.attempts.load();
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && !rig.input.retained() && rig.device.attempts == opened);
    CHECK(launches() == 2);
    // O texto descreve os bytes que chegaram ao motor. 20 e 30 pacotes de 10 ms.
    const auto& text = rig.input.draft().original;
    const auto second = text.find("9600 ");
    CHECK(text.starts_with("6400 ") && second != std::string::npos && second > 0);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && rig.clean());
    return 0;
}

// Três ciclos com relógio falso. Em cada um, tarefa no limite, prazo, liberação manual e suspensão.
int cycles() {
    set_free(plenty);
    constexpr Id second = 1000;
    Rig rig(true);
    auto& input = rig.input;
    // A espera vale só para a troca de processos. Os prazos usam rig.now.
    const auto tick = [&](Id after) { return input.maintain(rig.now += after); };
    const auto dictate = [&](Action action) {
        if (!rig.speak(action)) return false;
        rig.press(Action::pause);
        return rig.settle(L"Pausa");
    };
    std::size_t made = 0;
    for (int cycle = 0; cycle < 3; ++cycle) {
        const auto text = [&](int parts) {
            std::string all;
            for (int i = 0; i < parts; ++i) all += "teste ";
            return input.draft().original == all;
        };
        // A fala sai logo após a transferência. O revisor fica.
        CHECK(dictate(Action::start) && launches() == made + 2);
        CHECK(!alive(made) && alive(made + 1) && text(1));
        const auto first = made + 1;
        CHECK(tick(0) && tick(299 * second) && alive(first));
        // Uma gravação no limite impede a saída, mesmo depois dos 300 s.
        CHECK(rig.speak(Action::pause) && !tick(second) && !tick(100 * second) && alive(first));
        rig.press(Action::pause);
        CHECK(rig.settle(L"Pausa") && launches() == made + 3 && alive(first) && text(2));
        // O prazo recomeça do zero ao concluir.
        CHECK(tick(0) && tick(299 * second + 999) && alive(first));
        CHECK(tick(1) && until([&] { return !alive(first); }) && until([&] { return !tick(0); }));
        CHECK(launches() == made + 3 && exited() && text(2));

        // Recarga e liberação manual pedida durante a gravação. Espera o trabalho terminar.
        CHECK(rig.speak(Action::pause));
        input.unload();
        CHECK(!tick(0));
        rig.press(Action::pause);
        CHECK(rig.settle(L"Pausa") && launches() == made + 5 && alive(made + 4) && text(3));
        CHECK(tick(0) && until([&] { return !alive(made + 4); }) && until([&] { return !tick(0); }));

        // Suspensão com o revisor residente e um trecho em gravação.
        CHECK(dictate(Action::pause) && launches() == made + 7 && alive(made + 6));
        CHECK(rig.speak(Action::pause) && until([&] { return launches() == made + 8; }));
        input.suspend();
        CHECK(until([&] { input.poll(42); tick(0); return !input.busy() && exited(); }));
        // A tarefa que encerra o revisor pode terminar logo depois do processo.
        CHECK(until([&] { return !tick(0); }));
        const auto kept = launches();
        CHECK(rig.device.closed() && text(4) && !tick(1000 * second));
        input.wake();
        CHECK(!input.busy() && launches() == kept && int(input.confirmations()) == cycle);
        // Só uma nova ação recarrega.
        CHECK(dictate(Action::pause) && launches() == kept + 2 && text(5));
        rig.press(Action::confirm);
        CHECK(rig.settle(L"Repouso") && int(input.confirmations()) == cycle + 1);
        input.unload();
        CHECK(until([&] { tick(0); return exited(); }) && until([&] { return !tick(0); }));
        made = launches();
    }
    CHECK(rig.clean());
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    CHECK(argc == 2);
    const std::string_view mode = argv[1];
    int result = 1;
    if (mode == "profile") result = profile();
    else if (mode == "preview") result = preview();
    else if (mode == "review") result = review();
    else if (mode == "yield") result = yield();
    else if (mode == "pair") result = pair();
    else if (mode == "pending") result = pending();
    else if (mode == "overlap") result = overlap();
    else if (mode == "cycles") result = cycles();
    for (const auto child : children) CloseHandle(child);
    return result;
}
