// O roteiro de G6B na tela em uso: a janela que abre pequena, os movimentos dela e os avisos de tempo, nos dois monitores e nos dois temas.
// O motor, o microfone e o destino são os falsos. Só com a pessoa avisada e o PC livre. Depois ela experimenta, com os botões do mouse de verdade e, se estiver de fone, com os sons.
// Em outra área de trabalho, é o ensaio.
namespace live::moved {
using namespace ::learning;
using live::learning::facing_place;
using live::numbers::sized;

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
    UINT dpi_x = 96, dpi_y = 96;
    GetDpiForMonitor(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y);
    const int dpi = static_cast<int>(dpi_x), wide = 400 * dpi / 96, middle = (area.left + area.right) / 2, top = area.top + 330 * dpi / 96;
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

// Os quadros que a tela mostrou de verdade, um por composição do Windows. A foto comum pode juntar a moldura de um quadro com o desenho de outro.
class Composed {
public:
    struct Frame { double ms; Picture image; };
    std::vector<Frame> frames;
    bool open(const RECT& r) {
        Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
        CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT a = 0; factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf()) == S_OK; ++a) {
            Microsoft::WRL::ComPtr<IDXGIOutput> output;
            for (UINT o = 0; adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf()) == S_OK; ++o) {
                DXGI_OUTPUT_DESC about{};
                output->GetDesc(&about);
                const auto& all = about.DesktopCoordinates;
                if (r.left < all.left || r.left >= all.right || r.top < all.top || r.top >= all.bottom) continue;
                Microsoft::WRL::ComPtr<IDXGIOutput1> one;
                CHECK(SUCCEEDED(output.As(&one)) && SUCCEEDED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device_, nullptr, &context_)) && SUCCEEDED(one->DuplicateOutput(device_.Get(), &copy_)));
                box_ = {static_cast<UINT>(r.left - all.left), static_cast<UINT>(r.top - all.top), 0, static_cast<UINT>(r.right - all.left), static_cast<UINT>(r.bottom - all.top), 1};
                return true;
            }
        }
        return false;
    }
    void take(int ms) {
        const auto start = std::chrono::steady_clock::now();
        const auto passed = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
        std::vector<std::pair<double, Microsoft::WRL::ComPtr<ID3D11Texture2D>>> kept;
        std::map<HRESULT, int> misses;
        while (passed() < ms) {
            DXGI_OUTDUPL_FRAME_INFO info{};
            Microsoft::WRL::ComPtr<IDXGIResource> resource;
            if (const auto got = copy_->AcquireNextFrame(20, &info, &resource); got != S_OK) { ++misses[got]; continue; }
            Microsoft::WRL::ComPtr<ID3D11Texture2D> screen, part;
            if (info.LastPresentTime.QuadPart && SUCCEEDED(resource.As(&screen))) {
                D3D11_TEXTURE2D_DESC about{};
                screen->GetDesc(&about);
                about.Width = box_.right - box_.left, about.Height = box_.bottom - box_.top, about.MipLevels = 1, about.Usage = D3D11_USAGE_STAGING, about.BindFlags = 0, about.CPUAccessFlags = D3D11_CPU_ACCESS_READ, about.MiscFlags = 0;
                if (SUCCEEDED(device_->CreateTexture2D(&about, nullptr, &part))) context_->CopySubresourceRegion(part.Get(), 0, 0, 0, 0, screen.Get(), 0, &box_), kept.emplace_back(passed(), part);
            }
            copy_->ReleaseFrame();
        }
        for (const auto& [why, times] : misses) std::printf("captura: %08lx, %d vezes\n", why, times);
        std::printf("captura: %zu\n", kept.size());
        for (const auto& [at, part] : kept) {
            D3D11_MAPPED_SUBRESOURCE map{};
            if (FAILED(context_->Map(part.Get(), 0, D3D11_MAP_READ, 0, &map))) continue;
            Picture p{static_cast<int>(box_.right - box_.left), static_cast<int>(box_.bottom - box_.top), {}};
            p.bits.resize(static_cast<std::size_t>(p.width) * p.height * 4);
            for (int y = 0; y < p.height; ++y) std::memcpy(p.bits.data() + static_cast<std::size_t>(y) * p.width * 4, static_cast<const BYTE*>(map.pData) + static_cast<std::size_t>(y) * map.RowPitch, static_cast<std::size_t>(p.width) * 4);
            context_->Unmap(part.Get(), 0);
            frames.push_back({at, std::move(p)});
        }
    }
