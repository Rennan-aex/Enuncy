#pragma once
// Roteiro de F5 na tela em uso, com uma pessoa. Só roda com autorização e a pessoa avisada, porque abre janelas e o microfone de verdade,
// trata os botões laterais do mouse e a tecla F8, e pede para desligar e ligar um microfone.
// O programa é o de verdade, com pasta própria e motor falso. Nenhum som é gravado: o roteiro guarda só a contagem e o nível mais alto. Só sounds.cpp inclui este arquivo.
namespace live {
inline std::atomic<int> opens = 0, closes = 0, refused = 0;
inline std::atomic<float> loudest = 0;
inline std::atomic<ULONGLONG> closed_at = 0;
// Quanto o próprio Windows levou, para separar da demora do Enuncy.
inline std::atomic<ULONGLONG> opened_at = 0, open_time = 0, close_time = 0;
inline std::mutex names;
inline std::string opened;
inline bool shut() { return opens == closes; }
// Um ensaio sem pessoa nem aparelho, em uma área de trabalho própria, para provar o roteiro antes de ocupar alguém.
inline bool rehearsal = false;
inline std::vector<InputDevice> connected() { return rehearsal ? look({}).list : wasapi_microphones({}).list; }

// A fonte do produto, contando aberturas e fechamentos.
class Counted final : public CaptureSource {
public:
    explicit Counted(const std::string& id) : id_(id), source_(rehearsal ? device.factory()() : wasapi_source(std::wstring(id.begin(), id.end()))) {}
    CaptureError open(SourceFormat& format) override {
        const auto asked = GetTickCount64();
        const auto error = source_->open(format);
        if (error == CaptureError::none) {
            opened_at = GetTickCount64();
            open_time = opened_at - asked;
            { std::lock_guard lock(names); opened = id_; }
            ++opens;
            floating_ = format.encoding == SampleEncoding::float32;
        } else ++refused;
        return error;
    }
    SourceReading read() override {
        auto reading = source_->read();
        if (floating_ && reading.packet && !reading.packet->silent)
            for (std::size_t at = 0; at + 4 <= reading.packet->data.size(); at += 4) {
                float value;
                std::memcpy(&value, reading.packet->data.data() + at, 4);
                if (std::abs(value) > loudest) loudest = std::abs(value);
            }
        return reading;
    }
    void close() override {
        const auto asked = GetTickCount64();
        source_->close();
        closed_at = GetTickCount64();
        close_time = closed_at - asked;
        ++closes;
    }
private:
    std::string id_;
    std::unique_ptr<CaptureSource> source_;
    bool floating_ = false;
};
inline SourceFactory real(const std::string& id) { return [id] { return std::make_unique<Counted>(id); }; }

inline std::wstring order;
inline int orders = 0;
// O botão lateral de trás. O Enuncy segura o clique, e por isso o Windows não o mostra em GetAsyncKeyState.
inline std::atomic<bool> side = false, with_ctrl = false;
inline LRESULT CALLBACK see(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && (w == WM_XBUTTONDOWN || w == WM_XBUTTONUP) && HIWORD(reinterpret_cast<MSLLHOOKSTRUCT*>(l)->mouseData) == XBUTTON1)
    {
        if (w == WM_XBUTTONDOWN) with_ctrl = GetAsyncKeyState(VK_CONTROL) < 0;
        side = w == WM_XBUTTONDOWN;
    }
    return CallNextHookEx(nullptr, code, w, l);
}
constexpr UINT watch_mouse = WM_APP + 1;
// O que a pessoa precisa fazer agora, por cima de tudo e sem tirar o foco de ninguém.
class Guide {
public:
    Guide() {
        thread_ = std::thread([this] {
            WNDCLASSW type{};
            type.lpfnWndProc = [](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT {
                if (m != WM_PAINT) return DefWindowProcW(w, m, a, b);
                PAINTSTRUCT paint;
                const auto dc = BeginPaint(w, &paint);
                RECT r;
                GetClientRect(w, &r);
                FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                InflateRect(&r, -20, -14);
                static const auto font = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                SelectObject(dc, font);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(255, 255, 255));
                wchar_t text[512]{};
                GetWindowTextW(w, text, 512);
                DrawTextW(dc, text, -1, &r, DT_WORDBREAK);
                EndPaint(w, &paint);
                return 0;
            };
            type.hInstance = GetModuleHandleW(nullptr);
            type.lpszClassName = L"Enuncy.Roteiro";
            RegisterClassW(&type);
            window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP, 24, 24, 640, 150, nullptr, nullptr, type.hInstance, nullptr);
            ShowWindow(window_, SW_SHOWNOACTIVATE);
            made_ = true;
            MSG message{};
            HHOOK hook{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                // O último gancho é o primeiro a ser chamado, e este precisa ver antes do Enuncy.
                if (message.hwnd == window_ && message.message == watch_mouse) {
                    if (hook) UnhookWindowsHookEx(hook);
                    hook = SetWindowsHookExW(WH_MOUSE_LL, see, GetModuleHandleW(nullptr), 0);
                }
                DispatchMessageW(&message);
            }
            if (hook) UnhookWindowsHookEx(hook);
            DestroyWindow(window_);
        });
        while (!made_) Sleep(1);
    }
    ~Guide() {
        PostThreadMessageW(GetThreadId(thread_.native_handle()), WM_QUIT, 0, 0);
        thread_.join();
    }
    void say(const std::wstring& text) {
        { std::lock_guard lock(names); order = text; ++orders; }
        SetWindowTextW(window_, text.c_str());
        InvalidateRect(window_, nullptr, TRUE);
        if (!rehearsal && !side) PostMessageW(window_, watch_mouse, 0, 0);
        std::printf("%s\n", narrow(text).c_str());
    }
