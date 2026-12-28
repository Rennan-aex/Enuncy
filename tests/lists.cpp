// Páginas Comandos de voz e Destinos de F7. As janelas ficam em uma área de trabalho própria, com pasta e registro do teste.
#include "aside.hpp"
#include "opened.hpp"
#include "outside.hpp"
#include "panel_window.hpp"

namespace {
constexpr auto locked_note = L"O Enuncy não entendeu ", again = L"Ler de novo", retry = L"Tentar de novo", undo = L"Desfazer", usual = L"Restaurar frases padrão";
const std::string standard = R"("nova linha":"line","novo parágrafo":"paragraph","abre aspas":"open","fecha aspas":"close","novo item":"item","apagar frase":"erase","desfazer":"undo","selecionar tudo":"all")";
std::string phrases(const std::string& list) { return R"({"version":1,"commands":{)" + list + "}}\n"; }
std::string places(const std::string& programs, const std::string& sites) { return R"({"version":2,"programs":{)" + programs + R"(},"sites":{)" + sites + "}}\n"; }
fs::path file(Store id) { return folder->file(id); }
// Uma gravação troca o arquivo, e a leitura pode cair no meio dela.
bool has(Store id, const std::string& bytes) {
    if (until([&] { return read_bytes(file(id)) == bytes; })) return true;
    std::fprintf(stderr, "no arquivo: %s\nesperado: %s\n", read_bytes(file(id)).c_str(), bytes.c_str());
    return false;
}
// O disco pode recusar por um instante, como com um antivírus no meio. Aí a página avisa, e a pessoa tenta de novo.
// Sem o arquivo certo e sem o aviso, a mudança se perdeu calada, e o teste falha.
bool landed(Store id, const std::string& bytes) {
    const auto right = [&] { return read_bytes(file(id)) == bytes; };
    for (int tries = 0; tries < 20; ++tries) {
        if (until([&] { return right() || panes::says(unsaved); }) && right()) return true;
        if (!panes::says(unsaved)) break;
        std::fprintf(stderr, "o disco recusou a gravação, e o teste apertou Tentar de novo\n");
        if (!panes::press(retry)) break;
        until([&] { return right(); }, 500);
    }
    return has(id, bytes);
}
bool ready() {
    write_bytes(file(Store::settings), third({{"engine", json(folder->root / L"motor")}}));
    return true;
}
bool up() { return until([] { return shows(L"| Turbo |"); }) && resting(); }
void key(WPARAM code) { PostMessageW(panes::window(), WM_KEYDOWN, code, 1); }
void letters(std::wstring_view text) { for (const auto c : text) PostMessageW(panes::window(), WM_CHAR, c, 1); }
void act(PanelAct what, int plus = 0) { PostMessageW(::tray, WM_APP + 7, static_cast<WPARAM>(what) + plus, 0); }
bool drawn() { DWORD_PTR reply = 0; return caught_up() && SendMessageTimeoutW(panes::window(), WM_NULL, 0, 0, SMTO_NORMAL, 10000, &reply); }
bool there(std::wstring_view name) { return panes::find(name).has_value(); }
bool focused(std::wstring_view name) { return until([&] { const auto seen = panes::find(name); return seen && seen->focused; }); }
bool reach(std::wstring_view name) { const auto seen = panes::find(name); return seen && SUCCEEDED(seen->element->SetFocus()) && focused(name); }
std::wstring value(std::wstring_view name) {
    panes::ComPtr<IUIAutomationValuePattern> made;
    BSTR text = nullptr;
    const auto seen = panes::find(name);
    if (seen && SUCCEEDED(seen->element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&made))) && made) made->get_CurrentValue(&text);
    std::wstring got(text ? text : L"");
    SysFreeString(text);
    return got;
}
bool put(std::wstring_view name, const wchar_t* text) {
    panes::ComPtr<IUIAutomationValuePattern> made;
    const auto seen = panes::find(name);
    const auto wide = SysAllocString(text);
    panes::automation();
    const auto offered = seen ? seen->element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&made)) : E_FAIL;
    const auto taken = made ? made->SetValue(wide) : E_FAIL;
    SysFreeString(wide);
    // Uma opção desligada muda de nome e é recusada de propósito. Qualquer outra recusa precisa dizer onde parou.
    if (FAILED(taken) && taken != static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED) && taken != E_INVALIDARG) {
        std::fprintf(stderr, "não deu para pôr \"%s\": controle %d, padrão %08lx, valor %08lx. Na página:\n", narrow(text).c_str(), seen.has_value(), static_cast<unsigned long>(offered), static_cast<unsigned long>(taken));
        for (const auto& one : panes::all()) std::fprintf(stderr, "  %s\n", narrow(one.name).c_str());
    }
    return SUCCEEDED(taken);
}
// Abre o campo da ação, escreve e aperta Enter.
bool add(const std::wstring& say, const wchar_t* text) {
    const auto field = L"Nova frase para " + say;
    if (!there(field) && !(panes::press(L"Adicionar frase a " + say) && focused(field))) return false;
    if (!put(field, text)) return false;
    key(VK_RETURN);
    return drawn();
}

