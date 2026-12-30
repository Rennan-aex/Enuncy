// O roteiro de G6 na tela em uso: as notas e o som de conquista, sozinhos e com uma palavra aprendida, nos dois monitores e nos dois tamanhos.
// O motor, o microfone e o destino são os falsos, e os números são inventados. O som é o de verdade. Só com a pessoa avisada, de fone e com o PC livre.
// Depois ela experimenta. Em outra área de trabalho, é o ensaio, sem som.
namespace live::prized {
using namespace ::prized;
using live::learning::answer;
using live::learning::facing_place;
using live::numbers::closed;
using live::numbers::sized;

void prepare(const Record& record, bool compact, bool light, bool notes = true) {
    begin(record, dressed(compact, true, true, notes).replace(22, 6, light ? "light" : "dark"), {{"learning", "true"}});
    fs::remove(file(Store::lessons));
    adjust = [before = adjust](Shell& shell) {
        before(shell);
        if (!rehearsal) shell.foreground = GetForegroundWindow, shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState, shell.sound = windows_sound;
    };
}
bool one(HWND place) { return facing_place(place) && stats::one(); }
bool pictured(std::wstring_view title, const std::string& name) { return noted(title, 6000) && (Sleep(500), picture(bubble(title), name)); }
// Leva o foco, e a página rola até lá.
bool reach(const wchar_t* name) { const auto one = panes::find(name); return one && SUCCEEDED(one->element->SetFocus()) && focused(name) && drawn(); }
Record best_day() {
    auto made = count(1105, 1090);
    made.figures.active_days = 8, made.figures.busiest = {1095, eve - 1}, made.figures.reached[{Mark::thousand, 1000}] = eve;
    return made;
}
bool tour(int screen, const RECT& area, HWND place) {
    const auto tag = std::to_string(screen + 1);
    SetWindowPos(place, HWND_TOP, area.left + 40, area.top + 40, 560, 260, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    for (const bool compact : {false, true}) {
        const auto name = [&](const char* what) { return "nota-"s + what + (compact ? "-pequena-" : "-") + tag; };
        // Também seria um recorde do dia. Só o primeiro da ordem avisa.
        auto close_one = best_day();
        close_one.figures.total.words = 4990;
        for (const auto mark : {1000, 2500}) close_one.figures.reached[{Mark::total, static_cast<std::uint64_t>(mark)}] = eve - 3;
        prepare(close_one, compact, screen);
        Opened app;
        CHECK(up() && one(place) && pictured(L"5.000 palavras no total", name("total")) && until([] { return others().empty(); }, 15000));
        // Começar outro ditado tira a nota antes de o microfone abrir.
        CHECK(one(place) && !bubble(L"5.000") && app.close());
    }
    {
        // Com uma palavra aprendida: a do dicionário em cima, a da conquista embaixo, e um som.
        prepare(count(300, 245), false, screen);
        Opened app;
        CHECK(up() && facing_place(place) && ::learning::lesson(L"Cauê", L"Kauê") && noted(L"250 palavras hoje", 6000));
        Sleep(900);
        RECT above{}, below{};
        CHECK(bubble(L"Kauê adicionado") && GetWindowRect(bubble(L"Kauê adicionado"), &above) && GetWindowRect(bubble(L"250 palavras"), &below));
        UnionRect(&above, &above, &below);
        InflateRect(&above, 12, 12);
        store(out, shot(above), "par-" + tag);
        CHECK(answer(L"Kauê adicionado", 50) && ::learning::holds({}) && pictured(L"Kauê saiu do dicionário", "par-dicionario-" + tag));
        CHECK(facing_place(place) && stats::undo() && pictured(L"Inserção desfeita", "par-desfeita-" + tag) && app.close());
    }
    {
        // Os painéis: a chave, o aviso de que as notas estão desligadas e o botão do som.
        prepare(best_day(), false, screen);
        Opened app;
        CHECK(up() && one(place) && pictured(L"Novo recorde do dia", "nota-recorde-" + tag) && page(counted) && sized(panes::window(), 960, area));
        if (!rehearsal) SetCursorPos(area.right - 5, area.top + 5);
        CHECK(until([] { return others().empty(); }, 15000) && reach(tell_key) && picture(panes::window(), "chave-" + tag));
        CHECK(click(tell_key) && until([] { return !panes::on(tell_key); }) && picture(panes::window(), "chave-desligada-" + tag) && click(tell_key) && until([] { return panes::on(tell_key); }));
        CHECK(page(visuals));
        CHECK(shown(L"Ouvir Conquista"));
        CHECK(reach(L"Ouvir Conquista"));
        CHECK(click(L"Ouvir Conquista"));
        CHECK(picture(panes::window(), "som-" + tag));
        CHECK(click(L"Avisos de sucesso") && until([] { return !panes::on(L"Avisos de sucesso"); }) && page(counted) && there(L"Ver Aparência e sons") && reach(tell_key) && picture(panes::window(), "chave-sem-notas-" + tag));
        CHECK(closed() && app.close());
    }
    return true;
}
// O que cada ditado da pessoa alcança, em roda.
Record turn(int i) {
    switch (i % 4) {
    case 0: return count(4995);
    case 1: return count(300, 245);
    case 2: return best_day();
    default: { auto week = count(300); week.figures.streak = 6, week.figures.streak_day = eve - 1, week.figures.active_days = 6; return week; }
    }
}
int play(const fs::path& where, bool rehearsing) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    POINT start_at{};
    GetCursorPos(&start_at);
    bool good = false;
    {
        Guide guide;
        guide.say(L"TESTE SEM VOCÊ, por uns três minutos, com sons no fone.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        ::learning::Place place(101, L"stage");
        const auto areas = screens();
        good = place.good && [&] {
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) CHECK(tour(i, areas[i], place.outside.window));
            return true;
        }();
        if (!rehearsal) SetCursorPos(start_at.x, start_at.y);
        if (good) {
            guide.say(L"AGORA É COM VOCÊ, de fone, por uns 5 minutos. A fala e os números são de mentira.\n1. Aperte F9 e clique em Inserir. Meio segundo depois do resultado surge a conquista, com o som dela.\n2. F9 de novo: troque Cauê por Kauê e clique em Inserir. Surgem a nota do dicionário e a da conquista, com um som só. Clique em Desfazer na do dicionário.\n3. Repita como quiser. Cada F9 alcança uma conquista diferente. Dá para usar o modo pequeno também.\n\nFeche este aviso para terminar.");
            guide.closable();
            if (!rehearsal) RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_F9);
            const auto end = GetTickCount64() + 1200000;
            // Cada ditado abre o programa de novo, para as três vezes do dia não acabarem. O tamanho e as palavras ficam.
            for (int i = 0; good && GetTickCount64() < end && !stopped() && !guide.ended() && !(rehearsal && i == 4); ++i) {
                const auto look = i ? read_bytes(file(Store::look)) : dressed(false, true);
                prepare(turn(i), false, false);
                write_bytes(file(Store::look), look);
                Opened app;
                good = up();
                bool used = false;
                while (good && GetTickCount64() < end && !stopped() && !guide.ended()) {
                    MSG message{};
                    if (rehearsal ? !used : PeekMessageW(&message, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) {
                        // O próximo F9 começa a volta seguinte, com o ditado já pausado.
                        if (used && shows(L"| Repouso |")) { PostThreadMessageW(GetCurrentThreadId(), WM_HOTKEY, 1, 0); break; }
                        if (!shows(L"| Repouso |")) continue;
                        if (!rehearsal) SetForegroundWindow(place.outside.window), until([&] { return GetForegroundWindow() == place.outside.window; }, 1000);
                        if (dictate()) press(pause), paused();
                        used = true;
                        if (rehearsal) { good = waiting_text() && confirmed() && until([] { return !others().empty(); }); break; }
                    }
                    Sleep(15);
                }
                if (!shows(L"| Repouso |")) press(cancel), resting();
                good = app.close() && good;
            }
            if (!rehearsal) UnregisterHotKey(nullptr, 1);
        }
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 4000);
    }
    adjust = {};
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}
} // namespace live::prized