private:
    std::thread thread_;
    HWND window_{};
    std::atomic<bool> made_ = false;
};
// F12 para tudo.
inline bool stopped() { return GetAsyncKeyState(VK_F12) < 0; }
template<class Check>
inline bool wait(Check check, Id limit = 180000) { return until([&] { return stopped() || check(); }, limit) && !stopped(); }
inline bool down(int key) { return rehearsal ? down_key == key : key == VK_XBUTTON1 ? side.load() : GetAsyncKeyState(key) < 0; }
// Faz no ensaio o que a pessoa faria.
inline void robot(std::stop_token stop) {
    int done = 0;
    const auto touch = [](int vk, int length) {
        down_key = vk;
        if (vk == VK_F8) strike(0);
        else press(start);
        Sleep(length);
        down_key = 0;
        if (vk != VK_F8) PostMessageW(tray, lifted, vk, 0);
    };
    while (!stop.stop_requested()) {
        Sleep(5);
        std::wstring text;
        int number = 0;
        { std::lock_guard lock(names); text = order; number = orders; }
        if (number == done) continue;
        done = number;
        const auto has = [&](std::wstring_view part) { return text.find(part) != text.npos; };
        const int vk = has(L"Mouse 4") ? VK_XBUTTON1 : VK_F8;
        Sleep(60);
        // Duas vezes seguidas, sem esperar a contagem, como uma pessoa apressada.
        if (has(L"SEGURE")) { touch(vk, 700); Sleep(60); touch(vk, 600); }
        else if (has(L"TOQUES") || has(L"UM toque")) touch(vk, 60);
        else if (has(L"DOIS")) { touch(vk, 40); Sleep(60); touch(vk, 40); }
        else if (has(L"aperte F8")) { changing(0); combo(0, VK_F8); }
        else if (has(L"escolha em")) { unfold(); panes::press(desk.name); }
        else if (has(L"DESLIGUE")) { device.refusal = CaptureError::missing; plug({built}, built.name, desk.name); }
        else if (has(L"LIGUE")) { device.refusal = CaptureError::none; plug({desk, built}, built.name, desk.name); }
    }
}