// ---------- comandos de voz ----------

bool voice_editor() {
    CHECK(ready());
    Opened app;
    CHECK(up() && panel(voicing) && !panes::on(voicing + L", Experimental"s) && !fs::exists(file(Store::phrases)));
    // Só olhar não cria arquivo. As oito ações estão lá, cada uma com a sua frase.
    for (const auto& one : Phrases::standard().written()) CHECK(there(L"Remover a frase " + one.text) && there(L"Adicionar frase a "s + say_name(one.say)));
    // Uma frase nova, digitada tecla por tecla, com correções no meio.
    CHECK(panes::press(L"Adicionar frase a Nova linha") && focused(L"Nova frase para Nova linha"));
    letters(L"  Pulaa LINHA");
    CHECK(drawn() && value(L"Nova frase para Nova linha") == L"  Pulaa LINHA");
    for (int i = 0; i < 6; ++i) key(VK_LEFT);
    key(VK_BACK);
    CHECK(drawn() && value(L"Nova frase para Nova linha") == L"  Pula LINHA" && !fs::exists(file(Store::phrases)));
    key(VK_RETURN);
    CHECK(landed(Store::phrases, phrases(standard + R"(,"pula linha":"line")")) && until([] { return there(L"Remover a frase pula linha"); }) && focused(L"Adicionar frase a Nova linha"));
    // As mesmas recusas da leitura do arquivo, ditas antes de gravar. O que a pessoa escreveu continua no campo.
    const auto kept = read_bytes(file(Store::phrases));
    const std::pair<const wchar_t*, const wchar_t*> refused[]{{L"", L"A frase está vazia."}, {L"   ", L"A frase está vazia."}, {L"NOVA  linha", L"“nova linha” já é de Nova linha."},
        {L"novo paragrafo", L"“novo paragrafo” já é de Novo parágrafo."}, {L"pula linha", L"“pula linha” já é de Nova linha."}, {L"outra, linha", L"Só letras, números e espaços. A pontuação vem do motor de fala."},
        {L"linha!", L"Só letras, números e espaços. A pontuação vem do motor de fala."}, {L"Literalmente já", L"“Literalmente” pede para escrever a frase, então não pode começar um comando."}};
    for (const auto& [text, why] : refused) {
        CHECK(add(L"Novo item", text));
        CHECK(until([&] { return panes::says(why); }) && value(L"Nova frase para Novo item") == text && read_bytes(file(Store::phrases)) == kept);
    }
    // Esc desiste da frase, e a janela continua aberta.
    key(VK_ESCAPE);
    CHECK(until([] { return !there(L"Nova frase para Novo item"); }) && focused(L"Adicionar frase a Novo item") && panes::window());
    // Quarenta letras cabem, e a seguinte não entra.
    CHECK(panes::press(L"Adicionar frase a Desfazer") && focused(L"Nova frase para Desfazer") && !put(L"Nova frase para Desfazer", std::wstring(41, L'a').c_str()));
    letters(std::wstring(45, L'b'));
    CHECK(drawn() && value(L"Nova frase para Desfazer") == std::wstring(40, L'b'));
    // Sair da página desiste também.
    CHECK(panel(destinies) && panel(voicing) && !there(L"Nova frase para Desfazer") && read_bytes(file(Store::phrases)) == kept);

    // Remover grava na hora, e desfazer devolve a frase ao lugar em que estava.
    CHECK(panes::press(L"Remover a frase nova linha") && landed(Store::phrases, phrases(standard.substr(standard.find(',') + 1) + R"(,"pula linha":"line")")) && until([] { return there(L"“nova linha” removida"); }));
    CHECK(panes::press(undo) && landed(Store::phrases, kept) && until([] { return there(L"Remover a frase nova linha") && !there(undo); }));
    CHECK(reach(L"Remover a frase desfazer") && panes::press(L"Remover a frase desfazer") && until([] { return panes::says(L"Sem frase. Este comando não age."); }) && focused(L"Adicionar frase a Desfazer"));
    // Um pedido atrasado de uma frase que já saiu não tira a vizinha.
    const auto without = read_bytes(file(Store::phrases));
    CHECK(without.find("\"desfazer\"") == without.npos && without.find("selecionar tudo") != without.npos);
    // As padrão voltam, e dá para desfazer.
    CHECK(panes::press(usual) && landed(Store::phrases, phrases(standard)) && until([] { return there(L"Remover a frase desfazer") && !there(L"Remover a frase pula linha"); }));
    CHECK(panes::press(undo) && landed(Store::phrases, without) && until([] { return there(L"Remover a frase pula linha"); }));
    // Todas podem sair, e a lista vazia continua valendo na próxima abertura.
    for (const auto* text : {L"nova linha", L"pula linha", L"novo parágrafo", L"abre aspas", L"fecha aspas", L"novo item", L"apagar frase", L"selecionar tudo"}) CHECK(panes::press(L"Remover a frase "s + text) && until([&] { return !there(L"Remover a frase "s + text); }));
    CHECK(landed(Store::phrases, phrases("")) && app.close());
    Opened later;
    CHECK(up() && panel(voicing) && !panes::says(locked_note) && !there(L"Remover a frase nova linha") && panes::press(usual) && landed(Store::phrases, phrases(standard)));

    // Com os comandos ligados pelo painel, uma frase nova vale para a próxima fala, sem ligar de novo.
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"voice");
    CHECK(flip((voicing + L", Experimental"s).c_str()) && until([] { return LookFile(file(Store::look)).current().voice; }));
    CHECK(add(L"Novo item", L"Comprei Feijão") && until([] { return there(L"Remover a frase comprei feijão"); }));
    CHECK(dictate() && scene().voice);
    press(pause);
    CHECK(paused() && until([] { return scene().editable && scene().text.starts_with(L"Comprei arroz.\n- "); }) && scene().heard);
    press(cancel);
    CHECK(resting() && flip((voicing + L", Experimental"s).c_str()) && until([] { return !LookFile(file(Store::look)).current().voice; }) && later.close());
    return true;
}

