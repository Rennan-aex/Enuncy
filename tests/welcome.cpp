// Boas-vindas da primeira abertura, e abrir de novo pelo menu Iniciar. Tudo em uma área de trabalho própria, com pasta e registro do teste.
#include "aside.hpp"
#include "clipboard.hpp"
#include "guide.hpp"
#include "narrator.hpp"
#include "opened.hpp"
#include "welcome_window.hpp"

#include <cmath>
#include <shellapi.h>

namespace {
using W = WelcomeWindow;
constexpr unsigned bit(W::Gift gift) { return 1u << gift; }
double clock_now = 0;
double fake_clock() { return clock_now; }
bool moving() { return true; }
bool resting_motion() { return false; }

struct Case { UINT dpi; SIZE room; Palette colors; std::string name; };
std::vector<Case> cases() {
    std::vector<Case> all;
    for (const UINT dpi : {96u, 144u, 192u}) for (const bool dark : {false, true})
        all.push_back({dpi, {4000, 4000}, dark ? dark_palette() : light_palette(), std::to_string(dpi * 100 / 96) + (dark ? "-escuro" : "-claro")});
    all.push_back({96, {4000, 4000}, contrast_palette(), "contraste"});
    // 1920 por 1080 a 200%, sem a barra de tarefas, e uma tela em que as teclas ficam por cima do texto.
    all.push_back({192, {1920, 984}, light_palette(), "baixa"});
    all.push_back({96, {480, 640}, light_palette(), "estreita"});
    return all;
}

// Cada passo em cada escala: nada fora da janela, nada por cima do outro, e tudo à vista ou ao alcance da rolagem.
bool look(const fs::path& to) {
    Kit kit;
    CHECK(kit.create());
    if (!to.empty()) fs::create_directories(to);
    for (const auto& one : cases()) {
        W window(kit);
        CHECK(window.open(Theme::light, false, {.screen = false, .dpi = one.dpi, .motion = resting_motion, .colors = one.colors, .room = one.room}));
        for (int step = 1; step <= 3; ++step) {
            CHECK(window.step() == step && !window.moving());
            Image image;
            CHECK(window.still(image));
            const float width = image.width / window.unit(), height = image.height / window.unit();
            if (!to.empty()) std::ofstream(to / (one.name + "-" + std::to_string(step) + "_" + std::to_string(image.width) + "_" + std::to_string(image.height) + "_.bgra"), std::ios::binary).write(reinterpret_cast<const char*>(image.data.data()), static_cast<std::streamsize>(image.data.size()));
            if (one.room.cx == 4000) CHECK(std::abs(width - 720) < 1 && std::abs(height - 704) < 1 && window.length() <= window.viewport().h);
            if (one.name == "baixa" && step < 3) CHECK(window.length() > window.viewport().h);
            const auto& all = window.nodes();
            for (std::size_t i = 0; i < all.size(); ++i) {
                CHECK(!all[i].name.empty() && all[i].box.w > 0 && all[i].box.x >= 0 && all[i].box.x + all[i].box.w <= width + .5f);
                if (!all[i].flow) CHECK(all[i].box.y + all[i].box.h <= height + .5f);
                for (std::size_t j = 0; j < i; ++j) {
                    if (all[i].flow != all[j].flow) continue;
                    const auto& a = all[i].area ? all[i].area : all[i].box;
                    const auto& b = all[j].area ? all[j].area : all[j].box;
                    CHECK(a.x >= b.x + b.w || b.x >= a.x + a.w || a.y >= b.y + b.h - .5f || b.y >= a.y + a.h - .5f);
                }
            }
            for (const auto& n : all) if (n.flow && n.kind == W::Kind::toggle) {
                window.focus(n.id, true);
                const auto at = window.view(n), view = window.viewport();
                CHECK(at.y >= view.y && at.y + at.h <= view.y + view.h);
            }
            if (step < 3) window.act(W::next);
        }
    }
    return true;
}

// O que a pessoa liga, em ordem, e o que sai da janela.
bool choices() {
    Kit kit;
    CHECK(kit.create());
    unsigned chosen = 99;
    int told = 0, shut = 0;
    bool panels = false;
    const auto open = [&](W& window) {
        window.done = [&](unsigned what, bool also) { ++told; chosen = what; panels = also; };
        window.closed = [&] { ++shut; };
        return window.open(Theme::light, false, {.screen = false, .dpi = 96, .motion = resting_motion});
    };
    const auto gift = [](W::Gift which) { return W::gift0 + static_cast<int>(which); };
    {
        // Sem mexer em nada, nada liga.
        W window(kit);
        CHECK(open(window));
        for (int i = 0; i < 3; ++i) window.act(W::next);
        CHECK(told == 1 && !chosen && !panels && shut == 1 && !window.window());
    }
    {
        W window(kit);
        CHECK(open(window));
        window.act(W::next);
        CHECK(!window.node(gift(W::prizes))->enabled && !window.toggled(gift(W::prizes)));
        window.act(gift(W::prizes));
        CHECK(!window.toggled(gift(W::prizes)));
        // As conquistas ligam junto com as estatísticas, e saem com elas.
        window.act(gift(W::statistics));
        CHECK(window.toggled(gift(W::statistics)) && window.toggled(gift(W::prizes)) && window.node(gift(W::prizes))->enabled);
        window.act(gift(W::statistics));
        CHECK(!window.toggled(gift(W::prizes)) && !window.node(gift(W::prizes))->enabled);
        window.act(gift(W::statistics));
        window.act(gift(W::prizes));
        window.act(gift(W::history));
        window.act(W::next);
        // Voltar mostra o que já foi escolhido.
        window.act(W::back);
        CHECK(window.step() == 2 && window.toggled(gift(W::history)) && window.toggled(gift(W::statistics)) && !window.toggled(gift(W::prizes)) && window.node(gift(W::prizes))->enabled);
        window.act(W::next);
        window.act(gift(W::startup));
        window.act(W::panels);
        CHECK(told == 2 && chosen == (bit(W::history) | bit(W::statistics) | bit(W::startup)) && panels && shut == 2);
    }
    {
        // Fechar antes do fim não liga nada.
        W window(kit);
        CHECK(open(window));
        window.act(W::next);
        window.act(gift(W::history));
        SendMessageW(window.window(), WM_KEYDOWN, VK_ESCAPE, 1);
        CHECK(told == 2 && shut == 3 && !window.window());
    }
    return true;
}

// O movimento: começa pequena, cresce, pula com uma tecla, troca de passo no meio e para.
bool moves() {
    Kit kit;
    CHECK(kit.create());
    clock_now = 100;
    int told = 0;
    W window(kit);
    window.done = [&](unsigned, bool) { ++told; };
    const W::Options options{.screen = false, .dpi = 96, .motion = moving, .room = SIZE{1920, 1040}, .time = fake_clock};
    const auto picture = [&](double at) { clock_now = at; Image image; return window.still(image) ? image : Image{}; };
    CHECK(window.open(Theme::light, false, options));
    CHECK(picture(100).height < 40 && picture(100.5).width == 440 && picture(100.5).height == 128 && picture(101.2).width == 440);
    const auto growing = picture(101.35);
    CHECK(growing.width > 440 && growing.width < 720 && growing.height > 128 && growing.height < 704);
    CHECK(picture(101.8).width == 720 && window.moving());
    const auto ready = picture(103);
    CHECK(ready.height == 704 && !window.moving());
    // Um clique dado no meio da troca vale para o passo novo, sem esperar.
    window.act(W::next);
    CHECK(window.step() == 2 && window.moving() && picture(103.06).data != ready.data);
    window.act(W::next);
    CHECK(window.step() == 3);
    window.act(W::back);
    window.act(W::back);
    CHECK(window.step() == 1 && picture(105).data == ready.data && !window.moving());
    // O segundo clique de um clique duplo não pula um passo.
    const auto next = window.node(W::next)->box;
    const auto at = MAKELPARAM(static_cast<int>(next.x + 20), static_cast<int>(next.y + 20));
    for (const UINT message : {WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_LBUTTONUP}) SendMessageW(window.window(), message, 0, at);
    CHECK(window.step() == 2);
    clock_now = 110;
    window.act(W::next);
    clock_now = 112;
    // Concluir avisa já, e um segundo pedido não repete.
    window.act(W::next);
    window.act(W::next);
    CHECK(told == 1 && window.window() && !window.present_to_person());
    clock_now = 112.3;
    Image flying;
    CHECK(window.still(flying) && flying.width < 720);
    clock_now = 113;
    SendMessageW(window.window(), WM_TIMER, 0xF501, 0);
    CHECK(!window.window());

    // Uma tecla na abertura pula para a janela pronta e não faz mais nada.
    clock_now = 200;
    W other(kit);
    CHECK(other.open(Theme::light, false, options));
    clock_now = 200.4;
    SendMessageW(other.window(), WM_KEYDOWN, VK_ESCAPE, 1);
    CHECK(other.window() && other.present_to_person() && other.step() == 1);
    Image whole;
    CHECK(other.still(whole) && whole.data == ready.data);
    return true;
}

HWND welcome() {
    HWND found = nullptr;
    EnumWindows([](HWND w, LPARAM out) -> BOOL {
        wchar_t name[32]{};
        DWORD owner = 0;
        GetWindowThreadProcessId(w, &owner);
        GetClassNameW(w, name, 32);
        if (owner != GetCurrentProcessId() || wcscmp(name, W::window_class) || !IsWindowVisible(w)) return TRUE;
        *reinterpret_cast<HWND*>(out) = w;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
bool says(std::wstring_view part) {
    for (const auto& one : panes::all(welcome())) if (one.name.find(part) != one.name.npos) return true;
    return false;
}
// Como em wWinMain.
void greeting(Shell& shell) { shell.greet = Preferences(folder->profile).fresh(); }
Settings on_disk() { return Preferences(folder->profile).current(); }
bool gone() { return until([] { return !welcome(); }); }

// A primeira abertura mostra a janela. Fechada no X, tudo fica desligado e ela não volta.
bool once() {
    adjust = greeting;
    {
        Opened app;
        CHECK(app.shell().greet && until([] { return welcome() != nullptr; }) && until([] { return says(L"Bem-vindo ao Enuncy"); }));
        CHECK(until([] { return fs::exists(folder->file(Store::settings)); }));
        // O leitor de tela começa pelo título, e a janela tem barra de título de verdade.
        CHECK(until([] { const auto seen = panes::find(L"Bem-vindo ao Enuncy", welcome()); return seen && seen->focused; }));
        CHECK((GetWindowLongPtrW(welcome(), GWL_STYLE) & WS_CAPTION) == WS_CAPTION);
        CHECK(panes::press(L"Continuar", welcome()) && until([] { return says(L"O que você quer guardar?"); }) && panes::press(L"Histórico", welcome()));
        CHECK(until([] { const auto seen = panes::find(L"Histórico", welcome()); return seen && seen->on.value_or(false); }));
        CHECK(panes::press(L"Fechar", welcome()) && gone() && !panes::window() && app.close());
    }
    CHECK(on_disk() == Settings{} && folder->registered().empty());
    Opened app;
    CHECK(!app.shell().greet);
    Sleep(300);
    CHECK(!welcome() && app.close());
    return true;
}

// Só com o teclado, do começo ao fim. O que ficou ligado vai para o arquivo, e os painéis abrem.
bool kept() {
    adjust = greeting;
    Opened app;
    CHECK(until([] { return welcome() != nullptr; }) && until([] { return says(L"Bem-vindo ao Enuncy"); }));
    const auto focused = [] { for (const auto& it : panes::all(welcome())) if (it.focused) return it.name; return std::wstring{}; };
    const auto type = [](WPARAM key) { PostMessageW(welcome(), WM_KEYDOWN, key, 1); };
    const auto reach = [&](const std::wstring& name) {
        for (int i = 0; i < 12 && focused() != name; ++i) { const auto before = focused(); type(VK_TAB); if (!until([&] { return focused() != before; })) return false; }
        return focused() == name;
    };
    // Durante a abertura, a primeira tecla só a pula. Depois dela, ou sem animações no Windows, já anda..
    SendMessageW(welcome(), WM_KEYDOWN, VK_TAB, 1);
    CHECK(reach(L"Continuar"));
    type(VK_RETURN);
    CHECK(until([&] { return focused() == L"O que você quer guardar?"; }));
    for (const auto* name : {L"Histórico", L"Estatísticas", L"Avisar conquistas", L"Rascunhos", L"Aprender com as correções"}) {
        CHECK(reach(name));
        type(VK_SPACE);
        CHECK(until([&] { const auto seen = panes::find(name, welcome()); return seen && seen->on == (name != L"Avisar conquistas"s); }));
    }
    CHECK(reach(L"Continuar"));
    type(VK_SPACE);
    CHECK(until([&] { return focused() == L"O Enuncy fica perto do relógio"; }) && reach(starting_up));
    type(VK_SPACE);
    CHECK(reach(L"Abrir os painéis"));
    type(VK_RETURN);
    CHECK(until([] { return panes::window() != nullptr; }) && gone());
    CHECK(until([] { const auto now = on_disk(); return now.history && now.statistics && !now.prizes && now.drafts && now.learning && now.startup && !now.recovery; }));
    CHECK(!folder->registered().empty() && app.close());
    return true;
}

// Abrir de novo traz as boas-vindas para a frente, e depois delas, os painéis. Nunca um segundo ícone.
bool again() {
    adjust = greeting;
    const auto open = [](const Opened& app) {
        auto shell = app.shell();
        shell.greet = false;
        return run_host(shell);
    };
    Opened app;
    CHECK(until([] { return welcome() != nullptr; }) && until([] { return says(L"Bem-vindo ao Enuncy"); }));
    const HWND first = tray;
    CHECK(!open(app));
    Sleep(200);
    CHECK(welcome() && !panes::window());
    PostMessageW(welcome(), WM_CLOSE, 0, 0);
    CHECK(gone() && !open(app) && until([] { return panes::window() != nullptr; }) && until([] { return panes::on(L"Geral"); }) && tray == first);
    // Um pedido para outra instância não é deste programa.
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    CHECK(until([] { return !panes::window(); }));
    PostMessageW(tray, RegisterWindowMessageW(show_message(L"Local\\Enuncy.Outra").c_str()), 0, 0);
    Sleep(200);
    CHECK(!panes::window() && app.close());
    return true;
}
#include "welcome_live.hpp"
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 1;
    // Na tela em uso, só com autorização.
    if (argc == 4 && argv[1] == L"live"sv) {
        setvbuf(stdout, nullptr, _IONBF, 0);
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        live::out = argv[3];
        fs::create_directories(live::out);
        Folder mine;
        folder = &mine;
        return (argv[2] == L"narrador"sv ? live::narrated() : argv[2] == L"ver"sv ? live::shown() : live::play()) ? 0 : 1;
    }
    if (argv[1] != L"run"sv) {
        std::wstring line;
        for (int i = 1; i < argc; ++i) line += L"\""s + argv[i] + L"\" ";
        return aside(line);
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::wstring_view which = argc > 2 ? argv[2] : L"";
    if (which == L"look") return look(argc > 3 ? argv[3] : L"") ? 0 : 1;
    if (which == L"choices") return choices() ? 0 : 1;
    if (which == L"moves") return moves() ? 0 : 1;
    Folder mine;
    folder = &mine;
    const bool ok = which == L"once" ? once() : which == L"kept" ? kept() : which == L"again" && again();
    const bool clean = until(exited);
    for (const auto child : children) CloseHandle(child);
    children.clear();
    return ok && clean ? 0 : 1;
}
