// A janela que abre pequena e se abre ao pausar, de G6B, para looks.cpp. Microfone e motor falsos.
namespace little {
// O estilo antigo do arquivo, sem a escolha nova, e o novo com ela.
std::string kept_as(bool compact, bool as_left = false) {
    return std::format(R"({{"version":1,"theme":"system","compact":{},"width":660,"height":0{}}})", compact, as_left ? R"(,"openAsLeft":true)" : "");
}
std::string look_bytes() { return read_bytes(folder->file(Store::look)); }
RECT frame_now() { RECT r{}; GetWindowRect(::editor, &r); return r; }
bool in_view() { return ::editor && IsWindowVisible(::editor); }
// O nome do botão muda junto com o tamanho, antes de a janela terminar de se mover.
bool tiny() { return panes::find(L"Mostrar o texto", ::editor).has_value(); }
bool grown() { return panes::find(L"Só o indicador", ::editor).has_value(); }
bool settled(bool tiny_one) {
    const auto wanted = tiny_one ? tiny : grown;
    if (!until([&] { return in_view() && wanted(); })) { std::printf("esperada a janela %s\n", tiny_one ? "pequena" : "grande"); return false; }
    return true;
}
// A pequena tem 56 de altura no fim. Acima disso, a janela está se abrindo.
LONG tall() { const auto r = frame_now(); return (r.bottom - r.top) * 96 / static_cast<LONG>((std::max)(GetDpiForWindow(::editor), 1u)); }

// Olha a janela sem parar, para nenhuma mudança passar despercebida, nem por um quadro.
class Watching {
public:
    // Quantas vezes ela passou da altura da pequena, e a maior altura vista.
    std::atomic<LONG> most = 0;
    std::atomic<int> looks = 0;
private:
    std::jthread thread_{[this](std::stop_token stop) {
        while (!stop.stop_requested()) {
            if (in_view()) { ++looks; const auto now = tall(); if (now > most) most = now; }
            Sleep(1);
        }
    }};
};

bool ready_to_talk(const std::string& look, std::map<std::string, std::string> chosen = {}) {
    write_bytes(folder->file(Store::settings), with(std::move(chosen)));
    if (look.empty()) fs::remove(folder->file(Store::look));
    else write_bytes(folder->file(Store::look), look);
    choose_copy();
    return true;
}
bool deliver() { press(confirm); return resting() && until([] { return !in_view(); }); }

// Todo ditado novo abre pequeno: depois de fechar grande, de reiniciar e com um arquivo antigo.
bool start() {
    adjust = {};
    const Place place;
    facing = place.window;
    for (const auto& look : {std::string(), kept_as(false), kept_as(true)}) {
        CHECK(ready_to_talk(look));
        for (int opening = 0; opening < 2; ++opening) {
            Opened app;
            CHECK(ready());
            for (int i = 0; i < 2; ++i) {
                // Antes de o microfone abrir, ela já é a pequena.
                device.hold_open = true;
                press(::start);
                CHECK(until([] { return scene().mood == Mood::opening && in_view(); }) && tiny());
                device.hold_open = false;
                device.feed(40, {0.5f});
                CHECK(until([] { return device.drained() && scene().mood == Mood::recording; }) && tiny());
                press(pause);
                CHECK(paused() && texted() && settled(false) && chosen() && deliver());
            }
            // Sem esperar: a grande ainda conta como terminou o anterior, e o novo já é pequeno.
            CHECK(dictate());
            press(pause);
            CHECK(paused() && texted() && settled(false) && chosen());
            Sleep(600);
            press(confirm);
            CHECK(resting());
            BOOL moves = FALSE;
            SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0);
            const bool still_there = in_view();
            press(::start);
            CHECK(until([] { return scene().mood == Mood::opening || scene().mood == Mood::recording; }) && settled(true));
            // Com animações, o caso precisa ter acontecido mesmo.
            CHECK(still_there || !moves);
            device.feed(40, {0.5f});
            CHECK(until([] { return device.drained() && scene().mood == Mood::recording; }) && tiny());
            press(pause);
            CHECK(paused() && texted() && settled(false) && chosen() && deliver() && app.close());
        }
    }
    return true;
}

