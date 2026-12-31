// Preferências do programa inteiro, pela montagem de opened.hpp.
#include "aside.hpp"
#include "opened.hpp"

#include <optional>

namespace {
const std::string first_version = R"({"suspended":true, "version":1})";
const std::string second_version = R"({"version":2,"start":"F9","pause":"F10","confirm":"F11","cancel":"F12","suspended":true,"requirePause":true,"idleSeconds":60,"startup":false})" "\n";

// Versões anteriores sem perder valor, com cópia só na primeira gravação.
bool upgrade() {
    const auto file = folder->file(Store::settings), copy = folder->file(Store::previous);
    CHECK(file.filename() == L"settings.json" && copy.filename() == L"settings.v2.json");
    Settings one;
    one.suspended = true;
    Settings two = one;
    two.shortcuts = {"F9", "F10", "F11", "F12"};
    two.require_pause = true;
    two.idle_seconds = 60;
    two.power = Power::custom;
    for (const auto& [old, expected] : {std::pair{first_version, one}, std::pair{second_version, two}}) {
        write_bytes(file, old);
        fs::remove(copy);
        Preferences store(folder->profile);
        CHECK(store.writable() && store.current() == expected);
        CHECK(expected.review == Reviewing::direct && expected.preview && expected.microphone.empty() && expected.engine == EngineFolder{} && expected.reviewer == EngineFolder{});
        // Abrir e fechar o programa também não toca no arquivo.
        {
            Opened app;
            CHECK(until([] { return shows(L"Atalhos suspensos"); }) && app.close());
        }
        CHECK(read_bytes(file) == old && folder->names().size() == 1);
        auto next = expected;
        next.require_pause = !next.require_pause;
        CHECK(store.save(next) && read_bytes(copy) == old && read_bytes(file).starts_with(R"({"version":3,)"));
        CHECK(on_disk() == next);
        // Da segunda em diante, a cópia fica como está.
        next.idle_seconds = -1;
        next.power = Power::custom;
        CHECK(store.save(next) && read_bytes(copy) == old && on_disk() == next && folder->names().size() == 2);
    }
    // A cópia de uma mudança anterior dá lugar à nova.
    write_bytes(file, first_version);
    CHECK(Preferences(folder->profile).save(two) && read_bytes(copy) == first_version);
    // Outra coisa com o nome da cópia não é apagada, e sem cópia o original não muda.
    write_bytes(file, second_version);
    write_bytes(copy, "outra coisa");
    CHECK(!Preferences(folder->profile).save(one) && read_bytes(copy) == "outra coisa" && read_bytes(file) == second_version);
    fs::remove(copy);
    // Tudo o que a versão 3 guarda volta igual, com acento e barra.
    auto whole = two;
    whole.microphone = "{0.0.1.00000000}.{01234567-89ab-cdef-0123-456789abcdef}";
    whole.review = Reviewing::model;
    whole.preview = false;
    whole.preload = true;
    whole.keep_reviewer = false;
    whole.engine = {LR"(D:\Motores de fala\ação)", std::string(64, 'a')};
    whole.reviewer = {L"E:/revisor", {}};
    CHECK(Preferences(folder->profile).save(whole) && on_disk() == whole);
    CHECK(read_bytes(file).find(R"("engine":"D:\\Motores de fala\\)") != std::string::npos && read_bytes(copy) == second_version);
    return true;
}

// O que não se entende fica como está, com os padrões seguros.
bool foreign() {
    const auto file = folder->file(Store::settings);
    const auto good = third();
    write_bytes(file, good);
    CHECK(Preferences(folder->profile).writable() && on_disk() == Settings{});
    const auto with = [](const char* name, const char* value) { return third({{name, value}}); };
    const std::vector<std::string> bad{"", "{}", good.substr(0, good.size() / 2), good.substr(0, good.size() - 2), good + "!", with("version", "4"), with("version", "2"), with("version", "\"3\""),
        std::string(good).insert(1, R"("extra":0,)"), std::string(good).insert(1, R"("version":3,)"), with("start", "\"Mouse4\""), with("start", "\"A\""), with("idleSeconds", "-2"), with("suspended", "0"),
        with("microphone", "1"), with("microphone", "\"\xC3\xA7\""), with("microphone", R"("a\\b")"), with("review", "\"Model\""), with("review", "model"), with("review", "true"), with("preview", "\"true\""), with("power", "\"turbo\""),
        with("engine", R"("C:\motor")"), with("engine", R"("C:\\motor\")"), with("engine", "\"\xC3\""), with("engine", "\"C:/a\tb\""), with("engine", "null"), with("engineSeal", "\"abc\""),
        third({{"engine", "\"C:/motor\""}, {"engineSeal", "\"" + std::string(64, 'A') + "\""}}),
        std::string(good).replace(good.find("\"preview\""), 9, "\"Preview\""), second_version.substr(0, second_version.size() - 3), std::string(second_version).insert(1, R"("review":"rules",)"),
        std::string(16 * 1024 + 1, ' ') + good};
    Settings next;
    next.suspended = true;
    for (const auto& text : bad) {
        write_bytes(file, text);
        Preferences guarded(folder->profile);
        if (guarded.writable()) std::fprintf(stderr, "aceito: %s\n", text.substr(0, 400).c_str());
        CHECK(!guarded.writable() && guarded.current() == Settings{} && !guarded.save(next) && read_bytes(file) == text && folder->names().size() == 1);
    }
    // Com o programa aberto, tudo funciona até fechar, e o arquivo continua igual.
    const auto future = third({{"version", "4"}, {"suspended", "true"}, {"review", "\"model\""}, {"engine", json(folder->root / L"motor")}});
    write_bytes(file, future);
    Opened app;
    CHECK(resting() && until([] { return announced() == 1; }) && balloon().title == L"Preferências não entendidas" && balloon().body.find(L"settings.json") != std::wstring::npos);
    auto shown = look_at_menu();
    CHECK(shown.has(L"settings.json não foi entendido") && !shown.grayed(toggle));
    CHECK(choose(L's') && until([] { return shows(L"Atalhos suspensos"); }));
    // Os painéis mostram os padrões, bloqueados, e dizem por quê.
    CHECK(panel(speaking) && panes::says(L"O Enuncy não entendeu settings.json") && !panes::on(pausing) && !panes::enabled(pausing) && panes::on(glimpse) && !panes::enabled(glimpse) && !panes::enabled(L"Direto"));
    CHECK(!look_at_menu().has(unsaved));
    CHECK(!device.attempts && !created() && app.close() && read_bytes(file) == future && folder->names().size() == 1);
    // Mudado por outro programa com o Enuncy aberto, também não é substituído.
    write_bytes(file, good);
    Opened again;
    write_bytes(file, future);
    CHECK(choose(L's') && until([] { return look_at_menu().has(unsaved); }) && read_bytes(file) == future);
    again.close();
    CHECK(read_bytes(file) == future);
    return true;
}

// Atalhos, pausa, tempo ocioso, suspensão e prévia continuam depois de fechar e abrir.
std::atomic<int> slow = 0;
void crawl(const char* step) { if (slow && step == "opened"sv) Sleep(slow); }
bool local() {
    const auto file = folder->file(Store::settings);
    write_bytes(file, third({{"start", "\"F9\""}, {"pause", "\"F10\""}, {"confirm", "\"F11\""}, {"cancel", "\"F12\""}, {"idleSeconds", "1"}, {"microphone", "\"microfone {1}\""}, {"power", "\"custom\""},
        {"review", "\"model\""}, {"engine", json(folder->root / L"motor")}, {"reviewer", json(folder->root / L"revisor")}}));
    write_bytes(folder->file(Store::look), R"({"version":1,"theme":"dark","compact":false,"width":660,"height":0,"review":true})");
    auto expected = on_disk();
    CHECK(expected.idle_seconds == 1 && expected.shortcuts[0] == "F9");
    passing = crawl;
    {
        Opened app;
        CHECK(resting() && holds(1, VK_F9) && microphones == std::vector<std::string>{"microfone {1}"});
        CHECK(until([] { return shows(L"| Turbo |"); }) && until([] { return !on_disk().reviewer.seal.empty(); }));
        // A janela diz os atalhos em uso.
        CHECK(dictate() && holds(2, VK_F10) && holds(3, VK_F11) && holds(4, VK_F12) && (scene().keys == std::array{L"F10"s, L"F11"s, L"F12"s}));
        press(pause);
        CHECK(paused() && created(review_exe) == 1);
        press(cancel);
        // O tempo ocioso guardado vale. O de sempre seria de cinco minutos.
        CHECK(resting() && until(exited, 8000));
        // Mudanças seguidas, com uma gravação ainda em curso, e o programa fechado logo depois.
        CHECK(panel(speaking));
        slow = 200;
        CHECK(flip(pausing) && flip(glimpse) && choose(L's') && app.close());
        slow = 0;
    }
    expected.require_pause = expected.suspended = true;
    expected.preview = false;
    expected.engine.seal = on_disk().engine.seal;
    expected.reviewer.seal = on_disk().reviewer.seal;
    CHECK(on_disk() == expected && expected.engine.seal.size() == 64 && folder->names().size() == 2);
    {
        Opened app;
        CHECK(until([] { return shows(L"Atalhos suspensos"); }));
        auto shown = look_at_menu();
        CHECK(shown.has(L"Retomar atalhos") && !holds(1, VK_F9) && panel(speaking) && panes::on(pausing) && !panes::on(glimpse));
        press(start);
        CHECK(silent());
        CHECK(choose(L'r') && resting() && holds(1, VK_F9));
        // A pausa obrigatória vale: confirmar gravando não encerra. Sem prévia, nenhum texto aparece antes da pausa.
        CHECK(dictate());
        press(confirm);
        Sleep(200);
        CHECK(shows(L"| Gravando") && !shows(L"Prévia: ") && scene().provisional.empty());
        press(cancel);
        CHECK(resting());
        CHECK(panel(speaking) && flip(pausing) && flip(glimpse) && app.close());
    }
    expected.require_pause = expected.suspended = false;
    expected.preview = true;
    CHECK(on_disk() == expected);
    Opened app;
    CHECK(resting() && panel(speaking) && panes::on(glimpse) && !panes::on(pausing) && app.close());
    return true;
}

// Um processo que morre em cada passo da gravação.
int steps_left = 0;
void die(const char*) { if (!steps_left--) TerminateProcess(GetCurrentProcess(), 77); }
int doomed(const wchar_t* directory, const wchar_t* key, int step) {
    Preferences store({directory, key});
    if (!store.writable()) return 2;
    auto next = store.current();
    next.require_pause = next.startup = true;
    next.engine.path = L"C:\\motor de ação";
    steps_left = step;
    passing = die;
    return store.save(next) ? 0 : 3;
}
bool crash() {
    const auto file = folder->file(Store::settings), copy = folder->file(Store::previous);
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    for (const auto& old : {second_version, third({{"suspended", "true"}}), std::string{}}) {
        int step = 0;
        std::set<std::string> outcomes;
        for (bool finished = false; !finished; ++step) {
            CHECK(step < 20);
            for (const auto& name : folder->names()) fs::remove(folder->profile.directory / name);
            RegDeleteValueW(folder->key, L"Enuncy");
            if (!old.empty()) write_bytes(file, old);
            auto command = L"\""s + self + L"\" doomed \"" + folder->profile.directory.wstring() + L"\" \"" + folder->profile.run_key + L"\" " + std::to_wstring(step);
            STARTUPINFOW info{sizeof info};
            PROCESS_INFORMATION child{};
            CHECK(CreateProcessW(self, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &child));
            WaitForSingleObject(child.hProcess, INFINITE);
            DWORD code = 0;
            GetExitCodeProcess(child.hProcess, &code);
            CloseHandle(child.hThread);
            CloseHandle(child.hProcess);
            CHECK(code == 0 || code == 77);
            finished = code == 0;
            // O arquivo antigo ou o novo, inteiro. A cópia também, e nada com um nome desconhecido.
            const auto now = read_bytes(file);
            Preferences after(folder->profile);
            CHECK(after.writable() && (now == old || (now.starts_with(R"({"version":3,)") && after.current().engine.path == L"C:\\motor de ação" && after.current().require_pause)));
            CHECK(fs::exists(file) == !(old.empty() && now.empty()) && (!fs::exists(copy) || read_bytes(copy) == old));
            // Trocado o formato, a cópia já existe.
            CHECK(old != second_version || now == old || fs::exists(copy));
            for (const auto& name : folder->names()) CHECK(recognize(name).has_value());
            outcomes.insert(now);
            // A próxima gravação funciona.
            auto next = after.current();
            next.require_pause = true;
            next.idle_seconds = 7;
            next.power = Power::custom;
            next.startup = true;
            CHECK(after.save(next) && on_disk() == next && folder->registered().starts_with(L"\""));
        }
        std::printf("%d passos\n", step);
        // Os dois lados da troca foram vistos.
        CHECK(outcomes.size() == 2 && step >= (old == second_version ? 7 : 5));
    }
    // A sobra de um processo que caiu com o mesmo número dá lugar à gravação nova.
    write_bytes(folder->profile.directory / (L"settings.json." + std::to_wstring(GetCurrentProcessId()) + L".tmp"), "metade");
    CHECK(Preferences(folder->profile).save({}) && on_disk() == Settings{});
    // Outro programa lendo o arquivo na hora da troca só atrasa a gravação. Se não solta, vale o arquivo antigo.
    for (const DWORD busy_ms : {200, 3000}) {
        static DWORD wait_ms;
        wait_ms = busy_ms;
        static std::jthread reader;
        passing = [](const char* step) {
            if (step != "registered"sv) return;
            const auto held = CreateFileW(folder->file(Store::settings).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            reader = std::jthread([held] { Sleep(wait_ms); CloseHandle(held); });
        };
        const auto before = read_bytes(file);
        Preferences store(folder->profile);
        auto next = store.current();
        next.idle_seconds = static_cast<int>(busy_ms);
        next.power = Power::custom;
        const bool kept = store.save(next);
        passing = nullptr;
        reader.join();
        CHECK(kept == (busy_ms == 200) && (kept ? on_disk() == next : read_bytes(file) == before) && folder->names().size() == 1);
    }
    for (const auto* name : {L"settings.json", L"settings.v2.json", L"editor.json", L"profiles.json", L"commands.json", L"dictionary.json", L"statistics.json", L"statistics.json.12.tmp", L"editor.json.12.tmp", L"settings.12.tmp"}) CHECK(recognize(name));
    for (const auto* name : {L"", L"settings", L"settings.json.bak", L"settings.json..tmp", L"settings.json.x.tmp", L"settings..tmp", L"meusettings.json", L"notas.txt"}) CHECK(!recognize(name));
    CHECK(local_files().size() == 13 && local_file({}, Store::look).empty());
    for (const auto& one : local_files()) CHECK(*one.purpose && local_file(folder->profile, one.id).filename() == one.name && recognize(one.name) == one.id);
    return true;
}

// Sem argumento, o modo local. Sem pasta aceita, um aviso e nenhum microfone.
bool open() {
    const auto file = folder->file(Store::settings);
    CHECK(read_request({}).kind == Kind::local);
    {
        Opened app(read_request({}));
        CHECK(app.shell().mode == Mode::local && app.shell().speech.model == L"Turbo" && app.shell().speech.helper.executable == speech_exe);
        CHECK(resting() && shows(L"Enuncy LOCAL | sem motor de fala | nada é enviado"));
        CHECK(until([] { return announced() == 1; }) && balloon().title == L"Motor de fala não escolhido" && balloon().body.find(L"O microfone não abre") != std::wstring::npos && balloon().tip == L"Enuncy. Falta o motor de fala");
        CHECK(look_at_menu().has(L"Falta o motor de fala") && silent() && !device.attempts);
        // Pedir o ditado explica e não abre nada, nem ao tentar de novo.
        for (const auto action : {start, pause}) {
            press(action);
            CHECK(until([] { return shows(L"Motor de fala ausente"); }) && until([] { return scene().card.has_value(); }));
            CHECK(scene().card->title == L"Motor de fala não escolhido" && silent() && !device.attempts && !created());
        }
        press(cancel);
        CHECK(resting() && until([] { return announced() == 1; }) && app.close());
        // Abrir e fechar não cria arquivo.
        CHECK(folder->names().empty());
    }
    // Sem deixar outro auxiliar pronto depois da fala, para a conta de processos ser a dos ditados.
    write_bytes(file, third({{"engine", json(folder->root / L"motor")}, {"idleSeconds", "0"}}));
    // Como em Arquivos de Programas, onde uma conferência guardada vale e nada fica preso.
    sheltered = true;
    {
        Opened app;
        CHECK(until([] { return shows(L"Enuncy LOCAL | Turbo | nada é enviado"); }) && resting() && silent() && !device.attempts && !created());
        CHECK(!announced() && speaks() && created(speech_exe) == created() && created() == 1);
        CHECK(app.close());
    }
    // A conferência aceita fica guardada, e a próxima abertura já começa pronta.
    CHECK(on_disk().engine.seal.size() == 64);
    const auto kept = read_bytes(file);
    {
        Opened app;
        CHECK(until([&] { return app.shell().engine->state() == FolderState::ready; }) && !app.shell().engine->percent() && resting() && until([] { return shows(L"| Turbo |"); }) && !announced());
        // Trocado com o programa aberto, o motor não abre, e o aviso diz por quê.
        const auto model = folder->root / L"motor" / L"modelo.bin";
        write_bytes(model, std::string(31, 'x') + "y");
        touch(model);
        const int attempts = device.attempts;
        press(start);
        CHECK(until([] { return shows(L"Motor de fala ausente") && scene().card; }) && until([] { return scene().card->title == L"Motor de fala recusado"; }));
        CHECK(silent() && device.attempts == attempts && created() == 1);
        press(cancel);
        CHECK(until([] { return shows(L"| motor de fala recusado |"); }) && app.close() && read_bytes(file) == kept);
    }
    {
        Opened app;
        CHECK(until([] { return announced() == 1; }) && balloon().title == L"Motor de fala recusado" && !created(L"enuncy_speech.exe"));
        press(start);
        CHECK(until([] { return shows(L"Motor de fala ausente"); }) && silent() && created() == 1 && app.close());
    }
    // Um caminho de rede ou relativo não é conferido.
    for (const auto* path : {"\"motor\"", "\"//servidor/motor\""}) {
        write_bytes(file, third({{"engine", path}}));
        Opened app;
        CHECK(resting() && until([] { return announced() == 1; }) && balloon().title == L"Pasta do motor recusada");
        press(start);
        CHECK(until([] { return shows(L"Motor de fala ausente"); }) && silent() && created() == 1 && app.close());
    }
    return true;
}

// Só os arquivos do conjunto, conferidos por hash, e de novo quando mudam.
bool folders() {
    const auto root = folder->root / L"motor";
    std::atomic<int> ended = 0;
    const auto check = [&](const std::string& seal = {}) {
        auto made = engine_check(root, seal, {{}, [](const fs::path&, const std::vector<EngineFile>&) { return true; }});
        made->watch([&] { ++ended; });
        return made;
    };
    const auto settled = [](FolderCheck& one) {
        one.ready();
        return until([&] { return one.state() != FolderState::checking; }) ? one.state() : FolderState::checking;
    };
    auto good = check();
    CHECK(good->state() == FolderState::waiting && good->seal().empty() && !good->ready());
    CHECK(until([&] { return good->state() == FolderState::ready; }) && until([&] { return ended == 1; }) && good->ready() && good->percent() == 100 && good->seal().size() == 64);
    const auto seal = good->seal();
    // Uma conferência guardada vale sem ler tudo de novo. A de outra pasta não.
    auto kept = check(seal);
    CHECK(kept->ready() && !kept->percent() && ended == 1);
    const auto other = folder->speech(L"outro");
    CHECK(!engine_check(other, seal)->ready());
    // Cada arquivo do conjunto conta: trocado com o mesmo tamanho, com outro tamanho ou ausente.
    for (const auto* name : {L"modelo.bin", L"vad.bin", L"cuda/ggml-base.dll", L"cuda/ggml.dll", L"cuda/whisper.dll", L"cuda/ggml-cpu-haswell.dll", L"cuda/ggml-cuda.dll"}) {
        const auto file = root / name;
        const auto bytes = read_bytes(file);
        const auto date = fs::last_write_time(file);
        CHECK(kept->ready());
        auto wrong = bytes;
        wrong.back() ^= 1;
        write_bytes(file, wrong);
        fs::last_write_time(file, date + 5s);
        // Percebido na hora por quem já tinha aceitado, e recusado depois de ler.
        CHECK(!kept->ready() && settled(*kept) == FolderState::refused && kept->seal() == seal && settled(*check()) == FolderState::refused);
        // Reprovado, não lê tudo a cada tentativa.
        const int before = ended;
        CHECK(!kept->ready() && kept->state() == FolderState::refused && ended == before);
        write_bytes(file, bytes + "x");
        CHECK(!kept->ready() && kept->state() == FolderState::refused && settled(*check()) == FolderState::refused);
        fs::remove(file);
        CHECK(!kept->ready() && kept->state() == FolderState::refused);
        // De volta com outra data, só vale depois de conferir de novo.
        write_bytes(file, bytes);
        fs::last_write_time(file, date + 9s);
        CHECK(!kept->ready() && until([&] { return kept->ready(); }) && kept->seal() != seal);
        fs::last_write_time(file, date);
        CHECK(!kept->ready() && until([&] { return kept->ready(); }) && kept->seal() == seal);
    }
    CHECK(settled(*reviewer_check(folder->root / L"revisor", {})) == FolderState::ready && settled(*reviewer_check(root, {})) == FolderState::refused);
    // Nunca da rede, nem de um caminho que depende de onde o programa abriu.
    for (const auto* path : {L"motor", L".\\motor", L"\\motor", L"C:motor", L"\\\\servidor\\motor", L"//servidor/motor", L"\\\\?\\C:\\motor", L"\\\\.\\C:\\motor", L"\\\\localhost\\c$\\motor", L"1:\\motor"}) {
        const auto made = engine_check(path, seal);
        CHECK(!local_folder(path) && !made->ready() && made->state() == FolderState::foreign);
    }
    CHECK(engine_check({}, {})->state() == FolderState::none && !engine_check({}, {})->ready());
    CHECK(local_folder(root) && local_folder(root.generic_wstring()));
    // Uma leitura longa não segura quem pergunta, mostra o andamento e para a pedido.
    const auto large = folder->root / L"grande";
    fs::create_directories(large);
    constexpr std::uintmax_t bytes = 4ull << 30;
    const auto file = CreateFileW((large / L"g.bin").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD ignored = 0;
    FILE_END_OF_FILE_INFO end{};
    end.EndOfFile.QuadPart = bytes;
    CHECK(DeviceIoControl(file, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ignored, nullptr) && SetFileInformationByHandle(file, FileEndOfFileInfo, &end, sizeof end));
    CloseHandle(file);
    FolderCheck slow_one(large, {{L"g.bin", bytes, std::string(64, '0')}});
    const auto asked = GetTickCount64();
    CHECK(!slow_one.ready() && GetTickCount64() - asked < 1000 && slow_one.state() == FolderState::checking);
    CHECK(until([&] { return slow_one.percent() > 0; }, 30000) && !slow_one.ready() && slow_one.percent() < 100);
    // Preso enquanto é lido, ninguém troca o arquivo no meio.
    CHECK(slow_one.state() == FolderState::checking && !DeleteFileW((large / L"g.bin").c_str()));
    slow_one.cancel();
    CHECK(until([&] { return slow_one.state() == FolderState::cancelled; }, 3000) && slow_one.seal().empty());
    CHECK(!slow_one.ready() && slow_one.state() == FolderState::checking);
    return true;
}

// Os motores ao lado do programa, sem nenhuma pasta escolhida.
bool installed() {
    const auto file = folder->file(Store::settings);
    beside_motors = folder->root / L"motores";
    folder->speech(L"motores/fala");
    const auto said = [](Opened& app) { return until([] { return shows(L"| Turbo |"); }) && resting() && app.shell().engine->folder() == beside_motors / L"fala" && !announced(); };
    {
        // Só o de fala. O revisor não faz falta.
        Opened app;
        CHECK(said(app) && app.shell().reviewer->state() == FolderState::none && speaks() && panel(L"Geral") && panes::says(L"fala"));
        CHECK(until([] { return on_disk().engine.seal.size() == 64; }) && on_disk().engine.path.empty() && app.close());
    }
    folder->reviewer(L"motores/revisor");
    // Protegida, a conferência guardada vale na abertura seguinte. Com o revisor, uma revisão inteira.
    sheltered = true;
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", L"Marque na quinta. Houve problemas, viu.");
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    {
        Opened app;
        CHECK(said(app) && !app.shell().engine->percent() && panel(speaking) && panes::press(L"Regras e modelo, Experimental"));
        CHECK(until([] { return on_disk().reviewer.seal.size() == 64; }) && dictate());
        press(pause);
        CHECK(paused() && until([] { return created(review_exe) == 1; }));
        press(cancel);
        CHECK(resting() && app.close() && on_disk().reviewer.path.empty());
    }
    sheltered = false;
    SetEnvironmentVariableW(L"ENUNCY_FAKE", nullptr);
    // Uma pasta que a pessoa escolheu continua valendo, mesmo quando não serve.
    const auto kept = folder->root / L"motor";
    for (const auto& own : {kept, folder->root / L"sumiu"}) {
        write_bytes(file, third({{"engine", json(own)}}));
        Opened app;
        CHECK(until([&] { return shows(own == kept ? L"| Turbo |" : L"| motor de fala recusado |"); }) && resting() && app.shell().engine->folder() == own && app.close());
        CHECK(fs::path(on_disk().engine.path) == own);
    }
    return true;
}

// Trocado com o mesmo tamanho e a mesma data entre uma abertura e outra, e com o programa aberto.
bool swapped() {
    const auto file = folder->file(Store::settings), library = folder->root / L"motor/cuda/whisper.dll", model = folder->root / L"motor/modelo.bin";
    write_bytes(file, third({{"engine", json(folder->root / L"motor")}, {"idleSeconds", "0"}}));
    {
        Opened app;
        CHECK(until([] { return shows(L"| Turbo |"); }) && resting() && speaks());
        // O Windows recusa a troca, e o ditado seguinte continua funcionando.
        CHECK(!DeleteFileW(library.c_str()) && (GetLastError() == ERROR_SHARING_VIOLATION || GetLastError() == ERROR_ACCESS_DENIED));
        CHECK(!CopyFileW(library.c_str(), model.c_str(), FALSE) && GetLastError() == ERROR_SHARING_VIOLATION);
        CHECK(speaks() && until([] { return on_disk().engine.seal.size() == 64; }) && app.close());
    }
    const auto before = created();
    for (const auto& path : {library, model}) {
        const auto bytes = read_bytes(path);
        const auto date = fs::last_write_time(path);
        auto wrong = bytes;
        wrong.back() ^= 1;
        write_bytes(path, wrong);
        fs::last_write_time(path, date);
        {
            Opened app;
            CHECK(until([] { return shows(L"| motor de fala recusado |"); }) && until([] { return announced() == 1; }) && balloon().title == L"Motor de fala recusado");
            press(start);
            CHECK(until([] { return shows(L"Motor de fala ausente"); }) && silent() && created() == before);
            press(cancel);
            CHECK(resting() && app.close());
        }
        write_bytes(path, bytes);
        fs::last_write_time(path, date);
    }
    return true;
}

// Um computador sem o que o motor precisa. O programa abre, diz o motivo e não liga o microfone nem abre processo.
bool unfit() {
    write_bytes(folder->file(Store::settings), third({{"engine", json(folder->root / L"motor")}}));
    const auto room = roomy;
    const auto done = [&](bool passed) { machine.computer = {}; roomy = room; return passed; };
    struct Case { Computer computer; Memory memory; const wchar_t* title; const wchar_t* detail; bool lasting; };
    const Case cases[]{{{false, true, 61088}, room, L"Processador sem AVX2", L"processador", true}, {{true, false, {}}, room, L"Falta uma placa NVIDIA", L"placa de vídeo NVIDIA", true},
        {{true, true, 47212}, room, L"Driver da NVIDIA antigo", L"528.33", true}, {{true, true, 0}, room, L"Driver da NVIDIA antigo", L"528.33", true},
        {{true, true, 61088}, {2700, 8192}, L"Pouca memória livre", L"2,7 GB", false}, {{true, true, 61088}, {8192, 2900}, L"Pouca memória na placa de vídeo", L"2,9 GB", false},
        {{true, true, 61088}, {8192, {}}, L"Memória da placa sem leitura", L"não informou", false}};
    const auto run = [&](const Case& one) {
        machine.computer = [one] { return one.computer; };
        roomy = one.memory;
        const auto before = created();
        const int attempts = device.attempts;
        Opened app;
        CHECK(until([] { return announced() == 1; }) && balloon().title == one.title && balloon().body.find(one.detail) != std::wstring::npos && balloon().body.find(L" microfone não abre.") != std::wstring::npos);
        CHECK(until([&] { return shows(one.lasting ? L"| computador sem suporte ao motor |" : L"| Turbo |"); }));
        const auto shown = look_at_menu();
        CHECK(shown.has(L"Iniciar ditado") != one.lasting && shown.has(L"Carregar modelos") != one.lasting);
        press(start);
        CHECK(until([&] { return scene().mood == Mood::error && scene().card && scene().card->title == one.title; }) && silent());
        CHECK(scene().card->body.find(one.detail) != std::wstring::npos);
        // O motivo já aparece escrito, sem abrir a janela pequena.
        CHECK(until([] { return panes::find(L"Só o indicador", editor).has_value(); }) && !panes::find(L"Mostrar o texto", editor));
        // Tentar de novo não abre nada enquanto o motivo valer.
        ask(Command::retry);
        CHECK(caught_up() && silent() && device.attempts == attempts && created() == before);
        press(cancel);
        CHECK(resting() && panel(L"Geral") && until([&] { return panes::says(L"Este computador não serve para ditar") == one.lasting; }));
        if (!one.lasting) {
            // Com a memória de volta, a mesma abertura do programa dita.
            roomy = room;
            CHECK(speaks());
        }
        CHECK(app.close());
        return true;
    };
    for (const auto& one : cases) if (!run(one)) {
        std::fprintf(stderr, "caso: %ls\n", one.title);
        return done(false);
    }
    // Sem a pasta do motor, o motivo do computador vem antes. Não adianta mandar baixar.
    write_bytes(folder->file(Store::settings), third());
    machine.computer = [] { return Computer{true, false}; };
    const auto bare = [&] {
        Opened app;
        CHECK(until([] { return announced() == 1; }) && balloon().title == L"Falta uma placa NVIDIA" && panel(L"Geral"));
        CHECK(until([] { return panes::says(L"Este computador não serve para ditar"); }) && !panes::says(L"Falta o motor de fala") && silent() && announced() == 1 && app.close());
        return true;
    };
    return done(bare());
}

// O modo de revisão muda com o programa aberto, e a estrela nunca liga o modelo sozinha.
bool review() {
    const auto file = folder->file(Store::settings), star = folder->file(Store::look);
    const std::wstring said = L"Marque na terça, não, na quinta. Houveram problemas , viu.", ruled = L"Marque na quinta. Houve problemas, viu.";
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    const auto with = [](const char* mode) { return third({{"review", mode}, {"idleSeconds", "-1"}, {"engine", json(folder->root / L"motor")}, {"reviewer", json(folder->root / L"revisor")}}); };
    const auto ready = [] { return until([] { return shows(L"| Turbo |"); }) && resting(); };
    const auto text = [](const std::wstring& expected) { return until([&] { const auto now = scene(); return now.editable && now.text.starts_with(expected); }); };
    // Direto, e o revisor com pasta aceita não é chamado.
    write_bytes(file, with("\"direct\""));
    {
        Opened app;
        CHECK(ready() && dictate());
        press(pause);
        CHECK(paused() && text(said) && scene().marks.empty() && !scene().review && !created(review_exe));
        // Em Direto, a estrela não tem o que ligar. O modo é escolhido nos painéis.
        // O próximo auxiliar de fala abre logo depois da frase. Ele precisa estar contado antes da conferência de que nada abre.
        CHECK(until([] { return created(speech_exe) == 2; }));
        ask(Command::rules);
        CHECK(silent() && !scene().review && on_disk().review == Reviewing::direct && !fs::exists(star));
        CHECK(panel(speaking) && panes::press(L"Regras locais"));
        CHECK(until([] { return scene().review; }) && until([&] { return on_disk().review == Reviewing::rules && LookFile(star).current().review; }));
        press(cancel);
        CHECK(resting() && dictate());
        press(pause);
        CHECK(paused() && text(ruled) && scene().marks.size() == 2 && !created(review_exe) && app.close());
    }
    // Quem já usava a estrela, sem um modo escrito, continua com as regras, nunca com o modelo. O modo passa a ficar escrito.
    write_bytes(file, with("\"direct\""));
    {
        Opened app;
        CHECK(ready() && dictate());
        press(pause);
        CHECK(paused() && text(ruled) && scene().review && !created(review_exe) && app.close());
        CHECK(on_disk().review == Reviewing::rules);
    }
    // Com o modelo escolhido, a estrela suspende e religa.
    write_bytes(file, with("\"model\""));
    write_bytes(star, R"({"version":1,"theme":"dark","compact":false,"width":660,"height":0})");
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", ruled.c_str());
    std::optional<Opened> app(std::in_place);
    CHECK(ready() && dictate());
    press(pause);
    CHECK(paused() && text(said) && !created(review_exe));
    ask(Command::rules);
    CHECK(until([] { return scene().review; }) && until([] { return on_disk().reviewer.seal.size() == 64; }));
    press(cancel);
    CHECK(resting() && dictate());
    press(pause);
    CHECK(paused() && until([] { return created(review_exe) == 1; }) && text(ruled) && until([] { return scene().mood == Mood::paused; }) && !exited());
    CHECK(on_disk().review == Reviewing::model);
    press(cancel);
    CHECK(resting());
    // Desligar: o auxiliar parado sai logo, mesmo com o tempo ocioso em nunca. A escolha continua guardada.
    CHECK(dictate());
    ask(Command::rules);
    CHECK(until([] { return !scene().review; }));
    press(pause);
    CHECK(paused() && text(said) && scene().marks.empty() && until(exited) && created(review_exe) == 1);
    press(cancel);
    CHECK(resting() && on_disk().review == Reviewing::model);
    // Desligar no meio de uma revisão: ela para, o texto direto fica, e nada chega depois.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", L"slow_load");
    CHECK(dictate());
    ask(Command::rules);
    CHECK(until([] { return scene().review; }));
    press(pause);
    CHECK(until([] { return scene().mood == Mood::reviewing && created(review_exe) == 2; }) && !exited());
    const auto shown = scene().text;
    ask(Command::rules);
    CHECK(until([] { return !scene().review && scene().mood == Mood::paused; }, 3000) && scene().text == shown && paused() && until(exited));
    CHECK(silent() && scene().text == shown && scene().hint != L"A revisão falhou. Vale o texto direto");
    press(cancel);
    CHECK(resting() && app->close());
    app.reset();
    // Trocado com o programa fechado, porque aberto ele segura os arquivos. O texto direto continua, com o motivo.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", nullptr);
    const auto model = folder->root / L"revisor" / L"revisor.gguf";
    write_bytes(model, std::string(63, 'x') + "y");
    touch(model);
    Opened later;
    CHECK(ready() && dictate());
    if (!scene().review) ask(Command::rules);
    CHECK(until([] { return scene().review; }));
    press(pause);
    CHECK(paused(L"| Pausa — revisor não encontrado |") && text(ruled) && created(review_exe) == 2 && later.close());
    return true;
}

// Um argumento vence a preferência só naquela execução.
bool arguments() {
    const auto kind = [](std::vector<std::wstring> all) { return read_request(all).kind; };
    CHECK(kind({}) == Kind::local && kind({L"--self-test"}) == Kind::self_test && kind({L"--shortcut-test"}) == Kind::shortcuts && kind({L"--capture-test"}) == Kind::capture &&
        kind({L"--erase-data"}) == Kind::erase && kind({L"--erase-own-data"}) == Kind::erase_own);
    for (const auto& all : std::vector<std::vector<std::wstring>>{{L""}, {L"--local"}, {L"--local", L"pasta"}, {L"--local", L"C:pasta"}, {L"--local", L"\\pasta"}, {L"--local", L"C:\\a", L"sobra"}, {L"--local", L"C:\\a", L"--review"},
            {L"--local", L"C:\\a", L"--review", L"b"}, {L"--local", L"a", L"--review", L"C:\\b"}, {L"--review", L"C:\\b"}, {L"--self-test", L"C:\\a"}, {L"--capture-test", L"--local"}, {L"--Local", L"C:\\a"}, {L"--erase-data", L"C:\\a"}, {L"--local", L"--erase-data"}, {L"--Erase-data"}, {L"--local", L"C:\\a", L"--review", L"C:\\b", L"c"}})
        CHECK(kind(all) == Kind::refused);
    const auto one = read_request(std::vector<std::wstring>{L"--local", L"C:\\a"}), two = read_request(std::vector<std::wstring>{L"--local", L"C:\\a", L"--review", L"C:\\b"});
    CHECK(one.kind == Kind::local && one.engine == L"C:\\a" && one.reviewer.empty() && two.kind == Kind::local && two.engine == L"C:\\a" && two.reviewer == L"C:\\b");
    // Os modos de teste não têm motor real, janela nem arquivo.
    for (const auto mode : {Kind::shortcuts, Kind::capture}) {
        const auto shell = make_shell({mode}, folder->profile, {}, machine);
        CHECK(shell.mode == Mode::test && shell.speech.model.empty() && !shell.engine && !shell.reviewer && shell.look.empty() && shell.profiles.empty() && (shell.source != nullptr) == (mode == Kind::capture));
    }
    // O programa de verdade, só onde ele sai sozinho antes de ler qualquer arquivo.
    for (const auto& [line, expected] : {std::pair{L"--self-test", 0u}, std::pair{L"--local pasta", 2u}, std::pair{L"--outro", 2u}}) {
        const auto program = Folder::beside(L"enuncy.exe");
        auto command = L"\"" + program.wstring() + L"\" " + line;
        STARTUPINFOW info{sizeof info};
        PROCESS_INFORMATION child{};
        CHECK(CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &child));
        DWORD code = 99;
        if (WaitForSingleObject(child.hProcess, 10000) == WAIT_OBJECT_0) GetExitCodeProcess(child.hProcess, &code);
        else TerminateProcess(child.hProcess, 1);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        CHECK(code == expected);
    }
    // As pastas guardadas não servem, e as pedidas servem. O revisor pedido trabalha mesmo com a estrela desligada.
    const auto file = folder->file(Store::settings);
    write_bytes(file, third({{"engine", "\"C:/guardada\""}, {"reviewer", "\"C:/guardado\""}}));
    const auto before = on_disk();
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    {
        Opened app({Kind::local, folder->root / L"motor", folder->root / L"revisor"});
        CHECK(!app.shell().engine && !app.shell().reviewer && app.shell().insist && resting() && shows(L"| Turbo |") && !announced());
        CHECK(dictate());
        press(pause);
        CHECK(paused() && until([] { return created(review_exe) == 1; }) && !scene().review);
        press(cancel);
        // Uma preferência mudada nesta execução é gravada sem levar as pastas do argumento.
        CHECK(resting());
        CHECK(panel(speaking));
        CHECK(flip(glimpse));
        CHECK(until([] { return !on_disk().preview; }));
        CHECK(app.close());
    }
    auto expected = before;
    expected.preview = false;
    expected.power = Power::custom;
    CHECK(on_disk() == expected);
    // Só o motor pedido: o revisor segue o modo guardado.
    {
        Opened app({Kind::local, folder->root / L"motor"});
        CHECK(!app.shell().engine && app.shell().reviewer && !app.shell().insist && resting() && dictate());
        press(pause);
        CHECK(paused() && created(review_exe) == 1 && app.close());
    }
    CHECK(on_disk() == expected);
    // Sem o argumento, volta a valer a pasta guardada.
    Opened app;
    CHECK(until([] { return announced() == 1; }) && balloon().title == L"Motor de fala recusado" && app.close());
    return true;
}

// Iniciar com Windows, no modo local.
bool starting() {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const auto command = L"\""s + self + L"\"";
    // Mesmo aberto por argumento, só o executável é registrado.
    for (const auto& request : {Request{Kind::local}, Request{Kind::local, folder->root / L"motor"}}) {
        {
            Opened app(request);
            CHECK(resting() && panel(L"Geral") && panes::enabled(starting_up) && !panes::on(starting_up) && folder->registered().empty());
            CHECK(flip(starting_up) && until([&] { return folder->registered() == command; }) && panes::on(starting_up) && app.close());
        }
        CHECK(on_disk().startup);
        Opened app(request);
        CHECK(resting() && panel(L"Geral") && panes::on(starting_up));
        CHECK(flip(starting_up) && until([] { return folder->registered().empty(); }) && app.close());
        CHECK(!on_disk().startup);
    }
    // Um registro que não é deste programa não é trocado, e o painel volta a dizer a verdade.
    const auto other = L"\"C:\\Outro\\enuncy.exe\" --x"s;
    RegSetValueExW(folder->key, L"Enuncy", 0, REG_SZ, reinterpret_cast<const BYTE*>(other.c_str()), static_cast<DWORD>((other.size() + 1) * sizeof(wchar_t)));
    {
        Opened app;
        CHECK(resting() && panel(L"Geral") && panes::press(starting_up) && until([] { return panes::says(unsaved) && !panes::on(starting_up); }));
        CHECK(folder->registered() == other && look_at_menu().has(unsaved));
        // As outras preferências continuam sendo gravadas.
        CHECK(panel(speaking) && flip(pausing) && until([] { return on_disk().require_pause; }) && until([] { return !panes::says(unsaved); }) && !look_at_menu().has(unsaved) && app.close());
    }
    CHECK(folder->registered() == other && !on_disk().startup);
    // Um modo de teste não registra nada.
    Opened app({Kind::shortcuts});
    CHECK(look_at_menu().grayed(startup) && app.close());
    return true;
}

// O instalador pergunta se pode trocar o programa. Um texto, um rascunho ou uma página aberta fica, e sem nada disso ele fecha.
bool leave_when_asked() {
    write_bytes(folder->file(Store::settings), third({{"engine", json(folder->root / L"motor")}}));
    const auto message = RegisterWindowMessageW(leave_message);
    const auto ask_leave = [&](WPARAM go) {
        DWORD_PTR answer = 0;
        return SendMessageTimeoutW(tray, message, go, 0, SMTO_ABORTIFHUNG, 10000, &answer) ? static_cast<Leave>(answer) : Leave{};
    };
    Opened app;
    CHECK(until([] { return shows(L"| Turbo |"); }) && resting() && ask_leave(0) == Leave::leaving);
    // Perguntar não fecha.
    CHECK(resting() && dictate() && ask_leave(1) == Leave::staying);
    press(pause);
    CHECK(paused());
    const auto text = scene().text;
    CHECK(!text.empty() && ask_leave(1) == Leave::staying && ask_leave(1) == Leave::staying && scene().text == text && scene().mood == Mood::paused);
    // O texto vira rascunho, e um ditado vazio toma o lugar dele. Cancelado, sobra só o rascunho.
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::add), scene().generation);
    CHECK(until([] { return scene().drafts.size() == 2; }) && ask_leave(1) == Leave::staying && scene().drafts.size() == 2);
    press(cancel);
    CHECK(caught_up() && ask_leave(1) == Leave::staying);
    for (int tries = 0; tries < 4 && !shows(L"| Repouso |"); ++tries) { press(cancel); CHECK(caught_up()); }
    CHECK(resting() && panel(L"Geral") && ask_leave(1) == Leave::staying && panes::window());
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    CHECK(until([] { return !panes::window() || !IsWindowVisible(panes::window()); }) && ask_leave(1) == Leave::leaving);
    CHECK(until([] { return !IsWindow(tray); }) && app.close());
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 5 && argv[1] == L"doomed"sv) return doomed(argv[2], argv[3], _wtoi(argv[4]));
    // Em uma tela dividida com outros testes, o Windows fecha o menu da bandeja quando outro programa pega a frente, e a escolha se perde.
    if (argc == 2) return aside(L"\""s + argv[1] + L"\"");
    if (argc != 3 || argv[1] != L"run"sv) return 1;
    Folder made;
    folder = &made;
    const std::map<std::wstring_view, bool (*)()> all{{L"upgrade", upgrade}, {L"foreign", foreign}, {L"local", local}, {L"crash", crash}, {L"open", open},
        {L"folder", folders}, {L"review", review}, {L"arguments", arguments}, {L"startup", starting}, {L"installed", installed}, {L"swapped", swapped}, {L"leave", leave_when_asked}, {L"unfit", unfit}};
    const auto found = all.find(argv[2]);
    const bool passed = found != all.end() && found->second();
    const bool clean = until(exited);
    if (!clean) std::fprintf(stderr, "saída com processo\n");
    for (const auto child : children) CloseHandle(child);
    children.clear();
    return !passed || !clean;
}