bool voice_file() {
    CHECK(ready());
    const auto path = file(Store::phrases);
    // Escrito à mão, com espaços, maiúsculas e outra ordem. Olhar, ligar, ditar e fechar não mudam um byte.
    const std::string mine = "\xEF\xBB\xBF{ \"version\" : 1 ,\r\n \"commands\" : { \"Pula  Linha\" : \"line\" ,\r\n \"Item Novo\":\"item\" } }\r\n";
    write_bytes(path, mine);
    {
        Opened app;
        CHECK(up() && panel(voicing) && there(L"Remover a frase Pula  Linha") && there(L"Remover a frase Item Novo") && !there(L"Remover a frase nova linha"));
        CHECK(flip((voicing + L", Experimental"s).c_str()) && speaks() && panel(destinies) && panel(voicing) && read_bytes(path) == mine);
        // O que a pessoa escreve com o programa aberto continua lá depois de uma mudança no painel.
        write_bytes(path, R"({"version":1,"commands":{"Pula  Linha":"line","de fora":"undo"}})");
        CHECK(add(L"Novo parágrafo", L"parágrafo novo") && landed(Store::phrases, phrases(R"("Pula  Linha":"line","de fora":"undo","parágrafo novo":"paragraph")")) && until([] { return there(L"Remover a frase de fora"); }));
        // Estragado com a página aberta, ele não é alterado, e a página passa a dizer por quê.
        write_bytes(path, "{metade");
        CHECK(panes::press(L"Remover a frase de fora") && until([] { return panes::says(locked_note); }) && read_bytes(path) == "{metade" && app.close() && read_bytes(path) == "{metade");
    }
    // Um arquivo que não se entende fica como está, por qualquer caminho.
    for (const std::string bad : {R"({"version":1,"commands":{"nova linha":"line","Nova linha":"undo"}})", R"({"version":2,"commands":{"nova linha":"line"}})", ""}) {
        write_bytes(path, bad);
        Opened app;
        CHECK(up() && panel(voicing) && panes::says(locked_note + L"commands.json"s) && !panes::enabled(voicing + L", Experimental"s) && !panes::enabled(usual) && !panes::enabled(L"Remover a frase nova linha") && !panes::enabled(L"Adicionar frase a Nova linha"));
        act(PanelAct::voice);
        act(PanelAct::add_phrase, 2);
        act(PanelAct::default_phrases);
        act(PanelAct::save_again);
        act(PanelAct::undo_change);
        CHECK(drawn() && read_bytes(path) == bad && !there(L"Nova frase para Abre aspas"));
        CHECK(panes::press(again) && drawn() && panes::says(locked_note) && read_bytes(path) == bad);
        // As outras páginas são de outros arquivos.
        CHECK(panel(destinies) && !panes::says(locked_note) && panel(voicing));
        write_bytes(path, mine);
        CHECK(panes::press(again) && until([] { return !panes::says(locked_note) && panes::enabled(L"Remover a frase Item Novo"); }) && read_bytes(path) == mine && app.close());
    }
    // O disco recusa a gravação: a mudança vale até fechar, e tentar de novo grava.
    Opened app;
    CHECK(up() && panel(voicing));
    const auto held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE && add(L"Nova linha", L"desce") && until([] { return panes::says(unsaved) && there(L"Remover a frase desce"); }) && read_bytes(path) == mine);
    CloseHandle(held);
    CHECK(panel(destinies) && panel(voicing) && there(L"Remover a frase desce"));
    CHECK(panes::press(retry) && landed(Store::phrases, phrases(R"("Pula  Linha":"line","Item Novo":"item","desce":"line")")) && until([] { return !panes::says(unsaved); }));
    // Se a pessoa escreveu no arquivo depois da recusa, o que ela escreveu não se perde.
    const auto again_held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(again_held != INVALID_HANDLE_VALUE && add(L"Novo item", L"mais um") && until([] { return panes::says(unsaved); }));
    CloseHandle(again_held);
    write_bytes(path, phrases(R"("Escrita à mão":"line")"));
    CHECK(add(L"Novo item", L"outro") && landed(Store::phrases, phrases(R"("Escrita à mão":"line","outro":"item")")) && app.close());
    // Nada sobra na pasta além dos arquivos de sempre.
    for (const auto& name : folder->names()) CHECK(name.ends_with(L".json"));
    return true;
}

