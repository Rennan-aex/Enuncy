// Página Áudio e atalhos, com o programa inteiro aberto em uma área de trabalho própria. Nada aparece na tela em uso, e nenhum microfone de verdade abre.
#include "aside.hpp"
#include "opened.hpp"
#include "wasapi.hpp"

#include <wtsapi32.h>

namespace {
constexpr auto general = L"Geral", devices = L"Aparelho", testing = L"Testar", stop_testing = L"Parar o teste", usual = L"Usar o padrão do Windows", defaults = L"Restaurar teclas padrão", undo = L"Desfazer", give_up = L"Desistir";
constexpr auto one_tap = L"Um toque", hold = L"Segurar para falar", twice = L"Toque duplo";
constexpr UINT lifted = WM_APP + 8;

std::string with(std::map<std::string, std::string> changed = {}) {
    changed.try_emplace("engine", json(folder->root / L"motor"));
    changed.try_emplace("idleSeconds", "-1");
    return third(changed);
}
Settings kept() { return Preferences(folder->profile).current(); }
// O motor conferido na primeira abertura guarda a própria conferência, e depois disso o arquivo fica parado.
// O microfone abre antes de o título mudar. Sem esperar pelos dois, o teste leria o Repouso de antes.
bool listening(int opens) { return until([&] { return device.opens == opens; }) && until([] { return !shows(L"| Repouso |"); }); }
bool ready() { return until([] { return shows(L"| Turbo |"); }) && resting() && until([] { return !kept().engine.seal.empty(); }); }
bool gone() { return until([] { return !panes::window(); }); }
void plug(std::vector<InputDevice> list, std::wstring usual_one, std::wstring chosen = {}) {
    std::lock_guard lock(plugs);
    plugged = {std::move(list), std::move(usual_one), std::move(chosen)};
}
std::vector<std::string> heard_from() {
    std::lock_guard lock(plugs);
    return opened_as;
}
const InputDevice desk{"{0.0.1}.{usb}", L"Microfone USB de mesa"}, built{"{0.0.1}.{note}", L"Microfone embutido"}, phone{"{0.0.1}.{fone}", L"Fone Bluetooth"};

template<class Pattern>
panes::ComPtr<Pattern> pattern(std::wstring_view name, PATTERNID id) {
    panes::ComPtr<Pattern> made;
    if (const auto seen = panes::find(name)) seen->element->GetCurrentPatternAs(id, IID_PPV_ARGS(&made));
    return made;
}
// O que a lista de microfones mostra fechada.
std::wstring device_shown() {
    const auto value = pattern<IUIAutomationValuePattern>(devices, UIA_ValuePatternId);
    BSTR text = nullptr;
    if (!value || FAILED(value->get_CurrentValue(&text))) return {};
    std::wstring result(text ? text : L"");
    SysFreeString(text);
    return result;
}
std::vector<std::wstring> choices() {
    std::vector<std::wstring> names;
    for (const auto& seen : panes::all()) if (seen.type == UIA_ListItemControlTypeId) names.push_back(seen.name);
    return names;
}
bool unfold() {
    const auto list = pattern<IUIAutomationExpandCollapsePattern>(devices, UIA_ExpandCollapsePatternId);
    return list && SUCCEEDED(list->Expand()) && until([] { return !choices().empty(); });
}
bool sounds_page() { return panel(sounds) && until([] { return !device_shown().empty() && looks > 0; }); }

// O nome do botão de uma das quatro teclas.
std::wstring button(int which, std::wstring_view key) { return key_titles[which] + L": "s + std::wstring(key); }
constexpr auto waiting = L"aperte a nova tecla";
bool changing(int which) { return panes::press(button(which, show_chord(kept().shortcuts[which]))) && until([&] { return panes::find(button(which, waiting)).has_value(); }); }
bool settled(int which, std::string_view name) {
    return until([&] { return panes::find(button(which, show_chord(name))).has_value(); }) && until([&] { return kept().shortcuts[which] == name; });
}
// Uma combinação apertada na janela dos painéis, com os modificadores presos para a thread dela.
void combo(UINT mods, UINT key, bool falls = true) {
    const auto window = panes::window();
    const auto there = GetWindowThreadProcessId(window, nullptr), here = GetCurrentThreadId();
    AttachThreadInput(here, there, TRUE);
    BYTE state[256]{}, before[256]{};
    GetKeyboardState(before);
    const std::pair<UINT, int> all[]{{MOD_CONTROL, VK_CONTROL}, {MOD_ALT, VK_MENU}, {MOD_SHIFT, VK_SHIFT}, {MOD_WIN, VK_LWIN}};
    for (const auto& [bit, vk] : all) if (mods & bit) state[vk] = 0x80;
    SetKeyboardState(state);
    const Combo chord{mods, key};
    if (chord.mouse()) {
        SendMessageW(window, WM_XBUTTONDOWN, MAKEWPARAM(0, key == VK_XBUTTON1 ? XBUTTON1 : XBUTTON2), MAKELPARAM(300, 300));
        SendMessageW(window, WM_XBUTTONUP, MAKEWPARAM(0, key == VK_XBUTTON1 ? XBUTTON1 : XBUTTON2), MAKELPARAM(300, 300));
    } else {
        for (const auto& [bit, vk] : all) if (mods & bit) SendMessageW(window, WM_KEYDOWN, vk, 1);
        // Sem a descida, a combinação é de outro programa.
        if (falls) SendMessageW(window, WM_KEYDOWN, key, 1), SendMessageW(window, WM_KEYDOWN, key, 1 | 1 << 30);
        SendMessageW(window, WM_KEYUP, key, 1);
    }
    ZeroMemory(state, sizeof state);
    SetKeyboardState(state);
    AttachThreadInput(here, there, FALSE);
}
std::map<int, Combo> registered() {
    std::lock_guard lock(text_mutex);
    return chords;
}
void occupy(std::vector<Combo> all) {
    std::lock_guard lock(text_mutex);
    busy = std::move(all);
}
// Como o Windows entrega uma tecla registrada.
void strike(int which) {
    const auto all = registered();
    if (const auto at = all.find(which + 1); at != all.end()) PostMessageW(tray, WM_HOTKEY, at->first, MAKELPARAM(at->second.mods, at->second.key));
}
// A tela, o teclado e o microfone de verdade ficam como estavam.
bool untouched(int attempts) {
    Sleep(80);
    return device.attempts == attempts && device.closed();
}

bool audio_devices() {
    // Só pergunta ao Windows, sem abrir. Vale também em um computador sem microfone.
    for (const auto& one : wasapi_microphones("{0.0.1}.{nenhum}").list) CHECK(!one.id.empty() && !one.name.empty());
    write_bytes(folder->file(Store::settings), with());
    plug({desk, built, phone}, phone.name);
    Opened app;
    CHECK(ready() && !looks && sounds_page() && until([] { return device_shown() == L"Padrão do Windows (Fone Bluetooth)"; }));
    CHECK(unfold() && choices() == (std::vector<std::wstring>{L"Padrão do Windows (Fone Bluetooth)", desk.name, built.name, phone.name}));
    CHECK(panes::on(L"Padrão do Windows (Fone Bluetooth)") && !panes::on(desk.name) && untouched(0) && !created());
    // Escolher guarda o identificador, e não abre nada.
    CHECK(panes::press(desk.name) && until([] { return device_shown() == desk.name; }) && until([] { return kept().microphone == desk.id; }) && choices().empty());
    CHECK(microphones.back() == desk.id && untouched(0) && heard_from().empty());
    CHECK(dictate() && heard_from() == std::vector{desk.id});
    // Com um ditado em curso, a escolha vale para a próxima abertura.
    device.flowing = true;
    CHECK(unfold() && panes::press(built.name) && until([] { return kept().microphone == built.id; }) && shows(L"| Gravando |") && !device.closed() && device.opens == 1);
    device.flowing = false;
    press(pause);
    CHECK(paused());
    CHECK(dictate(pause) && heard_from() == (std::vector{desk.id, built.id}));
    press(cancel);
    CHECK(resting() && untouched(2));
    // Só pelo teclado, a lista abre, anda e escolhe.
    const auto key = [](WPARAM k) { SendMessageW(panes::window(), WM_KEYDOWN, k, 1); };
    const auto focused = [] { for (const auto& it : panes::all()) if (it.focused) return it.name; return std::wstring{}; };
    for (int i = 0; i < 24 && focused() != devices; ++i) key(VK_TAB);
    CHECK(focused() == devices);
    key(VK_RETURN);
    CHECK(until([] { return choices().size() == 4; }) && until([&] { return focused() == built.name; }));
    key(VK_ESCAPE);
    CHECK(until([] { return choices().empty(); }) && panes::window() && kept().microphone == built.id);
    key(VK_F4);
    key(VK_HOME);
    CHECK(until([&] { return focused() == L"Padrão do Windows (Fone Bluetooth)"; }));
    key(VK_RETURN);
    CHECK(until([] { return kept().microphone.empty(); }) && until([&] { return focused() == devices; }) && untouched(2));
    // Um microfone que chega aparece sozinho, sem mudar a escolha.
    plug({desk}, desk.name);
    CHECK(until([] { return device_shown() == L"Padrão do Windows (Microfone USB de mesa)"; }) && kept().microphone.empty() && untouched(2));
    // Fora da página, ninguém pergunta mais.
    CHECK(panel(speaking));
    Sleep(100);
    const int asked = looks;
    Sleep(2300);
    CHECK(looks == asked && app.close());
    // A escolha vale ao abrir de novo.
    write_bytes(folder->file(Store::settings), with({{"microphone", "\"" + phone.id + "\""}}));
    Opened again;
    CHECK(ready() && dictate() && heard_from().back() == phone.id);
    press(cancel);
    CHECK(resting() && again.close());
    return true;
}

bool audio_missing() {
    const auto file = folder->file(Store::settings);
    write_bytes(file, with({{"microphone", "\"" + desk.id + "\""}}));
    plug({built, phone}, phone.name, desk.name);
    // O que a fonte de verdade responde quando o escolhido não está conectado.
    device.refusal = CaptureError::missing;
    Opened app;
    CHECK(ready());
    const auto bytes = read_bytes(file);
    for (int i = 0; i < 3; ++i) {
        const int attempts = device.attempts;
        press(start);
        CHECK(until([] { const auto now = scene(); return now.card && now.card->title == L"O microfone escolhido sumiu"; }));
        CHECK(scene().card->command == Command::microphones && !device.opens && device.attempts == attempts + 1);
        if (i < 2) { press(cancel); CHECK(resting()); }
    }
    // O botão do aviso leva à página, que diz por quê. Nada mudou.
    ask(Command::microphones);
    CHECK(until([] { return panes::on(sounds); }) && until([] { return panes::says(L"O aparelho escolhido sumiu. O Enuncy não troca sozinho, e o microfone não abre."); }));
    CHECK(device_shown() == L"Microfone USB de mesa (desconectado)" && !panes::enabled(testing) && read_bytes(file) == bytes);
    for (const auto& id : heard_from()) CHECK(id == desk.id);
    press(cancel);
    CHECK(resting());
    // Conectado de novo, o aviso sai sozinho. Sem ele, volta.
    plug({desk, built}, built.name, desk.name);
    CHECK(until([] { return !panes::says(L"O aparelho escolhido sumiu"); }) && device_shown() == desk.name && panes::enabled(testing));
    plug({built, phone}, phone.name, desk.name);
    CHECK(until([] { return panes::says(L"O aparelho escolhido sumiu"); }) && !panes::enabled(testing) && read_bytes(file) == bytes && !device.opens);
    // Só a pessoa troca.
    device.refusal = CaptureError::none;
    CHECK(panes::press(usual) && until([] { return kept().microphone.empty(); }) && until([] { return !panes::says(L"O aparelho escolhido sumiu"); }));
    CHECK(device_shown() == L"Padrão do Windows (Fone Bluetooth)" && !device.opens && panes::enabled(testing));
    CHECK(speaks() && heard_from().back().empty());
    // Sem um escolhido, o aviso é o de sempre.
    device.refusal = CaptureError::missing;
    press(start);
    CHECK(until([] { const auto now = scene(); return now.card && now.card->command != Command::microphones && now.card->title != L"O microfone escolhido sumiu"; }));
    device.refusal = CaptureError::none;
    press(cancel);
    CHECK(resting() && app.close());
    return true;
}

bool audio_test() {
    CHECK(Shell{}.testing == 10s);
    write_bytes(folder->file(Store::settings), with());
    plug({desk}, desk.name);
    adjust = [](Shell& shell) { shell.testing = 1500ms; };
    const auto closes = [](const std::function<void()>& way) {
        const int opens = device.opens;
        device.flowing = true;
        CHECK(panes::press(testing) && until([&] { return device.opens == opens + 1; }) && until([] { return panes::enabled(stop_testing) && panes::says(L"Microfone aberto"); }));
        way();
        // Bem antes de fechar sozinho.
        CHECK(until([] { return device.closed(); }, 1000) && !device.violations);
        device.flowing = false;
        return true;
    };
    {
        Opened app;
        CHECK(ready() && sounds_page() && untouched(0) && panes::enabled(testing));
        const auto names = folder->names();
        const auto before = scene();
        const auto status = seen();
        // Fecha sozinho no prazo, e diz quanto falta.
        device.flowing = true;
        const auto began = GetTickCount64();
        CHECK(panes::press(testing) && until([] { return device.opens == 1; }) && until([] { return panes::says(L"Fecha sozinho em ") && panes::find(L"Nível do microfone").has_value(); }));
        CHECK(until([] { return device.closed(); }) && GetTickCount64() - began >= 1400);
        CHECK(until([] { return panes::enabled(testing) && !panes::says(L"Microfone aberto"); }));
        device.flowing = false;
        // Nenhuma amostra virou ditado, arquivo ou processo.
        const auto now = scene();
        CHECK(folder->names() == names && !created() && seen() == status && now.generation == before.generation && now.text == before.text && now.drafts.size() == before.drafts.size());
        // Cada saída fecha.
        CHECK(closes([] { panes::press(stop_testing); }) && until([] { return panes::enabled(testing); }));
        CHECK(closes([] { SendMessageW(panes::window(), WM_KEYDOWN, VK_ESCAPE, 1); }) && panes::window() && until([] { return panes::enabled(testing); }));
        CHECK(closes([] { panes::press(speaking); }) && panel(sounds));
        CHECK(closes([] { PostMessageW(panes::window(), WM_CLOSE, 0, 0); }) && gone() && sounds_page());
        CHECK(closes([] { PostMessageW(tray, WM_WTSSESSION_CHANGE, WTS_SESSION_LOCK, 0); }) && until([] { return panes::enabled(testing); }));
        CHECK(closes([] { PostMessageW(tray, WM_POWERBROADCAST, PBT_APMSUSPEND, 0); }));
        PostMessageW(tray, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
        CHECK(resting() && until([] { return panes::enabled(testing); }));
        // Um ditado passa na frente. Nunca há duas fontes abertas.
        const int opens = device.opens;
        device.flowing = true;
        CHECK(panes::press(testing) && until([&] { return device.opens == opens + 1; }));
        press(start);
        CHECK(until([&] { return device.opens == opens + 2; }) && !device.violations && until([] { return shows(L"| Gravando |"); }));
        CHECK(until([] { return panes::says(L"Há um ditado em curso, que já usa o microfone."); }) && !panes::enabled(testing) && !panes::press(testing));
        Sleep(60);
        CHECK(device.opens == opens + 2);
        device.flowing = false;
        press(cancel);
        CHECK(resting());
        // Sem permissão, a página diz o que fazer.
        device.refusal = CaptureError::denied;
        CHECK(until([] { return panes::enabled(testing); }) && panes::press(testing) && until([] { return panes::says(L"O Windows não deixou abrir o microfone."); }) && device.closed());
        device.refusal = CaptureError::none;
        CHECK(app.close());
    }
    // Fechar o programa no meio também fecha a fonte.
    Opened app;
    const int opens = device.opens;
    device.flowing = true;
    CHECK(ready() && sounds_page() && panes::press(testing) && until([&] { return device.opens == opens + 1; }) && app.close());
    device.flowing = false;
    adjust = nullptr;
    return true;
}

bool keys_capture() {
    // Cada combinação do teclado e do mouse, conferida com a regra escrita aqui de outro jeito.
    for (UINT mods = 0; mods < 16; ++mods) for (UINT key = 1; key < 256; ++key) {
        const bool control = mods & MOD_CONTROL, alt = mods & MOD_ALT, shift = mods & MOD_SHIFT, win = mods & MOD_WIN;
        const bool letter = (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'), function = key >= VK_F1 && key <= VK_F24, side = key == VK_XBUTTON1 || key == VK_XBUTTON2;
        bool good = !win && !(control && alt) && (side || function || (letter && shift && (control != alt)));
        if ((alt && !control && !shift && key == VK_F4) || (control && !shift && key == VK_F2) || (control && shift && key == 'Z')) good = false;
        if (key == VK_ESCAPE && !mods) good = true;
        const Combo chord{mods, key};
        if (unfit(chord).empty() != good) std::printf("%s\n", write_chord(chord).c_str());
        CHECK(unfit(chord).empty() == good);
        // O que serve pode ser guardado e lido de volta. O que não serve é recusado no arquivo.
        if (good) CHECK(read_chord(write_chord(chord)) == chord);
        else CHECK(!read_chord(write_chord(chord)) || !fit({write_chord(chord), "F13", "F14", "F15"}, Starting::tap));
    }
    const auto file = folder->file(Store::settings);
    write_bytes(file, with());
    plug({desk}, desk.name);
    Opened app;
    CHECK(ready() && sounds_page());
    // Uma de cada tipo.
    const std::tuple<int, Combo, const char*> good[]{{0, {MOD_CONTROL | MOD_SHIFT, 'M'}, "Ctrl+Shift+M"}, {1, {0, VK_F9}, "F9"}, {2, {MOD_SHIFT, VK_XBUTTON2}, "Shift+Mouse5"}, {3, {MOD_ALT | MOD_SHIFT, '7'}, "Alt+Shift+7"}, {0, {0, VK_F24}, "F24"}, {3, {0, VK_ESCAPE}, "Esc"}, {1, {0, VK_XBUTTON1}, "Mouse4"}};
    for (const auto& [which, chord, name] : good) {
        CHECK(changing(which) && panes::enabled(give_up));
        combo(chord.mods, chord.key);
        CHECK(settled(which, name) && !panes::find(give_up));
        if (!which) CHECK(until([&] { const auto all = registered(); return all.size() == 1 && all.contains(1) && all.at(1) == chord; }));
    }
    // As recusadas dizem por quê, e a tecla de antes continua valendo e guardada.
    const auto bytes = read_bytes(file);
    const auto before = registered();
    CHECK(changing(1));
    const std::pair<Combo, const wchar_t*> bad[]{{{0, 'C'}, L"C impediria o uso normal da tecla."}, {{MOD_CONTROL, 'C'}, L"Ctrl + C impediria o uso normal da tecla."}, {{MOD_WIN, VK_F5}, L"Combinações com a tecla Windows são do sistema."},
        {{MOD_CONTROL, VK_RETURN}, L"Ctrl + Enter já é usado pela janela do ditado."}, {{MOD_CONTROL | MOD_SHIFT, 'Z'}, L"Ctrl + Shift + Z já é usado pela janela do ditado."}, {{MOD_CONTROL | MOD_ALT, 'E'}, L"Ctrl + Alt é o AltGr do teclado brasileiro"}, {{0, VK_SPACE}, L"Esta tecla não serve."}};
    for (const auto& [chord, why] : bad) {
        combo(chord.mods, chord.key);
        CHECK(until([&] { return panes::says(why); }) && panes::find(button(1, waiting)) && read_bytes(file) == bytes);
    }
    // Esc desiste, e a janela continua aberta.
    combo(0, VK_ESCAPE);
    CHECK(settled(1, "Mouse4") && panes::window() && read_bytes(file) == bytes && registered() == before);
    CHECK(changing(2) && panes::press(give_up) && settled(2, "Shift+Mouse5"));
    // Mudar de página também.
    CHECK(changing(2) && panel(speaking) && panel(sounds) && settled(2, "Shift+Mouse5") && read_bytes(file) == bytes);
    // Trocando uma tecla, apertar a de iniciar não começa um ditado.
    CHECK(changing(1));
    strike(0);
    CHECK(until([] { return panes::says(L"F24 já é de Iniciar um ditado."); }) && untouched(0) && panes::press(give_up));
    // Com um ditado aberto, as teclas novas valem no próximo.
    CHECK(settled(1, "Mouse4") && dictate());
    const auto during = registered();
    CHECK(changing(0));
    combo(0, VK_F8);
    CHECK(settled(0, "F8") && registered() == during && shows(L"| Gravando |"));
    press(cancel);
    CHECK(resting() && until([] { const auto all = registered(); return all.size() == 1 && all.contains(1) && all.at(1) == Combo{0, VK_F8}; }) && app.close());
    // E ao abrir de novo.
    Opened again;
    CHECK(ready() && registered().at(1) == (Combo{0, VK_F8}));
    strike(0);
    CHECK(listening(2));
    press(cancel);
    CHECK(resting() && again.close());
    return true;
}

bool keys_conflict() {
    const auto file = folder->file(Store::settings);
    write_bytes(file, with({{"start", "\"F8\""}}));
    plug({desk}, desk.name);
    const Combo taken{MOD_CONTROL | MOD_SHIFT, 'M'};
    {
        Opened app;
        occupy({taken});
        CHECK(ready() && sounds_page());
        const auto bytes = read_bytes(file);
        const auto before = registered();
        CHECK(before.size() == 1);
        // Repetida em outra das quatro.
        CHECK(changing(2));
        combo(0, VK_XBUTTON1);
        CHECK(until([] { return panes::says(L"Mouse 4 já é de Pausar e retomar. A tecla de antes continua valendo."); }) && read_bytes(file) == bytes);
        // De outro programa, chegando ou não a esta janela.
        for (const bool falls : {true, false}) {
            CHECK(panes::press(give_up) && settled(2, "Mouse5") && changing(2));
            combo(taken.mods, taken.key, falls);
            CHECK(until([] { return panes::says(L"Outro programa já usa Ctrl + Shift + M. A tecla de antes continua valendo."); }) && read_bytes(file) == bytes && registered() == before);
        }
        // A tentativa seguinte pode dar certo, e a pergunta ao Windows não deixa nada registrado.
        combo(MOD_CONTROL | MOD_SHIFT, 'N');
        CHECK(settled(2, "Ctrl+Shift+N") && registered() == before);
        // A de antes continua funcionando.
        strike(0);
        CHECK(listening(1));
        press(cancel);
        CHECK(resting() && app.close());
    }
    // Ocupada ao abrir: a página mostra qual, e trocar religa os atalhos.
    occupy({{0, VK_F8}});
    Opened app;
    CHECK(until([] { return shows(L"Conflito"); }) && sounds_page() && until([] { return panes::says(L"Outro programa já usa F8. Os atalhos estão desligados até você trocar esta tecla."); }));
    CHECK(registered().empty() && changing(0));
    combo(0, VK_F7);
    CHECK(settled(0, "F7") && resting() && !panes::says(L"Outro programa já usa") && until([] { return registered().size() == 1; }));
    strike(0);
    CHECK(listening(2));
    press(cancel);
    CHECK(resting() && app.close());
    occupy({});
    return true;
}

BOOL WINAPI accept(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI drop(HWND, int) { return TRUE; }

bool keys_hold() {
    // O limite, com o relógio na mão.
    for (const auto& [length, lasts] : {std::pair<Id, bool>{0, false}, {1, false}, {299, false}, {300, true}, {5000, true}}) for (const bool drafts : {false, true}) {
        Shortcuts input({accept, drop}, [] { return Memory{4096, 2048}; });
        Settings s;
        s.starting = Starting::hold;
        input.use_drafts(drafts);
        input.enable(nullptr, s);
        input.press(Action::start, 42, 1000);
        CHECK(input.held() && input.situation().active && input.situation().holding && Composer().compose(input).hint == L"Solte a tecla para pausar");
        // A repetição do teclado não conta como outro toque.
        input.press(Action::start, 42, 1000 + length / 2);
        input.let_go(1000 + length);
        CHECK(!input.held() && input.situation().active == lasts && input.drafts().size() == (drafts && lasts));
        // Depois de uma pausa, segurar de novo retoma, e um toque não apaga o ditado.
        if (lasts) {
            input.press(Action::start, 42, 9000);
            CHECK(input.draft().phase == Phase::dictating);
            input.let_go(9100);
            CHECK(input.situation().active && input.draft().phase != Phase::dictating && !input.held());
        }
        input.disable();
    }
    // Um botão que saiu sem o Ctrl é a tecla de pausar. Presa, ela também só grava até subir, e um toque retoma como sempre.
    for (const auto& [length, lasts] : {std::pair<Id, bool>{299, true}, {300, false}, {5000, false}}) {
        Shortcuts input({accept, drop}, [] { return Memory{4096, 2048}; });
        Settings s;
        s.starting = Starting::hold;
        input.use_drafts(true);
        input.enable(nullptr, s);
        input.press(Action::start, 42, 1000);
        input.let_go(2000);
        CHECK(input.situation().active && input.draft().phase != Phase::dictating);
        input.press(Action::pause, 42, 3000);
        CHECK(input.held() && *input.held() == *read_chord(s.shortcuts[1]) && input.draft().phase == Phase::dictating);
        input.let_go(3000 + length);
        CHECK(!input.held() && (input.draft().phase == Phase::dictating) == lasts);
        if (lasts) {
            // Outro toque pausa, e soltar não faz mais nada.
            input.press(Action::pause, 42, 4000);
            CHECK(input.draft().phase != Phase::dictating && !input.held());
            input.let_go(5000);
            CHECK(input.draft().phase != Phase::dictating);
        }
        // A subida se perdeu. Apertar para pausar pausa, e não retoma.
        input.press(Action::start, 42, 6000);
        input.press(Action::pause, 42, 7000);
        CHECK(input.draft().phase != Phase::dictating && !input.held());
        // Nos outros jeitos de iniciar, a tecla de pausar só alterna.
        s.starting = Starting::tap;
        input.enable(nullptr, s);
        input.press(Action::start, 42, 8000);
        input.press(Action::pause, 42, 8100);
        input.press(Action::pause, 42, 8200);
        CHECK(!input.held() && input.draft().phase == Phase::dictating);
        input.disable();
    }
    write_bytes(folder->file(Store::settings), with({{"start", "\"F8\""}}));
    plug({desk}, desk.name);
    unlocked = true;
    Opened app;
    CHECK(ready() && sounds_page() && panes::press(hold) && until([] { return panes::on(hold); }) && until([] { return kept().starting == Starting::hold; }));
    // A pessoa volta ao programa dela.
    facing = reinterpret_cast<HWND>(42);
    // Fala enquanto a tecla está presa.
    const auto speak = [] {
        const int opens = device.opens;
        device.feed(40, {0.f});
        device.feed(20, {0.5f});
        device.feed(40, {0.f});
        device.flowing = true;
        down_key = VK_F8;
        strike(0);
        return until([&] { return device.opens == opens + 1; }) && until([] { return device.drained() && shows(L"| Gravando |"); });
    };
    const auto ended = [] {
        const bool closed = until([] { return device.closed(); }, 3000);
        device.flowing = false;
        down_key = 0;
        unlocked = true;
        return closed && until([] { return shows(L"| Pausa"); }) && until([] { return !scene().text.empty(); });
    };
    const auto over = [] { press(cancel); return resting(); };
    for (int i = 0; i < 10; ++i) {
        CHECK(speak());
        Sleep(i ? 0 : 400);
        CHECK(!device.closed());
        Sleep(300);
        down_key = 0;
        CHECK(ended() && over());
    }
    // A tela bloqueada, a de administrador e a suspensão encerram, mesmo com a tecla ainda presa para o Windows.
    CHECK(speak());
    Sleep(300);
    PostMessageW(tray, WM_WTSSESSION_CHANGE, WTS_SESSION_LOCK, 0);
    CHECK(ended() && over() && speak());
    Sleep(300);
    unlocked = false;
    CHECK(ended() && over() && speak());
    Sleep(300);
    PostMessageW(tray, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
    CHECK(until([] { return device.closed(); }, 3000));
    device.flowing = false;
    down_key = 0;
    PostMessageW(tray, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    CHECK(until([] { return shows(L"Transcrição interrompida"); }) && over());
    // Com o botão do mouse, a subida chega pelo gancho. Um toque não deixa ditado nem trecho.
    CHECK(changing(0));
    combo(MOD_CONTROL, VK_XBUTTON1);
    CHECK(settled(0, "Ctrl+Mouse4"));
    // Com o ditado aberto e o botão sem o Ctrl, segurar retoma e soltar fecha.
    device.flowing = true;
    press(start);
    CHECK(until([] { return !device.closed(); }));
    Sleep(400);
    PostMessageW(tray, lifted, VK_XBUTTON1, 0);
    CHECK(until([] { return device.closed(); }, 3000));
    for (int i = 0; i < 10; ++i) {
        const int opens = device.opens;
        CHECK(until([] { return shows(L"| Pausa"); }));
        press(pause);
        CHECK(until([&] { return device.opens == opens + 1; }));
        Sleep(400);
        CHECK(!device.closed());
        PostMessageW(tray, lifted, VK_XBUTTON1, 0);
        CHECK(until([] { return device.closed(); }, 3000));
    }
    CHECK(until([] { return shows(L"| Pausa"); }) && over());
    device.flowing = false;
    for (int i = 0; i < 10; ++i) {
        const int opens = device.opens;
        const auto before = scene().generation;
        press(start);
        PostMessageW(tray, lifted, VK_XBUTTON1, 0);
        // Começar e terminar mudam a situação, uma vez cada. Antes disso, o repouso é o de antes.
        CHECK(until([&] { return scene().generation >= before + 2; }) && resting() && until([] { return device.closed(); }) && device.opens <= opens + 1 && scene().drafts.empty());
    }
    const int opens = device.opens;
    device.flowing = true;
    press(start);
    CHECK(until([&] { return device.opens == opens + 1; }) && until([] { return shows(L"| Gravando |"); }));
    Sleep(500);
    CHECK(!device.closed());
    // A subida do outro botão não é a desta tecla.
    PostMessageW(tray, lifted, VK_XBUTTON2, 0);
    Sleep(80);
    CHECK(!device.closed());
    PostMessageW(tray, lifted, VK_XBUTTON1, 0);
    CHECK(until([] { return device.closed(); }));
    device.flowing = false;
    CHECK(until([] { return shows(L"| Pausa"); }) && over() && app.close());
    return true;
}

bool keys_double() {
    for (const auto& [gap, starts] : {std::pair<Id, bool>{0, true}, {120, true}, {500, true}, {501, false}, {4000, false}}) {
        Shortcuts input({accept, drop}, [] { return Memory{4096, 2048}; });
        Settings s;
        s.shortcuts[0] = "F8";
        s.starting = Starting::twice;
        input.enable(nullptr, s);
        input.press(Action::start, 42, 1000);
        CHECK(!input.situation().active);
        input.press(Action::start, 42, 1000 + gap);
        CHECK(input.situation().active == starts);
        // Um toque atrasado conta como o primeiro de outro par.
        if (!starts) { input.press(Action::start, 42, 1100 + gap); CHECK(input.situation().active); }
        // As outras três continuam com um toque.
        input.press(Action::pause, 42, 9000);
        CHECK(input.draft().phase != Phase::dictating && input.situation().active);
        input.press(Action::cancel, 42, 9100);
        CHECK(!input.situation().active);
        input.disable();
    }
    // No mouse, nem pela página, nem pelo arquivo.
    CHECK(!fit(Settings{}.shortcuts, Starting::twice) && fit({"F8", "Mouse4", "Mouse5", "Esc"}, Starting::twice));
    const auto file = folder->file(Store::settings);
    write_bytes(file, with());
    plug({desk}, desk.name);
    Opened app;
    CHECK(ready() && sounds_page() && !panes::enabled(twice) && panes::says(L"Só com tecla do teclado."));
    panes::press(twice);
    Sleep(80);
    CHECK(kept().starting == Starting::tap && changing(0));
    combo(0, VK_F8);
    CHECK(settled(0, "F8") && until([] { return panes::enabled(twice); }) && panes::press(twice) && until([] { return kept().starting == Starting::twice; }));
    // Com o toque duplo ligado, o botão do mouse é recusado.
    CHECK(changing(0));
    combo(MOD_CONTROL, VK_XBUTTON1);
    CHECK(until([] { return panes::says(L"Toque duplo só vale em tecla do teclado."); }) && panes::press(give_up) && settled(0, "F8"));
    for (int i = 0; i < 10; ++i) {
        const int opens = device.opens, attempts = device.attempts;
        strike(0);
        CHECK(untouched(attempts) && resting());
        Sleep(520);
        CHECK(device.attempts == attempts);
        strike(0);
        strike(0);
        CHECK(listening(opens + 1));
        press(cancel);
        CHECK(resting() && device.closed());
    }
    CHECK(app.close());
    return true;
}

bool keys_scope(const fs::path& source) {
    // Nenhum gancho de teclado, e nenhuma leitura de tudo o que se digita.
    int files = 0, mouse = 0;
    for (const auto& entry : fs::directory_iterator(source)) {
        const auto text = read_bytes(entry.path());
        ++files;
        for (const auto* banned : {"WH_KEYBOARD", "RegisterRawInputDevices", "WM_INPUT,", "GetKeyboardState", "WH_GETMESSAGE", "WH_CALLWNDPROC", "WH_JOURNAL"}) {
            if (text.find(banned) != text.npos) std::printf("%s: %s\n", entry.path().filename().string().c_str(), banned);
            CHECK(text.find(banned) == text.npos);
        }
        for (std::size_t at = 0; (at = text.find("SetWindowsHookEx", at)) != text.npos; ++at) { CHECK(text.substr(at, 60).find("WH_MOUSE_LL") != std::string::npos); ++mouse; }
    }
    CHECK(files > 40 && mouse == 1);
    // Fora de um ditado, só a de iniciar. Durante um, as outras três.
    const std::array<std::string, 4> keyed{"Ctrl+Shift+M", "F9", "F10", "F11"};
    const auto is = [](std::set<int> ids) {
        return until([&] { std::set<int> now; for (const auto& [id, chord] : registered()) if (id <= 4) now.insert(id); return now == ids; });
    };
    for (const auto* starting : {"\"tap\"", "\"hold\"", "\"double\""}) {
        const bool holding = starting == "\"hold\""sv;
        auto text = with({{"start", "\"" + keyed[0] + "\""}, {"pause", "\"F9\""}, {"confirm", "\"F10\""}, {"cancel", "\"F11\""}});
        if (starting != "\"tap\""sv) text.insert(text.rfind('}'), ",\"starting\":"s + starting);
        write_bytes(folder->file(Store::settings), text);
        Opened app;
        CHECK(ready() && is({1}) && registered().size() == 1 && registered().at(1) == (Combo{MOD_CONTROL | MOD_SHIFT, 'M'}));
        const int opens = device.opens;
        down_key = 'M';
        strike(0);
        if (!holding) strike(0);
        // Segurar de novo retoma, então a de iniciar fica.
        CHECK(until([&] { return device.opens > opens || !device.closed(); }) && until([] { return !shows(L"| Repouso |"); }) && is(holding ? std::set{1, 2, 3, 4} : std::set{2, 3, 4}));
        down_key = 0;
        press(cancel);
        CHECK(resting() && is({1}) && registered().size() == 1);
        CHECK(choose(L's') && until([] { return shows(L"Atalhos suspensos"); }) && registered().empty() && choose(L'r') && is({1}));
        CHECK(app.close() && registered().empty());
    }
    // Os botões do mouse, com cada conjunto de modificadores.
    for (const bool active : {false, true}) for (UINT mods = 0; mods < 16; ++mods) for (const unsigned side : {1u, 2u}) {
        Shortcuts input({accept, drop}, [] { return Memory{4096, 2048}; });
        input.enable(nullptr, {});
        if (active) input.execute(Action::start, 42, 1);
        const auto got = input.mouse(side, mods);
        const std::optional<Action> wanted = !active ? (side == 1 && mods == MOD_CONTROL ? std::optional(Action::start) : std::nullopt) : mods ? std::nullopt : std::optional(side == 1 ? Action::pause : Action::confirm);
        CHECK(got == wanted);
        input.disable();
    }
    return true;
}

bool keys_rescue() {
    const auto file = folder->file(Store::settings);
    // Todas as quatro em teclas que a pessoa não tem, e a de iniciar com outro programa.
    auto text = with({{"start", "\"F21\""}, {"pause", "\"F22\""}, {"confirm", "\"F23\""}, {"cancel", "\"F24\""}});
    text.insert(text.rfind('}'), ",\"starting\":\"double\"");
    write_bytes(file, text);
    plug({desk}, desk.name);
    occupy({{0, VK_F21}});
    Opened app;
    CHECK(until([] { return shows(L"Conflito"); }) && until([] { return !kept().engine.seal.empty(); }));
    const auto bad = kept();
    // Só com o teclado: a bandeja pela letra, a página pelas setas e o botão com Tab e Enter.
    const auto key = [](WPARAM k) { SendMessageW(panes::window(), WM_KEYDOWN, k, 1); };
    const auto focused = [] { for (const auto& it : panes::all()) if (it.focused) return it.name; return std::wstring{}; };
    const auto reach = [&](std::wstring_view name) {
        for (int i = 0; i < 30 && focused() != name; ++i) key(VK_TAB);
        return focused() == name;
    };
    CHECK(choose(L'p') && until([] { return panes::window() != nullptr; }) && reach(general));
    key(VK_DOWN);
    key(VK_DOWN);
    CHECK(until([] { return panes::on(sounds); }) && reach(defaults));
    key(VK_RETURN);
    CHECK(until([] { const auto now = kept(); return now.shortcuts == Settings{}.shortcuts && now.starting == Starting::tap; }));
    CHECK(resting() && until([] { return panes::says(L"Teclas padrão de volta"); }) && until([] { return panes::on(one_tap); }) && !panes::says(L"Outro programa já usa"));
    for (int i = 0; i < 4; ++i) CHECK(panes::find(button(i, show_chord(Settings{}.shortcuts[i]))).has_value());
    // O resto das preferências fica como estava.
    auto rest = bad;
    rest.shortcuts = Settings{}.shortcuts;
    rest.starting = Starting::tap;
    CHECK(kept() == rest);
    // Desfazer, também pelo teclado.
    occupy({});
    CHECK(reach(undo));
    key(VK_RETURN);
    CHECK(until([&] { return kept() == bad; }) && until([] { return !panes::find(undo); }) && until([&] { return focused() == defaults; }));
    key(VK_SPACE);
    CHECK(until([&] { return kept() == rest; }) && speaks());
    // O aviso sai sozinho, e a escolha fica.
    CHECK(until([] { return !panes::find(undo); }, 15000) && kept() == rest && app.close());
    return true;
}
#include "sounds_live.hpp"
} // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 1;
    // Na tela em uso e com o microfone de verdade, só com autorização.
    if (argv[1] == L"live"sv) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Folder mine;
        folder = &mine;
        return live::play({argv + 2, argv + argc});
    }
    if (argv[1] != L"run"sv) {
        std::wstring line;
        for (int i = 1; i < argc; ++i) line += L"\""s + argv[i] + L"\" ";
        return aside(line);
    }
    if (argc < 3) return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::wstring_view which = argv[2];
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {{L"audio_devices", audio_devices}, {L"audio_missing", audio_missing}, {L"audio_test", audio_test}, {L"keys_capture", keys_capture},
        {L"keys_conflict", keys_conflict}, {L"keys_hold", keys_hold}, {L"keys_double", keys_double}, {L"keys_rescue", keys_rescue}};
    Folder mine;
    folder = &mine;
    bool ok = false;
    if (which == L"rehearse") live::rehearsal = true, ok = !live::play({argv + 3, argv + argc});
    if (which == L"keys_scope" && argc == 4) ok = keys_scope(argv[3]);
    for (const auto& [name, scenario] : scenarios) if (name == which) ok = scenario();
    const bool clean = until(exited);
    if (!clean) std::fprintf(stderr, "saída com processo\n");
    for (const auto child : children) CloseHandle(child);
    children.clear();
    return ok && clean ? 0 : 1;
}
