// Aparência, sons e perfis de desempenho de F6. As janelas ficam em uma área de trabalho própria, e nenhum som sai pelo aparelho.
// Antes dos outros, porque scenes.hpp usa min e max do C++, e nomes que opened.hpp também tem.
#include "scenes.hpp"
#include "aside.hpp"
#include "destination.hpp"
#include "editor_window.hpp"
#include "opened.hpp"
#include "panel_window.hpp"

#include <cmath>
#include <complex>
#include <set>

namespace {
constexpr auto general = L"Geral";
constexpr const wchar_t* cue_names[]{L"Pode falar", L"Pausar", L"Revisão terminada", L"Texto entregue", L"Desfazer", L"Abrir a janela", L"Fechar a janela", L"Modo pequeno", L"Modo grande", L"Precisa de atenção",
    L"Abrir os painéis", L"Fechar os painéis", L"Ligar uma chave", L"Desligar uma chave", L"Palavra aprendida", L"Conquista",
    L"Falta 1 minuto para o limite", L"Apagar um item", L"Desfazer nos painéis", L"Ação que não é possível", L"O teste de digitação terminou", L"Algo demorado terminou"};
constexpr const wchar_t* group_names[]{L"Ditado", L"Janela", L"Avisos", L"Painéis"};
constexpr auto master = L"Tocar sons";
// Uma letra por som, na ordem de Cue.
constexpr char letters[] = "pzrtuofmgxaeldLC1kvnyq";
std::string with(std::map<std::string, std::string> changed = {}) {
    changed.try_emplace("engine", json(folder->root / L"motor"));
    return third(changed);
}
Settings kept() { return on_disk(); }
Look looked() { return LookFile(folder->file(Store::look)).current(); }
bool ready() { return until([] { return shows(L"| Turbo |"); }) && resting() && until([] { return !kept().engine.seal.empty(); }); }

// ---------- a janela do ditado ----------

void pump(int ms = 0) {
    const auto end = GetTickCount64() + ms;
    do {
        for (MSG msg{}; PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&msg);
        if (ms) Sleep(2);
    } while (GetTickCount64() < end);
}
RECT frame(const EditorWindow& window) {
    RECT r{};
    GetWindowRect(window.window(), &r);
    return r;
}
RECT desk_area() {
    MONITORINFO info{sizeof(info), {}, {}, 0};
    GetMonitorInfoW(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), &info);
    return info.rcWork;
}
bool inside(const RECT& r, const RECT& area) { return r.left >= area.left && r.top >= area.top && r.right <= area.right && r.bottom <= area.bottom; }
bool apart(const RECT& a, const RECT& b) { RECT both{}; return !IntersectRect(&both, &a, &b); }
Scene sample(std::wstring_view name) {
    for (auto& s : scenes::all()) if (s.name == name) return s.scene;
    return {};
}
bool moving() { return true; }
bool motionless() { return false; }
Palette contrasted(Theme) { return contrast_palette(); }