inline bool run(Guide& guide, const std::set<std::wstring>& parts) {
    constexpr int times = 10;
    const auto wants = [&](const wchar_t* part) { return parts.empty() || parts.contains(part); };
    // O Enuncy recusa uma ordem dada para outra janela, e a pessoa pode ter trocado de janela.
    const auto order_now = [](unsigned action) {
        if (!rehearsal) facing = GetForegroundWindow();
        press(action);
    };
    const auto over = [&] { order_now(cancel); return resting() && until(shut); };
    CHECK(ready() && sounds_page() && !opens);
    if (wants(L"nivel")) {
        guide.say(L"Teste de nível. Fale normalmente até ele fechar sozinho, em 10 segundos.");
        loudest = 0;
        const auto began = GetTickCount64();
        CHECK(panes::press(testing) && wait([] { return opens == 1; }) && wait([] { return shut(); }, 15000));
        std::printf("fechou sozinho em %.1f s, pico %.3f\n", (GetTickCount64() - began) / 1000., loudest.load());
        CHECK(loudest > .005f && GetTickCount64() - began < 13000);
        for (int i = 0; i < times; ++i) {
            guide.say(L"Teste de nível, abrindo e fechando sozinho. " + std::to_wstring(i + 1) + L" de 10. Não precisa fazer nada.");
            const int before = opens;
            CHECK(until([] { return panes::enabled(testing); }) && panes::press(testing) && wait([&] { return opens == before + 1; }));
            Sleep(400);
            CHECK(panes::press(stop_testing) && wait([] { return shut(); }, 1500));
        }
    }
    if (wants(L"trocar")) {
        const auto all = connected();
        std::printf("%zu microfones\n", all.size());
        CHECK(!all.empty());
        for (int i = 0; i < times; ++i) {
            // Com um só, alterna entre ele e o padrão.
            const auto& one = all[i % all.size()];
            const bool usual_one = all.size() == 1 && i % 2;
            guide.say(L"Trocando de microfone. " + std::to_wstring(i + 1) + L" de 10. Não precisa fazer nada.\n" + (usual_one ? L"Padrão do Windows" : one.name));
            const int before = opens;
            CHECK(unfold());
            CHECK(panes::press(usual_one ? choices().front() : one.name) && until([&] { return kept().microphone == (usual_one ? "" : one.id); }) && opens == before);
            CHECK(until([] { return panes::enabled(testing); }) && panes::press(testing) && wait([&] { return opens == before + 1; }));
            { std::lock_guard lock(names); CHECK(opened == kept().microphone); }
            Sleep(300);
            CHECK(panes::press(stop_testing) && wait([] { return shut(); }, 1500));
        }
    }
    // A pessoa vai no ritmo dela e pode apertar de novo antes de o roteiro conferir a vez anterior.
    const auto calm = [](int vk, Id quiet) {
        auto since = GetTickCount64();
        return wait([&] {
            const auto now = GetTickCount64();
            if (down(vk)) since = now;
            return now >= since + quiet;
        });
    };
    // Espera um tempo e diz se a tecla ficou solta.
    const auto alone = [](int vk, Id quiet) { return !until([&] { return down(vk); }, quiet); };
    const auto count = [&](const std::wstring& what, int done) { guide.say(what + L" No seu ritmo, até a contagem chegar a 10.\nContei " + std::to_wstring(done) + L" de 10."); };
    const auto holding = [&](int vk, const std::wstring& what) {
        const auto hold_it = L"SEGURE " + what + L" por um segundo ou mais, e solte.";
        const auto tap_it = L"Agora TOQUES RÁPIDOS em " + what + L", um por vez. Nada pode ficar na tela.";
        ULONGLONG worst = 0;
        CHECK(wait([&] { return !down(vk); }));
        int seen_before = opens;
        for (int done = 0; done < times;) {
            count(hold_it, done);
            CHECK(wait([&] { return down(vk); }));
            const auto pressed_at = GetTickCount64();
            CHECK(wait([&] { return !down(vk); }));
            const auto up = GetTickCount64();
            const bool long_enough = up - pressed_at >= 500;
            // Cada vez abre um microfone só dela, que fecha ao soltar, mesmo que outra vez já tenha começado.
            // Fora de um ditado, o botão sem o Ctrl não é do Enuncy.
            const bool ctrl = rehearsal || vk != VK_XBUTTON1 || with_ctrl;
            if (long_enough && !wait([&] { return opens > seen_before; }, 1500)) { CHECK(!ctrl); continue; }
            const int mine = opens;
            // Quem fecha é a subida. Precisar de outro aperto é a gravação presa.
            const bool shut_alone = until([&] { return closes >= mine || down(vk); }, 1000) && closes >= mine;
            if (!shut_alone) std::printf("NÃO FECHOU ao soltar. Ctrl preso: %s\n", ctrl ? "sim" : "não");
            CHECK(shut_alone);
            if (long_enough) {
                std::printf("Ctrl %s, segurou %llu ms, abriu em %lld, fechou %lld depois de soltar. Windows: abrir %llu, fechar %llu\n", ctrl ? "sim" : "não", up - pressed_at,
                    static_cast<long long>(opened_at - pressed_at), static_cast<long long>(closed_at - up), open_time.load(), close_time.load());
                worst = (std::max)(worst, GetTickCount64() - up);
                ++done;
            }
            seen_before = mine;
        }
        std::printf("fechou até %llu ms depois de soltar\n", worst);
        guide.say(L"Muito bem. Solte tudo por um instante.");
        CHECK(calm(vk, 1200) && until(shut) && until([] { return scene().mood != Mood::recording; }) && over());
        for (int done = 0; done < times;) {
            count(tap_it, done);
            CHECK(wait([&] { return down(vk); }));
            const auto pressed_at = GetTickCount64();
            CHECK(wait([&] { return !down(vk); }));
            const bool quick = GetTickCount64() - pressed_at <= 250 && (rehearsal || vk != VK_XBUTTON1 || with_ctrl);
            if (!alone(vk, 400)) continue;
            CHECK(until(shut));
            if (!quick) { CHECK(over()); continue; }
            CHECK(resting() && scene().drafts.empty());
            ++done;
        }
        return true;
    };
    if (wants(L"segurar")) {
        CHECK(panes::press(hold) && until([] { return kept().starting == Starting::hold; }));
        CHECK(holding(VK_XBUTTON1, L"Ctrl + Mouse 4 (o botão lateral de trás)"));
        guide.say(L"Clique no botão Ctrl + Mouse 4 da linha Iniciar um ditado, e aperte F8.");
        CHECK(wait([] { return kept().shortcuts[0] == "F8"; }, 120000) && wait([] { return !down(VK_F8); }));
        CHECK(holding(VK_F8, L"F8"));
    }
    if (wants(L"duplo")) {
        if (kept().shortcuts[0] != "F8") {
            guide.say(L"Clique no botão da linha Iniciar um ditado, e aperte F8.");
            CHECK(wait([] { return kept().shortcuts[0] == "F8"; }, 120000) && wait([] { return !down(VK_F8); }));
        }
        CHECK(until([] { return panes::enabled(twice); }) && panes::press(twice) && until([] { return kept().starting == Starting::twice; }));
        for (int done = 0; done < times;) {
            count(L"UM toque só em F8, com uma pausa de um segundo entre eles. Nada pode abrir.", done);
            CHECK(wait([] { return down(VK_F8); }));
            const int before = opens;
            CHECK(wait([] { return !down(VK_F8); }));
            // Outro toque logo depois é um toque duplo de verdade, e não conta aqui.
            if (!alone(VK_F8, 700)) { CHECK(calm(VK_F8, 700) && over()); continue; }
            CHECK(opens == before && shut());
            ++done;
        }
        guide.say(L"Muito bem. Solte tudo por um instante.");
        CHECK(calm(VK_F8, 1200) && over());
        for (int done = 0; done < times;) {
            const int before = opens;
            count(L"DOIS toques rápidos em F8. O microfone abre e eu fecho.", done);
            CHECK(wait([&] { return opens == before + 1; }));
            CHECK(calm(VK_F8, 700) && over());
            ++done;
        }
    }
    if (wants(L"desligar")) {
        CHECK(panes::press(one_tap) && until([] { return kept().starting == Starting::tap; }));
        // A troca de antes deixou um escolhido, e quem diz qual desligar é a pessoa.
        if (!kept().microphone.empty()) {
            CHECK(unfold());
            CHECK(panes::press(choices().front()) && until([] { return kept().microphone.empty(); }));
        }
        guide.say(L"Na página, escolha em Aparelho o microfone que você consegue desligar ou desconectar.");
        CHECK(wait([] { return !kept().microphone.empty(); }, 120000));
        const auto chosen = kept().microphone;
        for (int i = 0; i < times; ++i) {
            guide.say(L"DESLIGUE ou desconecte esse microfone. " + std::to_wstring(i + 1) + L" de 10.");
            CHECK(wait([] { return panes::says(L"O aparelho escolhido sumiu"); }, 180000));
            const int before = opens, tries = refused;
            order_now(start);
            CHECK(wait([&] { return refused == tries + 1; }, 5000) && until([] { const auto now = scene(); return now.card && now.card->title == L"O microfone escolhido sumiu"; }));
            CHECK(opens == before && kept().microphone == chosen && over());
            guide.say(L"LIGUE ou conecte de novo. " + std::to_wstring(i + 1) + L" de 10.");
            CHECK(wait([] { return !panes::says(L"O aparelho escolhido sumiu"); }, 180000));
        }
        CHECK(until([] { return panes::enabled(testing); }));
    }
    CHECK(shut());
    return true;
}

