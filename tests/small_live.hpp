// O roteiro de G6B na tela em uso: a janela que abre pequena, os movimentos dela e os avisos de tempo, nos dois monitores e nos dois temas.
// O motor, o microfone e o destino são os falsos. Só com a pessoa avisada e o PC livre. Depois ela experimenta, com os botões do mouse de verdade e, se estiver de fone, com os sons.
// Em outra área de trabalho, é o ensaio.
namespace live::moved {
using namespace ::learning;
using live::learning::facing_place;

// Uma voz de mentira, no ritmo de quem fala, enquanto o microfone falso está aberto.
class Voice {
public:
    std::atomic<int> fed = 0;
    // Adianta a gravação até este segundo do trecho.
    void jump(int second) { if (const int more = second * 100 - fed; !device.closed() && more > 0) device.feed(more, {.3f}), fed += more; }
private:
    std::jthread thread_{[this](std::stop_token stop) {
        int opens = device.opens;
        auto next = std::chrono::steady_clock::now();
        while (!stop.stop_requested()) {
            const auto now = std::chrono::steady_clock::now();
            if (device.closed()) {
                { std::lock_guard lock(device.mutex); device.packets.clear(); }
                next = now;
                Sleep(2);
                continue;
            }
            if (opens != device.opens) opens = device.opens, fed = 0, next = now;
            for (; next <= now; next += std::chrono::milliseconds(10)) {
                const double t = ++fed * .01;
                const double loud = .02 + .4 * std::pow(std::abs(std::sin(t * 5.1) * std::sin(t * 1.7 + 1)), 1.6);
                device.feed(1, {static_cast<float>(loud)});
            }
            Sleep(4);
        }
    }};
};

// Quadros da região da janela, no tempo pedido, contado do comando.
RECT region(const RECT& area) {
    const int dpi = GetDpiForWindow(::editor), wide = 400 * dpi / 96, middle = (area.left + area.right) / 2, top = area.top + 330 * dpi / 96;
    return {middle - wide, top - 20 * dpi / 96, middle + wide, (std::min)(static_cast<LONG>(top + 420 * dpi / 96), area.bottom)};
}
template<class Act>
void film_at(const RECT& r, const std::string& name, Act act, std::initializer_list<int> times) {
    std::vector<std::pair<int, Picture>> made;
    const auto from = GetTickCount64();
    act();
    for (const int at : times) {
        while (GetTickCount64() < from + at) Sleep(1);
        const int real = static_cast<int>(GetTickCount64() - from);
        made.emplace_back(real, shot(r));
    }
    for (std::size_t i = 0; i < made.size(); ++i) store(out, made[i].second, name + "-" + std::to_string(i));
    std::printf("%s:", name.c_str());
    for (const auto& [at, one] : made) std::printf(" %d", at);
    std::puts(" ms");
}
template<class Act>
void film(const RECT& area, const std::string& name, Act act, std::initializer_list<int> times = {30, 90, 160, 260, 400, 700}) { film_at(region(area), name, act, times); }
bool tiny() { return panes::find(L"Mostrar o texto", ::editor).has_value(); }
bool grown() { return panes::find(L"Só o indicador", ::editor).has_value(); }
bool talking() { return until([] { return scene().mood == Mood::recording && scene().seconds >= 1; }); }

void prepare(const RECT& area, bool light, bool audible, bool as_left = false) {
    begin({{"preview", "true"}, {"statistics", "true"}});
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"voice");
    SetEnvironmentVariableW(L"ENUNCY_SAID", L"Precisamos decidir o piso ainda esta semana. Nova linha. O eletricista já terminou os três pontos.");
    SetEnvironmentVariableW(L"ENUNCY_RUN_MS", L"250");
    Look look;
    look.theme = light ? Theme::light : Theme::dark;
    look.voice = true;
    look.as_left = as_left;
    look.sounds = audible, look.groups.fill(true);
    look.anchor = {(area.left + area.right) / 2, area.top + 330 * static_cast<int>(GetDpiForSystem()) / 96};
    LookFile(file(Store::look)).save(look);
    adjust = [audible](Shell& shell) {
        if (rehearsal) return;
        shell.foreground = GetForegroundWindow, shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState;
        if (!audible) return;
        // A parte da pessoa: os botões do mouse e as teclas dela, e o som de verdade.
        shell.sound = windows_sound;
        shell.mouse = true, shell.bind = RegisterHotKey, shell.release = UnregisterHotKey, shell.reachable = desk_reachable;
    };
}
bool over() { press(cancel); return resting(); }

