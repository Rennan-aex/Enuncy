// Medidas de F6 com o Turbo real, só em bancada autorizada e fora do CTest.
// "profiles" mede os perfis e o que seria o Desempenho, retirado depois da medida, com voz sintética, sem microfone, em uma área de trabalho própria.
// "live" é o roteiro com uma pessoa, na tela em uso, com o microfone, a caixa de som e o fone. Só com ela avisada e o PC livre.
// A parte "sozinho" não precisa de ninguém: ela clica, leva o mouse, abre um Firefox vazio e fotografa.
// "rehearse" é o mesmo roteiro sem ninguém, com voz sintética no lugar do microfone, sem som, em uma área própria.
#include "scenes.hpp"
#include "clips.hpp"
#include "editor_window.hpp"
#include "field.hpp"
#include "opened.hpp"
#include "panel_window.hpp"
#include "resources.hpp"
#include "wasapi.hpp"

#include <deque>

namespace {
using Clock = std::chrono::steady_clock;
std::vector<float> voice;
std::atomic<bool> played = false;
std::atomic<int> opened = 0;

double since(Clock::time_point then) { return std::chrono::duration<double, std::milli>(Clock::now() - then).count(); }
// Memória da placa em uso por todo o computador, em MiB.
unsigned long long busy_mib() {
    FILE* pipe = _popen("nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits", "r");
    char text[64]{};
    if (pipe) { std::fgets(text, 64, pipe); _pclose(pipe); }
    return std::strtoull(text, nullptr, 10);
}
bool living(const wchar_t* image) {
    std::lock_guard lock(watch);
    for (std::size_t i = 0; i < children.size(); ++i) if (images[i] == image && WaitForSingleObject(children[i], 0) == WAIT_TIMEOUT) return true;
    return false;
}
std::string narrow(const std::wstring& text) {
    std::string out(text.size() * 3 + 1, 0);
    out.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr));
    return out;
}
struct Took { double recording = 0, text = 0; };
// Uma fala inteira. O fim é o texto definitivo à vista.
bool speak(Took& took) {
    const int before = opened;
    played = false;
    const auto began = Clock::now();
    press(start);
    CHECK(until([&] { return opened == before + 1 && shows(L"| Gravando |"); }, 60000));
    took.recording = since(began);
    CHECK(until([] { return played.load(); }, 60000));
    Sleep(100);
    const auto stopped = Clock::now();
    press(pause);
    CHECK(until([] { const auto now = scene(); return now.mood == Mood::paused && !now.text.empty() && now.provisional.empty(); }, 60000));
    took.text = since(stopped);
    return true;
}
struct Kind3 { const char* name; const char* power; const char* idle; const char* preload; const char* preview; const char* keep; };
constexpr Kind3 kinds[]{{"economico", "\"economy\"", "0", "false", "false", "false"}, {"equilibrado", "\"balanced\"", "300", "false", "true", "true"}, {"desempenho", "\"custom\"", "-1", "true", "true", "true"}};
// Tira os arquivos da memória do Windows, como logo depois de ligar o PC. Abrir sem buffer um arquivo que ninguém usa descarta as páginas dele.
void chill(const fs::path& engine) {
    for (const auto& root : {engine, engine / L"cuda"}) for (const auto& entry : fs::directory_iterator(root)) {
        const auto ending = entry.path().extension();
        if (!entry.is_regular_file() || (ending != L".bin" && ending != L".dll")) continue;
        const auto file = CreateFileW(entry.path().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, nullptr);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
}
bool profiles(const fs::path& engine, const std::vector<std::string>& clips, int times, bool cold) {
    // A primeira abertura confere o motor inteiro. As medidas usam o selo dela, como no uso normal.
    std::string seal;
    adjust = [](Shell& shell) {
        shell.memory = available_memory;
        shell.source = [] { ++opened; return std::make_unique<Player>(voice, played); };
    };
    write_bytes(folder->file(Store::settings), third({{"engine", json(engine)}}));
    {
        Opened app;
        CHECK(until([] { return shows(L"| Turbo |") && shows(L"| Repouso |"); }, 180000) && until([&] { seal = Preferences(folder->profile).current().engine.seal; return !seal.empty(); }));
        CHECK(app.close());
    }
    std::printf("clipe\tvez\tperfil\tpronto\tram_repouso\tplaca_repouso\tgravando_1\ttexto_1\tram_depois\tplaca_depois\tgravando_2\ttexto_2\n");
    for (const auto& clip : clips) {
        voice = upsample(load_pcm(clip));
        for (int i = 0; i < times; ++i) for (int k = 0; k < 3; ++k) {
            // A ordem roda, para nenhum perfil ir sempre depois do mesmo.
            const auto& kind = kinds[(k + i) % 3];
            write_bytes(folder->file(Store::settings), third({{"engine", json(engine)}, {"engineSeal", "\"" + seal + "\""}, {"power", kind.power}, {"idleSeconds", kind.idle}, {"preload", kind.preload}, {"preview", kind.preview}, {"keepReviewer", kind.keep}}));
            if (cold) chill(engine);
            const auto empty = busy_mib();
            const auto began = Clock::now();
            Opened app;
            CHECK(until([] { return shows(L"| Turbo |") && shows(L"| Repouso |"); }, 60000));
            const auto ready = since(began);
            // O mesmo tempo parado em todos. É o bastante para o Desempenho carregar.
            Sleep(cold ? 12000 : 6000);
            CHECK(living(speech_exe) == (std::string_view(kind.name) == "desempenho"));
            const auto quiet = current_burden();
            const auto card = busy_mib();
            Took first, second;
            CHECK(speak(first));
            const auto text = scene().text;
            press(cancel);
            CHECK(resting());
            Sleep(4000);
            const auto after = current_burden();
            const auto card_after = busy_mib();
            CHECK(speak(second) && scene().text == text);
            press(cancel);
            CHECK(resting() && app.close() && until(exited, 20000));
            std::printf("%s\t%d\t%s\t%.0f\t%llu\t%lld\t%.0f\t%.0f\t%llu\t%lld\t%.0f\t%.0f\n", fs::path(clip).stem().string().c_str(), i + 1, kind.name, ready, static_cast<unsigned long long>(quiet.ram ? quiet.ram->ours : 0),
                static_cast<long long>(card) - static_cast<long long>(empty), first.recording, first.text, static_cast<unsigned long long>(after.ram ? after.ram->ours : 0),
                static_cast<long long>(card_after) - static_cast<long long>(empty), second.recording, second.text);
            Sleep(1500);
        }
    }
    return true;
}

// ---------- o roteiro com uma pessoa ----------

namespace live {
bool rehearsal = false;
std::mutex guard;
std::wstring order;
int orders = 0;
std::atomic<int> opens = 0, closes = 0, rings = 0, robot_key = 0;
std::atomic<float> loudest = 0;
std::atomic<ULONGLONG> opened_at = 0, first_at = 0, rang_at = 0;
std::vector<float> taken;
bool shut() { return opens == closes; }
bool stopped() { return GetAsyncKeyState(VK_F12) < 0; }
bool down(int key) { return rehearsal ? robot_key == key : GetAsyncKeyState(key) < 0; }

// O microfone do produto, com uma cópia do que ele ouviu, em um canal, só na memória até o fim da frase.
class Kept final : public CaptureSource {
public:
    explicit Kept(std::unique_ptr<CaptureSource> source) : source_(std::move(source)) {}
    CaptureError open(SourceFormat& format) override {
        const auto error = source_->open(format);
        if (error != CaptureError::none) return error;
        format_ = format;
        { std::lock_guard lock(guard); taken.clear(); }
        loudest = 0;
        first_at = 0;
        opened_at = GetTickCount64();
        ++opens;
        return error;
    }
    SourceReading read() override {
        auto reading = source_->read();
        if (!reading.packet) return reading;
        if (!first_at) first_at = GetTickCount64();
        if (format_.encoding != SampleEncoding::float32) return reading;
        const auto& packet = *reading.packet;
        std::lock_guard lock(guard);
        for (std::size_t at = 0; at + 4 * format_.channels <= packet.data.size(); at += 4 * static_cast<std::size_t>(format_.channels)) {
            float value = 0;
            if (!packet.silent) std::memcpy(&value, packet.data.data() + at, 4);
            taken.push_back(value);
            if (std::abs(value) > loudest) loudest = std::abs(value);
        }
        return reading;
    }
    void close() override { source_->close(); ++closes; }
private:
    std::unique_ptr<CaptureSource> source_;
    SourceFormat format_{};
};
std::unique_ptr<CaptureSource> hear() {
    if (rehearsal) return std::make_unique<Kept>(std::make_unique<Player>(voice, played));
    return std::make_unique<Kept>(wasapi_source({}));
}
// Na parte da posição ninguém precisa falar, e o microfone fica fechado.
std::atomic<bool> mute = false;
const std::vector<float> hush(48000 * 600);
std::unique_ptr<CaptureSource> source() { return mute ? std::make_unique<Kept>(std::make_unique<Player>(hush, played)) : hear(); }
bool ring(const BYTE* wave) {
    if (wave) { ++rings; rang_at = GetTickCount64(); }
    return rehearsal || windows_sound(wave);
}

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
                InflateRect(&r, -24, -16);
                static const auto font = CreateFontW(-MulDiv(21, GetDpiForSystem(), 96), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                SelectObject(dc, font);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(255, 255, 255));
                wchar_t text[1024]{};
                GetWindowTextW(w, text, 1024);
                DrawTextW(dc, text, -1, &r, DT_WORDBREAK | DT_NOPREFIX);
                EndPaint(w, &paint);
                return 0;
            };
            type.hInstance = GetModuleHandleW(nullptr);
            type.lpszClassName = L"Enuncy.Roteiro.F6";
            RegisterClassW(&type);
            // Embaixo, à esquerda, longe de onde a janela do ditado abre.
            const int dpi = GetDpiForSystem();
            RECT area{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
            window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP, area.left + 24, area.bottom - 24 - MulDiv(250, dpi, 96), MulDiv(760, dpi, 96), MulDiv(250, dpi, 96), nullptr, nullptr, type.hInstance, nullptr);
            ShowWindow(window_, SW_SHOWNOACTIVATE);
            made_ = true;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
            DestroyWindow(window_);
        });
        while (!made_) Sleep(1);
    }
    ~Guide() { PostThreadMessageW(GetThreadId(thread_.native_handle()), WM_QUIT, 0, 0); thread_.join(); }
    void say(const std::wstring& text) {
        { std::lock_guard lock(guard); order = text; ++orders; }
        SetWindowTextW(window_, text.c_str());
        InvalidateRect(window_, nullptr, TRUE);
        SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        auto line = narrow(text);
        std::ranges::replace(line, '\n', ' ');
        std::printf("# %s\n", line.c_str());
    }