// ---------- destinos ----------

bool places_manage() {
    CHECK(ready());
    const auto path = file(Store::profiles);
    {
        Opened empty;
        CHECK(up() && panel(destinies));
        CHECK(until([] { return panes::says(L"Tudo usa Inserir"); }));
        CHECK(!fs::exists(path) && empty.close() && !fs::exists(path));
    }
    const auto first = places(R"("chrome":"copy","Code":"insert","notepad":"send:ctrl+enter")", R"("keep.google.com":"copy")");
    write_bytes(path, first);
    Opened app;
    CHECK(up() && panel(destinies) && !panes::says(L"Tudo usa Inserir") && read_bytes(path) == first);
    CHECK(value(L"Ação em Code") == L"Inserir" && value(L"Ação em chrome") == L"Copiar" && value(L"Ação em notepad") == L"Inserir e enviar" && value(L"Ação em keep.google.com") == L"Copiar");
    CHECK(panes::says(L"notepad. Programa. Insere, confere e aperta Ctrl + Enter") && panes::says(L"keep.google.com. Site") && !there(L"Ctrl no envio em Code") && panes::on(L"Ctrl no envio em notepad"));
    // Em um navegador não dá para saber para quem a mensagem iria, então enviar não pode ser escolhido.
    CHECK(panes::says(L"chrome. Programa. O site não foi identificado. O envio fica desligado") && !put(L"Ação em chrome", L"Inserir e enviar") && drawn() && read_bytes(path) == first);
    // Mudar grava só o nome e a ação.
    CHECK(put(L"Ação em keep.google.com", L"Inserir e enviar") && landed(Store::profiles, places(R"("chrome":"copy","Code":"insert","notepad":"send:ctrl+enter")", R"("keep.google.com":"send:enter")")));
    CHECK(put(L"Ação em notepad", L"Copiar") && landed(Store::profiles, places(R"("chrome":"copy","Code":"insert","notepad":"copy")", R"("keep.google.com":"send:enter")")));
    // O que veio de fora com a página aberta continua lá.
    write_bytes(path, places(R"("chrome":"copy","Code":"insert","notepad":"copy","outro":"copy")", R"("keep.google.com":"send:enter")"));
    CHECK(reach(L"Remover Code") && panes::press(L"Remover Code") && landed(Store::profiles, places(R"("chrome":"copy","notepad":"copy","outro":"copy")", R"("keep.google.com":"send:enter")")));
    CHECK(until([] { return there(L"Code volta a usar Inserir") && !there(L"Remover Code") && there(L"Remover outro"); }) && focused(L"Remover notepad") && Profiles(path).action(L"Code") == Act::insert);
    CHECK(panes::press(undo) && landed(Store::profiles, places(R"("chrome":"copy","Code":"insert","notepad":"copy","outro":"copy")", R"("keep.google.com":"send:enter")")) && until([] { return there(L"Remover Code"); }));
    // Um programa e um site com o mesmo nome são dois lugares.
    CHECK(panes::press(L"Remover keep.google.com") && until([] { return !there(L"Remover keep.google.com"); }) && Profiles(path).action(L"chrome", L"keep.google.com") == Act::copy && there(L"keep.google.com volta a seguir o navegador"));
    // Estragado com a página aberta, ele não é alterado.
    write_bytes(path, "{metade");
    CHECK(panes::press(L"Remover outro") && until([] { return panes::says(locked_note + L"profiles.json"s); }) && read_bytes(path) == "{metade" && !there(L"Remover outro"));
    CHECK(panes::press(again) && drawn() && panes::says(locked_note) && read_bytes(path) == "{metade");
    write_bytes(path, first);
    CHECK(panes::press(again) && until([] { return !panes::says(locked_note) && there(L"Remover keep.google.com"); }) && read_bytes(path) == first);
    // O disco recusa: vale até fechar, e tentar de novo grava as duas mudanças.
    const auto held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE && put(L"Ação em Code", L"Copiar") && until([] { return panes::says(unsaved); }) && panes::press(L"Remover chrome") && until([] { return !there(L"Remover chrome"); }) && read_bytes(path) == first);
    CloseHandle(held);
    CHECK(panel(voicing) && panel(destinies) && value(L"Ação em Code") == L"Copiar" && !there(L"Remover chrome"));
    CHECK(panes::press(retry) && landed(Store::profiles, places(R"("Code":"copy","notepad":"send:ctrl+enter")", R"("keep.google.com":"copy")")) && until([] { return !panes::says(unsaved); }));
    for (const auto* name : {L"Remover Code", L"Remover notepad", L"Remover keep.google.com"}) CHECK(panes::press(name) && until([&] { return !there(name); }));
    CHECK(until([] { return panes::says(L"Tudo usa Inserir"); }) && landed(Store::profiles, places("", "")) && app.close());
    return true;
}

