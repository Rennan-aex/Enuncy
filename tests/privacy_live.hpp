// O roteiro de F8 na tela em uso: Privacidade e Histórico com mouse e teclado, nos dois monitores. O motor e o microfone são os falsos, os textos são
// inventados, a pasta é a do teste, e a cifra é a da conta do Windows. Só com a pessoa avisada e o PC livre. Depois ela experimenta as páginas.
// Em outra área de trabalho, o mesmo roteiro é o ensaio: sem mouse e sem teclas.
namespace live {
// No roteiro, o que se escreve vai para os painéis.
void letters(std::wstring_view text) { for (const auto c : text) PostMessageW(panes::window(), WM_CHAR, c, 1); }
} // namespace live
#include "tour.hpp"

namespace live {
// Ditados de mentira para a pessoa buscar, reabrir e apagar.
bool stock_up() {
    const int day = local_moment().day;
    Vault vault(home());
    vault.allow(keeping(true, true, true, 30));
    vault.sweep();
    const std::tuple<int, int, const wchar_t*, const wchar_t*> all[]{{0, 541, L"Codex", L"Separa a tela de preferências em dois arquivos e mantém os nomes que já existem."}, {0, 502, L"Google Keep", L"Lista do mercado: arroz, café, tomate e duas caixas de leite."},
        {0, 485, L"Bloco de Notas", L"Oi, Marina. Vi a planta da cozinha ontem à noite e a bancada ficou ótima. Precisamos decidir o piso ainda esta semana."}, {1, 1100, L"Firefox", L"Chego às oito. Levo a sobremesa e o suco."},
        {1, 962, L"Claude Code", L"Explica por que este teste falha só quando o computador está ocupado."}, {2, 615, L"Bloco de Notas", L"Medidas da estante: um metro e oitenta de altura por noventa de largura."}, {2, 530, L"Google Keep", L"Ligar para a Marcenaria Teixeira antes do almoço."}};
    for (const auto& [back, minute, program, text] : all) CHECK(vault.add({fresh_id(), day - back, minute, program, text}));
    return true;
}
Texts kept() { Vault vault(home()); return texts(vault.list()); }
bool gone_from_page(const wchar_t* part) { return until([&] { return !panes::says(part); }, 3000); }

bool tour(int screen, const RECT& area) {
    const auto tag = std::to_string(screen + 1);
    CHECK(page(privately));
    const auto window = panes::window();
    const auto place = [&](int wide, int tall) {
        const int dpi = static_cast<int>(GetDpiForWindow(window));
        const int w = (std::min)(static_cast<int>(area.right - area.left) - 40, MulDiv(wide, dpi, 96)), h = (std::min)(static_cast<int>(area.bottom - area.top) - 40, MulDiv(tall, dpi, 96));
        return SetWindowPos(window, nullptr, area.left + 30, area.top + 20, w, h, SWP_NOZORDER | SWP_NOACTIVATE) && drawn();
    };
    CHECK(place(960, 900) && place(960, 900) && picture(window, "priv-inicio-" + tag));
    for (const auto* one : keys) if (!panes::on(one)) CHECK(click(one) && until([&] { return panes::on(one); }, 3000));
    // Desligar pergunta, e manter não muda nada.
    CHECK(until([] { return there(L"Apagar o histórico guardado"); }, 3000) && picture(window, "priv-ligado-" + tag) && click(keys[0]) && until([] { return there(L"Manter guardado"); }, 3000) && picture(window, "priv-pergunta-" + tag));
    CHECK(click(L"Manter guardado") && click(keys[0]) && until([] { return there(L"Prazo do histórico"); }, 3000) && picked(L"Prazo do histórico", L"90 dias") && picked(L"Prazo do histórico", L"30 dias"));
    CHECK(click(L"Apagar tudo") && focused(L"Cancelar") && picture(window, "priv-dialogo-" + tag) && click(L"Cancelar") && gone(L"Cancelar") && kept().size() == 7);
    CHECK(place(520, 900) && picture(window, "priv-estreita-" + tag) && place(960, 900));
    CHECK(panes::press(past) && until([] { return there(ask_field); }) && picture(window, "hist-" + tag));
    CHECK((rehearsal ? SUCCEEDED(panes::find(ask_field)->element->SetFocus()) : click(ask_field)) && focused(ask_field) && type(L"marina") && gone_from_page(L"sobremesa") && picture(window, "hist-busca-" + tag) && type(L"xx") && shown(L"Nada com “marinaxx”") && picture(window, "hist-nada-" + tag));
    CHECK(click(L"Limpar a busca") && shown(L"sobremesa"));
    CHECK(place(520, 900) && picture(window, "hist-estreita-" + tag) && place(960, 900));
    // Um ditado sai com um clique, e o dia com dois. Os dois têm Desfazer.
    CHECK(click(L"Apagar o ditado das 08:22") && gone_from_page(L"Lista do mercado") && picture(window, "hist-apagado-" + tag) && click(L"Desfazer") && shown(L"Lista do mercado"));
    std::wstring whole;
    for (const auto& one : panes::all()) if (one.name.starts_with(L"Apagar o dia: Ontem")) whole = one.name;
    const auto yes = L"Confirmar, a" + whole.substr(1), no = L"Desistir de a" + whole.substr(1);
    CHECK(!whole.empty() && click(whole.c_str()) && until([&] { return there(yes); }, 3000) && picture(window, "hist-dia-" + tag) && click(no.c_str()) && until([&] { return there(whole); }, 3000));
    CHECK(click(whole.c_str()) && until([&] { return there(yes); }, 3000));
    Sleep(800);
    CHECK(click(yes.c_str()) && gone_from_page(L"sobremesa") && picture(window, "hist-dia-apagado-" + tag) && click(L"Desfazer") && shown(L"sobremesa") && kept().size() == 7);
    // Reabrir põe o texto na janela de ditado, sem entregar nada.
    CHECK(click(L"Reabrir o ditado das 16:02") && until([] { return scene().text.starts_with(L"Explica por que"); }, 3000) && !scene().note && kept().size() == 7);
    CHECK(picture(GetAncestor(editor, GA_ROOT), "reaberto-" + tag));
    // A janela de ditado ficou na frente, pronta para editar.
    if (!rehearsal) CHECK(until([] { return GetForegroundWindow() == GetAncestor(editor, GA_ROOT); }, 3000));
    facing = GetAncestor(editor, GA_ROOT);
    press(cancel);
    CHECK(resting());
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    return until([] { return !panes::window(); });
}

// Com brief, a pessoa só olha as páginas, sem o passeio.
int play(const fs::path& where, bool rehearsing, bool brief = false) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    ready();
    // O relógio e a área de transferência de verdade.
    adjust = [](Shell& shell) { if (!rehearsal) shell.foreground = GetForegroundWindow, shell.hands.copy = copy_text; };
    POINT start_at{};
    GetCursorPos(&start_at);
    bool good = false;
    {
        Guide guide;
        guide.say(brief ? L"Abrindo os painéis. Espere um instante." : L"TESTE SEM VOCÊ, por uns dois minutos.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        Opened app;
        const auto all = [&] {
            CHECK(up() && kept_kinds().empty());
            const auto areas = screens();
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) {
                fs::remove_all(home() / L"historico");
                CHECK(stock_up() && tour(i, areas[i]));
                CHECK(panel(visuals) && panes::press(i ? L"Claro" : L"Escuro") && until([&] { return LookFile(file(Store::look)).current().theme == (i ? Theme::light : Theme::dark); }));
                PostMessageW(panes::window(), WM_CLOSE, 0, 0);
                CHECK(until([] { return !panes::window(); }));
            }
            return true;
        };
        // Tudo ligado e com ditados, que é quando a página Privacidade fica mais comprida.
        const auto quick = [&] {
            CHECK(up() && page(privately));
            for (const auto* one : keys) if (!panes::on(one)) CHECK(panes::press(one) && until([&] { return panes::on(one); }, 3000));
            return true;
        };
        good = brief ? quick() : all();
        if (!rehearsal) SetCursorPos(start_at.x, start_at.y);
        if (good) {
            fs::remove_all(home() / L"historico");
            good = stock_up() && resting() && page(past);
            guide.say(brief ? L"AGORA É COM VOCÊ, por 1 minuto. Os ditados são de mentira, e nada seu é apagado.\nPrivacidade: Apagar tudo agora é a primeira linha. Pode usar.\n\nF8: terminei.   F12: parar tudo."
                : L"AGORA É COM VOCÊ, por uns 5 minutos. Os ditados são de mentira, e nada seu é apagado.\nHistórico: busque, copie, reabra e apague.\nPrivacidade: ligue e desligue, mude o prazo e use Apagar tudo.\n\nF8: terminei.   F12: parar tudo.");
            // F8 fecha. Os painéis podem ser fechados antes, sem encerrar.
            if (!rehearsal && good) until([] { return GetAsyncKeyState(VK_F8) < 0 || stopped(); }, 1200000);
        }
        good = app.close() && good;
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 4000);
    }
    adjust = {};
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}
} // namespace live
