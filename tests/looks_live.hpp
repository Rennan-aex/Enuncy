// O roteiro de F6B na tela em uso, com os sons saindo pelo Windows. O motor, o revisor e o microfone são os falsos do teste.
// Só com a pessoa avisada e o PC livre. Primeiro o roteiro clica e fotografa sozinho, em silêncio. Depois a pessoa ouve.
// Em outra área de trabalho, o mesmo roteiro é o ensaio: sem som, sem mouse, e com as respostas prontas.
#include "guide.hpp"

namespace live {
bool rehearsal = false;
// Na parte sem a pessoa, cada som é contado e não sai.
std::atomic<bool> aloud = false;
fs::path out;

bool ring(const BYTE* wave) {
    listen_to(wave);
    return rehearsal || !aloud || windows_sound(wave);
}
bool stopped() { return !rehearsal && GetAsyncKeyState(VK_F12) < 0; }
// Verdadeiro em F8, falso em F9, nada se a pessoa parou. No ensaio, a primeira resposta é repetir.
std::optional<bool> answer() {
    if (rehearsal) { static int asked = 0; return ++asked != 2; }
    const auto down = [](int key) { return GetAsyncKeyState(key) < 0; };
    const auto wait = [&](auto check) { return until([&] { return stopped() || check(); }, 600000) && !stopped(); };
    std::optional<bool> said;
    if (!wait([&] { return !down(VK_F8) && !down(VK_F9); }) || !wait([&] { if (down(VK_F8)) said = true; else if (down(VK_F9)) said = false; return said.has_value(); })) return {};
    return wait([&] { return !down(VK_F8) && !down(VK_F9); }) ? said : std::nullopt;
}
bool raised() {
    const auto window = panes::window();
    for (const auto level : {HWND_TOPMOST, HWND_NOTOPMOST}) SetWindowPos(window, level, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Sleep(200);
    return IsWindowVisible(window) != FALSE;
}
bool picture(HWND window, const std::string& name) {
    RECT r{};
    CHECK(GetWindowRect(window, &r));
    Sleep(350);
    store(out, shot(r), name);
    return true;
}
// Um clique de verdade no meio do controle, depois de trazê-lo para a parte visível. No ensaio, pela automação.
bool click(const wchar_t* name) {
    if (rehearsal) return panes::press(name);
    for (int i = 0; i < 40 && !stopped(); ++i) {
        const auto control = panes::find(name);
        CHECK(control);
        RECT r{}, all{};
        CHECK(SUCCEEDED(control->element->get_CurrentBoundingRectangle(&r)) && GetWindowRect(panes::window(), &all));
        const POINT at{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
        const bool above = r.top < all.top + 60 || IsRectEmpty(&r), below = r.bottom > all.bottom - 12;
        if (!above && !below) {
            CHECK(GetAncestor(WindowFromPoint(at), GA_ROOT) == panes::window());
            SetCursorPos(at.x, at.y);
            Sleep(60);
            for (const DWORD flag : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) {
                INPUT one{};
                one.type = INPUT_MOUSE;
                one.mi.dwFlags = flag;
                CHECK(SendInput(1, &one, sizeof(one)) == 1);
                Sleep(40);
            }
            return true;
        }
        SetCursorPos((all.left * 2 + all.right) / 3 + 60, (all.top + all.bottom) / 2);
        INPUT wheel{};
        wheel.type = INPUT_MOUSE;
        wheel.mi.dwFlags = MOUSEEVENTF_WHEEL;
        wheel.mi.mouseData = static_cast<DWORD>(below ? -WHEEL_DELTA : WHEEL_DELTA);
        SendInput(1, &wheel, sizeof(wheel));
        Sleep(180);
    }
    return false;
}
bool open_visuals() { return panel(visuals) && raised(); }
bool turned(const wchar_t* name, bool on) { return click(name) && until([&] { return panes::on(name) == on; }, 3000); }

// Sozinho: as chaves e os botões com o mouse, a janela nos dois tamanhos e o que tocaria em cada passo.
bool alone() {
    CHECK(open_visuals() && !panes::on(master) && !panes::enabled(group_names[0]));
    silence();
    CHECK(turned(L"Avisos de sucesso", false) && turned(L"Avisos de sucesso", true) && hears(""));
    CHECK(turned(master, true) && until([] { return panes::on(group_names[0]) && panes::on(group_names[3]); }) && hears("l") && looked().sounds);
    CHECK(picture(panes::window(), "pagina-ligada"));
    for (int i = 0; i < offered_cues; ++i) {
        silence();
        CHECK(click((L"Ouvir "s + cue_names[i]).c_str()) && hears(std::string(1, letters[i]).c_str()) && !stopped());
    }
    CHECK(picture(panes::window(), "pagina-fim"));
    // Uma chave de grupo desligada cala só o grupo dela, inclusive a própria chave dos painéis.
    silence();
    CHECK(turned(group_names[3], false) && hears("") && turned(group_names[3], true) && hears("l"));
    CHECK(turned(master, false) && until([] { return !panes::enabled(group_names[1]); }) && picture(panes::window(), "pagina-desligada"));
    CHECK(turned(master, true) && shut_panel());
    Sleep(300);
    silence();
    CHECK(dictate() && hears("p") && picture(editor, "gravando"));
    CHECK(shrink(true) && picture(editor, "pequeno") && shrink(false) && hears("p"));
    press(pause);
    CHECK(paused() && texted() && hears("pzr") && picture(editor, "pausado"));
    press(cancel);
    return resting() && hears("pzrf");
}

// A pessoa ouve um ditado inteiro, com cada passo escrito no cartaz.
bool concert(Guide& guide) {
    for (;;) {
        guide.say(L"AGORA É COM VOCÊ, por um minuto. Coloque o fone, no volume de sempre.\nVou fazer um ditado de mentira, com os sons do programa. O microfone não abre, e você não precisa falar.\n\nF8: começar.   F12: parar tudo.");
        if (!answer()) return false;
        aloud = true;
        const auto step = [&](const wchar_t* text, auto act, const char* expected) {
            if (stopped()) return false;
            guide.say(text);
            Sleep(rehearsal ? 20 : 1100);
            silence();
            CHECK(act() && hears(expected));
            Sleep(rehearsal ? 700 : 1400);
            return true;
        };
        CHECK(step(L"1. Começar a ditar: PODE FALAR", [] { return dictate(); }, "p"));
        CHECK(step(L"2. Pausar: PAUSAR e, logo depois, REVISÃO TERMINADA", [] { press(pause); return paused() && texted(); }, "zr"));
        CHECK(step(L"3. Diminuir a janela: MODO PEQUENO", [] { return shrink(true); }, "m"));
        CHECK(step(L"4. Voltar ao tamanho normal: MODO GRANDE", [] { return shrink(false); }, "g"));
        CHECK(step(L"5. Confirmar: TEXTO ENTREGUE", [] { CHECK(chosen()); press(confirm); return resting(); }, "t"));
        CHECK(step(L"6. Reabrir o texto: ABRIR A JANELA", [] { return choose(L'b') && until([] { return scene().editable; }); }, "o"));
        CHECK(step(L"7. Cancelar: FECHAR A JANELA", [] { press(cancel); return resting(); }, "f"));
        CHECK(step(L"8. O microfone foi recusado, de mentira: PRECISA DE ATENÇÃO", [] { device.refusal = CaptureError::denied; press(start); return until([] { return scene().mood == Mood::error; }); }, "x"));
        device.refusal = CaptureError::none;
        CHECK(step(L"9. Fechar o aviso: FECHAR A JANELA", [] { press(cancel); return resting(); }, "f"));
        CHECK(step(L"10. Abrir os painéis: ABRIR OS PAINÉIS", [] { return open_visuals(); }, "a"));
        CHECK(step(L"11. Desligar uma chave", [] { return turned(L"Avisos de sucesso", false); }, "d"));
        CHECK(step(L"12. Ligar a mesma chave", [] { return turned(L"Avisos de sucesso", true); }, "l"));
        CHECK(step(L"13. O contrário de TEXTO ENTREGUE: DESFAZER, pelo botão da página", [] { return click(L"Ouvir Desfazer"); }, "u"));
        CHECK(step(L"14. Fechar os painéis: FECHAR OS PAINÉIS", [] { return shut_panel(); }, "e"));
        aloud = false;
        guide.say(L"Os sons estão certos, no volume e na hora certa?\n\nF8: estão certos.   F9: ouvir de novo.   F12: algo está errado, e eu conto na conversa.");
        const auto said = answer();
        if (!said) return false;
        if (*said) return true;
    }
}

// only_listen deixa de fora a parte com o mouse.
int play(const fs::path& where, bool rehearsing, bool only_listen) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    reviewing();
    choose_copy();
    write_bytes(folder->file(Store::settings), modeled());
    Look look;
    look.review = true;
    if (only_listen) look.sounds = true, look.groups.fill(true);
    LookFile(folder->file(Store::look)).save(look);
    adjust = [](Shell& shell) { shell.sound = ring; };
    const Place place;
    facing = place.window;
    POINT home{};
    GetCursorPos(&home);
    bool good = false;
    {
        Guide guide;
        if (!only_listen) guide.say(L"TESTE SEM VOCÊ, por menos de um minuto, em silêncio.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        Opened app;
        const auto all = [&] {
            CHECK(ready() && judged() && (only_listen || alone()));
            if (!rehearsal && !only_listen) SetCursorPos(home.x, home.y);
            return concert(guide);
        };
        good = all();
        aloud = false;
        good = app.close() && good;
        guide.say(good ? L"Pronto. Obrigado!" : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 3000);
    }
    if (stopped()) std::puts("parado pela pessoa");
    std::printf("%s, %d chamadas de som, %d aberturas do microfone falso\n", good ? "passou" : "FALHOU", calls.load(), device.opens.load());
    return good ? 0 : 1;
}
} // namespace live