std::atomic<int> sent = 0;
std::mutex sent_mutex;
std::vector<WORD> last_keys;
UINT WINAPI take_keys(UINT count, LPINPUT keys, int) {
    std::lock_guard lock(sent_mutex);
    last_keys.clear();
    for (UINT i = 0; i < count; ++i) last_keys.push_back(static_cast<WORD>(keys[i].ki.wVk | (keys[i].ki.dwFlags & KEYEVENTF_KEYUP ? 0x100 : 0)));
    ++sent;
    return count;
}
bool places_keys() {
    CHECK(ready());
    const auto path = file(Store::profiles);
    write_bytes(path, places(R"("destination_tests":"insert")", ""));
    // Quando a escolha mudou na janela e quando a confirmação foi aceita. O prazo do programa corre entre os dois,
    // e contar daqui as esperas do próprio teste falharia em um computador lento.
    static std::atomic<ULONGLONG> wished, accepted;
    adjust = [](Shell& shell) {
        shell.hands.send = take_keys;
        shell.staged = [](Scene& now) {
            std::lock_guard lock(text_mutex);
            // Só com o texto à espera. Depois da entrega, o destino volta ao começo.
            if (now.mood == Mood::paused && now.aim.wanted != staged.aim.wanted) wished = GetTickCount64();
            if (now.mood == Mood::delivering && staged.mood != Mood::delivering) accepted = GetTickCount64();
            staged = now;
        };
    };
    const auto quick = [] { return accepted >= wished && accepted - wished < 200; };
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    Opened app;
    CHECK(up() && panel(destinies));
    const auto list = L"Ação em destination_tests";
    const auto stored_as = [&](const std::string& wish) { return landed(Store::profiles, places(R"("destination_tests":")" + wish + "\"", "")); };
    CHECK(put(list, L"Inserir e enviar") && stored_as("send:enter") && until([] { return there(L"Ctrl no envio em destination_tests"); }));
    // As oito junções, uma tecla por vez.
    const std::pair<const wchar_t*, const char*> steps[]{{L"Ctrl", "send:ctrl+enter"}, {L"Alt", "send:ctrl+alt+enter"}, {L"Shift", "send:ctrl+alt+shift+enter"}, {L"Ctrl", "send:alt+shift+enter"}, {L"Alt", "send:shift+enter"},
        {L"Ctrl", "send:ctrl+shift+enter"}, {L"Shift", "send:ctrl+enter"}, {L"Ctrl", "send:enter"}, {L"Alt", "send:alt+enter"}, {L"Alt", "send:enter"}};
    for (const auto& [name, wish] : steps) CHECK(flip((name + L" no envio em destination_tests"s).c_str()) && stored_as(wish));

    const auto dictated = [] { if (!dictate()) return false; press(pause); return paused() && until([] { return scene().editable && scene().mood == Mood::paused && scene().aim.checked; }); };
    const auto noted = [](const wchar_t* title) { return until([&] { return scene().note && scene().note->title == title; }); };
    // Escolher no painel não vale como ter visto a ação. Se o computador demorou, a tentativa não conta.
    bool hasty = false;
    for (int turn = 0; turn < 6 && !hasty; ++turn) {
        CHECK(put(list, L"Inserir") && stored_as("insert") && dictated() && scene().act == Act::insert);
        const int before = sent;
        CHECK(put(list, L"Inserir e enviar"));
        press(confirm);
        CHECK(until([] { return scene().note.has_value(); }) && resting());
        if (!quick()) continue;
        hasty = true;
        CHECK(sent == before && scene().note->title == L"Inserido, mas não enviado");
    }
    CHECK(hasty);
    // Com Enter já visto, trocar para Ctrl + Enter e confirmar logo também não envia.
    hasty = false;
    for (int turn = 0; turn < 6 && !hasty; ++turn) {
        CHECK(put(list, L"Inserir") && stored_as("insert") && put(list, L"Inserir e enviar") && stored_as("send:enter") && dictated() && until([] { return scene().act == Act::send; }));
        Sleep(400);
        const int before = sent;
        // Sem esperar a chave mudar: em um computador lento, a espera sozinha já passaria do prazo.
        CHECK(panes::press(L"Ctrl no envio em destination_tests"));
        press(confirm);
        CHECK(until([] { return scene().note.has_value(); }) && resting());
        if (!quick()) continue;
        hasty = true;
        CHECK(sent == before && scene().note->title == L"Inserido, mas não enviado");
    }
    CHECK(hasty && put(list, L"Inserir") && stored_as("insert") && put(list, L"Inserir e enviar") && stored_as("send:enter"));
    // Depois de ficar à vista na janela do ditado, envia com as teclas escolhidas, uma vez.
    CHECK(dictated() && until([] { return scene().act == Act::send; }));
    for (const auto* name : {L"Ctrl", L"Alt", L"Shift"}) CHECK(flip((name + L" no envio em destination_tests"s).c_str()));
    CHECK(until([] { return scene().aim.wanted == Wish{Act::send, SendKey::ctrl_alt_shift_enter} && scene().hint == L"Insere e aperta Ctrl + Alt + Shift + Enter"; }));
    Sleep(400);
    const int before = sent;
    for (int i = 0; i < 5; ++i) press(confirm);
    CHECK(noted(L"Inserido e Ctrl + Alt + Shift + Enter enviado") && resting() && sent == before + 1);
    {
        std::lock_guard lock(sent_mutex);
        CHECK((last_keys == std::vector<WORD>{VK_CONTROL, VK_MENU, VK_SHIFT, VK_RETURN, VK_RETURN | 0x100, VK_SHIFT | 0x100, VK_MENU | 0x100, VK_CONTROL | 0x100}));
    }
    adjust = {};
    return app.close();
}