// Cada forma de pausar abre a janela, ainda com o microfone fechando. Mouse 5 durante a fala nunca mostra a grande.
bool pausing_ways() {
    adjust = {};
    const Place place;
    facing = place.window;
    for (const bool button : {false, true}) {
        CHECK(ready_to_talk({}));
        Opened app;
        CHECK(ready() && dictate() && settled(true));
        device.hold_close = true;
        if (button) CHECK(panes::press(L"Pausar", ::editor)); else press(pause);
        CHECK(settled(false) && !device.closed() && scene().mood == Mood::transcribing && scene().text.empty());
        device.hold_close = false;
        CHECK(paused() && texted() && grown() && chosen() && deliver() && app.close());
    }
    // Soltar a tecla em segurar para falar.
    {
        CHECK(ready_to_talk({}, {{"starting", "\"hold\""}}));
        Opened app;
        CHECK(ready());
        down_key = VK_XBUTTON1;
        CHECK(dictate() && settled(true));
        Sleep(400);
        CHECK(tiny());
        down_key = 0;
        // Com o botão do mouse, a subida chega pelo gancho.
        PostMessageW(tray, WM_APP + 8, VK_XBUTTON1, 0);
        CHECK(settled(false) && paused() && texted() && deliver() && app.close());
    }
    // Direto, com o microfone demorando a fechar e a transcrição presa por 1 s.
    const auto gate = L"Local\\Enuncy.Small." + std::to_wstring(GetCurrentProcessId());
    const auto held = CreateEventW(nullptr, TRUE, FALSE, gate.c_str());
    SetEnvironmentVariableW(L"ENUNCY_GATE", gate.c_str());
    const bool good = [&] {
        CHECK(ready_to_talk({}));
        Opened app;
        CHECK(ready());
        for (int i = 0; i < 3; ++i) {
            ResetEvent(held);
            Watching eye;
            CHECK(dictate() && settled(true));
            device.hold_close = true;
            press(confirm);
            Sleep(400);
            CHECK(!device.closed() && tiny());
            device.hold_close = false;
            CHECK(until([] { return device.closed(); }));
            Sleep(1000);
            CHECK(in_view() && tiny());
            SetEvent(held);
            CHECK(resting() && copied.find(L"ação ") != copied.npos);
            Sleep(900);
            if (eye.most > 60 || eye.looks < 100) { std::printf("altura %ld em %d leituras\n", eye.most.load(), eye.looks.load()); return false; }
            copied.clear();
        }
        return app.close();
    }();
    SetEnvironmentVariableW(L"ENUNCY_GATE", nullptr);
    CloseHandle(held);
    CHECK(good);
    // Exigindo pausa, Mouse 5 não faz nada durante a fala.
    CHECK(ready_to_talk({}, {{"requirePause", "true"}}));
    Opened app;
    CHECK(ready() && dictate() && settled(true));
    press(confirm);
    Sleep(400);
    CHECK(!device.closed() && scene().mood == Mood::recording && tiny());
    press(pause);
    CHECK(paused() && settled(false) && texted() && deliver());
    return app.close();
}