private:
    std::thread thread_;
    HWND window_{};
    std::atomic<bool> made_ = false;
};
constexpr Id patience = 600000;
template<class Check> bool wait(Check check, Id limit = patience) { return until([&] { return stopped() || check(); }, limit) && !stopped(); }
// Verdadeiro em F8, falso em F9, nada se a pessoa parou. A tecla precisa subir antes de valer de novo.
std::optional<bool> answer() {
    if (!wait([] { return !down(VK_F8) && !down(VK_F9); })) return {};
    std::optional<bool> said;
    if (!wait([&] { if (down(VK_F8)) said = true; else if (down(VK_F9)) said = false; return said.has_value(); })) return {};
    return wait([] { return !down(VK_F8) && !down(VK_F9); }) ? said : std::nullopt;
}
void act(unsigned action) {
    if (!rehearsal) facing = GetForegroundWindow();
    press(action);
}
bool over() { act(cancel); return resting() && until(shut); }
// Sem um clique da pessoa no menu, o Windows abre os painéis atrás do programa em uso. O roteiro traz para a frente.
bool raised() {
    const auto window = panes::window();
    if (!window) return false;
    if (IsIconic(window)) ShowWindow(window, SW_SHOWNOACTIVATE);
    for (const auto level : {HWND_TOPMOST, HWND_NOTOPMOST}) SetWindowPos(window, level, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    RECT box{};
    if (rehearsal || !GetWindowRect(window, &box)) return rehearsal;
    // Pontos longe do centro, onde a janela do ditado pode estar.
    return until([&] { return GetAncestor(WindowFromPoint({box.left + 60, box.bottom - 60}), GA_ROOT) == window && GetAncestor(WindowFromPoint({box.left + 60, box.top + 60}), GA_ROOT) == window; }, 3000);
}
// Um clique perdido em outro programa fecha o menu da bandeja. Vale tentar de novo.
bool page(const wchar_t* name) {
    for (int i = 0; i < 4; ++i) { if (panes::window() && IsIconic(panes::window())) raised(); if (panel(name) && raised()) return true; Sleep(500); }
    return false;
}
// As escolhas passam pelos painéis, que ficam minimizados fora da parte deles.
bool tuck() {
    if (!panes::window() && !page(visuals)) return false;
    ShowWindow(panes::window(), SW_SHOWMINNOACTIVE);
    return until([] { return IsIconic(panes::window()) != FALSE; });
}
void choose_act(PanelAct one) { PostMessageW(::tray, WM_APP + 7, static_cast<WPARAM>(one), 0); }
Look looked() { return LookFile(folder->file(Store::look)).current(); }

// Faz no ensaio o que a pessoa faria, com um tropeço de cada tipo.
void robot(std::stop_token stop) {
    int done = 0, reads = 0;
    const auto key = [](int vk) { robot_key = vk; Sleep(60); robot_key = 0; };
    while (!stop.stop_requested()) {
        Sleep(5);
        std::wstring text;
        int number = 0;
        { std::lock_guard lock(guard); text = order; number = orders; }
        if (number == done) continue;
        done = number;
        Sleep(120);
        const auto has = [&](std::wstring_view part) { return text.find(part) != text.npos; };
        if (has(L"leia em voz alta")) {
            // Na quinta leitura a pessoa diz que errou a anterior, e depois segue.
            if (++reads == 5) { key(VK_F9); continue; }
            press(start);
            if (!until([] { return shows(L"| Gravando |") && played.load(); }, 60000)) continue;
            Sleep(150);
            press(pause);
        } else if (has(L"Não fale nada")) press(start);
        else if (has(L"F8")) key(VK_F8);
    }
}

// ---- partes ----

RECT frame(HWND window) { RECT r{}; GetWindowRect(window, &r); return r; }
struct Picture { int width = 0, height = 0; std::vector<BYTE> bits; };
Picture shot(const RECT& r) {
    Picture made{r.right - r.left, r.bottom - r.top, {}};
    made.bits.resize(static_cast<std::size_t>(made.width) * made.height * 4);
    const auto screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen, made.width, made.height);
    const auto old = SelectObject(dc, bitmap);
    BitBlt(dc, 0, 0, made.width, made.height, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    SelectObject(dc, old);
    BITMAPINFO layout{};
    layout.bmiHeader = {sizeof(layout.bmiHeader), made.width, -made.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    GetDIBits(dc, bitmap, 0, made.height, made.bits.data(), &layout, DIB_RGB_COLORS);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return made;
}
fs::path out;
void store(const Picture& p, const std::string& name) {
    std::ofstream file(out / (name + ".bgra"), std::ios::binary);
    file.write(reinterpret_cast<const char*>(&p.width), 4).write(reinterpret_cast<const char*>(&p.height), 4).write(reinterpret_cast<const char*>(p.bits.data()), static_cast<std::streamsize>(p.bits.size()));
}
double light(COLORREF c) {
    const auto one = [](double v) { v /= 255; return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * one(GetRValue(c)) + .7152 * one(GetGValue(c)) + .0722 * one(GetBValue(c));
}
double contrast(COLORREF a, COLORREF b) { const auto x = light(a), y = light(b); return ((std::max)(x, y) + .05) / ((std::min)(x, y) + .05); }
void turn(int ms) {
    const auto end = GetTickCount64() + ms;
    while (GetTickCount64() < end) { for (MSG m{}; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m); Sleep(2); }
}
// A janela de verdade, com o desfoque do Windows, sobre uma janela preta, uma branca e uma listrada. Mede o fundo que aparece atrás do texto.
bool backdrop(Guide& guide) {
    guide.say(L"Medindo a transparência. A tela vai piscar em preto e branco por uns 30 segundos.\nNão precisa fazer nada.");
    bool good = true;
    // O que aparece por trás com 50%, no preto e no branco. Se for igual, a cor de teste não estava atrás da janela.
    std::map<Theme, std::vector<double>> tones_behind;
    std::printf("fundo\ttema\topacidade\tatras\tcor\tpior_contraste\n");
    for (const int back : {0, 255, 128}) {
        const auto behind = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        const auto paint = [&] { const auto dc = GetDC(behind); RECT r{}; GetClientRect(behind, &r); const auto brush = CreateSolidBrush(RGB(back, back, back)); FillRect(dc, &r, brush); DeleteObject(brush); ReleaseDC(behind, dc); };
        for (const auto theme : {Theme::light, Theme::dark}) for (const int percent : {50, 75, 93}) {
            Look look;
            look.theme = theme;
            look.opacity = percent;
            EditorWindow window;
            CHECK(window.create(look, {true, 0, front, SetForegroundWindow, windows_motion}));
            Scene scene;
            for (auto& one : scenes::all()) if (one.name == L"pausa"sv) scene = one.scene;
            CHECK(window.show(scene));
            turn(100);
            // Logo atrás da janela, no monitor em que ela abriu, com folga para o desfoque.
            const auto place = frame(window.window());
            CHECK(SetWindowPos(behind, window.window(), place.left - 200, place.top - 200, place.right - place.left + 400, place.bottom - place.top + 400, SWP_NOACTIVATE | SWP_SHOWWINDOW));
            turn(50);
            paint();
            turn(900);
            const auto picture = shot(frame(window.window()));
            store(picture, "fundo-" + std::to_string(back) + (theme == Theme::light ? "-c-" : "-e-") + std::to_string(percent));
            // A cor que mais aparece é a do fundo.
            std::map<COLORREF, int> colors;
            for (std::size_t i = 0; i + 3 < picture.bits.size(); i += 4) ++colors[RGB(picture.bits[i + 2], picture.bits[i + 1], picture.bits[i])];
            const auto most = std::ranges::max_element(colors, {}, [](const auto& c) { return c.second; })->first;
            const auto p = veil(theme == Theme::light ? light_palette() : dark_palette(), percent);
            double worst = 99;
            for (const auto text : {p.ink, p.dim, p.blue, p.attention, p.recording}) worst = (std::min)(worst, contrast(text, most));
            const double alpha = percent / 100.;
            if (percent == 50 && back != 128) tones_behind[theme].push_back((GetGValue(most) - GetGValue(p.back) * alpha) / (1 - alpha));
            std::printf("%d\t%s\t%d\t%.0f\t%d,%d,%d\t%.2f\n", back, theme == Theme::light ? "claro" : "escuro", percent, percent == 100 ? -1. : (GetGValue(most) - GetGValue(p.back) * alpha) / (1 - alpha),
                GetRValue(most), GetGValue(most), GetBValue(most), worst);
            // Numa área de trabalho que não está na tela, o Windows não compõe nada.
            if (!rehearsal && worst < 4.5) good = false;
        }
        DestroyWindow(behind);
        turn(50);
    }
    if (!rehearsal) for (const auto& [theme, tones] : tones_behind) if (std::abs(tones[0] - tones[1]) < 5) { std::printf("A COR DE TESTE NAO APARECEU ATRAS\n"); return false; }
    if (!good) std::printf("CONTRASTE ABAIXO DE 4,5\n");
    return good;
}
bool ask_person(Guide& guide, const std::wstring& text, const char* name) {
    guide.say(text + L"\n\nF8: está certo.   F9: algo está errado.   F12: parar tudo.");
    const auto said = answer();
    if (said) std::printf("resposta\t%s\t%s\n", name, *said ? "certo" : "ERRADO");
    return said.has_value();
}
bool pages(Guide& guide) {
    CHECK(page(visuals));
    for (const auto [act_now, name] : {std::pair{PanelAct::theme_light, "claro"}, {PanelAct::theme_dark, "escuro"}}) {
        choose_act(act_now);
        Sleep(700);
        CHECK(page(visuals));
        store(shot(frame(panes::window())), std::string("pagina-aparencia-") + name);
        CHECK(page(powers));
        Sleep(2500);
        store(shot(frame(panes::window())), std::string("pagina-desempenho-") + name);
    }
    choose_act(PanelAct::theme_system);
    CHECK(page(visuals));
    mute = true;
    act(start);
    CHECK(until([] { return shows(L"| Gravando |"); }));
    CHECK(ask_person(guide, L"PÁGINA Aparência e sons, com a janela do ditado aberta ao lado. O microfone está fechado.\nTroque o tema e arraste a opacidade. A janela muda junto, na hora?", "aparencia"));
    CHECK(over());
    CHECK(page(powers) && ask_person(guide, L"PÁGINA Desempenho. Leia e troque de perfil à vontade.\nEla faz sentido, e nada está cortado ou desalinhado?", "desempenho"));
    // O resto do roteiro usa os padrões, seja qual for a escolha dela.
    choose_act(PanelAct::theme_system);
    choose_act(PanelAct::power_balanced);
    mute = false;
    return tuck();
}
bool places(Guide& guide) {
    CHECK(tuck());
    mute = true;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const auto api = field::automation();
    CHECK(api);
    int unknown = 0;
    for (int i = 0; i < 6; ++i) {
        const bool mouse = i >= 3;
        choose_act(mouse ? PanelAct::place_pointer : PanelAct::place_field);
        CHECK(until([&] { return looked().placing == (mouse ? Placing::pointer : Placing::field); }));
        guide.say(L"POSIÇÃO, " + std::to_wstring(i + 1) + L" de 6, perto do " + (mouse ? L"mouse" : L"campo") + L". Não fale nada, o microfone está fechado.\n" + (mouse ? L"Clique em um campo de texto, leve o mouse para onde quiser, também no outro monitor, e aperte Ctrl + Mouse 4." : L"Clique dentro de um campo de texto, de preferência um diferente a cada vez, também no outro monitor, e aperte Ctrl + Mouse 4."));
        const int before = opens;
        // Onde o mouse estava quando a janela abriu.
        POINT held{};
        CHECK(wait([&] { if (!IsWindowVisible(editor)) GetCursorPos(&held); return opens > before && shows(L"| Gravando |") && IsWindowVisible(editor); }));
        Sleep(400);
        const auto at = frame(editor);
        const auto target = GetForegroundWindow();
        const auto spot = target ? field::spot_of(api.Get(), target) : std::nullopt;
        MONITORINFO info{sizeof(info), {}, {}, 0};
        GetMonitorInfoW(MonitorFromRect(&at, MONITOR_DEFAULTTONEAREST), &info);
        const bool inside = at.left >= info.rcWork.left && at.top >= info.rcWork.top && at.right <= info.rcWork.right && at.bottom <= info.rcWork.bottom;
        RECT both{};
        const bool known = spot && !IsRectEmpty(&*spot), covers = known && IntersectRect(&both, &at, &*spot);
        const bool same_screen = MonitorFromRect(&at, MONITOR_DEFAULTTONEAREST) == (mouse ? MonitorFromPoint(held, MONITOR_DEFAULTTONEAREST) : MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST));
        unknown += !known;
        Sleep(2500);
        const auto later = frame(editor);
        const bool still = later.left == at.left && later.right == at.right && (later.top == at.top || later.bottom == at.bottom);
        // Só as posições, sem o nome do programa nem o texto.
        const RECT f = spot.value_or(RECT{});
        std::printf("posicao\t%s\tjanela %ld,%ld,%ld,%ld\tcampo %ld,%ld,%ld,%ld\tmouse %ld,%ld\t%s\t%s\t%s\t%s\n", mouse ? "mouse" : "campo", at.left, at.top, at.right, at.bottom, f.left, f.top, f.right, f.bottom, held.x, held.y,
            known ? covers ? "COBRE" : "livre" : "desconhecido", inside ? "na tela" : "FORA", still ? "parada" : "ANDOU", same_screen ? "mesmo monitor" : "OUTRO MONITOR");
        CHECK(inside && still);
        CHECK(ask_person(guide, L"A janela abriu em um bom lugar, no monitor certo?", "posicao") && over());
    }
    std::printf("sem campo conhecido: %d de 6\n", unknown);
    choose_act(PanelAct::place_fixed);
    mute = false;
    return until([] { return looked().placing == Placing::fixed; });
}
std::vector<std::wstring> words(const std::wstring& text) {
    std::vector<std::wstring> all;
    std::wstring word;
    for (const wchar_t c : text + L" ") {
        if (IsCharAlphaNumericW(c)) word += static_cast<wchar_t>(towlower(c));
        else if (!word.empty()) all.push_back(std::exchange(word, {}));
    }
    return all;
}
// ---- sem ninguém ----
// O próprio roteiro clica, leva o mouse e fotografa. Uma janela dele cobre cada monitor, e as fotos só mostram o que é dele.
class Stage {
public:
    struct Side { RECT work{}; HWND window{}, fields[3]{}; };
    std::vector<Side> sides;
    Stage() {
        thread_ = std::thread([this] {
            WNDCLASSW type{};
            type.lpfnWndProc = [](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT {
                if (m != WM_PAINT) return DefWindowProcW(w, m, a, b);
                PAINTSTRUCT paint;
                const auto dc = BeginPaint(w, &paint);
                RECT r;
                GetClientRect(w, &r);
                // Faixas de cores fortes, escuras e claras, para a transparência aparecer.
                constexpr COLORREF colors[]{RGB(0x12, 0x24, 0x4a), RGB(0xd8, 0x3a, 0x2a), RGB(0xf4, 0xf4, 0xf0), RGB(0x10, 0x10, 0x12), RGB(0x1d, 0x9a, 0x5b), RGB(0xf2, 0xb8, 0x1c)};
                for (int x = 0, i = 0; x < r.right; x += 160, ++i) {
                    const RECT band{x, 0, x + 160, r.bottom};
                    const auto brush = CreateSolidBrush(colors[i % 6]);
                    FillRect(dc, &band, brush);
                    DeleteObject(brush);
                }
                EndPaint(w, &paint);
                return 0;
            };
            type.hInstance = GetModuleHandleW(nullptr);
            type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            type.lpszClassName = L"Enuncy.Palco.F6";
            RegisterClassW(&type);
            EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, RECT*, LPARAM self) -> BOOL {
                MONITORINFO info{sizeof(info), {}, {}, 0};
                if (GetMonitorInfoW(monitor, &info)) reinterpret_cast<Stage*>(self)->sides.push_back({info.rcWork, {}, {}});
                return TRUE;
            }, reinterpret_cast<LPARAM>(this));
            for (auto& side : sides) {
                const auto& r = side.work;
                const int w = r.right - r.left, h = r.bottom - r.top;
                side.window = CreateWindowExW(0, L"Enuncy.Palco.F6", L"Teste do Enuncy", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, r.left, r.top, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
                const int tops[]{40, h / 2, h - 70};
                for (int i = 0; i < 3; ++i) side.fields[i] = CreateWindowExW(0, L"EDIT", L"Campo de teste", WS_CHILD | WS_VISIBLE | WS_BORDER, w / 6, tops[i], w / 2, 30, side.window, nullptr, GetModuleHandleW(nullptr), nullptr);
            }
            made_ = true;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
            for (auto& side : sides) DestroyWindow(side.window);
        });
        while (!made_) Sleep(1);
    }
    ~Stage() { PostThreadMessageW(GetThreadId(thread_.native_handle()), WM_QUIT, 0, 0); thread_.join(); }
private:
    std::thread thread_;
    std::atomic<bool> made_ = false;
};
POINT sent{};
// Verdadeiro enquanto ninguém mais mexe no mouse.
bool alone() { POINT now{}; return rehearsal || (GetCursorPos(&now) && std::abs(now.x - sent.x) <= 2 && std::abs(now.y - sent.y) <= 2); }
void go(POINT to) { sent = to; if (!rehearsal) SetCursorPos(to.x, to.y); Sleep(60); }
void button(DWORD flag) {
    if (rehearsal) return;
    INPUT one{};
    one.type = INPUT_MOUSE;
    one.mi.dwFlags = flag;
    SendInput(1, &one, sizeof(one));
    Sleep(40);
}
void click(POINT at) { go(at); button(MOUSEEVENTF_LEFTDOWN); button(MOUSEEVENTF_LEFTUP); }
POINT middle(const RECT& r) { return {(r.left + r.right) / 2, (r.top + r.bottom) / 2}; }
LONG apart(const RECT& r, const RECT& other) { return (std::max)({r.left - other.right, other.left - r.right, r.top - other.bottom, other.top - r.bottom, 0l}); }
// Uma abertura, com tudo o que dá para conferir sem uma pessoa.
bool opens_well(const Stage& stage, IUIAutomation* api, HWND target, POINT mouse, bool by_mouse, const std::string& name) {
    const auto want = by_mouse ? Placing::pointer : Placing::field;
    if (looked().placing != want) choose_act(by_mouse ? PanelAct::place_pointer : PanelAct::place_field);
    CHECK(until([&] { return looked().placing == want; }) && !stopped());
    go(mouse);
    if (rehearsal) facing = target;
    CHECK(rehearsal || GetForegroundWindow() == target);
    const auto spot = field::spot_of(api, target);
    act(start);
    CHECK(until([] { return shows(L"| Gravando |") && IsWindowVisible(editor); }));
    Sleep(rehearsal ? 50 : 450);
    const auto at = frame(editor);
    const auto monitor = MonitorFromPoint(middle(at), MONITOR_DEFAULTTONEAREST);
    // Sem saber onde está o campo, vale o monitor do programa.
    const bool known = by_mouse || (spot && !IsRectEmpty(&*spot));
    const RECT ends = by_mouse ? RECT{mouse.x, mouse.y, mouse.x + 1, mouse.y + 1} : known ? *spot : frame(target);
    MONITORINFO info{sizeof(info), {}, {}, 0};
    GetMonitorInfoW(monitor, &info);
    const auto& work = info.rcWork;
    const bool inside = at.left >= work.left && at.top >= work.top && at.right <= work.right && at.bottom <= work.bottom;
    const bool right = monitor == MonitorFromPoint(middle(ends), MONITOR_DEFAULTTONEAREST);
    RECT both{};
    const bool covers = spot && IntersectRect(&both, &at, &*spot);
    const auto far_from = apart(at, ends);
    const bool good = inside && right && !covers && (!known || far_from <= 60) && alone() && (rehearsal || GetForegroundWindow() == target);
    const RECT f = spot.value_or(RECT{});
    std::printf("sozinho\t%s\t%s\tjanela %ld,%ld,%ld,%ld\tcampo %ld,%ld,%ld,%ld\tmouse %ld,%ld\tdistancia %ld\t%s\t%s\t%s\t%s\t%s\n", name.c_str(), by_mouse ? "mouse" : "campo", at.left, at.top, at.right, at.bottom, f.left, f.top, f.right, f.bottom,
        mouse.x, mouse.y, far_from, inside ? "na tela" : "FORA", right ? "monitor certo" : "OUTRO MONITOR", covers ? "COBRE" : "livre", alone() ? "" : "MEXERAM NO MOUSE", good ? "certo" : "ERRADO");
    if (!rehearsal) for (std::size_t i = 0; i < stage.sides.size(); ++i) store(shot(stage.sides[i].work), "s-" + name + "-m" + std::to_string(i + 1));
    CHECK(over() && alone());
    return rehearsal || good;
}
// O Firefox com um perfil vazio e temporário, sem nada da pessoa.
bool firefox(const Stage& stage, IUIAutomation* api) {
    const fs::path program = L"C:/Program Files/Mozilla Firefox/firefox.exe", profile = out / L"firefox";
    if (rehearsal || !fs::exists(program)) return true;
    fs::create_directories(profile);
    write_bytes(profile / L"user.js", "user_pref(\"browser.shell.checkDefaultBrowser\",false);user_pref(\"browser.aboutwelcome.enabled\",false);user_pref(\"datareporting.policy.dataSubmissionEnabled\",false);"
        "user_pref(\"toolkit.telemetry.enabled\",false);user_pref(\"app.update.enabled\",false);user_pref(\"network.captive-portal-service.enabled\",false);user_pref(\"termsofuse.bypassNotification\",true);user_pref(\"network.proxy.type\",1);user_pref(\"network.proxy.http\",\"127.0.0.1\");user_pref(\"network.proxy.http_port\",9);user_pref(\"network.proxy.ssl\",\"127.0.0.1\");user_pref(\"network.proxy.ssl_port\",9);");
    const auto windows = [] { std::set<HWND> all; for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"MozillaWindowClass", nullptr));) if (IsWindowVisible(w)) all.insert(w); return all; };
    const auto before = windows();
    std::wstring line = L"\"" + program.wstring() + L"\" -no-remote -profile \"" + profile.wstring() + L"\" -new-window about:blank";
    STARTUPINFOW info{sizeof(info)};
    PROCESS_INFORMATION made{};
    // Tudo o que ele abrir acaba junto com este grupo.
    const auto job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
    CHECK(CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &info, &made));
    AssignProcessToJobObject(job, made.hProcess);
    ResumeThread(made.hThread);
    CloseHandle(made.hThread);
    CloseHandle(made.hProcess);
    HWND window{};
    bool good = until([&] { for (const auto w : windows()) if (!before.contains(w)) window = w; return window != nullptr; }, 20000);
    Sleep(3000);
    for (std::size_t i = 0; good && i < stage.sides.size(); ++i) {
        const auto& r = stage.sides[i].work;
        ShowWindow(window, SW_RESTORE);
        SetWindowPos(window, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, 0);
        Sleep(800);
        ComPtr<IUIAutomationElement> root, bar;
        ComPtr<IUIAutomationCondition> named;
        VARIANT id{};
        id.vt = VT_BSTR;
        id.bstrVal = SysAllocString(L"urlbar-input");
        api->ElementFromHandle(window, &root);
        api->CreatePropertyCondition(UIA_AutomationIdPropertyId, id, &named);
        VariantClear(&id);
        RECT box{};
        good = until([&] { return root && SUCCEEDED(root->FindFirst(TreeScope_Descendants, named.Get(), &bar)) && bar && SUCCEEDED(bar->get_CurrentBoundingRectangle(&box)) && !IsRectEmpty(&box); }, 10000);
        if (!good) { std::printf("barra do Firefox nao encontrada\n"); break; }
        for (const bool by_mouse : {true, false}) {
            click(middle(box));
            Sleep(500);
            good = opens_well(stage, api, window, {(r.left + r.right) / 3, r.top + (r.bottom - r.top) * 3 / 5}, by_mouse, "firefox-" + std::to_string(i + 1) + (by_mouse ? "-mouse" : "-campo")) && good;
        }
    }
    if (window) PostMessageW(window, WM_CLOSE, 0, 0);
    Sleep(1500);
    CloseHandle(job);
    Sleep(500);
    std::error_code ignored;
    fs::remove_all(profile, ignored);
    return good;
}
bool solo() {
    CHECK(tuck());
    mute = true;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const auto api = field::automation();
    CHECK(api);
    POINT home{};
    GetCursorPos(&home);
    bool good = true;
    {
        Stage stage;
        Sleep(300);
        for (std::size_t i = 0; i < stage.sides.size(); ++i) for (int f = 0; f < 3; ++f) for (int kind = 0; kind < 3; ++kind) {
            // 0: mouse no mesmo monitor. 1: mouse no outro. 2: perto do campo, com o mouse no outro.
            if (kind == 1 && stage.sides.size() < 2) continue;
            const auto& side = stage.sides[i];
            const auto& there = kind ? stage.sides[(i + 1) % stage.sides.size()].work : side.work;
            const int w = there.right - there.left, h = there.bottom - there.top;
            const POINT spots[]{{there.left + w / 2, there.top + h * 3 / 5}, {there.right - 30, there.bottom - 30}, {there.left + 40, there.top + h / 5}};
            if (rehearsal) { SendMessageW(side.window, WM_ACTIVATE, WA_ACTIVE, 0); }
            else {
                click(middle(frame(side.fields[f])));
                CHECK(until([&] { return GetForegroundWindow() == side.window; }, 2000));
            }
            const char* const kinds_[]{"mesmo", "outro", "campo"};
            good = opens_well(stage, api.Get(), side.window, spots[f], kind != 2, "m" + std::to_string(i + 1) + "-" + std::to_string(f + 1) + "-" + kinds_[kind]) && good;
        }
        good = firefox(stage, api.Get()) && good;
        // A opacidade, com o mouse no controle de verdade e a janela do ditado sobre as faixas.
        const auto& work = stage.sides[0].work;
        for (const auto theme : {Theme::light, Theme::dark}) {
            choose_act(theme == Theme::light ? PanelAct::theme_light : PanelAct::theme_dark);
            if (looked().placing != Placing::pointer) choose_act(PanelAct::place_pointer);
            CHECK(until([&] { return looked().theme == theme && looked().placing == Placing::pointer; }));
            CHECK(page(visuals));
            go({work.left + 30, work.top + 30});
            act(start);
            CHECK(until([] { return shows(L"| Gravando |") && IsWindowVisible(editor); }));
            RECT rail{};
            for (const auto& seen : panes::all()) if (seen.type == UIA_SliderControlTypeId) seen.element->get_CurrentBoundingRectangle(&rail);
            CHECK(rehearsal || !IsRectEmpty(&rail));
            for (const int percent : {100, 93, 75, 50}) {
                if (rehearsal) continue;
                const LONG low = rail.left + 9, high = rail.right - 9;
                go({low + (high - low) * (looked().opacity - 50) / 50, middle(rail).y});
                button(MOUSEEVENTF_LEFTDOWN);
                go({low + (high - low) * (percent - 50) / 50, middle(rail).y});
                button(MOUSEEVENTF_LEFTUP);
                CHECK(until([&] { return std::abs(looked().opacity - percent) <= 1; }, 3000) && !stopped());
                Sleep(500);
                const auto name = std::string("opaco-") + (theme == Theme::light ? "claro-" : "escuro-") + std::to_string(percent);
                store(shot(frame(editor)), name);
                if (percent == 50) store(shot(work), name + "-tela");
                std::printf("opacidade\t%s\tguardada %d\n", name.c_str(), looked().opacity);
            }
            CHECK(over() && tuck());
        }
    }
    if (!rehearsal) SetCursorPos(home.x, home.y);
    mute = false;
    choose_act(PanelAct::theme_system);
    choose_act(PanelAct::place_fixed);
    return good;
}
struct Diff { int made = 0, lost = 0, changed = 0; };
// Palavras criadas, apagadas e trocadas, pelo menor número de mudanças.
Diff compare(const std::vector<std::wstring>& want, const std::vector<std::wstring>& got) {
    std::vector<std::vector<int>> cost(want.size() + 1, std::vector<int>(got.size() + 1));
    for (std::size_t i = 0; i <= want.size(); ++i) for (std::size_t j = 0; j <= got.size(); ++j)
        cost[i][j] = !i ? static_cast<int>(j) : !j ? static_cast<int>(i) : (std::min)({cost[i - 1][j] + 1, cost[i][j - 1] + 1, cost[i - 1][j - 1] + (want[i - 1] != got[j - 1])});
    Diff made;
    for (std::size_t i = want.size(), j = got.size(); i || j;) {
        if (i && j && cost[i][j] == cost[i - 1][j - 1] + (want[i - 1] != got[j - 1])) made.changed += want[i - 1] != got[j - 1], --i, --j;
        else if (i && cost[i][j] == cost[i - 1][j] + 1) ++made.lost, --i;
        else ++made.made, --j;
    }
    return made;
}
bool phrases(Guide& guide, const std::vector<std::wstring>& texts, const std::vector<std::vector<float>>& voices, const wchar_t* where, bool headset) {
    for (;;) {
        guide.say(std::wstring(headset ? L"FONE. Coloque o fone e deixe o som do Windows sair por ele." : L"CAIXA DE SOM. Deixe o som do Windows sair pela caixa de som, no volume de sempre.") +
            L"\nConfira também se o microfone padrão do Windows é o que você quer usar.\n\nF8: toque o som de exemplo.   F12: parar tudo.");
        if (!answer()) return false;
        const int before = rings;
        ring(nullptr);
        static const auto example = cue_wave(Cue::ready);
        ring(example.data());
        CHECK(rings == before + 1);
        guide.say(L"Ouviu o som, curto e baixo, " + std::wstring(headset ? L"no fone" : L"na caixa de som") + L"?\n\nF8: ouvi.   F9: não ouvi, voltar.   F12: parar tudo.");
        const auto said = answer();
        if (!said) return false;
        if (*said) break;
    }
    CHECK(tuck());
    int silent_ones = 0, tries = 0;
    std::vector<int> turns(texts.size());
    for (std::size_t i = 0; i < texts.size();) {
        // Metade com o aviso. Quem teve na caixa não tem no fone, e cada frase é lida dos dois jeitos.
        const bool on = (i % 2 == 0) != headset;
        if (looked().sounds[0] != on) choose_act(PanelAct::sound_ready);
        CHECK(until([&] { return looked().sounds[0] == on; }));
        if (rehearsal) voice = voices[i];
        guide.say(std::wstring(where) + L", frase " + std::to_wstring(i + 1) + L" de " + std::to_wstring(texts.size()) + L". Aperte Ctrl + Mouse 4, espere aparecer Gravando" + (on ? L" e tocar o som" : L"") +
            L", leia em voz alta e aperte Mouse 4.\n\n" + texts[i] + L"\n\n" + (i ? L"F9: errei ao ler a anterior, repetir.   " : L"") + L"F12: parar tudo.");
        const int before = opens, rung = rings;
        bool again = false;
        CHECK(wait([&] { again = i && down(VK_F9); return again || opens > before; }));
        if (again) {
            CHECK(wait([] { return !down(VK_F9); }));
            --i;
            std::printf("refazer\t%ls\t%zu\n", where, i + 1);
            continue;
        }
        CHECK(wait([] { return shut(); }));
        if (!until([] { const auto now = scene(); return now.mood == Mood::error || (now.mood == Mood::paused && now.provisional.empty()); }, 30000)) return false;
        Sleep(200);
        const auto now = scene();
        std::vector<float> sound;
        { std::lock_guard lock(guard); sound = taken; }
        ++tries;
        char name[64];
        sprintf_s(name, "%s-%02zu-%d-%s", headset ? "fone" : "caixa", i + 1, ++turns[i], on ? "com" : "sem");
        { std::ofstream file(out / (std::string(name) + ".f32"), std::ios::binary); file.write(reinterpret_cast<const char*>(sound.data()), static_cast<std::streamsize>(sound.size() * 4)); }
        const auto diff = compare(words(texts[i]), words(now.text));
        std::printf("frase\t%s\tcriou %d\tapagou %d\ttrocou %d\tpico %.3f\t%.1f s\ttoques %d\tprimeiro quadro +%lld ms, som +%lld ms\t%s\t%s\n", name, diff.made, diff.lost, diff.changed, loudest.load(), sound.size() / 48000.,
            rings - rung, static_cast<long long>(first_at - opened_at), on ? static_cast<long long>(rang_at - first_at) : -1ll, narrow(texts[i]).c_str(), narrow(now.text).c_str());
        CHECK(rings - rung == (on ? 1 : 0));
        CHECK(over());
        if (now.text.empty() || loudest < .003f) {
            CHECK(++silent_ones < 3);
            guide.say(L"Não ouvi nada nessa. Vamos repetir. Se acontecer de novo, confira o microfone padrão do Windows.");
            Sleep(rehearsal ? 100 : 2500);
            continue;
        }
        silent_ones = 0;
        ++i;
    }
    std::printf("%ls: %d leituras\n", where, tries);
    return true;
}
bool run(const std::set<std::wstring>& parts, const std::vector<std::wstring>& texts, const std::vector<std::vector<float>>& voices) {
    const auto wants = [&](const wchar_t* part) { return parts.empty() || parts.contains(part); };
    Guide guide;
    const auto finish = [&](bool ok) {
        guide.say(ok ? L"Pronto. O microfone está fechado e os sons terminaram. Obrigado!" : L"O roteiro parou. O microfone está fechado. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 200 : 5000);
        return ok;
    };
    // Um contraste baixo não impede o resto da sessão, e fica escrito.
    const bool legible = !wants(L"fundo") || backdrop(guide);
    Opened app;
    const auto all = [&] {
        CHECK(until([] { return shows(L"| Turbo |") && shows(L"| Repouso |"); }, 180000) && until([] { return !Preferences(folder->profile).current().engine.seal.empty(); }, 30000) && !opens);
        if (wants(L"paginas")) CHECK(pages(guide));
        if (wants(L"lugar")) CHECK(places(guide));
        if (parts.contains(L"sozinho")) {
            guide.say(L"TESTE SEM VOCÊ, por um ou dois minutos. Não mexa no mouse nem no teclado.\n\nF12: parar tudo.");
            CHECK(solo());
        }
        if (wants(L"caixa")) CHECK(phrases(guide, texts, voices, L"CAIXA DE SOM", false));
        if (wants(L"fone")) CHECK(phrases(guide, texts, voices, L"FONE", true));
        return true;
    };
    const bool ok = all();
    if (stopped()) std::printf("parado pela pessoa\n");
    return finish(app.close() && shut() && ok) && legible;
}
int play(const fs::path& engine, const fs::path& where, const fs::path& list, const std::set<std::wstring>& parts) {
    out = where;
    fs::create_directories(out);
    std::vector<std::wstring> texts;
    std::vector<std::vector<float>> voices;
    std::ifstream file(list, std::ios::binary);
    for (std::string line; texts.size() < 20 && std::getline(file, line);) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        line = line.substr(line.find('\t') + 1);
        std::wstring text(line.size(), 0);
        text.resize(MultiByteToWideChar(CP_UTF8, 0, line.data(), static_cast<int>(line.size()), text.data(), static_cast<int>(text.size())));
        texts.push_back(text);
        char name[16];
        sprintf_s(name, "%03zu.pcm", texts.size());
        if (rehearsal) voices.push_back(upsample(load_pcm(list.parent_path() / "vozes" / name)));
    }
    if (texts.size() != 20) return 4;
    write_bytes(folder->file(Store::settings), third({{"engine", json(engine)}}));
    adjust = [](Shell& shell) {
        shell.memory = available_memory;
        shell.burden = current_burden;
        shell.source = source;
        shell.sources = [](const std::string&) -> SourceFactory { return source; };
        shell.sound = ring;
        if (rehearsal) return;
        shell.mouse = true;
        shell.foreground = GetForegroundWindow;
        shell.bind = RegisterHotKey;
        shell.release = UnregisterHotKey;
        shell.reachable = desk_reachable;
        shell.hands.key = GetAsyncKeyState;
    };
    facing = rehearsal ? reinterpret_cast<HWND>(42) : GetForegroundWindow();
    std::jthread helper;
    if (rehearsal) helper = std::jthread(robot);
    const bool ok = run(parts, texts, voices);
    std::printf("%s. %d aberturas, %d fechamentos, %d sons\n", ok && shut() ? "passou" : "FALHOU", opens.load(), closes.load(), rings.load());
    return ok && shut() ? 0 : 1;
}
} // namespace live
} // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 5) return 2;
    const std::wstring_view mode = argv[1];
    // Quem chama cria a área de trabalho. Na tela em uso, só abre o roteiro com a pessoa.
    wchar_t place[128]{};
    const bool in_use = !GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, place, sizeof(place), nullptr) || !_wcsicmp(place, L"Default");
    if (in_use != (mode == L"live")) return 3;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Folder mine;
    folder = &mine;
    if (mode == L"live" || mode == L"rehearse") {
        live::rehearsal = mode == L"rehearse";
        return live::play(argv[2], argv[3], argv[4], {argv + 5, argv + argc});
    }
    if (mode != L"profiles" && mode != L"cold") return 2;
    std::vector<std::string> clips;
    for (int i = 4; i < argc; ++i) clips.push_back(fs::path(argv[i]).string());
    const bool ok = profiles(argv[2], clips, _wtoi(argv[3]), mode == L"cold");
    std::printf("%s\n", ok ? "completo" : "PAROU");
    return ok ? 0 : 1;
}
