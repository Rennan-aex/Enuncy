// O roteiro de G4 na tela em uso: a página Estatísticas com números inventados de um dia, de meses e de um milhão de palavras, nos dois monitores.
// O motor, o microfone e o destino são os falsos, sem som. Só com a pessoa avisada e o PC livre. Depois ela experimenta. Em outra área de trabalho, é o ensaio.
namespace live::figured {
using namespace ::figured;
using live::numbers::sized;
using live::numbers::closed;
enum class Story { day, months, million };
Record invented(Story story, int day) {
    Record made;
    auto& f = made.figures;
    const int weeks = story == Story::day ? 1 : story == Story::months ? 20 : 150;
    const auto put_in = [&](int at, std::uint64_t words, std::uint64_t dictations) { f.weeks[week_of(at)].words += words, f.weeks[week_of(at)].dictations += dictations, f.weeks[week_of(at)].speech_ms += words * 480; };
    constexpr std::uint64_t usual[]{0, 640, 820, 310, 1240, 1110, 180};
    f.since = story == Story::day ? day : week_of(day) - 7 * (weeks - 1) + 2;
    for (int at = f.since; at < day; ++at) {
        const auto words = (usual[date_of(at).weekday] * (60 + at * 37 % 83)) / 100 * (story == Story::million ? 3 : 1) / 2;
        if (!words) continue;
        put_in(at, words, 9);
        if (at > day - 56) f.days[at] = {words, 9, words * 480, words * 700};
    }
    put_in(day, 750, 11);
    f.days[day] = {750, 11, 351'500, 500'000};
    for (const auto& [at, sum] : f.weeks) f.total.words += sum.words, f.total.dictations += sum.dictations, f.total.speech_ms += sum.speech_ms;
    // O milhão chega no próximo ditado: faltam 5 palavras.
    if (story == Story::million) { auto& first = f.weeks.begin()->second.words; if (f.total.words < 999'995) first += 999'995 - f.total.words, f.total.words = 999'995; else first -= (std::min)(first, f.total.words - 999'995), f.total.words = 999'995; }
    f.total.effort_ms = f.total.speech_ms * 2;
    f.hours_day = day;
    for (const auto& [hour, words] : {std::pair{9, 96}, {10, 38}, {11, 142}, {14, 64}, {15, 185}, {16, 120}, {18, 71}, {19, 34}}) f.hours[hour] = words;
    f.active_days = f.days.size(), f.streak = 1, f.streak_day = day;
    f.longest = {story == Story::day ? 210u : 612u, story == Story::day ? day : day - 47}, f.fastest = {171, story == Story::day ? day : day - 24};
    f.busiest = {story == Story::day ? 750u : 1940u, story == Story::day ? day : day - 38}, f.steady = {story == Story::day ? 1u : 9u, story == Story::day ? day : day - 3};
    f.reached[{Mark::first, 1}] = f.since;
    if (story != Story::day) f.reached[{Mark::thousand, 1000}] = f.since + 19, f.reached[{Mark::streak, 7}] = f.since + 38;
    // Cada marco na semana em que a soma passa dele.
    std::uint64_t so_far = 0;
    for (const auto& [at, sum] : f.weeks) {
        so_far += sum.words;
        for (const auto mark : total_marks()) if (mark <= so_far) f.reached.try_emplace({Mark::total, mark}, (std::min)(day, (std::max)(f.since, at + 3)));
    }
    return made;
}
// O mouse para em cima de uma barra, sem clicar.
bool hover(std::wstring_view name) {
    RECT r{};
    const auto one = panes::find(name, panes::window(), UIA_DataItemControlTypeId);
    CHECK(one && SUCCEEDED(one->element->get_CurrentBoundingRectangle(&r)) && !IsRectEmpty(&r));
    POINT at{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    if (!rehearsal) return SetCursorPos(at.x, at.y) && drawn();
    ScreenToClient(panes::window(), &at);
    SendMessageW(panes::window(), WM_MOUSEMOVE, 0, MAKELPARAM(at.x, at.y));
    return true;
}
bool tour(int screen, const RECT& area, HWND place) {
    const auto tag = std::to_string(screen + 1);
    const int day = local_moment().day;
    SetWindowPos(place, HWND_TOP, area.left + 40, area.top + 40, 560, 260, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    HWND window = nullptr;
    for (const auto& [story, name] : {std::pair{Story::day, "dia"}, {Story::months, "meses"}, {Story::million, "milhao"}}) {
        write_bytes(file(Store::statistics), encode_record(invented(story, day)));
        CHECK(page(counted) && shown(L"750 palavras hoje."));
        window = panes::window();
        CHECK(sized(window, 960, area) && hover(L"15h: 185 palavras") && picture(window, "fig-hoje-"s + name + "-" + tag));
        CHECK(click(week_tab) && shown(L"nesta semana.") && picture(window, "fig-semana-"s + name + "-" + tag));
        CHECK(click(total_tab) && shown(L" desde ") && picture(window, "fig-total-"s + name + "-" + tag));
        CHECK(sized(window, 520, area) && picture(window, "fig-estreita-"s + name + "-" + tag) && sized(window, 960, area));
        // Conquistas, larga e estreita, e a volta.
        const auto prizes_button = [] { for (const auto& one : panes::all()) if (one.name.starts_with(L"Ver conquistas, ")) return one.name; return std::wstring{}; }();
        CHECK(!prizes_button.empty() && click(prizes_button.c_str()) && focused(L"Voltar") && shown(L"50 palavras. Um bilhete.") && drawn() && picture(window, "fig-conquistas-"s + name + "-" + tag));
        CHECK(sized(window, 520, area) && picture(window, "fig-conquistas-estreita-"s + name + "-" + tag) && sized(window, 960, area) && click(L"Voltar") && focused(prizes_button));
        if (story == Story::million) {
            // Um ano sozinho, com a nota de uma barra, e todos de novo.
            const auto year = std::to_wstring(date_of(day).year - 1);
            CHECK(click(year.c_str()) && until([&] { return panes::on(year); }) && shown(L"palavras em " + year) && drawn() && picture(window, "fig-ano-" + tag) && sized(window, 520, area) && picture(window, "fig-ano-estreita-" + tag) && sized(window, 960, area));
            CHECK(click(L"Todos os anos") && until([] { return panes::on(L"Todos os anos"); }));
            // O primeiro milhão chega com a página aberta. O mouse passa pelo campo de destino e volta.
            CHECK(shown(L"Próximo marco, 1 milhão de palavras. Faltam 5") && live::learning::facing_place(place) && stats::one() && shown(L"1.000.006 palavras") && !panes::says(L"Faltam 5") && (rehearsal || front(window)) && picture(window, "fig-um-milhao-" + tag));
        }
        CHECK(closed());
    }
    // Pelo teclado, com o anel à vista.
    CHECK(page(counted) && shown(L"palavras hoje.") && sized(panes::window(), 960, area) && click(today_tab));
    window = panes::window();
    if (rehearsal) CHECK(SUCCEEDED(panes::find(L"7h: 0 palavras")->element->SetFocus()));
    else { key(VK_TAB); key(VK_HOME); }
    for (int i = 0; i < 4; ++i) key(VK_RIGHT);
    CHECK(drawn() && picture(window, "fig-teclado-" + tag));
    // O arquivo que não se entende, e a pergunta antes de apagar.
    write_bytes(file(Store::statistics), "{\"version\":9}");
    CHECK(closed() && page(counted) && shown(L"O Enuncy não entendeu statistics.json") && sized(panes::window(), 960, area));
    window = panes::window();
    CHECK(picture(window, "fig-arquivo-" + tag) && click(restart) && until([] { return there(L"Cancelar"); }) && picture(window, "fig-pergunta-" + tag) && click(L"Cancelar") && gone(L"Cancelar") && stats::bytes_now() == "{\"version\":9}");
    CHECK(click(restart) && until([] { return there(L"Cancelar"); }));
    // O botão da pergunta tem o mesmo nome do da página.
    key(VK_TAB);
    key(VK_RETURN);
    CHECK(shown(L"Ainda sem números") && picture(window, "fig-sem-numeros-" + tag));
    // Desligada, sem nada guardado.
    CHECK(page(privately) && click(stats::key_name) && until([] { return !on_disk().statistics; }) && page(counted) && shown(L"As estatísticas estão desligadas") && picture(window, "fig-desligada-" + tag));
    CHECK(click(start_counting) && shown(L"Ainda sem números") && until([] { return on_disk().statistics; }));
    return closed();
}
int play(const fs::path& where, bool rehearsing) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    stats::begin();
    adjust = [](Shell& shell) {
        // O relógio de verdade, para as datas da tela serem as de hoje.
        if (!rehearsal) shell.foreground = GetForegroundWindow, shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState;
    };
    POINT start_at{};
    GetCursorPos(&start_at);
    bool good = false;
    {
        Guide guide;
        guide.say(L"TESTE SEM VOCÊ, por uns três minutos.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        ::learning::Place place(101, L"stage");
        Opened app;
        const auto areas = screens();
        const auto all = [&] {
            CHECK(place.good && up());
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) {
                CHECK(panel(visuals) && panes::press(i ? L"Escuro" : L"Claro") && until([&] { return LookFile(file(Store::look)).current().theme == (i ? Theme::dark : Theme::light); }) && closed());
                CHECK(tour(i, areas[i], place.outside.window));
            }
            return true;
        };
        good = all();
        if (!rehearsal) SetCursorPos(start_at.x, start_at.y);
        if (good) {
            const int day = local_moment().day;
            int story = 2;
            const auto tell_story = [&] {
                write_bytes(file(Store::statistics), encode_record(invented(static_cast<Story>(story), day)));
                return (!panes::window() || closed()) && page(counted);
            };
            good = tell_story();
            guide.say(L"AGORA É COM VOCÊ, por uns 5 minutos. Os números são inventados, e a fala é de mentira, sempre com 11 palavras.\n1. Olhe Hoje, Semana e Total. Passe o mouse nas barras.\n2. F8 troca os números: um dia, meses e quase um milhão.\n3. No milhão, em Total, clique em um ano, na lista ou embaixo do desenho.\n4. Em Marcos, abra Ver conquistas e volte.\n5. F9 dita. Clique em Inserir e veja os números subirem.\n\nFeche este aviso para terminar.");
            guide.closable();
            // Como atalhos do Windows, eles também dão ao teste o direito de trazer uma janela para a frente.
            if (!rehearsal) RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_F9), RegisterHotKey(nullptr, 2, MOD_NOREPEAT, VK_F8);
            const auto end = GetTickCount64() + 1200000;
            int left = rehearsal ? 4 : -1;
            while (good && GetTickCount64() < end && left && !stopped()) {
                if (guide.ended()) break;
                MSG message{};
                const bool asked = rehearsal || PeekMessageW(&message, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE);
                const bool change = rehearsal ? left % 2 != 0 : message.wParam == 2;
                if (asked && shows(L"| Repouso |")) {
                    if (change) story = (story + 1) % 3, good = tell_story();
                    else {
                        if (!rehearsal) SetForegroundWindow(place.outside.window), until([&] { return GetForegroundWindow() == place.outside.window; }, 1000);
                        if (dictate()) press(pause), paused();
                        if (rehearsal) { good = waiting_text(); press(cancel); good = resting() && good; }
                    }
                    if (rehearsal) --left;
                }
                Sleep(15);
            }
            if (!rehearsal) UnregisterHotKey(nullptr, 1), UnregisterHotKey(nullptr, 2);
        }
        good = app.close() && good;
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 4000);
    }
    adjust = {};
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}
} // namespace live::figured