bool places_old() {
    CHECK(ready());
    const auto path = file(Store::profiles);
    // A versão 1 só tinha programas. A 2 tem sites e o envio com três teclas.
    const std::string old = R"({"version":1,"programs":{"Code":"copy","notepad":"insert"}})" "\n", two = places(R"("a":"send:enter","b":"send:ctrl+enter","c":"send:alt+enter")", R"("web.whatsapp.com":"send:enter")");
    write_bytes(path, old);
    {
        Opened app;
        CHECK(up() && panel(destinies) && value(L"Ação em Code") == L"Copiar" && value(L"Ação em notepad") == L"Inserir" && read_bytes(path) == old);
        CHECK(put(L"Ação em notepad", L"Copiar") && landed(Store::profiles, places(R"("Code":"copy","notepad":"copy")", "")) && app.close());
    }
    write_bytes(path, two);
    Opened app;
    CHECK(up() && panel(destinies) && !panes::on(L"Ctrl no envio em a") && panes::on(L"Ctrl no envio em b") && panes::on(L"Alt no envio em c") && value(L"Ação em web.whatsapp.com") == L"Inserir e enviar" && read_bytes(path) == two && app.close());
    CHECK(read_bytes(path) == two);
    return true;
}
#include "lists_live.hpp"
} // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 1;
    const std::wstring_view first = argv[1];
    if (first == L"fields") return live::box();
    // Na tela em uso, só com autorização. "rehearse" é o ensaio, em uma área criada por quem chama.
    if (argc == 3 && (first == L"live" || first == L"rehearse")) {
        wchar_t desk[128]{};
        const bool in_use = !GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr) || !_wcsicmp(desk, L"Default");
        if (in_use != (first == L"live")) return 3;
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Folder mine;
        folder = &mine;
        const int result = live::play(argv[2], first == L"rehearse");
        return until(exited) ? result : 1;
    }
    if (first != L"run") return aside(L"\""s + argv[1] + L"\" ");
    if (argc < 3) return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {{L"voice_editor", voice_editor}, {L"voice_file", voice_file}, {L"places_manage", places_manage}, {L"places_keys", places_keys}, {L"places_old", places_old}};
    for (const auto& [key, scenario] : scenarios) if (key == argv[2]) {
        Folder mine;
        folder = &mine;
        const bool ok = scenario();
        const bool clean = until(exited);
        if (!clean) std::fprintf(stderr, "saída com processo\n");
        return ok && clean ? 0 : 1;
    }
    return 1;
}