inline int play(const std::set<std::wstring>& parts) {
    write_bytes(folder->file(Store::settings), with());
    adjust = [](Shell& shell) {
        shell.source = real({});
        shell.sources = real;
        if (rehearsal) return;
        shell.microphones = [](const std::string& chosen) { ++looks; return wasapi_microphones(chosen); };
        shell.mouse = true;
        shell.foreground = GetForegroundWindow;
        shell.bind = RegisterHotKey;
        shell.release = UnregisterHotKey;
        shell.reachable = desk_reachable;
        shell.hands.key = GetAsyncKeyState;
    };
    // O lugar em que a pessoa está não importa. As ordens do roteiro usam a janela em uso.
    facing = rehearsal ? reinterpret_cast<HWND>(42) : GetForegroundWindow();
    std::jthread helper;
    if (rehearsal) {
        plug({desk, built}, built.name);
        device.flowing = true;
        helper = std::jthread(robot);
    }
    Guide guide;
    Opened app;
    const bool ok = run(guide, parts);
    const bool left = app.close();
    std::printf("%s. %d aberturas, %d fechamentos, %d recusas\n", ok && left && shut() ? "passou" : "FALHOU", opens.load(), closes.load(), refused.load());
    guide.say(ok ? L"Pronto. O microfone está fechado. Obrigado!" : L"O roteiro parou. O microfone está fechado.");
    Sleep(4000);
    return ok && left && shut() ? 0 : 1;
}
} // namespace live