bool rules() {
    adjust = {};
    const Place place;
    facing = place.window;
    CHECK(ready_to_talk({}));
    Opened app;
    CHECK(ready());
    // Retomar continua na grande.
    CHECK(dictate() && settled(true));
    press(pause);
    CHECK(paused() && settled(false) && dictate(pause) && grown());
    press(pause);
    CHECK(paused() && texted() && grown() && chosen() && deliver());
    // Encolhida à mão, ela fica assim até aquele ditado terminar.
    CHECK(dictate());
    press(pause);
    CHECK(paused() && texted() && settled(false) && panes::press(L"Só o indicador", ::editor) && settled(true));
    CHECK(dictate(pause) && tiny());
    press(pause);
    CHECK(paused() && texted());
    Sleep(300);
    CHECK(tiny() && chosen() && deliver());
    CHECK(dictate() && settled(true));
    press(pause);
    CHECK(paused() && texted() && settled(false));
    // Aberta à mão durante a fala, continua grande.
    CHECK(chosen() && deliver() && dictate() && settled(true) && panes::press(L"Mostrar o texto", ::editor) && settled(false));
    press(cancel);
    CHECK(resting());
    // Reabrir vai direto para a grande.
    CHECK(choose(L'b') && until([] { return scene().editable; }) && settled(false));
    press(cancel);
    CHECK(resting());
    // O microfone que não abre deixa a pequena com o triângulo, que abre o aviso.
    device.refusal = CaptureError::denied;
    press(::start);
    CHECK(until([] { return scene().mood == Mood::error; }));
    device.refusal = CaptureError::none;
    Sleep(300);
    CHECK(settled(true) && scene().card);
    CHECK(panes::press(L"Mostrar o texto", ::editor) && settled(false));
    press(cancel);
    CHECK(resting());
    return app.close();
}

// ---------- o limite de dez minutos ----------