double light(double r, double g, double b) {
    const auto one = [](double v) { v /= 255; return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * one(r) + .7152 * one(g) + .0722 * one(b);
}
double contrast(COLORREF text, COLORREF back, double opacity, int behind) {
    const auto over = [&](int part) { return std::round(part * opacity + behind * (1 - opacity)); };
    const double a = light(GetRValue(text), GetGValue(text), GetBValue(text)), b = light(over(GetRValue(back)), over(GetGValue(back)), over(GetBValue(back)));
    return ((std::max)(a, b) + .05) / ((std::min)(a, b) + .05);
}
// O desfoque do Windows clareia o que está atrás da janela clara e escurece o que está atrás da escura.
// Estes são os piores tons aceitos. O roteiro da tela confere, com uma janela preta e uma branca atrás, que o Windows fica dentro deles.
constexpr int darkest_behind_light = 130, lightest_behind_dark = 165;
bool opacity() {
    for (const auto theme : {Theme::light, Theme::dark}) {
        const auto p = theme == Theme::light ? light_palette() : dark_palette();
        const int behind = theme == Theme::light ? darkest_behind_light : lightest_behind_dark;
        for (int percent = 50; percent <= 100; ++percent) for (const auto q = veil(p, percent); const auto text : {q.ink, q.dim, q.blue, q.attention, q.recording}) for (const int back : {behind, theme == Theme::light ? 255 : 0}) {
            const auto got = contrast(text, p.back, percent / 100., back);
            if (got < 4.5) std::printf("%d%%, fundo %d, texto %06lx: %.2f\n", percent, back, text, got);
            CHECK(got >= 4.5);
        }
        // A janela desenha com a opacidade escolhida, também depois de aberta. Fora da faixa, nada muda.
        Look look;
        look.theme = theme;
        look.opacity = 50;
        EditorWindow window;
        CHECK(window.create(look, {false, 96, GetForegroundWindow, SetForegroundWindow, motionless}));
        const auto scene = sample(L"pausa");
        const auto alpha = [&] {
            const auto shots = window.still(scene, {}, 1);
            const auto& image = shots.front().image;
            return static_cast<int>(image.data[(static_cast<std::size_t>(image.height / 2) * image.width + 4) * 4 + 3]);
        };
        // Na opacidade do protótipo e acima dela, as cores são as aprovadas.
        for (int percent = 93; percent <= 100; ++percent) { const auto q = veil(p, percent); CHECK(q.ink == p.ink && q.dim == p.dim && q.blue == p.blue && q.attention == p.attention && q.recording == p.recording); }
        for (const int percent : {50, 65, 80, 93, 100}) {
            look.opacity = percent;
            window.restyle(look);
            CHECK(std::abs(alpha() - std::lround(percent * 2.55)) <= 1);
        }
        // O alto contraste vence.
        EditorWindow strong;
        look.opacity = 50;
        CHECK(strong.create(look, {false, 96, GetForegroundWindow, SetForegroundWindow, motionless, contrasted}));
        CHECK(static_cast<int>(strong.still(scene, {}, 1).front().image.data[3 + 4 * (strong.still(scene, {}, 1).front().image.width * 40 + 4)]) == 255);
    }
    for (const int wrong : {0, 49, 101}) { Look look; look.opacity = wrong; CHECK(!valid(look)); }
    // No alto contraste, a página também não mostra o exemplo transparente.
    return Look{}.opacity == 93;
}

// Todos os lugares de um campo e do ponteiro na tela, sem janela nenhuma.
bool berths() {
    constexpr RECT area{100, 50, 2020, 1090};
    constexpr SIZE wanted{660, 560};
    constexpr LONG least = 400, gap = 12;
    // Do menor ao maior tamanho: sempre dentro da tela, sem tocar no que não pode e sem sair do lugar.
    const auto grows = [&](const Berth& berth, std::initializer_list<RECT> clear) {
        if (berth.room < (std::min)(least, wanted.cy) || berth.work.left != area.left) return false;
        for (LONG height = 200; height <= (std::min)(berth.room, wanted.cy); height += 40) {
            const LONG top = berth.side == Berth::Side::above ? berth.edge - height : berth.edge;
            const RECT window{berth.x, top, berth.x + wanted.cx, top + height};
            if (!inside(window, area)) return false;
            for (const auto& one : clear) if (!apart(window, one)) return false;
        }
        return true;
    };
    int near_field = 0, beside = 0, none = 0, by_mouse = 0, moved = 0;
    for (LONG x = -200; x < 2000; x += 97) for (LONG y = -100; y < 1100; y += 61) for (const LONG w : {60L, 400L, 1100L, 1900L}) for (const LONG h : {24L, 200L, 520L, 1000L}) {
        const RECT field{x, y, x + w, y + h};
        RECT shown{};
        const bool visible = IntersectRect(&shown, &field, &area) != FALSE;
        const auto berth = find_berth(area, field, {}, wanted, least, gap);
        // Onde caberia, olhando só a conta.
        const bool vertical = visible && (std::max)(shown.top - gap - area.top, area.bottom - shown.bottom - gap) >= least;
        const bool sideways = visible && (std::max)(shown.left - gap - area.left, area.right - shown.right - gap) >= wanted.cx;
        CHECK(berth.has_value() == (vertical || sideways));
        if (!berth) ++none;
        else {
            CHECK(grows(*berth, {field}));
            ++(berth->side == Berth::Side::beside ? beside : near_field);
        }
        // O ponteiro em cima do campo, longe dele e na barra de tarefas.
        for (const POINT mouse : {POINT{x + w / 2, y + h / 2}, POINT{300, 200}, POINT{1900, 1000}, POINT{1000, 1105}}) {
            const POINT held{(std::clamp)(mouse.x, area.left, area.right - 1), (std::clamp)(mouse.y, area.top, area.bottom - 1)};
            const RECT arrow{held.x, held.y, held.x + 1, held.y + 1};
            const auto by = find_berth(area, field, mouse, wanted, least, gap);
            CHECK(by.has_value());
            if (vertical || sideways) CHECK(grows(*by, {field}));
            else CHECK(grows(*by, {arrow}));
            // Sem o campo no caminho, a janela encosta no ponteiro.
            const auto alone = find_berth(area, {}, mouse, wanted, least, gap);
            CHECK(alone && grows(*alone, {arrow}));
            const LONG away = alone->side == Berth::Side::above ? held.y - alone->edge : alone->edge - held.y;
            CHECK(away >= gap && away <= gap * 3 && alone->x == (std::min)(held.x, area.right - wanted.cx));
            ++(by->side == alone->side && by->x == alone->x && by->edge == alone->edge ? by_mouse : moved);
        }
    }
    CHECK(!find_berth(area, {}, {}, wanted, least, gap));
    // Medido na sessão guiada: uma linha no alto da tela e o ponteiro no meio. A janela fica junto do ponteiro e cresce até a linha.
    const auto close = find_berth({0, 0, 1920, 1080}, {324, 48, 1567, 80}, POINT{552, 611}, {660, 596}, 388, 12);
    CHECK(close && close->side == Berth::Side::above && close->x == 552 && close->edge == 599 && close->room == 507);
    // A posição guardada, levada para um monitor à direita, um menor e um à esquerda.
    const auto carried = [](std::array<int, 2> at, RECT to) { return transposed(at, {0, 0, 1920, 1040}, to); };
    CHECK((carried({960, 94}, {1920, 0, 3840, 1040}) == std::array{2880, 94}) && (carried({960, 520}, {1920, 0, 3200, 520}) == std::array{2560, 260}) && (carried({0, 0}, {-1280, 200, 0, 1000}) == std::array{-1280, 200}));
    std::printf("acima ou abaixo %d, ao lado %d, posição fixa %d, no ponteiro %d, desviou do campo %d\n", near_field, beside, none, by_mouse, moved);
    return near_field && beside && none && by_mouse && moved;
}

bool place() {
    const auto area = desk_area();
    const LONG across = area.right - area.left, tall = area.bottom - area.top;
    const auto rec = sample(L"rec"), done = sample(L"pausa");
    auto lengthy = done;
    for (int i = 0; i < 40; ++i) lengthy.text += L" Mais uma frase para a janela crescer até o limite dela.";
    Scene rest;
    rest.rest = true;
    int asked = 0;
    std::optional<RECT> spot;
    static POINT mouse;
    const auto where_mouse = [](POINT* at) -> BOOL { *at = mouse; return TRUE; };
    // Em cima, no meio e embaixo, à esquerda e à direita. Uma tela pequena pode não ter espaço, e aí vale a posição fixa.
    const std::vector<RECT> fields{{area.left + 20, area.top + 10, area.left + 420, area.top + 40}, {area.right - 320, area.bottom - 60, area.right - 10, area.bottom - 20},
        {area.left + across / 2, area.bottom - 40, area.left + across / 2 + 300, area.bottom + 30}, {area.left + 40, area.top + 6, area.right - 40, area.top + 30},
        // Só sobra lugar para a janela com pouco texto.
        {area.left + 40, area.top + 420, area.right - 40, area.bottom}};
    // Uma janela só, como no programa. Cada janela nova em uma área sem teclado espera dois segundos pelo Windows.
    EditorWindow window;
    window.locate = [&] { ++asked; return spot; };
    CHECK(window.create({}, {false, 96, GetForegroundWindow, SetForegroundWindow, motionless, choose_palette, where_mouse}));
    for (const bool as_left : {false, true}) for (const auto placing : {Placing::field, Placing::pointer}) for (const int width : {380, 660}) for (const auto& field : fields) {
        Look look;
        look.as_left = as_left;
        look.placing = placing;
        look.width = width;
        look.anchor = std::array<int, 2>{field.left + 100, field.top};
        window.restyle(look);
        spot = field;
        mouse = {field.left + 60, field.top + 5};
        asked = 0;
        CHECK(window.show(rec));
        pump(20);
        const auto opened = frame(window);
        CHECK(asked == 1 && inside(opened, area) && apart(opened, field));
        const bool above = opened.bottom <= field.top;
        // O campo e o ponteiro andam, o texto cresce e a gravação volta. A janela só cresce para longe do campo.
        spot = area;
        mouse = {area.left + 5, area.top + 5};
        for (const Scene* one : std::initializer_list<const Scene*>{&rec, &done, &lengthy, &rec, &lengthy, &done}) {
            CHECK(window.show(*one));
            pump(20);
            const auto now = frame(window);
            CHECK(inside(now, area) && apart(now, field) && now.left == opened.left && (above ? now.bottom == opened.bottom : now.top == opened.top));
        }
        // Todos os estados, com aviso e contagem.
        if (placing == Placing::field && width == 660) for (const auto& one : scenes::all()) if (!one.compact && one.width == 660) {
            CHECK(window.show(one.scene));
            pump();
            CHECK(inside(frame(window), area) && apart(frame(window), field));
        }
        CHECK(asked == 1 && window.look().anchor == look.anchor);
        // Na abertura seguinte, pergunta de novo.
        CHECK(window.show(rest));
        window.hide();
        CHECK(window.show(rec) && asked == 2);
        window.hide();
    }
    // Sem campo, na posição fixa ou com a tela tomada, vale o lugar em que a pessoa deixou.
    Look look;
    look.anchor = std::array<int, 2>{area.left + across / 2, area.top + tall / 4};
    const auto opens = [&](Placing placing, std::optional<RECT> where, POINT at = {}) {
        look.placing = placing;
        spot = where;
        mouse = at;
        window.restyle(look);
        window.show(rec);
        pump(20);
        const auto shown = frame(window);
        window.hide();
        return shown;
    };
    asked = 0;
    const auto usual = opens(Placing::fixed, fields[0]);
    CHECK(!asked && usual.top == (*look.anchor)[1]);
    const auto same = [&](const RECT& r) { return EqualRect(&r, &usual) != FALSE; };
    CHECK(same(opens(Placing::field, {})) && same(opens(Placing::field, RECT{})) && same(opens(Placing::field, area)) && asked == 3);
    // Junto do ponteiro, com ou sem campo conhecido, e mesmo com um campo que toma a tela.
    const POINT low{area.left + 30, area.bottom - 30}, high{area.left + 30, area.top + 30};
    for (const auto& field : {std::optional<RECT>{}, std::optional<RECT>{area}}) for (const auto at : {low, high}) {
        const auto by = opens(Placing::pointer, field, at);
        CHECK(inside(by, area) && by.left == at.x && (at.y == low.y ? by.bottom < at.y && by.bottom > at.y - 40 : by.top > at.y && by.top < at.y + 60));
    }
    CHECK(window.look().anchor == look.anchor);
    return true;
}

bool motion() {
    // Com as duas ligadas, a janela desliza ao crescer. Com qualquer uma desligada, o tamanho novo vale na hora.
    const auto slides = [](decltype(&windows_motion) windows, bool still) {
        Look look;
        look.still = still;
        EditorWindow window;
        if (!window.create(look, {false, 96, GetForegroundWindow, SetForegroundWindow, windows})) return -1;
        auto scene = sample(L"pausa");
        window.show(scene);
        pump(900);
        for (int i = 0; i < 12; ++i) scene.text += L" Mais uma frase para a janela crescer.";
        window.show(scene);
        const auto first = frame(window);
        pump(900);
        const auto final_one = frame(window);
        return EqualRect(&first, &final_one) ? 0 : 1;
    };
    CHECK(slides(moving, false) == 1 && slides(moving, true) == 0 && slides(motionless, false) == 0 && slides(motionless, true) == 0);
    // Muda também com a janela aberta.
    Look look;
    EditorWindow window;
    CHECK(window.create(look, {false, 96, GetForegroundWindow, SetForegroundWindow, moving}));
    auto scene = sample(L"pausa");
    CHECK(window.show(scene));
    pump(900);
    look.still = true;
    window.restyle(look);
    for (int i = 0; i < 12; ++i) scene.text += L" Mais uma frase para a janela crescer.";
    CHECK(window.show(scene));
    const auto first = frame(window);
    pump(600);
    const auto final_one = frame(window);
    CHECK(EqualRect(&first, &final_one));
    return true;
}

// ---------- os sons ----------

struct Played { int cue; bool closed; int opens, reads; std::string status; };
std::mutex played_mutex;
std::vector<Played> played;
std::atomic<int> calls = 0, hushes = 0;
std::atomic<bool> broken = false, stuck = false;
int cue_of(const BYTE* wave) {
    static const std::array<std::vector<BYTE>, cue_count> known = [] { std::array<std::vector<BYTE>, cue_count> all; for (int i = 0; i < cue_count; ++i) all[i] = cue_wave(static_cast<Cue>(i)); return all; }();
    DWORD size = 0;
    std::memcpy(&size, wave + 4, 4);
    for (int i = 0; i < cue_count; ++i) if (known[i].size() == size + 8ull && !std::memcmp(known[i].data(), wave, known[i].size())) return i;
    return -1;
}
bool listen_to(const BYTE* wave) {
    ++calls;
    while (stuck) Sleep(1);
    if (!wave) { ++hushes; return true; }
    std::lock_guard lock(played_mutex);
    played.push_back({cue_of(wave), device.closed(), device.opens, device.reads, {}});
    return !broken;
}
std::vector<Played> heard() { std::lock_guard lock(played_mutex); return played; }
std::string order() { std::string all; for (const auto& one : heard()) all += one.cue < 0 ? '?' : letters[one.cue]; return all; }
bool hears(const char* expected) {
    const bool good = until([&] { return order().size() >= std::strlen(expected); });
    Sleep(150);
    if (good && order() == expected) return true;
    std::printf("sons: %s, esperados: %s\n", order().c_str(), expected);
    return false;
}
void silence() { std::lock_guard lock(played_mutex); played.clear(); }

struct Place {
    HWND window{};
    std::thread thread;
    Place() {
        std::atomic<bool> made = false;
        thread = std::thread([&] {
            window = CreateWindowExW(0, L"STATIC", L"lugar", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            made = true;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
            DestroyWindow(window);
        });
        while (!made) Sleep(1);
    }
    ~Place() { PostThreadMessageW(GetThreadId(thread.native_handle()), WM_QUIT, 0, 0); thread.join(); }
};
void choose_copy() { write_bytes(folder->file(Store::profiles), R"({"version":2,"programs":{"looks_tests":"copy"},"sites":{}})"); }
// Por grupo: ditado, janela, avisos e painéis.
void sounding(std::array<bool, cue_groups> groups, bool on = true) {
    Look look;
    look.sounds = on;
    look.groups = groups;
    // Só vale quando as preferências pedem regras ou modelo.
    look.review = true;
    LookFile(folder->file(Store::look)).save(look);
}
bool texted() { return until([] { return scene().mood == Mood::paused && !scene().text.empty(); }); }
// O destino já foi consultado, e a ação à vista é copiar por escolha.
bool chosen() { return until([] { return scene().aim.checked && scene().act == Act::copy; }); }

bool sound_off() {
    adjust = [](Shell& shell) { shell.sound = listen_to; };
    write_bytes(folder->file(Store::settings), with());
    choose_copy();
    const Place place;
    facing = place.window;
    // Sem a chave geral, os grupos ligados também ficam em silêncio.
    for (const bool chosen_groups : {false, true}) {
        sounding(chosen_groups ? std::array{true, true, true, true} : std::array<bool, cue_groups>{}, false);
        Opened app;
        CHECK(ready());
        // Um ditado entregue, um que o motor não transcreve, um cancelado e um com o microfone recusado.
        CHECK(dictate());
        press(pause);
        CHECK(paused() && texted() && chosen());
        press(confirm);
        CHECK(resting() && dictate());
        press(cancel);
        CHECK(resting());
        device.refusal = CaptureError::denied;
        press(start);
        CHECK(until([] { return scene().mood == Mood::error; }));
        device.refusal = CaptureError::none;
        press(cancel);
        CHECK(resting() && panel(visuals) && flip(L"Avisos de sucesso") && flip(L"Avisos de sucesso") && panes::press(L"Escuro"));
        PostMessageW(panes::window(), WM_CLOSE, 0, 0);
        CHECK(until([] { return !panes::window(); }));
        Sleep(200);
        CHECK(!calls && app.close());
    }
    // Ligado só o grupo dos avisos, os outros continuam sem chamar ninguém.
    sounding({false, false, true, false});
    Opened app;
    CHECK(ready() && dictate());
    press(pause);
    CHECK(paused() && texted() && chosen());
    press(confirm);
    CHECK(resting() && !calls);
    device.refusal = CaptureError::denied;
    press(start);
    CHECK(until([] { return scene().mood == Mood::error; }) && hears("x") && calls == 1);
    device.refusal = CaptureError::none;
    press(cancel);
    CHECK(resting() && hears("x") && app.close());
    return true;
}

bool sound_events() {
    adjust = [](Shell& shell) { shell.sound = listen_to; };
    write_bytes(folder->file(Store::settings), with());
    sounding({true, false, true, false});
    choose_copy();
    const Place place, other;
    facing = place.window;
    Opened app;
    CHECK(ready() && !calls);
    // O aparelho abre e demora a entregar som. Até lá, silêncio.
    press(start);
    CHECK(until([] { return device.opens == 1; }));
    Sleep(300);
    CHECK(!calls);
    device.feed(20, {0.f});
    device.feed(40, {0.5f});
    CHECK(until([] { return device.drained(); }) && hears("p") && !heard()[0].closed);
    press(pause);
    CHECK(paused() && texted() && chosen() && hears("pz") && heard()[1].closed);
    // Retomar é outra abertura, com outro aviso.
    CHECK(dictate(pause) && hears("pzp"));
    press(pause);
    CHECK(paused() && texted() && chosen() && hears("pzpz"));
    press(confirm);
    CHECK(resting() && hears("pzpzt") && heard()[4].closed);
    // Nada toca de novo com o Enuncy parado, nem ao reabrir e cancelar.
    CHECK(choose(L'b') && until([] { return scene().editable; }));
    press(cancel);
    CHECK(resting() && hears("pzpzt"));
    // Copiar por falta de opção não é entregar.
    silence();
    write_bytes(folder->file(Store::profiles), R"({"version":2,"programs":{},"sites":{}})");
    CHECK(app.close());
    {
        Opened again;
        CHECK(ready() && dictate() && hears("p"));
        press(pause);
        CHECK(paused() && texted() && chosen() && hears("pz"));
        press(confirm);
        CHECK(resting() && hears("pzx") && heard()[2].closed);
        // Confirmado durante a fala, o resultado só chega com o microfone já fechado.
        silence();
        device.hold_close = true;
        CHECK(dictate() && hears("p"));
        press(confirm);
        Sleep(200);
        CHECK(order() == "p");
        device.hold_close = false;
        CHECK(resting() && hears("px") && heard()[1].closed);
        // O microfone recusado pede atenção, uma vez só, e nunca diz que pode falar.
        silence();
        device.refusal = CaptureError::denied;
        press(start);
        CHECK(until([] { return scene().mood == Mood::error; }) && hears("x"));
        device.refusal = CaptureError::none;
        press(cancel);
        CHECK(resting() && hears("x"));
        // Parado antes do primeiro quadro, também não.
        silence();
        const int opens = device.opens;
        press(start);
        CHECK(until([&] { return device.opens == opens + 1; }));
        press(cancel);
        CHECK(resting() && until([] { return device.closed(); }) && hears(""));
        // O exemplo dos painéis toca com o microfone fechado, e nunca com ele aberto.
        CHECK(panel(visuals) && panes::enabled(L"Ouvir Pode falar"));
        for (std::size_t i = 0; i < std::size(cue_names); ++i) CHECK(panes::press(L"Ouvir "s + cue_names[i]) && until([&] { return heard().size() == i + 1; }));
        CHECK(order() == std::string(letters, cue_count));
        silence();
        CHECK(dictate() && hears("p") && until([] { return !panes::enabled(L"Ouvir Pode falar"); }));
        for (int i = 0; i < cue_count; ++i) PostMessageW(::tray, WM_APP + 7, static_cast<WPARAM>(PanelAct::hear) + i, 0);
        CHECK(caught_up() && hears("p"));
        press(cancel);
        CHECK(resting() && again.close());
    }
    // Um trecho falha enquanto a pessoa já fala o seguinte. O aviso fica escrito, e o som espera o microfone fechar.
    silence();
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"run_fail_late");
    {
        Opened app_late;
        CHECK(ready() && dictate() && hears("p"));
        press(pause);
        CHECK(until([] { return device.closed(); }) && hears("pz"));
        device.flowing = true;
        device.feed(40, {0.5f});
        press(pause);
        CHECK(hears("pzp"));
        Sleep(2200);
        CHECK(scene().mood == Mood::recording && order() == "pzp");
        press(pause);
        device.flowing = false;
        CHECK(until([] { return device.closed(); }) && hears("pzpx") && heard()[3].closed);
        press(cancel);
        CHECK(resting() && app_late.close());
    }
    SetEnvironmentVariableW(L"ENUNCY_FAKE", nullptr);
    return true;
}

bool sound_absent() {
    write_bytes(folder->file(Store::settings), with());
    sounding({true, true, true, true});
    choose_copy();
    const Place place;
    facing = place.window;
    adjust = [](Shell& shell) { shell.sound = listen_to; };
    // Sem saída de som, a chamada volta com erro. Depois, um driver travado, que não volta nunca.
    for (const bool frozen : {false, true}) {
        broken = !frozen;
        stuck = frozen;
        calls = 0;
        Opened app;
        CHECK(ready());
        for (int i = 0; i < 3; ++i) {
            CHECK(dictate());
            press(pause);
            CHECK(paused() && texted() && chosen());
            press(confirm);
            CHECK(resting() && scene().mood != Mood::error);
        }
        CHECK(until([] { return calls >= 1; }) && copied.find(L"ação 16000") != copied.npos && !announced());
        // A janela nunca esperou pelo som, nem para sair.
        const auto before = GetTickCount64();
        CHECK(app.close() && GetTickCount64() - before < 5000);
    }
    stuck = false;
    // Sem ninguém para tocar, também.
    adjust = {};
    Opened app;
    CHECK(ready() && dictate());
    press(cancel);
    CHECK(resting() && app.close());
    return true;
}

// O volume que se ouve, em dB: a curva A, que desconta os graves como o ouvido, e uma média móvel de 125 ms, em que um som muito curto pesa menos.
double loudness(const std::vector<float>& samples) {
    constexpr double rate = 44100, turn = 2 * 3.14159265358979;
    std::vector<std::complex<double>> x(65536);
    std::ranges::copy(samples, x.begin());
    const auto transform = [&] {
        const auto n = x.size();
        for (std::size_t i = 1, j = 0; i < n; ++i) {
            auto bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(x[i], x[j]);
        }
        for (std::size_t size = 2; size <= n; size *= 2) {
            const auto step = std::polar(1., -turn / static_cast<double>(size));
            for (std::size_t at = 0; at < n; at += size) {
                std::complex<double> w = 1;
                for (std::size_t k = 0; k < size / 2; ++k, w *= step) {
                    const auto a = x[at + k], b = x[at + k + size / 2] * w;
                    x[at + k] = a + b, x[at + k + size / 2] = a - b;
                }
            }
        }
    };
    transform();
    for (std::size_t k = 0; k < x.size(); ++k) {
        const double f = static_cast<double>((std::min)(k, x.size() - k)) * rate / static_cast<double>(x.size()), q = f * f;
        const auto square = [](double v) { return v * v; };
        x[k] = std::conj(x[k] * 1.2589 * square(12194.217) * q * q / ((q + square(20.598997)) * std::sqrt((q + square(107.65265)) * (q + square(737.86223))) * (q + square(12194.217))));
    }
    transform();
    double mean = 0, most = 0;
    for (const auto& one : x) most = (std::max)(most, mean += (std::norm(one) / static_cast<double>(x.size()) / static_cast<double>(x.size()) - mean) * (1 - std::exp(-1 / (.125 * rate))));
    return 10 * std::log10(most);
}

// Só a conta, sem janela nem aparelho.
bool cues() {
    using M = CueMoment;
    CueWatch watcher;
    const auto next = [&](M moment) { const auto cue = watcher.next(moment, [](Cue) { return true; }); return cue ? letters[static_cast<int>(*cue)] : '-'; };
    CHECK(next({}) == '-' && next({.run = 1, .open = true}) == '-' && next({.run = 1, .heard = true, .open = true}) == 'p' && next({.run = 1, .heard = true, .open = true}) == '-');
    // O resultado espera o microfone fechar, e toca uma vez.
    CHECK(next({.run = 1, .open = true, .ended = 5, .fine = true}) == '-' && next({.run = 1, .ended = 5, .fine = true}) == 't' && next({.run = 1, .ended = 5, .fine = true}) == '-');
    CHECK(next({.run = 1, .ended = 6}) == 'x' && next({.run = 1}) == '-' && next({.run = 1, .trouble = 3}) == 'x' && next({.run = 1, .trouble = 3}) == '-' && next({.run = 1, .trouble = 4}) == 'x');
    // Uma fala nova apaga o que ainda não tocou.
    CHECK(next({.run = 1, .open = true, .trouble = 9}) == '-' && next({.run = 2, .open = true}) == '-' && next({.run = 2, .heard = true, .open = true}) == 'p' && next({.run = 2}) == '-');
    // Duas aberturas seguidas, sem nada entre elas, dão dois avisos.
    CHECK(next({.run = 3, .heard = true, .open = true}) == 'p' && next({.run = 4, .heard = true, .open = true}) == 'p');
    // Trocar para um rascunho que já tinha problema não é um acontecimento.
    CHECK(next({.run = 4}) == '-' && next({.run = 4, .trouble = 7, .draft = 2}) == '-' && next({.run = 4, .draft = 1}) == '-');
    // Uma conversa inteira: falar, pausar, revisar, entregar, desfazer e guardar de novo.
    watcher = {};
    CHECK(next({}) == '-' && next({.active = true}) == 'o' && next({.run = 1, .open = true, .active = true}) == '-' && next({.run = 1, .heard = true, .open = true, .active = true}) == 'p');
    CHECK(next({.run = 1, .active = true}) == 'z' && next({.run = 1, .active = true}) == '-' && next({.run = 1, .reviewed = 1, .active = true}) == 'r');
    CHECK(next({.run = 1, .ended = 1, .fine = true, .reviewed = 1}) == 't' && next({.run = 1, .undone = 1, .reviewed = 1, .active = true}) == 'u' && next({.run = 1, .undone = 1, .reviewed = 1}) == 'f');
    CHECK(next({.run = 1, .undone = 1, .reviewed = 1, .compact = true}) == 'm' && next({.run = 1, .undone = 1, .reviewed = 1}) == 'g');
    // Confirmar durante a fala não é pausar. Mudar de tamanho durante a fala não toca nem depois dela.
    watcher = {};
    CHECK(next({}) == '-' && next({.run = 1, .heard = true, .open = true, .active = true}) == 'p' && next({.run = 1, .heard = true, .open = true, .active = true, .compact = true}) == '-');
    CHECK(next({.run = 1, .active = true, .compact = true, .leaving = true}) == '-' && next({.run = 1, .ended = 1, .fine = true, .compact = true}) == 't');
    // O teste de nível abre o microfone sem ditado. Fechá-lo não é pausar.
    CHECK(next({.run = 1, .open = true, .ended = 1, .fine = true, .compact = true}) == '-' && next({.run = 1, .ended = 1, .fine = true, .active = true, .compact = true}) == 'o');
    // Expandir sozinha não tem som, nem a janela que volta a ser pequena escondida. À mão, tem.
    watcher = {};
    CHECK(next({.compact = true}) == '-' && next({.run = 1, .heard = true, .open = true, .active = true, .compact = true}) == 'p' && next({.run = 1, .active = true, .alone = 1}) == 'z');
    CHECK(next({.run = 1, .active = true, .compact = true, .alone = 1}) == 'm' && next({.run = 1, .active = true, .alone = 2}) == '-' && next({.run = 1, .alone = 2}) == 'f' && next({.run = 1, .compact = true, .alone = 3}) == '-');
    // Falta um minuto toca com o microfone aberto, uma vez por trecho, e nunca com ele fechado.
    watcher = {};
    CHECK(next({}) == '-' && next({.run = 1, .heard = true, .open = true, .active = true}) == 'p' && next({.run = 1, .heard = true, .open = true, .active = true, .soon = true}) == '1' && next({.run = 1, .heard = true, .open = true, .active = true, .soon = true}) == '-');
    CHECK(next({.run = 1, .active = true}) == 'z' && next({.run = 1, .active = true, .soon = true}) == '-' && next({.run = 1, .active = true}) == '-');
    CHECK(next({.run = 2, .heard = true, .open = true, .active = true}) == 'p' && next({.run = 2, .heard = true, .open = true, .active = true, .soon = true}) == '1');
    // Parar no limite pede atenção, e não é uma pausa.
    CHECK(next({.run = 2, .active = true, .trouble = 1}) == 'x' && next({.run = 2, .active = true, .trouble = 1}) == '-');
    // Juntos, toca só o mais importante, em qualquer combinação. Um grupo desligado não tira a vez dos outros.
    struct Event { Cue cue; std::function<void(CueMoment&)> happen; };
    const Event events[]{{Cue::attention, [](M& m) { m.trouble = 1; }}, {Cue::delivered, [](M& m) { m.ended = 1, m.fine = true; }}, {Cue::undone, [](M& m) { m.undone = 1; }}, {Cue::reviewed, [](M& m) { m.reviewed = 1; }},
        {Cue::paused, [](M& m) { m.open = false; }}, {Cue::smaller, [](M& m) { m.compact = true; }}};
    for (int mask = 1; mask < 64; ++mask) for (int off = -1; off < cue_groups; ++off) {
        CueWatch one;
        const auto wanted = [&](Cue cue) { return static_cast<int>(group_of(cue)) != off; };
        // Com o microfone aberto antes de tudo, só a pausa muda o que está em volta.
        const bool stopping = mask & 16;
        one.next({}, wanted);
        one.next({.run = 1, .heard = true, .open = stopping, .active = true}, wanted);
        one.next({.run = 1, .heard = true, .open = stopping, .active = true}, wanted);
        M now{.run = 1, .heard = true, .open = stopping, .active = true};
        int best = -1;
        std::set<int> allowed;
        for (int i = 0; i < 6; ++i) if (mask >> i & 1) {
            events[i].happen(now);
            if (!wanted(events[i].cue)) continue;
            const int weight = weight_of(events[i].cue);
            if (weight > best) allowed.clear(), best = weight;
            if (weight == best) allowed.insert(static_cast<int>(events[i].cue));
        }
        const auto cue = one.next(now, wanted);
        if (cue.has_value() != !allowed.empty() || (cue && !allowed.contains(static_cast<int>(*cue)))) { std::printf("juntos %d, sem o grupo %d: %c\n", mask, off, cue ? letters[static_cast<int>(*cue)] : '-'); return false; }
        CHECK(!one.next(now, wanted));
    }
    // A ordem combinada: atenção, entrega, conquista e, por último, a janela e os painéis.
    CHECK(weight_of(Cue::attention) > weight_of(Cue::delivered) && weight_of(Cue::delivered) > weight_of(Cue::achieved) && weight_of(Cue::achieved) > weight_of(Cue::learned) && weight_of(Cue::learned) > weight_of(Cue::paused));
    for (int i = 0; i < cue_count; ++i) if (const auto cue = static_cast<Cue>(i); group_of(cue) == CueGroup::window || group_of(cue) == CueGroup::panels) CHECK(weight_of(cue) < weight_of(Cue::paused));
    // Só é entrega o que a pessoa pediu. Não conferido, recusado e copiado por falta de opção pedem atenção.
    const auto fine = [](Act act, Outcome outcome, Sent sent, bool chosen) {
        Conclusion done;
        done.receipt.act = act, done.receipt.outcome = outcome, done.receipt.sent = sent;
        done.chosen = chosen, done.text = "a";
        return outcome_note(done, {}, L"Mouse 5").fine;
    };
    CHECK(fine(Act::insert, Outcome::inserted, Sent::no, false) && fine(Act::copy, Outcome::copied, Sent::no, true) && fine(Act::send, Outcome::inserted, Sent::yes, false));
    CHECK(!fine(Act::copy, Outcome::copied, Sent::no, false) && !fine(Act::insert, Outcome::uncertain, Sent::no, false) && !fine(Act::send, Outcome::inserted, Sent::unsure, false) &&
        !fine(Act::send, Outcome::inserted, Sent::no, false) && !fine(Act::send, Outcome::uncertain, Sent::no, false));
    // Curtos, baixos, diferentes entre si e sem estalo no começo ou no fim.
    const auto peak_of = [](Cue cue) { float most = 0; for (const float one : synthesize(cue)) most = (std::max)(most, std::abs(one)); return most; };
    std::set<std::vector<BYTE>> different;
    for (int i = 0; i < cue_count; ++i) {
        const auto cue = static_cast<Cue>(i);
        const auto samples = synthesize(cue);
        // O de ação que não é possível é grave, e o ouvido pede mais amplitude para o mesmo volume.
        const float peak = cue == Cue::refused ? .25f : .18f;
        if (peak_of(cue) > peak) std::printf("%c: pico %.3f\n", letters[i], peak_of(cue));
        CHECK(cue_length(cue) <= (cue == Cue::achieved ? 1.2 : .7) && peak_of(cue) > .02f && peak_of(cue) <= peak && std::abs(samples.front()) < .01f && std::abs(samples.back()) < .01f);
        const auto wave = cue_wave(cue);
        CHECK(!std::memcmp(wave.data(), "RIFF", 4) && wave.size() == 44 + samples.size() * 2);
        different.insert(wave);
        for (const float bar : cue_shape(cue)) CHECK(bar >= 0 && bar <= 1);
    }
    CHECK(different.size() == cue_count);
    // Todos com o mesmo volume para o ouvido, com folga de 1 dB.
    for (int i = 0; i < cue_count; ++i) if (const auto level = loudness(synthesize(static_cast<Cue>(i))); std::abs(level + 35) > 1) { std::printf("%c: %.1f dB, esperados -35\n", letters[i], level); return false; }
    // Um som menos importante não corta outro. Um pedido da pessoa, sim, e o microfone abrindo também.
    {
        std::mutex lock;
        std::string rung;
        CuePlayer speaker([&](const BYTE* wave) { std::lock_guard guard(lock); rung += wave ? letters[cue_of(wave)] : '.'; return true; });
        const auto rings = [&](const char* expected) { until([&] { std::lock_guard guard(lock); return rung.size() >= std::strlen(expected); }, 2000); Sleep(30); std::lock_guard guard(lock); return rung == expected; };
        speaker.play(Cue::attention);
        // Na mesma hora, sem esperar nada: o som dura menos de um segundo, e depois dele os outros valem.
        speaker.play(Cue::opened);
        speaker.play(Cue::delivered);
        CHECK(rings("x"));
        speaker.play(Cue::opened, true);
        CHECK(rings("xo"));
        speaker.play(Cue::attention);
        CHECK(rings("xox"));
        speaker.hush();
        CHECK(rings("xox."));
        speaker.play(Cue::smaller);
        CHECK(rings("xox.m"));
    }
    // Quem pede um som não espera por ele, e calar sem nada tocando não chama ninguém.
    std::atomic<int> count = 0;
    std::atomic<bool> held = true;
    {
        CuePlayer speaker([&](const BYTE*) { ++count; while (held) Sleep(1); return true; });
        speaker.hush();
        const auto before = GetTickCount64();
        for (int i = 0; i < 100; ++i) speaker.play(Cue::ready);
        speaker.hush();
        CHECK(GetTickCount64() - before < 2000 && until([&] { return count == 1; }));
    }
    held = false;
    // A thread solta ainda usa as duas variáveis. O último pedido é o de sair.
    CHECK(until([&] { return count == 2; }));
    Sleep(50);
    return true;
}

// ---------- os sons no programa inteiro, F6B ----------

bool shrink(bool tiny) {
    return panes::press(tiny ? L"Só o indicador" : L"Mostrar o texto", editor) && until([&] { return looked().compact == tiny; }) && caught_up();
}
bool shut_panel() { PostMessageW(panes::window(), WM_CLOSE, 0, 0); return until([] { return !panes::window(); }) && caught_up(); }
std::string modeled() { return with({{"reviewer", json(folder->root / L"revisor")}, {"review", "\"model\""}}); }
bool judged() { return until([] { return !kept().reviewer.seal.empty(); }); }
void reviewing() {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", L"Marque na quinta. Houve problemas, viu.");
}
// Cada acontecimento toca o seu som uma vez. Sem o grupo dele, ou sem a chave geral, nenhum.
bool each_sound(std::initializer_list<int> kinds) {
    adjust = [](Shell& shell) { shell.sound = listen_to; };
    reviewing();
    choose_copy();
    const Place place;
    facing = place.window;
    // -1 são todos, de 0 a 3 cada grupo sozinho, e 4 todos sem a chave geral.
    for (const int kind : kinds) {
        write_bytes(folder->file(Store::settings), modeled());
        std::array<bool, cue_groups> groups{};
        for (int i = 0; i < cue_groups; ++i) groups[i] = kind == i || kind < 0 || kind == cue_groups;
        sounding(groups, kind != cue_groups);
        silence();
        Opened app;
        CHECK(ready() && judged());
        std::string expected;
        const auto then = [&](const char* cues) {
            double longest = 0;
            for (; *cues; ++cues) {
                const auto cue = static_cast<Cue>(std::strchr(letters, *cues) - letters);
                if (kind != cue_groups && groups[static_cast<std::size_t>(group_of(cue))]) expected += *cues, longest = (std::max)(longest, cue_length(cue));
            }
            const bool good = hears(expected.c_str());
            // Até o som acabar, um menos importante não toca.
            Sleep(static_cast<DWORD>(longest * 1000));
            return good;
        };
        // A janela já abre para ditar, então vale só o "pode falar".
        CHECK(dictate() && then("p"));
        press(pause);
        CHECK(paused() && texted() && then("zr") && chosen());
        CHECK(shrink(true) && then("m") && shrink(false) && then("g"));
        press(confirm);
        CHECK(resting() && then(groups[0] ? "t" : "f"));
        CHECK(choose(L'b') && until([] { return scene().editable; }) && then("o"));
        press(cancel);
        CHECK(resting() && then("f"));
        device.refusal = CaptureError::denied;
        press(start);
        CHECK(until([] { return scene().mood == Mood::error; }) && then("x"));
        device.refusal = CaptureError::none;
        press(cancel);
        CHECK(resting() && then("f"));
        // Os painéis, a chave que liga e a que desliga. Escolher um tema não é uma chave.
        CHECK(panel(visuals) && then("a") && flip(L"Avisos de sucesso") && then("d") && flip(L"Avisos de sucesso") && then("l") && panes::press(L"Escuro") && until([] { return panes::on(L"Escuro"); }) && then(""));
        CHECK(shut_panel() && then("e") && app.close());
    }
    SetEnvironmentVariableW(L"ENUNCY_FAKE", nullptr);
    return true;
}

bool sound_all() { return each_sound({-1, cue_groups}); }
bool sound_groups() { return each_sound({0, 1, 2, 3}); }

// Um pouco de fala de tempo em tempo, enquanto existe. Sem parar, a janela se redesenharia mil vezes por segundo.
class Speaking {
    std::jthread thread_{[](std::stop_token stop) { while (!stop.stop_requested()) { device.feed(1, {.5f}); Sleep(200); } }};
};

// Tantos segundos de fala de uma vez. O motor falso diz quantas amostras recebeu.
bool speak(int seconds) { device.feed(seconds * 100, {.5f}); return until([] { return device.drained(); }, 60000); }

// Com o microfone aberto, só o "pode falar" e, aos nove minutos, o "falta 1 minuto". Os outros nem tocam depois, atrasados.
bool sound_mic() {
    adjust = [](Shell& shell) { shell.sound = listen_to; };
    write_bytes(folder->file(Store::settings), with());
    sounding({true, true, true, true});
    choose_copy();
    const Place place;
    facing = place.window;
    std::optional<Speaking> voiced;
    Opened app;
    CHECK(ready());
    // Com os painéis abertos ou não, falando, tudo o que tem som acontece. Termina de quatro jeitos.
    for (const char ending : {'c', 'p', 'k', 'r'}) {
        const bool panels = ending == 'p' || ending == 'k';
        if (panels) CHECK(panel(visuals)); else if (panes::window()) CHECK(shut_panel());
        Sleep(100);
        silence();
        CHECK(dictate() && hears("p") && !heard()[0].closed);
        // A gravação continua chegando. Sem ela, em um computador lento, o microfone seria dado como parado.
        voiced.emplace();
        const auto before = calls.load();
        CHECK(shrink(false) && shrink(true));
        // Fechar os painéis abertos, abrir os fechados, e mudar uma chave.
        if (panels) CHECK(shut_panel());
        CHECK(panel(visuals) && flip(L"Avisos de sucesso") && flip(L"Avisos de sucesso"));
        Sleep(150);
        CHECK(calls == before && !device.closed() && order() == "p");
        voiced.reset();
        if (ending == 'c') {
            // O microfone demora a fechar. Até lá, silêncio.
            device.hold_close = true;
            press(cancel);
            Sleep(700);
            CHECK(order() == "p");
            device.hold_close = false;
            CHECK(resting() && hears("pf") && heard()[1].closed);
        } else if (ending == 'k') {
            device.hold_close = true;
            press(confirm);
            Sleep(200);
            CHECK(order() == "p");
            device.hold_close = false;
            CHECK(resting() && until([] { return order().size() > 1; }) && order().substr(0, 2) == "pt");
        } else {
            press(pause);
            CHECK(paused() && texted() && hears("pz"));
            if (ending == 'r') {
                CHECK(dictate(pause) && hears("pzp"));
                voiced.emplace();
                CHECK(shrink(false) && shrink(true) && flip(L"Avisos de sucesso") && flip(L"Avisos de sucesso") && hears("pzp"));
                voiced.reset();
                press(pause);
                CHECK(paused() && texted() && hears("pzpz"));
            }
            press(cancel);
            CHECK(resting());
        }
        for (const auto& one : heard()) CHECK(one.cue == 0 || one.closed);
        Sleep(700);
    }
    // Nove minutos de fala, com o mesmo de antes acontecendo depois do aviso.
    silence();
    CHECK(dictate() && hears("p") && speak(540) && hears("p1") && !heard()[1].closed);
    voiced.emplace();
    CHECK(shrink(false) && shrink(true) && panel(visuals) && flip(L"Avisos de sucesso") && flip(L"Avisos de sucesso") && shut_panel() && hears("p1") && !device.closed());
    voiced.reset();
    press(cancel);
    CHECK(resting() && hears("p1f") && heard()[2].closed);
    Sleep(700);
    // O teste de nível também abre o microfone, e não é uma pausa.
    CHECK(panel(L"Áudio e atalhos"));
    Sleep(100);
    silence();
    const int opens = device.opens;
    CHECK(panes::press(L"Testar") && until([&] { return device.opens == opens + 1 && !device.closed(); }));
    CHECK(panel(visuals) && hears("") && app.close());
    return true;
}

bool sound_priority() {
    // Um aparelho lento, que segura cada chamada.
    static std::atomic<int> hold = 0;
    adjust = [](Shell& shell) { shell.sound = [](const BYTE* wave) { const bool good = listen_to(wave); Sleep(hold); return good; }; };
    write_bytes(folder->file(Store::settings), with());
    sounding({true, true, true, true});
    choose_copy();
    const Place place;
    facing = place.window;
    Opened app;
    CHECK(ready());
    silence();
    CHECK(dictate() && hears("p"));
    press(pause);
    // O som da pausa pode sair depois de a pausa aparecer. Ainda tocando, ele calaria a primeira troca de modo.
    CHECK(paused() && texted() && chosen() && hears("pz"));
    Sleep(500);
    // O som sai na hora da troca, e não na próxima volta do relógio da janela, de meio segundo. As trocas caem em pontos diferentes dessa volta.
    silence();
    ULONGLONG late = 0;
    for (int i = 0; i < 6; ++i) {
        Sleep(130 * i);
        CHECK(shrink(i % 2 == 0));
        const auto changed = GetTickCount64();
        CHECK(until([&] { return heard().size() == static_cast<std::size_t>(i) + 1; }));
        late += GetTickCount64() - changed;
    }
    if (late >= 6 * 150) std::printf("trocas: %llu ms de atraso somados\n", late);
    CHECK(late < 6 * 150);
    // Trocar de modo dez vezes seguidas: nada fica na fila, e o último som é o do modo que ficou.
    silence();
    hold = 400;
    const auto began = GetTickCount64();
    for (int i = 0; i < 11; ++i) CHECK(shrink(i % 2 == 0));
    const auto took = GetTickCount64() - began;
    const auto at_once = order().size();
    Sleep(1300);
    const auto rung = order();
    CHECK(!rung.empty() && rung.back() == 'm' && rung.size() <= took / 400 + 2 && rung.size() <= at_once + 1);
    Sleep(500);
    CHECK(order() == rung && shrink(false));
    hold = 0;
    Sleep(900);
    // Entregar fecha a janela. Toca um som só, o da entrega.
    silence();
    press(confirm);
    CHECK(resting() && hears("t"));
    // Não deu para copiar por falta de opção, nem abrir o microfone: só a atenção, com a janela abrindo ou fechando junto.
    Sleep(500);
    silence();
    device.refusal = CaptureError::denied;
    press(start);
    CHECK(until([] { return scene().mood == Mood::error; }) && hears("x"));
    device.refusal = CaptureError::none;
    Sleep(700);
    press(cancel);
    CHECK(resting() && hears("xf") && app.close());
    return true;
}

// Um aparelho de som que demora meio segundo em cada chamada não pode atrasar nada.
bool sound_delay() {
    static std::atomic<int> rang = 0;
    constexpr int slow = 500;
    adjust = [](Shell& shell) { shell.sound = [](const BYTE*) { ++rang; Sleep(slow); return true; }; };
    choose_copy();
    const Place place;
    facing = place.window;
    std::array<std::array<long long, 4>, 2> best{};
    for (const bool on : {false, true}) {
        write_bytes(folder->file(Store::settings), with());
        sounding({true, true, true, true}, on);
        Opened app;
        CHECK(ready());
        auto& least = best[on];
        least.fill(LLONG_MAX);
        for (int i = 0; i < 5; ++i) {
            const auto timed = [&](int which, auto act, auto done) {
                LARGE_INTEGER a, b, unit;
                QueryPerformanceFrequency(&unit);
                QueryPerformanceCounter(&a);
                act();
                // A janela também precisa estar livre para a próxima mensagem.
                if (!until(done) || !caught_up()) return false;
                QueryPerformanceCounter(&b);
                least[which] = (std::min)(least[which], (b.QuadPart - a.QuadPart) * 1000 / unit.QuadPart);
                return true;
            };
            const int opens = device.opens;
            // Abrir o microfone, mostrar a janela dos painéis, trocar de modo e entregar.
            device.feed(40, {0.5f});
            CHECK(timed(0, [] { press(start); }, [&] { return device.opens == opens + 1 && device.drained() && scene().mood == Mood::recording; }));
            Sleep(100);
            press(pause);
            CHECK(paused() && texted() && chosen());
            CHECK(timed(1, [] { panes::press(L"Só o indicador", editor); }, [] { return looked().compact; }) && shrink(false));
            CHECK(timed(2, [] { press(confirm); }, [] { return shows(L"| Repouso |"); }) && resting());
            CHECK(timed(3, [] { choose(L'p'); }, [] { return panes::window() != nullptr; }) && shut_panel());
        }
        CHECK(on == (rang > 0) && app.close());
    }
    const char* names[]{"microfone", "modo", "entrega", "painéis"};
    bool good = true;
    for (int i = 0; i < 4; ++i) {
        std::printf("%s: %lld ms sem sons, %lld ms com sons\n", names[i], best[0][i], best[1][i]);
        good = good && best[1][i] < best[0][i] + slow / 2;
    }
    return good;
}

// ---------- os perfis ----------

struct Profile4 { const wchar_t* name; Power power; bool preload; int idle; bool preview, reviewer; };
constexpr Profile4 profiles[]{{L"Econômico", Power::economy, false, 0, false, false}, {L"Equilibrado", Power::balanced, false, 300, true, true}};
bool matches(const Settings& s, const Profile4& p) { return s.power == p.power && s.preload == p.preload && s.idle_seconds == p.idle && s.preview == p.preview && s.keep_reviewer == p.reviewer; }
// Os mesmos valores com o resto igual ao de antes.
Settings rested(Settings s) { s.power = {}, s.preload = {}, s.idle_seconds = {}, s.preview = {}, s.keep_reviewer = {}; return s; }

bool table() {
    CHECK(matches(Settings{}, profiles[1]));
    for (const auto& p : profiles) {
        Settings s;
        s.require_pause = true, s.microphone = "usb", s.review = Reviewing::rules;
        const auto before = rested(s);
        use_power(s, p.power);
        CHECK(matches(s, p) && rested(s) == before && power_of(s) == p.power);
        // Qualquer dos quatro, mudado, tira o nome.
        for (int i = 0; i < 4; ++i) {
            auto other = s;
            if (i == 0) other.preload = !other.preload;
            if (i == 1) other.idle_seconds = 60;
            if (i == 2) other.preview = !other.preview;
            if (i == 3) other.keep_reviewer = !other.keep_reviewer;
            CHECK(power_of(other) == Power::custom);
        }
        auto same = s;
        use_power(same, Power::custom);
        CHECK(same.power == Power::custom);
        same.power = s.power;
        CHECK(same == s);
        // Ida e volta pelo arquivo.
        Preferences file(folder->profile);
        CHECK(file.save(s) && Preferences(folder->profile).current() == s);
    }
    return true;
}

// O rádio de um perfil.
std::optional<panes::Seen> radio(std::wstring_view name) {
    for (auto& seen : panes::all()) if (seen.name == name && seen.type == UIA_RadioButtonControlTypeId) return seen;
    return {};
}
bool pick_radio(std::wstring_view name) {
    const auto seen = radio(name);
    panes::ComPtr<IUIAutomationSelectionItemPattern> choice;
    return seen && SUCCEEDED(seen->element->GetCurrentPatternAs(UIA_SelectionItemPatternId, IID_PPV_ARGS(&choice))) && choice && SUCCEEDED(choice->Select()) &&
        until([&] { const auto now = radio(name); return now && now->on.value_or(false); });
}
constexpr auto preloading = L"Carregar ao abrir", keeping = L"Manter o revisor carregado", idling = L"Liberar após ficar parado";
std::wstring idle_shown() {
    const auto seen = panes::find(idling);
    panes::ComPtr<IUIAutomationValuePattern> value;
    BSTR text = nullptr;
    for (const auto& one : panes::all()) if (one.name == idling && one.type == UIA_ComboBoxControlTypeId && SUCCEEDED(one.element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) && value) value->get_CurrentValue(&text);
    std::wstring shown(text ? text : L"");
    SysFreeString(text);
    return shown;
}
bool profiles_page() {
    write_bytes(folder->file(Store::settings), with({{"review", "\"rules\""}, {"requirePause", "true"}}));
    Burden now{Burden::Part{16384, 9000, 200}, Burden::Part{8192, 1400, 0}};
    adjust = [&](Shell& shell) { shell.burden = [now] { return now; }; };
    {
        Opened app;
        CHECK(ready() && panel(powers) && radio(L"Equilibrado")->on.value_or(false) && idle_shown() == L"5 minutos");
        CHECK(until([] { return panes::find(L"RAM: Enuncy usa 0,2 GB de 16 GB") && panes::find(L"Vídeo: Enuncy usa 0 GB de 8 GB"); }));
        const auto before = rested(kept());
        const wchar_t* shown[]{L"Liberar logo", L"5 minutos"};
        for (int i = 0; i < 4; ++i) {
            const auto& p = profiles[i % 2];
            CHECK(pick_radio(p.name) && until([&] { return matches(kept(), p); }) && rested(kept()) == before);
            CHECK(panes::on(preloading) == p.preload && panes::on(glimpse) == p.preview && panes::on(keeping) == p.reviewer && idle_shown() == shown[i % 2]);
            // Escolher um perfil não carrega nada na hora.
            CHECK(!created() && !device.attempts);
        }
        // Mudar um item passa para Personalizado, e voltar devolve o nome.
        for (const auto* item : {preloading, glimpse, keeping}) {
            CHECK(flip(item) && until([] { return radio(L"Personalizado")->on.value_or(false); }) && until([] { return kept().power == Power::custom; }));
            CHECK(flip(item) && until([] { return radio(L"Equilibrado")->on.value_or(false); }) && until([] { return matches(kept(), profiles[1]); }));
        }
        // Escolher Personalizado não muda valor nenhum.
        const auto same = kept();
        CHECK(pick_radio(L"Personalizado") && until([] { return kept().power == Power::custom; }));
        auto expected = same;
        expected.power = Power::custom;
        CHECK(kept() == expected);
        // Carregar e liberar por aqui, sem microfone.
        CHECK(panes::press(L"Carregar modelos") && until([] { return created(speech_exe) == 1; }) && until([] { return panes::enabled(L"Liberar agora"); }));
        CHECK(panes::press(L"Liberar agora") && until(exited) && until([] { return panes::enabled(L"Carregar modelos"); }) && !device.attempts && app.close());
    }
    return true;
}
bool profiles_run() {
    adjust = {};
    // Econômico: nada antes da fala, sem prévia, e nada depois.
    write_bytes(folder->file(Store::settings), with({{"power", "\"economy\""}, {"idleSeconds", "0"}, {"preview", "false"}, {"keepReviewer", "false"}}));
    {
        const auto before = created();
        Opened app;
        CHECK(ready() && matches(kept(), profiles[0]));
        Sleep(300);
        CHECK(created() == before && speaks() && created() == before + 1 && until(exited));
        Sleep(700);
        CHECK(created() == before + 1 && look_at_menu().has(L"Carregar modelos") && app.close());
    }
    // Equilibrado: a primeira fala carrega, e a seguinte já encontra o modelo.
    write_bytes(folder->file(Store::settings), with());
    {
        const auto before = created();
        Opened app;
        CHECK(ready() && matches(kept(), profiles[1]));
        Sleep(300);
        CHECK(created() == before && speaks() && until([&] { return created() == before + 2; }) && until([] { return look_at_menu().has(L"Liberar modelos"); }));
        CHECK(speaks() && until([&] { return created() == before + 3; }));
        // Liberado pela pessoa, não volta sozinho.
        CHECK(choose(L'l') && until(exited));
        Sleep(700);
        CHECK(created() == before + 3 && app.close());
    }
    // Carregar ao abrir, à parte dos perfis: pronto sem microfone. O nome antigo do arquivo vale como Personalizado.
    const auto fast = with({{"power", "\"performance\""}, {"idleSeconds", "-1"}, {"preload", "true"}});
    write_bytes(folder->file(Store::settings), fast);
    {
        const auto before = created();
        const int attempts = device.attempts;
        Opened app;
        CHECK(until([&] { return created() == before + 1; }) && ready() && kept().power == Power::custom && kept().preload && kept().idle_seconds == -1 && device.attempts == attempts);
        CHECK(speaks() && until([&] { return created() == before + 2; }) && app.close());
    }
    // A proteção de memória vale em todos. Sem folga, nada carrega ao abrir nem depois da fala, e ninguém é avisado à toa.
    full = true;
    for (const auto& text : {fast, with(), with({{"power", "\"economy\""}, {"idleSeconds", "0"}, {"preview", "false"}, {"keepReviewer", "false"}})}) {
        write_bytes(folder->file(Store::settings), text);
        const auto before = created();
        Opened app;
        CHECK(ready());
        Sleep(300);
        CHECK(created() == before && !announced() && dictate());
        press(pause);
        CHECK(until([] { return device.closed() && scene().mood == Mood::error; }) && created() == before);
        press(cancel);
        CHECK(resting() && app.close());
    }
    full = false;
    return true;
}
bool powers_all() { return profiles_page() && profiles_run(); }

// ---------- a página Aparência e sons ----------

// O valor da opacidade, como um leitor de tela o ouve.
double dragged() { for (const auto& one : panes::all()) if (one.type == UIA_SliderControlTypeId) return one.value.value_or(0); return 0; }
bool look_page() {
    write_bytes(folder->file(Store::settings), with());
    const auto file = folder->file(Store::look);
    {
        Opened app;
        CHECK(ready() && panel(visuals));
        Look expected = looked();
        CHECK(expected.sounds && std::ranges::count(expected.groups, true) == cue_groups && panes::on(master) && panes::on(group_names[0]));
        const std::vector<std::pair<const wchar_t*, std::function<void(Look&)>>> controls{
            {L"Claro", [](Look& l) { l.theme = Theme::light; }}, {L"Escuro", [](Look& l) { l.theme = Theme::dark; }}, {L"Do Windows", [](Look& l) { l.theme = Theme::system; }},
            {L"Estreita", [](Look& l) { l.width = 380; }}, {L"Larga", [](Look& l) { l.width = 900; }}, {L"Padrão", [](Look& l) { l.width = 660; }},
            {L"Perto do campo", [](Look& l) { l.placing = Placing::field; }}, {L"Perto do mouse", [](Look& l) { l.placing = Placing::pointer; }}, {L"Fixa", [](Look& l) { l.placing = Placing::fixed; }},
            {L"Do jeito que ficou", [](Look& l) { l.as_left = true; }}, {L"Pequena, e abre ao pausar", [](Look& l) { l.as_left = false; }},
            {L"Desligadas", [](Look& l) { l.still = true; }}, {L"Seguir o Windows", [](Look& l) { l.still = false; }}, {L"Avisos de sucesso", [](Look& l) { l.notes = false; }},
            // Tudo começa ligado. A chave geral cala os quatro, e cada um guarda a sua escolha.
            {master, [](Look& l) { l.sounds = false; }}, {master, [](Look& l) { l.sounds = true; }}, {group_names[0], [](Look& l) { l.groups[0] = false; }}, {group_names[3], [](Look& l) { l.groups[3] = false; }},
            {master, [](Look& l) { l.sounds = false; }}, {master, [](Look& l) { l.sounds = true; }}, {group_names[1], [](Look& l) { l.groups[1] = false; }}, {group_names[2], [](Look& l) { l.groups[2] = false; }},
            {group_names[1], [](Look& l) { l.groups[1] = true; }}};
        const auto settings = read_bytes(folder->file(Store::settings));
        for (const auto& [name, change] : controls) {
            change(expected);
            if (!(panes::press(name) && until([&] { return looked() == expected; }))) { std::printf("%ls\n", name); return false; }
        }
        // Sem a chave geral, as dos grupos aparecem apagadas e não mudam.
        expected.sounds = false;
        CHECK(panes::press(master) && until([&] { return looked() == expected; }) && until([] { return !panes::enabled(group_names[1]); }));
        for (int i = 0; i < cue_groups; ++i) PostMessageW(::tray, WM_APP + 7, static_cast<WPARAM>(PanelAct::sound_dictation) + i, 0);
        CHECK(caught_up() && looked() == expected && panes::enabled(L"Ouvir Pausar"));
        // A opacidade pela automação, como faria um leitor de tela. Fora da faixa é recusada.
        panes::ComPtr<IUIAutomationRangeValuePattern> range;
        for (const auto& seen : panes::all()) if (seen.type == UIA_SliderControlTypeId) seen.element->GetCurrentPatternAs(UIA_RangeValuePatternId, IID_PPV_ARGS(&range));
        CHECK(range && FAILED(range->SetValue(40)) && SUCCEEDED(range->SetValue(84)));
        expected.opacity = 84;
        CHECK(until([&] { return looked() == expected; }) && until([] { return dragged() == 84; }));
        // Arrastar mostra na hora e grava só quando a pessoa solta.
        const auto window = panes::window();
        for (const auto& slider : panes::all()) if (slider.type == UIA_SliderControlTypeId) {
            RECT r{};
            CHECK(SUCCEEDED(slider.element->get_CurrentBoundingRectangle(&r)));
            const auto at = [&](LONG x) { POINT p{x, (r.top + r.bottom) / 2}; ScreenToClient(window, &p); return MAKELPARAM(p.x, p.y); };
            SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at(r.right - 1));
            CHECK(until([] { return dragged() == 100; }) && looked().opacity == 84);
            SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, at(r.left));
            CHECK(until([] { return dragged() == 50; }) && looked().opacity == 84);
            SendMessageW(window, WM_LBUTTONUP, 0, at(r.left));
            expected.opacity = 50;
            CHECK(until([&] { return looked() == expected; }));
        }
        CHECK(read_bytes(folder->file(Store::settings)) == settings && !device.attempts && app.close() && looked() == expected);
    }
    // Um arquivo que não se entende fica como está, e a página não muda nada até ele ser corrigido.
    write_bytes(file, "{metade");
    Opened app;
    CHECK(ready() && panel(visuals) && panes::says(L"O Enuncy não entendeu editor.json") && !panes::enabled(L"Escuro") && !panes::enabled(master));
    PostMessageW(::tray, WM_APP + 7, static_cast<WPARAM>(PanelAct::theme_dark), 0);
    CHECK(caught_up() && read_bytes(file) == "{metade" && !panes::on(L"Escuro") && panes::on(L"Do Windows"));
    // As três chaves de antes dos grupos continuam valendo.
    for (const auto& [name, group] : {std::pair("soundReady", 0), std::pair("soundDelivered", 0), std::pair("soundAttention", 2)}) {
        const auto old = folder->root / L"antigo.json";
        write_bytes(old, R"({"version":1,"theme":"system","compact":false,"width":660,"height":0,")"s + name + R"(":true})");
        const auto read = LookFile(old).current();
        std::array<bool, cue_groups> wanted{};
        wanted[group] = true;
        CHECK(read.sounds && read.groups == wanted);
    }
    // Um arquivo de quando os sons começavam desligados só dizia os ligados.
    const auto read = [](const char* chosen) { return parse_look(R"({"version":1,"theme":"system","compact":false,"width":660,"height":0)"s + chosen + "}").value(); };
    CHECK(read("") == Look{} && !read(R"(,"soundWindow":true)").sounds);
    const auto some = read(R"(,"sounds":true,"soundWindow":true)");
    CHECK((some.sounds && some.groups == std::array{false, true, false, false}));
    // Desligar é o que fica escrito, em qualquer combinação.
    for (int mask = 0; mask < 32; ++mask) {
        Look one;
        one.sounds = mask & 16;
        for (int i = 0; i < cue_groups; ++i) one.groups[i] = mask >> i & 1;
        CHECK(parse_look(write_look(one)) == one);
    }
    // As outras páginas são do outro arquivo.
    CHECK(panel(powers) && panes::enabled(preloading) && panel(visuals));
    fs::remove(file);
    Look fixed;
    fixed.theme = Theme::dark;
    fixed.placing = Placing::pointer;
    CHECK(LookFile(file).save(fixed) && panes::press(L"Ler de novo") && until([] { return panes::on(L"Escuro") && panes::on(L"Perto do mouse") && panes::enabled(L"Claro"); }));
    CHECK(panes::press(L"Claro") && until([] { return looked().theme == Theme::light; }) && app.close());
    return true;
}
#include "small_app.hpp"
#include "panel_moves.hpp"
#include "looks_live.hpp"
} // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 1;
    const std::wstring_view first = argv[1];
    if (first == L"berths") return berths() ? 0 : 1;
    if (first == L"cues") return cues() ? 0 : 1;
    if (first == L"table") {
        Folder mine;
        folder = &mine;
        return table() ? 0 : 1;
    }
    // Na tela em uso, só com autorização. "rehearse" é o ensaio, em uma área criada por quem chama.
    if ((argc == 3 || (argc == 4 && argv[3] == L"ouvir"sv)) && (first == L"live" || first == L"rehearse")) {
        wchar_t desk[128]{};
        const bool in_use = !GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr) || !_wcsicmp(desk, L"Default");
        if (in_use != (first == L"live")) return 3;
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Folder mine;
        folder = &mine;
        const int result = live::play(argv[2], first == L"rehearse", argc == 4);
        return until(exited) ? result : 1;
    }
    if (first != L"run") return aside(L"\""s + argv[1] + L"\" ");
    if (argc < 3) return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {{L"look_opacity", opacity}, {L"look_place", place}, {L"look_motion", motion}, {L"sound_off", sound_off},
        {L"sound_events", sound_events}, {L"sound_absent", sound_absent}, {L"sound_all", sound_all}, {L"sound_groups", sound_groups}, {L"sound_mic", sound_mic}, {L"sound_priority", sound_priority}, {L"sound_delay", sound_delay}, {L"power_profiles", powers_all}, {L"panel_look", look_page},
        {L"small_start", little::start}, {L"small_pause", little::pausing_ways}, {L"small_rules", little::rules}, {L"small_limit", little::limit}, {L"small_keep", little::keep}, {L"small_mic", little::microphone}, {L"small_deliver", little::deliveries}, {L"small_focus", little::focus},
        {L"move_window", move::window}, {L"move_still", move::still}, {L"move_rest", move::rest}, {L"move_chart", move::chart}, {L"move_panels", move::panels}};
    for (const auto& [key, scenario] : scenarios) if (key == argv[2]) {
        Folder mine;
        folder = &mine;
        const bool ok = scenario();
        stuck = false;
        const bool clean = until(exited);
        if (!clean) std::fprintf(stderr, "saída com processo\n");
        return ok && clean ? 0 : 1;
    }
    return 1;
}