private:
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> copy_;
    D3D11_BOX box_{};
};
// A medida curta: em cada quadro da troca de tamanho, quanto sobra entre o botão Inserir e a borda de baixo. Pequena ou grande, sobram cerca de 10 pixels a 100%.
bool measured(int screen, const RECT& area, HWND place, Voice&) {
    const auto tag = "-" + std::to_string(screen + 1);
    prepare(area, true, false);
    auto look = LookFile(file(Store::look)).current();
    look.opacity = 100, look.voice = false;
    LookFile(file(Store::look)).save(look);
    const auto r = region(area);
    // Um fundo liso, para a borda da janela se achar pela cor.
    WNDCLASSW plain{};
    plain.lpfnWndProc = DefWindowProcW, plain.hInstance = GetModuleHandleW(nullptr), plain.lpszClassName = L"Enuncy.Liso", plain.hbrBackground = CreateSolidBrush(RGB(0, 128, 0));
    RegisterClassW(&plain);
    const auto back = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, plain.lpszClassName, L"", WS_POPUP | WS_VISIBLE, r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, plain.hInstance, nullptr);
    UpdateWindow(back);
    // Sem mouse nem teclado de verdade: a pessoa pode continuar no que está fazendo.
    adjust = {};
    facing = place;
    Opened app;
    CHECK(up());
    press(start);
    CHECK(talking());
    const int dpi = GetDpiForWindow(::editor);
    Composed screen_now;
    if (!rehearsal) CHECK(screen_now.open(r));
    const auto read = [&](const char* name) {
        std::printf("%s: %zu quadros da tela\n", name, screen_now.frames.size());
        for (std::size_t i = 0; i < screen_now.frames.size(); ++i) store(out, screen_now.frames[i].image, "cru-"s + name + tag + "-" + std::to_string(i));
        double before = 0;
        int cut = 0, seen = 0;
        double longest = 0;
        for (std::size_t i = 0; i < screen_now.frames.size(); ++i) {
            const auto& [at, p] = screen_now.frames[i];
            const auto pixel = [&](int x, int y) { return p.bits.data() + (static_cast<std::size_t>(y) * p.width + x) * 4; };
            const auto green = [&](int x, int y) { const auto* c = pixel(x, y); return c[1] > 100 && c[0] < 40 && c[2] < 40; };
            int bottom = -1, dark = -1;
            for (int y = p.height - 1; y >= 0 && bottom < 0; --y) if (!green(p.width / 2, y) && pixel(p.width / 2, y)[1] > 180) bottom = y;
            // O botão Inserir é o único escuro. As notas embaixo ficam fora.
            for (int y = 0; y <= bottom; ++y) { int run = 0; for (int x = 0; x < p.width; ++x) { const auto* c = pixel(x, y); run = c[0] < 70 && c[1] < 70 && c[2] < 70 ? run + 1 : 0; if (run > 20 * dpi / 96) dark = y; } }
            if (bottom < 0 || dark < 0) continue;
            ++seen;
            const int room = (bottom - dark) * 96 / dpi;
            if (room < 5) ++cut;
            if (before) longest = (std::max)(longest, at - before);
            before = at;
            std::printf("%s%s %.0f ms: borda %d, sobra %d\n", name, tag.c_str(), at, bottom * 96 / dpi, room);
        }
        std::printf("%s%s: %d quadros, %d cortados, maior intervalo %.0f ms\n", name, tag.c_str(), seen, cut, longest);
        screen_now.frames.clear();
    };
    const auto during = [&](const char* name, auto act) {
        if (rehearsal) { act(); Sleep(700); return; }
        screen_now.take(40);
        screen_now.frames.clear();
        act();
        screen_now.take(650);
        read(name);
    };
    during("pausar", [] { press(pause); });
    CHECK(paused() && waiting_text());
    Sleep(600);
    during("encolher", [] { panes::press(L"Só o indicador", ::editor); });
    during("expandir", [] { panes::press(L"Mostrar o texto", ::editor); });
    DestroyWindow(back);
    return over() && app.close() && !stopped();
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

int play(const fs::path& where, bool rehearsing, bool only_you, bool all, bool measuring) {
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
            if (measuring) guide.say(L"MEDINDO A JANELA, por uns 40 segundos, sem som.\nPode continuar usando o PC. Só não ponha nada em cima dela.\n\nF12: parar tudo.");
            else guide.say(L"TESTE SEM VOCÊ, por uns dois minutos, sem som.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
            good = [&] {
                for (int i = 0; i < static_cast<int>(areas.size()); ++i) CHECK(measuring ? measured(i, areas[i], place.outside.window, voice) : all ? rooms(i, areas[i], place.outside.window) : tour(i, areas[i], place.outside.window, voice));
                return true;
            }();
            if (!rehearsal) SetCursorPos(start_at.x, start_at.y);
        }
        if (good && !measuring && (rehearsal || only_you)) {
            SetWindowPos(place.outside.window, HWND_TOPMOST, areas[0].left + 40, areas[0].top + 40, 560, 220, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            prepare(areas[0], false, true);
            if (all) write_bytes(file(Store::statistics), encode_record(live::figured::invented(live::figured::Story::million, local_moment().day)));
            Opened app;
            // Quem clica no campo é a pessoa, quando puder.
            good = up();
            // O teste não põe ícone na bandeja. Os painéis abrem pelo roteiro.
            guide.say(all ? L"AGORA É COM VOCÊ, de fone. Tudo é de mentira: números, fala e microfone.\nF9: abrir os painéis, se você os fechar.\nCtrl+Mouse 4 começa a ditar. Mouse 4 pausa. Mouse 5 insere.\nO que experimentar está na conversa.\n\nEncerrar termina." :
                L"AGORA É COM VOCÊ, de fone. A fala é de mentira. Clique antes no campo de teste.\nCtrl+Mouse 4 começa. Mouse 4 pausa. Mouse 5 insere.\nF8: adiantar para 9 minutos, e depois para 10.\nF9: abrir os painéis.\n\nEncerrar termina.");
            if (all && good) good = panel(::counted) && sized(panes::window(), 960, areas[0]);
            guide.closable();
            if (!rehearsal) RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_F8), RegisterHotKey(nullptr, 2, MOD_NOREPEAT, VK_F9);
            const auto end = GetTickCount64() + (rehearsal ? 2000 : 1500000);
            while (good && GetTickCount64() < end && !stopped() && !guide.ended()) {
                MSG message{};
                if (PeekMessageW(&message, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) {
                    if (message.wParam == 1) voice.jump(voice.fed < 53700 ? 537 : 595);
                    else if (panel(all ? ::counted : visuals)) SetForegroundWindow(panes::window());
                }
                Sleep(15);
            }
            if (!rehearsal) UnregisterHotKey(nullptr, 1), UnregisterHotKey(nullptr, 2);
            if (panes::window()) live::numbers::closed();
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