bool tour(int screen, const RECT& area, HWND place, Voice& voice) {
    const auto tag = "-" + std::to_string(screen + 1);
    SetWindowPos(place, HWND_TOP, area.left + 40, area.top + 40, 560, 220, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    prepare(area, !screen, false);
    Opened app;
    CHECK(up() && facing_place(place));
    // Abrir, falar, pausar: a pequena se abre com o texto.
    film(area, "abre" + tag, [] { press(start); });
    CHECK(talking() && tiny());
    Sleep(400);
    film(area, "pausa" + tag, [] { press(pause); });
    CHECK(paused() && waiting_text() && grown() && !stopped());
    film(area, "encolhe" + tag, [] { panes::press(L"Só o indicador", ::editor); });
    film(area, "expande" + tag, [] { panes::press(L"Mostrar o texto", ::editor); });
    // Voltar a falar mantém a grande. Encolhida à mão, a nota do comando de voz sai embaixo dela.
    CHECK(facing_place(place));
    press(pause);
    CHECK(talking() && grown() && panes::press(L"Só o indicador", ::editor) && until(tiny));
    Sleep(600);
    film(area, "comando" + tag, [] { press(pause); }, {200, 450, 700, 1000, 1400});
    CHECK(paused() && waiting_text() && tiny());
    CHECK(facing_place(place));
    film(area, "entrega" + tag, [] { press(confirm); }, {40, 120, 250, 450, 800});
    CHECK(resting());
    Sleep(1500);
    // Mouse 5 direto: a grande nunca aparece.
    CHECK(facing_place(place));
    press(start);
    CHECK(talking() && tiny());
    film(area, "direto" + tag, [] { press(confirm); }, {40, 120, 250, 400, 600, 900, 1300});
    CHECK(resting() && !stopped());
    Sleep(1500);
    // Nove minutos, na pequena e, depois da pausa, na grande.
    CHECK(facing_place(place));
    press(start);
    CHECK(talking());
    voice.jump(537);
    CHECK(until([] { return scene().seconds >= 537; }, 60000) && !scene().soon && until([] { return scene().soon; }, 8000));
    film(area, "falta1" + tag, [] {}, {40, 160, 400, 900, 1600});
    film(area, "falta1-pausa" + tag, [] { press(pause); });
    CHECK(paused() && waiting_text() && grown() && facing_place(place));
    press(pause);
    CHECK(talking());
    voice.jump(537);
    CHECK(until([] { return scene().soon; }, 60000));
    film(area, "falta1-grande" + tag, [] {}, {40, 160, 400, 900});
    CHECK(over());
    // Dez minutos: a pequena se abre com o cartão.
    CHECK(facing_place(place));
    press(start);
    CHECK(talking());
    voice.jump(597);
    CHECK(until([] { return scene().limited; }, 60000));
    film(area, "limite" + tag, [] {}, {30, 160, 300, 600, 1200});
    CHECK(until([] { return scene().mood == Mood::paused && scene().card; }) && grown() && panes::press(L"Entendi", ::editor) && until([] { return !scene().card; }));
    CHECK(over() && app.close());
    return !stopped();
}

// Estatísticas e painéis, com números inventados: o ano que se abre e volta, as abas, as chaves, as listas e a página de sons.
bool rooms(int screen, const RECT& area, HWND place) {
    using namespace live::figured;
    const auto tag = "-" + std::to_string(screen + 1);
    const int day = local_moment().day;
    SetWindowPos(place, HWND_TOP, area.left + 40, area.top + 40, 560, 220, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    prepare(area, !screen, false);
    write_bytes(file(Store::statistics), encode_record(invented(Story::million, day)));
    Opened app;
    CHECK(up() && page(::counted) && shown(L"palavras hoje.") && sized(panes::window(), 960, area));
    const auto window = panes::window();
    const auto run = [&](const char* name, const std::wstring& button, std::initializer_list<int> times = {20, 80, 150, 250, 400, 700}) {
        if (stopped() || !until([&] { return there(button); }, 3000)) { std::printf("sem %s\n", narrow(button).c_str()); return false; }
        RECT r{};
        GetWindowRect(window, &r);
        InflateRect(&r, -8, -8);
        film_at(r, name + tag, [&] { panes::press(button); }, times);
        return true;
    };
    if (!rehearsal) SetCursorPos(area.right - 5, area.top + 5);
    CHECK(run("semana", week_tab) && run("total", total_tab));
    const auto year = std::to_wstring(date_of(day).year - 1), before = std::to_wstring(date_of(day).year - 2);
    CHECK(run("ano-abre", year) && run("ano-troca", before) && run("ano-volta", L"Todos os anos"));
    const auto prizes_button = [] { for (const auto& one : panes::all()) if (one.name.starts_with(L"Ver conquistas, ")) return one.name; return std::wstring{}; }();
    CHECK(!prizes_button.empty() && run("conquistas", prizes_button) && run("conquistas-volta", L"Voltar"));
    // Estreita, o ano também se abre até a largura toda.
    CHECK(sized(window, 520, area) && run("ano-estreito", year) && run("ano-estreito-volta", L"Todos os anos") && sized(window, 960, area));
    CHECK(run("pagina", visuals) && picture(window, "escolha" + tag) && run("escolha-troca", L"Do jeito que ficou") && run("escolha-volta", L"Pequena, e abre ao pausar"));
    CHECK(run("chave", L"Tocar sons") && run("tema", screen ? L"Claro" : L"Escuro") && run("tema-volta", screen ? L"Escuro" : L"Claro"));
    using live::prized::reach;
    CHECK(reach(L"Ouvir Falta 1 minuto para o limite") && picture(window, "sons" + tag) && reach(L"Ouvir Algo demorado terminou") && picture(window, "sons-fim" + tag));
    return closed() && app.close() && !stopped();
}

int play(const fs::path& where, bool rehearsing, bool only_you, bool all) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    POINT start_at{};
    GetCursorPos(&start_at);
    bool good = false;
    {
        Guide guide;
        ::learning::Place place(101, L"stage");
        Voice voice;
        const auto areas = screens();
        good = place.good;
        if (good && !only_you) {
            guide.say(L"TESTE SEM VOCÊ, por uns dois minutos, sem som.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
            good = [&] {
                for (int i = 0; i < static_cast<int>(areas.size()); ++i) CHECK(all ? rooms(i, areas[i], place.outside.window) : tour(i, areas[i], place.outside.window, voice));
                return true;
            }();
            if (!rehearsal) SetCursorPos(start_at.x, start_at.y);
        }
        if (good && (rehearsal || only_you)) {
            SetWindowPos(place.outside.window, HWND_TOP, areas[0].left + 40, areas[0].top + 40, 560, 220, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            prepare(areas[0], false, true);
            if (all) write_bytes(file(Store::statistics), encode_record(live::figured::invented(live::figured::Story::million, local_moment().day)));
            Opened app;
            good = up() && facing_place(place.outside.window);
            if (all) guide.say(L"AGORA É COM VOCÊ, de fone, por uns 5 minutos. Os números são inventados, e a fala é de mentira.\n1. Bandeja, Painéis, Estatísticas, Total: clique em um ano, troque de ano no meio e volte para Todos os anos.\n2. Faça o teste de digitação e tente colar nele.\n3. Em Dicionário, ponha uma palavra, apague e desfaça.\n4. Em Aparência e sons, ouça os seis sons novos e troque o tema.\n5. Dite com Ctrl+Mouse 4, pause com Mouse 4, insira com Mouse 5.\n\nEncerrar termina.");
            else guide.say(L"AGORA É COM VOCÊ, de fone, por uns 5 minutos. O microfone não abre, e a fala é de mentira. Clique antes no campo de teste.\n1. Ctrl+Mouse 4 começa. Mouse 4 pausa, e a janela se abre.\n2. Comece de novo e aperte Mouse 5 direto.\n3. Encolha e expanda pelo botão da janela.\n4. Gravando, F8 adianta para perto de 9 minutos. F8 de novo, para perto de 10.\n5. Bandeja, Painéis, Aparência e sons: a escolha nova.\n\nEncerrar termina.");
            guide.closable();
            if (!rehearsal) RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_F8);
            const auto end = GetTickCount64() + (rehearsal ? 2000 : 1500000);
            while (good && GetTickCount64() < end && !stopped() && !guide.ended()) {
                MSG message{};
                if (PeekMessageW(&message, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) voice.jump(voice.fed < 53700 ? 537 : 595);
                Sleep(15);
            }
            if (!rehearsal) UnregisterHotKey(nullptr, 1);
            if (!shows(L"| Repouso |")) press(cancel), resting();
            good = app.close() && good;
        }
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 3000);
    }
    adjust = {};
    for (const auto* name : {L"ENUNCY_SAID", L"ENUNCY_RUN_MS"}) SetEnvironmentVariableW(name, nullptr);
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}
} // namespace live::moved
