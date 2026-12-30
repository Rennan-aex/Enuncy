// Janela do editor em uma área de trabalho própria, com texto fictício. Nada aparece na tela em uso.
// "pictures <pasta>" grava cada estado para comparar com o protótipo.
#include "editor_window.hpp"
#include "scenes.hpp"

#include <cstdio>
#include <string_view>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

// Roteiro na tela em uso, em editor_live.cpp. Exige autorização.
int live(const std::wstring& part, const std::wstring& folder);

namespace {
void pump(int ms = 0) {
    const auto end = GetTickCount64() + ms;
    do {
        for (MSG msg{}; PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&msg);
        if (ms) Sleep(2);
    } while (GetTickCount64() < end);
}
RECT frame(const EditorWindow& editor) {
    RECT r{};
    GetWindowRect(editor.window(), &r);
    return r;
}
scenes::Sample sample(std::wstring_view name) {
    for (auto& s : scenes::all()) if (s.name == name) return s;
    return {};
}
// only escolhe as cenas pelo começo do nome.
bool pictures(const std::wstring& folder, UINT dpi, const std::wstring& only) {
    for (const auto theme : {Theme::light, Theme::dark})
        for (auto& s : scenes::all()) {
            if (!std::wstring_view(s.name).starts_with(only)) continue;
            EditorWindow editor;
            Look look;
            look.theme = theme;
            look.compact = s.compact, look.as_left = true;
            look.width = s.width;
            CHECK(editor.create(look, {false, dpi}));
            const auto shots = editor.still(s.scene, s.history, 1.2);
            CHECK(!shots.empty());
            int index = 0;
            for (const auto& shot : shots) {
                const auto path = folder + L"\\" + s.name + (theme == Theme::light ? L"-light-" : L"-dark-") + std::to_wstring(index++) + L"_" +
                    std::to_wstring(shot.image.width) + L"_" + std::to_wstring(shot.image.height) + L"_" +
                    std::to_wstring(shot.at.x - shots[0].at.x) + L"_" + std::to_wstring(shot.at.y - shots[0].at.y) + L"_.bgra";
                FILE* file{};
                CHECK(!_wfopen_s(&file, path.c_str(), L"wb"));
                std::fwrite(shot.image.data.data(), 1, shot.image.data.size(), file);
                std::fclose(file);
            }
        }
    return true;
}

// Troca o texto da cena pela da sessão real, com fonte própria do teste.
struct Bench {
    EditorWindow editor;
    std::vector<std::pair<Command, unsigned>> asked;
    std::vector<Look> kept;
    bool ready = false;
    // As cenas de sempre, no tamanho pedido. O tamanho que muda sozinho é de small_app.hpp.
    explicit Bench(Look look = {}, EditorWindow::Options options = {false, 96}) {
        look.as_left = true;
        ready = editor.create(look, options);
        editor.ask = [this](Command command, unsigned generation) { asked.push_back({command, generation}); };
        editor.keep = [this](const Look& next) { kept.push_back(next); };
    }
    // Espera o movimento de abertura terminar.
    bool open(const Scene& scene) {
        const bool seen = editor.show(scene);
        pump(900);
        return seen;
    }
    bool visible() const { return IsWindowVisible(editor.window()) != FALSE; }
    void click(POINT p) {
        SendMessageW(editor.window(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
        SendMessageW(editor.window(), WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
        pump();
    }
};
bool same(const RECT& a, const RECT& b) { return EqualRect(&a, &b) != FALSE; }
// Área de trabalho do monitor da janela, ou a do principal.
RECT desk(HWND window = nullptr) {
    MONITORINFO info{sizeof(info), {}, {}, 0};
    GetMonitorInfoW(window ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), &info);
    return info.rcWork;
}
bool inside(const RECT& r, const RECT& area) { return r.left >= area.left && r.top >= area.top && r.right <= area.right && r.bottom <= area.bottom; }

// Aparece sem tomar o foco em cada estado, e some em repouso sem deixar texto para trás.
bool show() {
    const auto other = CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 40, nullptr, nullptr, nullptr, nullptr);
    CHECK(other);
    SetForegroundWindow(other);
    SetFocus(other);
    Bench bench;
    auto& editor = bench.editor;
    CHECK(bench.ready && !bench.visible());
    Scene rest;
    rest.rest = true;
    CHECK(editor.show(rest) && !bench.visible());
    const auto style = GetWindowLongPtrW(editor.window(), GWL_EXSTYLE);
    CHECK((style & (WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW)) == (WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW));
    for (const auto& s : scenes::all()) {
        CHECK(editor.show(s.scene) && bench.visible());
        pump(30);
        CHECK(editor.text().text() == s.scene.text);
        CHECK(GetFocus() == other && !editor.activations);
    }
    for (const auto code : {HTCAPTION, HTLEFT, HTCLIENT})
        CHECK(SendMessageW(editor.window(), WM_MOUSEACTIVATE, 0, MAKELPARAM(code, WM_LBUTTONDOWN)) == MA_NOACTIVATE);
    bench.click(editor.middle(Command::main));
    CHECK(GetFocus() == other && !editor.activations);
    CHECK(editor.show(rest) && !bench.visible() && editor.text().text().empty());
    // Escondida por fora, volta na atualização seguinte.
    const auto rec = sample(L"rec").scene;
    CHECK(editor.show(rec) && bench.visible());
    ShowWindow(editor.window(), SW_HIDE);
    CHECK(editor.show(rec) && bench.visible());
    // Destruída por fora, nunca mais diz que está à vista.
    DestroyWindow(editor.window());
    CHECK(!editor.show(rec));
    DestroyWindow(other);
    return true;
}

bool buttons() {
    Bench bench;
    auto& editor = bench.editor;
    auto scene = sample(L"pausa").scene;
    scene.generation = 41;
    CHECK(bench.ready && bench.open(scene));
    bench.click(editor.middle(Command::main));
    bench.click(editor.middle(Command::confirm));
    CHECK((bench.asked == std::vector<std::pair<Command, unsigned>>{{Command::main, 41}, {Command::confirm, 41}}));
    // Soltar fora do botão desiste.
    const auto p = editor.middle(Command::confirm);
    SendMessageW(editor.window(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
    SendMessageW(editor.window(), WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y - 150));
    CHECK(bench.asked.size() == 2);
    // Sem texto não há o que confirmar.
    CHECK(bench.open(sample(L"opening").scene));
    bench.click(editor.middle(Command::confirm));
    CHECK(bench.asked.size() == 2);
    // O cartão de erro leva o próprio pedido.
    CHECK(bench.open(sample(L"trecho").scene));
    bench.click(editor.middle(Command::retry));
    CHECK(bench.asked.size() == 3 && bench.asked.back().first == Command::retry);
    return true;
}

// Lembra a posição, o tamanho e o modo, e continua inteira na tela.
bool place() {
    const auto area = desk();
    const auto scene = sample(L"pausa").scene;
    Bench bench;
    CHECK(bench.ready && bench.open(scene));
    const auto first = frame(bench.editor);
    CHECK(inside(first, area) && first.right - first.left == 660);
    CHECK(std::abs((first.left + first.right) - (area.left + area.right)) <= 2);
    // A posição muda com o cursor real, que não existe nesta área. Os cantos vêm da preferência.
    const int left = area.left, high = area.top, right = area.right, low = area.bottom;
    for (const auto& anchor : {std::array{left + 400, high + 120}, std::array{-30000, -30000}, std::array{30000, 30000}, std::array{right, low}}) {
        Look look;
        look.anchor = anchor;
        look.width = 520;
        look.height = 200;
        Bench other(look);
        CHECK(other.ready && other.open(scene));
        const auto r = frame(other.editor);
        CHECK(inside(r, desk(other.editor.window())) && r.right - r.left == 520);
        if (anchor[0] == area.left + 400) CHECK(r.left == area.left + 140 && r.top == area.top + 120);
        // Voltar à tela não apaga a posição lembrada, para quando o monitor voltar.
        CHECK(other.editor.look().anchor == look.anchor && other.kept.empty());
        // Outra escala muda o tamanho e mantém o meio da borda de cima. Sem altura na tela, a janela sobe só o que falta.
        other.editor.scale(144);
        const auto big = frame(other.editor);
        CHECK(big.right - big.left == 780 && inside(big, desk(other.editor.window())));
        if (anchor[0] == area.left + 400) CHECK(big.left == area.left + 10 && big.top == (std::min)(r.top, area.bottom - (big.bottom - big.top)));
        SendMessageW(other.editor.window(), WM_DISPLAYCHANGE, 32, 0);
        CHECK(same(frame(other.editor), big) && !other.editor.activations);
    }
    // O modo reduzido fica guardado e volta ao mesmo lugar.
    const auto toggle = POINT{first.right - first.left - 32, 26};
    bench.click(toggle);
    pump(700);
    const auto mini = frame(bench.editor);
    CHECK(mini.right - mini.left == 380 && mini.bottom - mini.top == 56 && mini.top == first.top);
    CHECK(bench.kept.size() == 1 && bench.kept[0].compact);
    bench.click({380 - 26, 28});
    pump(700);
    CHECK(same(frame(bench.editor), first) && bench.kept.size() == 2 && !bench.kept[1].compact);
    return true;
}

// A altura acompanha o texto até o limite. O tamanho escolhido vale daí em diante.
bool layout() {
    Bench bench;
    CHECK(bench.ready);
    const auto height = [&](const wchar_t* name) {
        bench.open(sample(name).scene);
        const auto r = frame(bench.editor);
        return static_cast<int>(r.bottom - r.top);
    };
    // As mesmas alturas medidas no protótipo, com um pixel de folga.
    for (const auto& [name, expected] : {std::pair{L"idle", 256}, {L"rec", 256}, {L"pausa", 322}, {L"corr", 324}, {L"longo", 434}, {L"mic", 402}, {L"trecho", 391}, {L"mem", 423}}) {
        const int got = height(name);
        if (std::abs(got - expected) > 1) std::printf("%ls: %d em vez de %d\n", name, got, expected);
        CHECK(std::abs(got - expected) <= 1);
    }
    // Na menor largura, com escala alta, nenhum botão sai da janela nem cobre outro.
    for (const UINT dpi : {96u, 120u, 144u, 192u, 276u})
        for (const int width : {380, 660}) {
            // Abaixo de 372 de altura útil, o cartão de erro e os botões já não cabem juntos.
            const auto area = desk();
            if (MulDiv(area.bottom - area.top, 96, dpi) < 372) continue;
            Look look;
            look.width = width;
            Bench other(look, {false, dpi});
            CHECK(other.ready && other.open(sample(L"mic").scene));
            RECT client{};
            GetClientRect(other.editor.window(), &client);
            const auto main = other.editor.middle(Command::main), ok = other.editor.middle(Command::confirm), retry = other.editor.middle(Command::retry);
            for (const auto p : {main, ok, retry}) CHECK(PtInRect(&client, p));
            CHECK(ok.x - main.x > MulDiv(80, dpi, 96) && main.y - retry.y > MulDiv(60, dpi, 96));
            CHECK(inside(frame(other.editor), desk(other.editor.window())));
        }
    return true;
}

// Cor do fundo no canto livre da janela, para saber o tema.
int light_level(EditorWindow& editor) {
    const auto shots = editor.still(sample(L"idle").scene, {}, 0);
    if (shots.empty()) return -1;
    return shots[0].image.data[(shots[0].image.width * 30 + 20) * 4 + 1];
}
int reddish(EditorWindow& editor, const Scene& scene, COLORREF wanted) {
    const auto shots = editor.still(scene, {}, 0);
    int count = 0;
    if (shots.empty()) return -1;
    const auto& image = shots[0].image;
    for (UINT y = 14; y < 42; ++y)
        for (UINT x = 50; x < 130; ++x) {
            const auto* p = &image.data[(y * image.width + x) * 4];
            count += std::abs(p[2] - GetRValue(wanted)) < 14 && std::abs(p[1] - GetGValue(wanted)) < 14 && std::abs(p[0] - GetBValue(wanted)) < 14;
        }
    return count;
}
bool theme() {
    HIGHCONTRASTW contrast{sizeof(contrast), 0, nullptr};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    if (contrast.dwFlags & HCF_HIGHCONTRASTON) return true;
    Bench bench;
    CHECK(bench.ready);
    auto& editor = bench.editor;
    DWORD apps = 1, size = sizeof(apps);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &apps, &size);
    CHECK((light_level(editor) > 128) == (apps != 0));
    // A escolha da pessoa vale mais que a do Windows e não mexe na dele.
    editor.theme(Theme::dark);
    CHECK(light_level(editor) < 60 && editor.look().theme == Theme::dark);
    const auto rec = sample(L"rec").scene;
    CHECK(reddish(editor, rec, RGB(0xff, 0x6b, 0x52)) > 20);
    SendMessageW(editor.window(), WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"));
    CHECK(light_level(editor) < 60);
    editor.theme(Theme::light);
    CHECK(light_level(editor) > 200);
    // No claro, só a palavra Gravando usa o vermelho mais escuro.
    CHECK(reddish(editor, rec, RGB(0xc2, 0x18, 0x2b)) > 20);
    editor.theme(Theme::system);
    CHECK((light_level(editor) > 128) == (apps != 0));
    return true;
}

// Com a placa de vídeo, a camada do texto é refeita quando só o destaque ou a consulta mudam.
bool marks() {
    Bench bench({}, {true, 96});
    CHECK(bench.ready);
    const auto corr = sample(L"corr").scene, consulta = sample(L"consulta").scene;
    auto plain = corr;
    plain.marks.clear();
    CHECK(plain.text == corr.text && corr.text == consulta.text);
    CHECK(bench.open(plain));
    for (const Scene* next : std::initializer_list<const Scene*>{&corr, &consulta, &corr, &plain}) {
        const int before = bench.editor.layers;
        CHECK(bench.editor.show(*next));
        RedrawWindow(bench.editor.window(), nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        CHECK(bench.editor.layers == before + 1);
        // Parada, a janela não refaz o texto.
        RedrawWindow(bench.editor.window(), nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        CHECK(bench.editor.layers == before + 1);
        pump(600);
    }
    return true;
}

// O que é passageiro sai sozinho e não volta, mas uma gravação nova aparece.
bool leave() {
    Bench bench;
    CHECK(bench.ready);
    Scene done;
    done.mood = Mood::done;
    done.text = L"frase curta";
    done.hint = L"Texto confirmado";
    done.fleeting = 300;
    CHECK(bench.editor.show(done) && bench.visible());
    pump(600);
    CHECK(!bench.visible() && bench.editor.text().text().empty());
    CHECK(bench.editor.show(done) && !bench.visible());
    const auto rec = sample(L"rec").scene;
    CHECK(bench.editor.show(rec) && bench.visible());
    pump(600);
    CHECK(bench.visible());
    return true;
}

// As janelinhas usam o dispositivo da janela. Criar outro na hora do aviso podia parar tudo por segundos.
bool share() {
    Kit kit;
    CHECK(kit.create() && !kit.screens);
    const auto window = [] { return CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, L"STATIC", L"", WS_POPUP, 0, 0, 80, 40, nullptr, nullptr, nullptr, nullptr); };
    const auto draws = [](Surface& surface) { return surface.present(80, 40, [](ID2D1DeviceContext* target) { target->Clear(D2D1_COLOR_F{1, 0, 0, 1}); }); };
    Surface first(kit), second(kit), third(kit);
    CHECK(first.create(window()) && second.create(window()) && kit.screens == 1 && draws(first) && draws(second));
    // Só quem falhou troca o dispositivo. A outra janela passa para o novo quando também falhar.
    CHECK(first.create(window()) && kit.screens == 2 && draws(first) && draws(second));
    CHECK(second.create(window()) && kit.screens == 2 && draws(second) && draws(first));
    CHECK(third.create(window()) && kit.screens == 2 && draws(third));
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc > 2 && std::wstring_view(argv[1]) == L"live") return live(argv[2], argc > 3 ? argv[3] : L"");
    const auto name = L"Enuncy.D4." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    // Só depois da troca. A inicialização cria uma janela escondida e prenderia a thread à área em uso.
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring_view which = argc > 1 ? argv[1] : L"";
    if (which == L"pictures" && argc > 2) return pictures(argv[2], argc > 3 ? _wtoi(argv[3]) : 96, argc > 4 ? argv[4] : L"") ? 0 : 1;
    const bool passed = which == L"show" ? show() : which == L"buttons" ? buttons() : which == L"place" ? place() : which == L"layout" ? layout() :
        which == L"theme" ? theme() : which == L"leave" ? leave() : which == L"share" ? share() : which == L"marks" && marks();
    return passed ? 0 : 1;
}
