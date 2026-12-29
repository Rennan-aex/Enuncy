// O roteiro de G5 na tela em uso: o teste de digitação e o tempo poupado, nos dois monitores, com o teclado, o minuto inteiro e números inventados.
// O motor, o microfone e o destino são os falsos, sem som. Só com a pessoa avisada e o PC livre. Depois ela faz o teste. Nessa parte não há imagem nem registro.
// Em outra área de trabalho, é o ensaio.
namespace live::typed {
using namespace ::typed;
using live::figured::Story;
using live::figured::invented;
using live::numbers::sized;
using live::numbers::closed;
using ::figured::today_tab;
using ::figured::week_tab;
using ::figured::total_tab;
Record story(int day, bool tested) {
    auto made = invented(Story::months, day);
    auto& f = made.figures;
    // Perto de noventa palavras por minuto do começo ao fim de cada ditado.
    f.total.effort_ms = 0;
    for (auto& [at, sum] : f.weeks) f.total.effort_ms += sum.effort_ms = sum.words * 670;
    if (tested) f.typing = {42, day - 60}, f.reached[{Mark::hour, 1}] = day - 60;
    return made;
}
// Como o teclado manda, uma tecla de cada vez.
bool keyed(std::wstring_view text, int pace) {
    for (const auto c : text) {
        if (rehearsal) PostMessageW(panes::window(), WM_CHAR, c, 1);
        else {
            if (GetForegroundWindow() != panes::window() || stopped()) return false;
            INPUT pair[2]{};
            for (auto& one : pair) one.type = INPUT_KEYBOARD, one.ki.wScan = c, one.ki.dwFlags = KEYEVENTF_UNICODE;
            pair[1].ki.dwFlags |= KEYEVENTF_KEYUP;
            if (SendInput(2, pair, sizeof(INPUT)) != 2) return false;
        }
        Sleep(static_cast<DWORD>(pace));
    }
    return drawn();
}
std::wstring sample_now() {
    for (const auto text : samples()) if (panes::says(text.substr(0, 20))) return std::wstring(text);
    return {};
}
bool ready_to_type(const wchar_t* button) { return click(button) && focused(copy_name) && shown(L"O tempo ainda não começou"); }
bool tour(int screen, const RECT& area, HWND place) {
    const auto tag = std::to_string(screen + 1);
    const int day = local_moment().day;
    SetWindowPos(place, HWND_TOP, area.left + 40, area.top + 40, 560, 260, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    write_bytes(file(Store::statistics), encode_record(story(day, false)));
    CHECK(page(counted) && shown(L"750 palavras hoje."));
    const auto window = panes::window();
    CHECK(sized(window, 960, area) && there(row_new) && !panes::says(L"poupados") && picture(window, "dig-convite-" + tag));
    // Desistir no meio.
    CHECK(ready_to_type(row_new) && picture(window, "dig-pronto-" + tag) && keyed(first_words(8, sample_now()), 25) && picture(window, "dig-comeco-" + tag));
    key(VK_ESCAPE);
    CHECK(shown(L"Teste cancelado.") && picture(window, "dig-cancelado-" + tag));
    // O minuto inteiro, com um erro e uma palavra pulada, em mais ou menos 45 palavras por minuto.
    CHECK(ready_to_type(row_new));
    const auto sample = sample_now();
    const auto words = words_in(sample);
    const auto word = [&](std::size_t i) { return sample.substr(words[i].begin, words[i].end - words[i].begin); };
    const auto from = GetTickCount64();
    std::size_t right = 0;
    for (std::size_t i = 0; i < 46; ++i) {
        if (i == 14) continue;
        CHECK(keyed((i == 10 ? L"xis" : word(i)) + L" ", 8));
        right += i != 10;
        if (i == 24) CHECK(picture(window, "dig-durante-" + tag) && sized(window, 520, area) && picture(window, "dig-durante-estreita-" + tag) && sized(window, 960, area) && focused(copy_name));
        until([&] { return GetTickCount64() - from > (i + 1) * 1000 || stopped(); }, 3000);
    }
    CHECK(until([&] { return GetTickCount64() - from > 52'000; }, 20000) && drawn() && picture(window, "dig-fim-do-tempo-" + tag));
    CHECK(until([] { return panes::says(L"palavras certas por minuto."); }, 15000) && panes::says(std::to_wstring(right) + L" palavras certas por minuto.") && panes::says(L"Uma palavra com erro ficou fora da conta.") && shown(L"Cerca de ") && picture(window, "dig-resultado-" + tag));
    CHECK(sized(window, 520, area) && picture(window, "dig-resultado-estreita-" + tag) && sized(window, 960, area));
    CHECK(until([&] { const auto now = stats::numbers(); return now && now->figures.typing == Best{right, day}; }) && until([] { return !panes::says(L"Não deu para guardar"); }));
    // De volta à página, com a estimativa em cada período, e a conquista nova.
    CHECK(click(see_all) && shown(L"poupados, em estimativa") && picture(window, "dig-hoje-" + tag) && click(week_tab) && shown(L"nesta semana.") && picture(window, "dig-semana-" + tag) && click(total_tab) && shown(L" desde ") && picture(window, "dig-total-" + tag));
    CHECK(sized(window, 520, area) && picture(window, "dig-total-estreita-" + tag) && sized(window, 960, area));
    const auto prizes_button = [] { for (const auto& one : panes::all()) if (one.name.starts_with(L"Ver conquistas, ")) return one.name; return std::wstring{}; }();
    CHECK(!prizes_button.empty() && click(prizes_button.c_str()) && shown(L"Primeira hora poupada") && drawn() && picture(window, "dig-conquistas-" + tag));
    PostMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-1200)), 0);
    Sleep(600);
    CHECK(drawn() && picture(window, "dig-primeira-hora-" + tag) && click(L"Voltar") && click(today_tab));
    // Um ditado começa no meio do teste.
    CHECK(ready_to_type(row_again) && keyed(L"zepelim ", 25) && live::learning::facing_place(place) && dictate() && shown(L"Um ditado começou, e o teste foi cancelado.") && !panes::enabled(row_again) && picture(window, "dig-ditado-" + tag));
    press(cancel);
    CHECK(resting() && until([] { return panes::enabled(row_again); }) && (rehearsal || front(window)));
    // Rápido demais para ter ganho.
    CHECK(ready_to_type(row_again) && keyed(sample_now(), 6) && shown(L"Ainda sem tempo poupado.") && picture(window, "dig-sem-ganho-" + tag) && click(see_all) && until([] { return panes::says(L"Pela estimativa, digitar essas palavras"); }) && picture(window, "dig-pagina-sem-ganho-" + tag));
    // Pouco para medir, só em um dos monitores, porque espera o minuto.
    if (!screen) CHECK(ready_to_type(row_again) && keyed(first_words(6, sample_now()), 25) && until([] { return panes::says(L"Poucas palavras para medir") || stopped(); }, 65000) && panes::says(L"6 palavras saíram certas") && picture(window, "dig-curto-" + tag) && click(L"Voltar"));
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
        guide.say(L"TESTE SEM VOCÊ, por uns cinco minutos.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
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
            // A pessoa faz o teste dela. Daqui em diante nenhuma imagem é feita, e a pasta do teste sai no fim.
            write_bytes(file(Store::statistics), encode_record(story(local_moment().day, false)));
            good = page(counted) && shown(L"750 palavras hoje.");
            guide.say(L"AGORA É COM VOCÊ, por uns 5 minutos. Os números da página são inventados, e a fala é de mentira.\n1. Em Estatísticas, clique em Fazer o teste e copie o texto no seu ritmo normal, por um minuto.\n2. Veja se o resultado parece justo, e abra Ver estatísticas para ver o tempo poupado.\n3. Se quiser, refaça, cancele com Esc e tente colar.\n4. F9 dita, e um ditado cancela o teste.\nO que você digitar some no fim, e nada é fotografado.\n\nFeche este aviso para terminar.");
            guide.closable();
            if (!rehearsal) RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_F9);
            const auto end = GetTickCount64() + 1200000;
            int left = rehearsal ? 1 : -1;
            while (good && GetTickCount64() < end && left && !stopped()) {
                if (guide.ended()) break;
                MSG message{};
                const bool asked = rehearsal || PeekMessageW(&message, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE);
                if (asked && shows(L"| Repouso |")) {
                    if (!rehearsal) SetForegroundWindow(place.outside.window), until([&] { return GetForegroundWindow() == place.outside.window; }, 1000);
                    if (dictate()) press(pause), paused();
                    if (rehearsal) { good = waiting_text(); press(cancel); good = resting() && good; --left; }
                }
                Sleep(15);
            }
            if (!rehearsal) UnregisterHotKey(nullptr, 1);
        }
        good = app.close() && good;
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 4000);
    }
    adjust = {};
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}
} // namespace live::typed