// O balão da janela pequena, com o texto dele.
HWND minute_bubble() {
    HWND found = nullptr;
    EnumThreadWindows(GetWindowThreadProcessId(::editor, nullptr), [](HWND w, LPARAM to) -> BOOL {
        wchar_t title[128]{};
        GetWindowTextW(w, title, 128);
        if (IsWindowVisible(w) && std::wstring_view(title).starts_with(L"Falta 1 minuto")) { *reinterpret_cast<HWND*>(to) = w; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
// O cartão não tem botão nem elemento próprio: ele aumenta a janela, e a frase vai para o leitor de tela.
int without_card = 0;
int height() { RECT r{}; GetWindowRect(::editor, &r); return static_cast<int>(r.bottom - r.top); }
bool minute_card() { return grown() && height() >= without_card + 60; }
// As amostras que o motor recebeu, somadas de todos os trechos à vista.
std::uint64_t samples_shown() {
    std::uint64_t all = 0;
    const auto text = scene().text;
    for (std::size_t at = 0; (at = text.find(L"ação ", at)) != text.npos;) all += std::wcstoull(text.c_str() + (at += 5), nullptr, 10);
    return all;
}
// Segura a thread da janela, para dois acontecimentos chegarem a ela na mesma volta.
std::atomic<bool> holding = false, held_up = false, limited_leaving = false;
LRESULT CALLBACK hold_up(int code, WPARAM w, LPARAM l) {
    if (code >= 0 && holding) {
        held_up = true;
        while (holding) Sleep(1);
        held_up = false;
    }
    return CallNextHookEx(nullptr, code, w, l);
}
// Mouse 5 chega antes de a janela ver os últimos quadros, que passam do limite.
bool limit_while_leaving() {
    adjust = [](Shell& shell) {
        shell.sound = listen_to;
        shell.staged = [](Scene& now) {
            if (now.limited && now.leaving) limited_leaving = true;
            std::lock_guard lock(text_mutex);
            staged = now;
        };
    };
    CHECK(ready_to_talk({}, {{"preview", "false"}}));
    Opened app;
    CHECK(ready());
    device.flowing = false;
    copied.clear();
    press(::start);
    device.feed(59900, {.5f});
    CHECK(until([] { return device.drained() && scene().seconds >= 598; }, 60000) && settled(true));
    Watching eye;
    const auto hook = SetWindowsHookExW(WH_GETMESSAGE, hold_up, nullptr, GetWindowThreadProcessId(tray, nullptr));
    CHECK(hook);
    holding = true;
    PostMessageW(tray, WM_NULL, 0, 0);
    const bool stopped = until([] { return held_up.load(); });
    device.feed(300, {.5f});
    const bool fed = until([] { return device.drained(); });
    press(confirm);
    limited_leaving = false;
    holding = false;
    const bool done = resting();
    UnhookWindowsHookEx(hook);
    if (!stopped || !fed || !done || !limited_leaving || copied.find(L"9600000") == copied.npos) { std::printf("presa %d, lida %d, fim %d, limite saindo %d, texto %ls\n", stopped, fed, done, limited_leaving.load(), copied.c_str()); return false; }
    Sleep(900);
    if (eye.most > 60 || eye.looks < 20) { std::printf("altura %ld em %d leituras\n", eye.most.load(), eye.looks.load()); return false; }
    return app.close();
}
bool limit() {
    adjust = [](Shell& shell) { shell.sound = listen_to; };
    const Place place;
    facing = place.window;
    {
        CHECK(ready_to_talk({}, {{"preview", "false"}}));
        sounding({true, true, true, true});
        for (const bool large : {false, true}) {
            Opened app;
            CHECK(ready());
            silence();
            device.flowing = false;
            press(::start);
            // Um décimo a mais, porque o conversor guarda as últimas amostras.
            device.feed(10, {.5f});
            CHECK(speak(539) && until([] { return scene().seconds == 539; }));
            if (large) CHECK(panes::press(L"Mostrar o texto", ::editor) && settled(false));
            Sleep(600);
            without_card = height();
            CHECK(!scene().soon && !minute_bubble() && !minute_card() && order() == "p");
            CHECK(speak(1) && until([] { return scene().soon; }) && hears("p1"));
            if (large) CHECK(until(minute_card) && !minute_bubble());
            else {
                CHECK(until([] { return minute_bubble() != nullptr; }));
                Sleep(700);
                RECT mine{}, note{};
                GetWindowRect(::editor, &mine), GetWindowRect(minute_bubble(), &note);
                CHECK(note.right - note.left - 28 == mine.right - mine.left && note.left + 14 == mine.left && note.top + 14 == mine.bottom + 12 && tiny());
            }
            // Mais fala não repete, e pausar tira o aviso.
            CHECK(speak(5) && hears("p1") && scene().soon);
            press(pause);
            CHECK(paused() && settled(false) && texted() && until([] { return !minute_bubble() && !scene().soon; }) && hears("p1z") && samples_shown() == 5451ull * 1600);
            // Retomar recomeça a conta.
            press(pause);
            CHECK(until([] { return scene().mood == Mood::recording; }) && speak(20) && settled(false) && !scene().soon);
            Sleep(500);
            without_card = height();
            CHECK(speak(521) && until([] { return scene().soon; }) && hears("p1zp1") && until(minute_card));
            press(cancel);
            CHECK(resting() && until([] { return !minute_bubble(); }) && app.close());
        }
    }
    // Aos dez, a janela sempre abre: pequena, encolhida à mão e com a escolha de deixar como ficou.
    for (int way = 0; way < 3; ++way) {
        CHECK(ready_to_talk({}, {{"preview", "false"}}));
        Look look;
        look.sounds = true, look.groups.fill(true), look.compact = look.as_left = way == 2;
        LookFile(folder->file(Store::look)).save(look);
        Opened app;
        CHECK(ready() && dictate() && settled(true));
        std::uint64_t before = 0;
        if (way == 1) {
            press(pause);
            CHECK(paused() && texted() && settled(false) && panes::press(L"Só o indicador", ::editor) && settled(true));
            before = samples_shown();
            CHECK(dictate(pause) && tiny());
        }
        silence();
        device.feed(60000, {.5f});
        CHECK(until([] { return device.closed(); }, 60000) && settled(false));
        CHECK(until([] { return scene().mood == Mood::paused && scene().card; }, 60000) && scene().card->title == L"A gravação parou" && scene().card->command == Command::noted);
        // A fala inteira, até o último décimo.
        if (samples_shown() != before + 9600000) { std::printf("%llu amostras, com %llu de antes\n", samples_shown(), before); return false; }
        const auto rung = order();
        CHECK(until([] { return order().ends_with('x'); }) && rung.find('z') == rung.npos);
        const auto text = scene().text;
        CHECK(panes::press(L"Entendi", ::editor) && until([] { return !scene().card; }) && scene().text == text && grown());
        CHECK(chosen() && deliver() && app.close());
        { std::lock_guard lock(device.mutex); device.packets.clear(); }
    }
    return limit_while_leaving();
}

// ---------- a escolha ----------

bool keep() {
    adjust = {};
    const Place place;
    facing = place.window;
    // Do jeito que ficou, nos dois tamanhos.
    for (const bool compact : {true, false}) {
        CHECK(ready_to_talk(kept_as(compact, true)));
        const auto bytes = look_bytes();
        Opened app;
        CHECK(ready());
        for (int i = 0; i < 2; ++i) {
            CHECK(dictate() && settled(compact));
            press(pause);
            CHECK(paused() && texted());
            Sleep(300);
            CHECK((compact ? tiny() : grown()) && chosen() && deliver());
        }
        CHECK(app.close() && look_bytes() == bytes);
    }
    // Abrir sozinha não grava nada.
    CHECK(ready_to_talk(kept_as(true)));
    {
        const auto bytes = look_bytes();
        Opened app;
        CHECK(ready());
        for (int i = 0; i < 5; ++i) {
            CHECK(dictate() && settled(true));
            press(pause);
            CHECK(paused() && settled(false) && texted() && chosen() && deliver());
        }
        CHECK(look_bytes() == bytes);
        // A escolha na página vale na hora e fica depois de fechar.
        CHECK(panel(visuals) && panes::on(L"Pequena, e abre ao pausar") && panes::press(L"Do jeito que ficou") && until([] { return looked().as_left; }) && panes::on(L"Do jeito que ficou"));
        CHECK(app.close());
    }
    Opened app;
    CHECK(ready() && looked().as_left && dictate() && settled(true));
    press(pause);
    CHECK(paused() && texted());
    Sleep(300);
    CHECK(tiny() && chosen() && deliver());
    CHECK(panel(visuals) && panes::press(L"Pequena, e abre ao pausar") && until([] { return !looked().as_left; }) && look_bytes().find("openAsLeft") == std::string::npos);
    return app.close();
}

// ---------- microfone, entrega e foco ----------

// Vinte voltas sem espera entre os comandos. Uma abertura e um fechamento por trecho, e toda a fala no texto.
bool microphone() {
    adjust = {};
    const Place place;
    facing = place.window;
    CHECK(ready_to_talk({}, {{"preview", "false"}}));
    Opened app;
    CHECK(ready());
    const int opens = device.opens;
    std::uint64_t said = 0;
    for (int i = 0; i < 20; ++i) {
        device.feed(30 + i, {.5f});
        said += (30 + i) * 160ull;
        press(i ? pause : ::start);
        CHECK(until([&] { return device.opens == opens + i + 1 && device.drained(); }) && until([] { return scene().mood == Mood::recording; }));
        // Trocar de tamanho no meio da fala e no meio do movimento.
        panes::press(grown() ? L"Só o indicador" : L"Mostrar o texto", ::editor);
        const auto asked = GetTickCount64();
        press(pause);
        CHECK(until([] { return device.closed(); }, 2000));
        if (GetTickCount64() - asked > 1000) { std::printf("microfone fechou em %llu ms\n", GetTickCount64() - asked); return false; }
        panes::press(grown() ? L"Só o indicador" : L"Mostrar o texto", ::editor);
        CHECK(until([] { return scene().mood == Mood::transcribing || scene().mood == Mood::paused; }));
        CHECK(until([&] { return scene().mood == Mood::paused && samples_shown() == said; }));
    }
    CHECK(device.opens == opens + 20 && device.closed() && !device.violations && chosen() && deliver());
    return app.close();
}

// Durante a abertura da janela: Mouse 5, Esc e dez letras, em cada ponto do caminho.
bool deliveries() {
    adjust = {};
    const Place place;
    facing = place.window;
    CHECK(ready_to_talk({}));
    Opened app;
    CHECK(ready());
    for (int wait = 0; wait <= 600; wait += 50) for (const char way : {'5', 'e', 'd'}) {
        copied.clear();
        CHECK(dictate());
        const auto heard_all = 100 * 160ull;
        press(pause);
        CHECK(settled(false));
        Sleep(wait);
        if (way == 'e') {
            press(cancel);
            CHECK(resting());
            Sleep(250);
            CHECK(copied.empty() && !in_view());
            continue;
        }
        if (way == 'd') {
            CHECK(until([] { return scene().editable; }));
            for (const auto c : L"abcdefghij"sv) PostMessageW(::editor, WM_CHAR, c, 1);
        }
        CHECK(until([] { return scene().mood == Mood::paused && scene().aim.checked; }));
        if (way == 'd') CHECK(until([] { return scene().text.find(L"abcdefghij") != std::wstring::npos; }));
        CHECK(samples_shown() == heard_all);
        auto text = scene().text;
        // O espaço do fim não vai junto.
        while (text.ends_with(L' ')) text.pop_back();
        press(confirm);
        CHECK(resting() && copied == text);
    }
    return app.close();
}

// Abrir não toma o foco, e o leitor de tela já recebe o estado novo.
bool focus() {
    adjust = {};
    const Place place;
    facing = place.window;
    CHECK(ready_to_talk({}));
    Opened app;
    CHECK(ready());
    for (int i = 0; i < 3; ++i) {
        CHECK(dictate());
        raised = nullptr;
        press(pause);
        CHECK(settled(false) && facing == place.window && !raised && panes::find(L"Retomar", ::editor));
        CHECK(paused() && texted() && GetForegroundWindow() != ::editor && !raised && facing == place.window);
        CHECK(chosen() && deliver());
    }
    return app.close();
}
} // namespace little

// ---------- o movimento da janela ----------

namespace move {
struct Stage {
    EditorWindow window;
    bool ready;
    explicit Stage(decltype(&windows_motion) windows = moving, bool still = false) {
        Look look;
        look.still = still, look.as_left = true;
        ready = window.create(look, {false, 96, GetForegroundWindow, SetForegroundWindow, windows});
    }
    bool open(const Scene& scene) { return window.show(scene); }
    // O botão de tamanho, como a pessoa o aperta.
    void swap() {
        const auto& box = window.pose().expand;
        const auto at = MAKELPARAM(static_cast<int>(box.x + box.w / 2), static_cast<int>(box.y + box.h / 2));
        SendMessageW(window.window(), WM_LBUTTONDOWN, MK_LBUTTON, at);
        SendMessageW(window.window(), WM_LBUTTONUP, 0, at);
    }
};
std::array<float, 18> numbers_of(const Pose& p) {
    std::array<float, 18> all{p.width, p.height};
    int i = 2;
    for (const auto* box : {&p.wave, &p.main, &p.confirm, &p.expand}) for (const float v : {box->x, box->y, box->w, box->h}) all[i++] = v;
    return all;
}
bool between_ends(const Stage& stage, const Pose& from, const Pose& to) {
    auto latest = numbers_of(from);
    const auto end = numbers_of(to);
    for (int percent = 0; percent <= 100; ++percent) {
        const auto pose = stage.window.posed(.5 * percent / 100);
        CHECK(pose);
        const auto now = numbers_of(*pose);
        for (std::size_t i = 0; i < now.size(); ++i) {
            // Sempre na direção do destino, sem passar dele nem voltar.
            const float way = end[i] - latest[i], step = now[i] - latest[i];
            if (step * way < -.01f || std::abs(step) > std::abs(way) + .01f) { std::printf("%d%%, medida %zu: %.2f, depois %.2f, até %.2f\n", percent, i, latest[i], now[i], end[i]); return false; }
        }
        for (const auto* box : {&pose->wave, &pose->main, &pose->confirm, &pose->expand}) if (box->w > 0)
            CHECK(box->x >= -.01f && box->y >= -.01f && box->x + box->w <= pose->width + .01f && box->y + box->h <= pose->height + .01f);
        latest = now;
    }
    CHECK(latest == end);
    return true;
}
bool window() {
    for (const auto* name : {L"pausa", L"longo", L"rec"}) {
        Stage stage;
        CHECK(stage.ready && stage.open(sample(name)));
        pump(900);
        for (int i = 0; i < 2; ++i) {
            const auto from = stage.window.pose();
            stage.swap();
            pump(1);
            const auto to = stage.window.posed(1);
            CHECK(to && between_ends(stage, from, *to) && stage.window.little() == !i);
            pump(900);
            CHECK(stage.window.pose() == *to);
        }
        // Interrompido, parte de onde está.
        for (const int ms : {60, 150, 260}) {
            stage.swap();
            pump(ms);
            const auto here = stage.window.pose();
            stage.swap();
            const auto begin = stage.window.posed(0);
            CHECK(begin && *begin == here);
            const auto goal = stage.window.posed(1);
            CHECK(goal && between_ends(stage, here, *goal));
            pump(900);
        }
    }
    return true;
}
// Sem animações, o primeiro quadro já é o final.
bool still() {
    for (const auto& [windows, off] : {std::pair{moving, true}, std::pair{motionless, false}, std::pair{motionless, true}}) {
        Stage stage(windows, off);
        CHECK(stage.ready && stage.open(sample(L"pausa")));
        for (int i = 0; i < 4; ++i) {
            stage.swap();
            const auto first = frame(stage.window);
            const auto pose = stage.window.pose();
            CHECK(!stage.window.posed(0) && stage.window.little() == !(i % 2));
            pump(300);
            const auto later = frame(stage.window);
            CHECK(EqualRect(&first, &later) && stage.window.pose() == pose);
        }
        stage.window.hide();
        CHECK(!IsWindowVisible(stage.window.window()) && stage.window.resting());
    }
    return true;
}
// Terminado o movimento, nenhum relógio, e nenhum quadro novo.
bool rest() {
    Stage stage;
    CHECK(stage.ready);
    const auto idle = [&](const char* what) {
        for (int i = 0; i < 1500 && !stage.window.resting(); i += 10) pump(10);
        const int painted = stage.window.painted, frames = stage.window.frames;
        pump(300);
        if (stage.window.resting() && stage.window.painted == painted && stage.window.frames == frames) return true;
        std::printf("%s: %d desenhos e %d quadros a mais\n", what, stage.window.painted - painted, stage.window.frames - frames);
        return false;
    };
    auto scene = sample(L"pausa");
    CHECK(stage.open(scene) && idle("abrir"));
    stage.swap();
    CHECK(idle("encolher"));
    stage.swap();
    CHECK(idle("crescer"));
    scene.review = !scene.review;
    CHECK(stage.open(scene) && idle("estrela"));
    scene.voice = !scene.voice;
    CHECK(stage.open(scene) && idle("chave de voz"));
    scene.card = Card{L"A gravação parou", L"O limite de dez minutos acabou. O que você falou está aqui.", L"Entendi", Command::noted};
    CHECK(stage.open(scene) && idle("cartão"));
    scene.card.reset();
    CHECK(stage.open(scene) && idle("sem cartão"));
    stage.window.hide();
    return idle("fechar");
}
} // namespace move
