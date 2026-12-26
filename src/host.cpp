#include "host.hpp"
#include "core.hpp"
#include "editor_window.hpp"
#include "settings.hpp"
#include "shortcuts.hpp"
#include <algorithm>
#include <cmath>
#include <future>
#include <string>
#include <vector>
#include <windowsx.h>

namespace enuncy {
namespace {
constexpr wchar_t window_class[] = L"Enuncy.Host";
constexpr UINT callback = WM_APP + 1;
constexpr UINT shortcut = WM_APP + 2;
// Botão da janela do editor. wParam traz o pedido e lParam a geração da cena.
constexpr UINT request = WM_APP + 3;
// O destino respondeu.
constexpr UINT delivered = WM_APP + 4;
constexpr UINT toggle = 1, quit = 2, startup = 3, pause = 4, unload = 5, discard = 6, recover = 7, preview = 8;
constexpr UINT themes = 9;
// Tempo para a pessoa ver que vai enviar antes de a confirmação valer como envio.
constexpr Id noticed = 200;
constexpr UINT reopen = 12, erase = 13, drafts = 14, withdraw = 15;

const wchar_t* explain(Phrases::Flaw flaw) {
    switch (flaw) {
    case Phrases::Flaw::empty: return L"Comandos de voz desligados. Há uma frase vazia na lista";
    case Phrases::Flaw::repeated: return L"Comandos de voz desligados. Há uma frase repetida na lista";
    default: return L"Comandos de voz desligados. A lista de frases não foi entendida";
    }
}
const wchar_t* explain(Refusal refusal) {
    switch (refusal) {
    case Refusal::recording: return L"Pause antes de trocar de rascunho";
    case Refusal::crowded: return L"Limite de cinco rascunhos. Descarte um";
    case Refusal::elsewhere: return L"Volte ao destino ou clique em Usar este campo";
    case Refusal::waiting: return L"Aguarde a transcrição para voltar a falar";
    case Refusal::cancelled: return L"Cancelado. Nada foi inserido";
    case Refusal::unresolved: return L"Resolva antes os trechos sem texto dos outros rascunhos";
    default: return nullptr;
    }
}

// O fim do texto, que é a parte mais recente. breaks conserva as quebras de linha.
std::wstring tail(std::string_view text, std::size_t longest, bool breaks) {
    std::wstring wide(text.size(), L'\0');
    wide.resize(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                    wide.data(), static_cast<int>(wide.size())));
    for (auto& c : wide) if (c < L' ' && !(breaks && c == L'\n')) c = L' ';
    if (wide.size() <= longest) return wide;
    auto begin = wide.size() - longest;
    if (const auto space = wide.find_first_of(L" \n", begin); space != std::wstring::npos) begin = space;
    // Sem espaço, o corte não pode dividir um caractere.
    else if (IS_LOW_SURROGATE(wide[begin])) ++begin;
    return L"…" + wide.substr(begin);
}

struct Host {
    Shell shell;
    UINT taskbar;
    NOTIFYICONDATAW icon{};
    Preferences* preferences = nullptr;
    Settings settings{};
    std::future<bool> pending{};
    bool failed = false;
    bool sleeping = false;
    bool closing = false;
    bool menu_open = false;
    int result = 0;
    Shortcuts input{Keys{shell.bind, shell.release}, shell.memory, shell.speech};
    Buttons buttons{};
    HWND indicator{};
    // Só no modo local. Nos testes sem motor real, o indicador simples continua.
    std::unique_ptr<EditorWindow> editor{};
    Composer composer{};
    LookFile look{};
    Profiles profiles{};
    // Por que os comandos de voz não ligaram ao abrir o programa. Dito quando a janela aparecer.
    const wchar_t* muted = nullptr;
    // Depois de confirmar, a escolha daquele ditado não muda mais. O que a pessoa escolher vale na próxima.
    struct Held { Id serial; Wish wanted; Pledge pledge; };
    std::optional<Held> held{};
    // O envio que está à vista, e desde quando. Só vale depois que deu tempo de ver.
    struct Shown { Id serial; Wish wish; std::wstring place; Id since_ms; };
    std::optional<Shown> sighted{};
    // Onde cada ditado começou. Só existe com a janela do editor.
    std::unique_ptr<Destinations> destinations{};
    // Quem escreve no destino. Usa destinations e editor, então sai antes deles.
    std::unique_ptr<Insertion> insertion{};

    bool local() const { return !shell.speech.model.empty(); }
    std::wstring title() const { return L"Enuncy LOCAL | " + shell.speech.model + L" | nada é enviado"; }
    Aim aim(Id serial) const {
        const auto* at = destinations ? destinations->find(serial) : nullptr;
        if (!at) return {};
        const auto kept = profiles.action(at->program, at->site.name);
        return {at->name, at->checked, !at->field.empty(), at->barrier, at->terminal, longest_paste(at->program), at->program,
            held && held->serial == serial ? held->wanted : kept, kept, profiles.lasting(), at->site, at->dozing};
    }

    // Falso quando o usuário pode não estar vendo o estado do microfone.
    bool display() {
        if (!indicator) return !shell.source;
        // O título repete o estado em texto, para ferramentas e auditoria. A cena desenha a janela.
        const bool written = describe();
        if (!editor) return written && IsWindowVisible(indicator);
        auto scene = composer.compose(input);
        if (shell.staged) shell.staged(scene);
        const bool visible = editor->show(scene);
        if (!visible || scene.rest || scene.act != Act::send || scene.mood == Mood::delivering) sighted.reset();
        else if (const auto serial = input.draft().serial; !sighted || sighted->serial != serial || sighted->wish != scene.aim.wanted || sighted->place != place_of(scene.aim))
            sighted = Shown{serial, scene.aim.wanted, place_of(scene.aim), GetTickCount64()};
        return visible && written;
    }
    // O compromisso de um envio, com o que a pessoa viu. A tecla e o site saem do que está na tela.
    Pledge promise(const Aim& at, Id serial) const {
        const bool seen = sighted && sighted->serial == serial && sighted->wish == at.wanted && sighted->place == place_of(at) && GetTickCount64() >= sighted->since_ms + noticed;
        return {at.wanted.key, at.site.name, seen ? Barrier::none : Barrier::unseen};
    }
    // O que confirmar faz agora. Depois do pedido de confirmação, nada disso muda.
    void plan() {
        const auto& draft = input.draft();
        if (!input.confirming()) held.reset();
        else if (!held || held->serial != draft.serial) {
            const auto now = aim(draft.serial);
            held = Held{draft.serial, now.kept, promise(now, draft.serial)};
        }
        if (!input.situation().active) return;
        const auto at = aim(draft.serial);
        const auto act = planned(at, draft.document.text(), repeated(draft));
        input.deliver(act, at.wanted.act == Act::copy, act != Act::send ? Pledge{} : held ? held->pledge : promise(at, draft.serial));
    }
    // Antes de abrir a fonte. Em repouso a janela está escondida e aparece aqui.
    bool reveal() {
        if (!editor || input.situation().active) return display();
        return describe() && editor->show(opening_scene());
    }
    // O editor na frente não é um destino. Vale o que o ditado memorizou.
    Id focus() const {
        const auto front = shell.foreground();
        if (!editor || front != editor->window()) return reinterpret_cast<Id>(front);
        return input.situation().active ? input.draft().destination : reinterpret_cast<Id>(editor->origin());
    }
    bool describe() const {
        wchar_t text[256]{};
        if (const auto* capture = input.capture()) {
            const auto& view = capture->view();
            const auto tenths = view.samples * 10 / sample_rate;
            // Oito passos de 6 dB até a escala cheia.
            const int level = view.peak ? std::clamp(
                static_cast<int>(std::ceil(8 + 20 * std::log10(view.peak / 32768.0) / 6)), 0, 8) : 0;
            const auto first = view.latency ? std::to_wstring(view.latency->count()) + L" ms" : L"—";
            swprintf_s(text, L"MICROFONE | %s | %02llu:%02llu,%llu | Nível %s%s | Início %s | Confirmações: %u",
                input.status(), tenths / 600, tenths / 10 % 60, tenths % 10,
                std::wstring(level, L'█').c_str(), std::wstring(8 - level, L'░').c_str(),
                first.c_str(), input.confirmations());
            std::wstring shown = (local() ? title() + L"\n" : L"Enuncy ") + text;
            const auto& glimpse = input.preview();
            if (glimpse.failed()) shown += L"\nPrévia indisponível — a pausa transcreve o trecho inteiro";
            else if (!glimpse.text().empty()) shown += L"\nPrévia: " + tail(glimpse.text(), 240, false);
            // Só no modo local o texto vem da fala.
            if (local()) if (const auto said = input.transcript(); !said.empty()) shown += L"\n\n" + tail(said, 600, true);
            return shell.indicate(indicator, shown.c_str());
        } else {
            swprintf_s(text, L"Enuncy TESTE | %s | Confirmações: %u", input.status(), input.confirmations());
        }
        return shell.indicate(indicator, text);
    }

    // Guarda o destino depois de a fonte já ter sido pedida. Nada aqui espera o outro programa.
    void follow(bool fresh = false) {
        if (!destinations) return;
        const auto& draft = input.draft();
        const bool active = input.situation().active;
        if (active) destinations->follow(draft.serial, reinterpret_cast<HWND>(draft.destination), fresh);
        std::vector<Id> alive{active ? draft.serial : 0, input.closed_serial()};
        for (const auto& kept : input.drafts()) alive.push_back(kept.serial);
        destinations->keep(alive);
        // Durante a entrega, só ela pergunta ao destino.
        destinations->poll(active && !input.delivering() ? draft.serial : 0, GetTickCount64());
        plan();
        if (insertion) insertion->tend(GetTickCount64());
    }
    void execute(Action action) {
        const auto dictating = [&] { return input.draft().phase == Phase::dictating; };
        // Um rascunho ainda vazio vale para o campo em que a pessoa começar a falar.
        const bool blank = !dictating() && (action == Action::start || input.pristine());
        // A confirmação pode criar o pedido na mesma hora.
        if (action == Action::confirm && destinations) plan();
        input.execute(action, focus(), GetTickCount64());
        if (blank && dictating()) follow(true);
    }

    void update_worker() {
        const bool monitor = input.maintain(GetTickCount64());
        follow();
        const bool soon = input.busy() || (destinations && destinations->busy()) || (insertion && insertion->lending());
        // Com um ditado aberto, o destino continua sendo conferido.
        const bool later = monitor || (destinations && input.situation().active);
        if (!soon && !later) KillTimer(icon.hWnd, 1);
        else if (!SetTimer(icon.hWnd, 1, soon ? 20 : 500, nullptr)) close(1);
        if (!display() && shell.source) input.interrupt(CaptureError::indicator);
        if (muted && editor && input.situation().active && IsWindowVisible(editor->window())) editor->tell(std::exchange(muted, nullptr));
    }

    bool allowed(Action action) {
        // Não abre o microfone sem indicador. Pausar e cancelar continuam disponíveis.
        const auto* capture = input.capture();
        const bool opens = action == Action::start || action == Action::pause;
        return !capture || capture->active() || !opens || reveal();
    }

    void remember(const Look& next) { if (!look.save(next)) failed = true; }

    // Lê a lista de novo a cada vez, porque a pessoa pode ter mudado o arquivo. Nulo se ligou.
    const wchar_t* listen() {
        auto flaw = Phrases::Flaw::none;
        auto phrases = read_phrases(shell.phrases, flaw);
        const bool on = phrases.has_value();
        input.use_commands(std::move(phrases));
        return on ? nullptr : explain(flaw);
    }
    // A ação que a pessoa escolheu para um site ou um programa. Vale da próxima confirmação em diante.
    void choose(const Aim& at, Wish wish) {
        // O campo pode ter mudado com a escolha aberta.
        if (wish.act == Act::send && unsendable(at)) return;
        const bool kept = profiles.choose(at.program, at.site.name, wish);
        // O motivo da última recusa era da outra ação.
        if (const auto now = aim(input.draft().serial); !input.delivering() && input.situation().active && now.program == at.program && now.site == at.site) input.excuse();
        failed = !kept;
        update_worker();
        if (!kept && editor) editor->tell(L"Escolha não guardada. Vale até o Enuncy fechar");
    }

    // Diz por que o último comando não teve efeito.
    void explain_refusal() {
        if (const auto* reason = explain(input.take_refusal()); reason && editor) editor->tell(reason);
    }
    // Pedidos sobre rascunhos. O ID é do rascunho, ou o número do ditado encerrado.
    void manage(Command command, Id id, unsigned generation) {
        if (menu_open) return;
        if (command == Command::reopen) {
            if (id != input.closed()) return;
            input.reopen();
        } else if (command == Command::withdraw) input.withdraw(id);
        else if (generation != input.generation()) return;
        else if (command == Command::move) move();
        else if (command == Command::add) input.add_draft(focus());
        else if (command == Command::open) input.open_draft(id);
        else if (command == Command::drop) input.drop_draft(id);
        else if (command == Command::restore) input.restore(id);
        update_worker();
        explain_refusal();
    }

    // O rascunho passa a valer para a janela e o campo em uso agora.
    void move() {
        if (!destinations || !editor) return;
        const auto front = shell.foreground();
        const bool ours = front == editor->window();
        if (!input.move(reinterpret_cast<Id>(ours ? editor->origin() : front))) return;
        // Com o editor na frente, o campo só pode ser visto depois que a janela dele voltar.
        if (ours) editor->leave();
        destinations->forget(input.draft().serial);
        follow(true);
    }
    // Os botões da janela pedem as mesmas ações dos atalhos, com as mesmas regras.
    void obey(Command command, unsigned generation) {
        if (generation != input.generation() || menu_open || !input.situation().active) return;
        if (command == Command::undo || command == Command::redo) {
            if (command == Command::undo ? input.undo() : input.redo()) update_worker();
            return;
        }
        if (command == Command::copy) {
            input.excuse();
            update_worker();
            return;
        }
        if (command == Command::rules) {
            if (!editor || !input.rules()) return;
            const bool on = !input.rules().value_or(false);
            input.use_rules(on);
            editor->review(on);
            failed = false;
            remember(editor->look());
            update_worker();
            editor->tell(on ? L"Revisão ligada para a próxima fala" : L"Revisão desligada. Vale o texto direto");
            return;
        }
        if (command == Command::voice) {
            if (!editor || !input.commands()) return;
            const wchar_t* wrong = nullptr;
            const bool on = !*input.commands();
            if (on) wrong = listen();
            else input.use_commands({});
            if (!wrong) {
                editor->voice(on);
                failed = false;
                remember(editor->look());
            }
            update_worker();
            if (wrong) editor->tell(wrong);
            else if (on) editor->notice({Glyph::voice, L"Comandos de voz ligados", L"Faça uma pausa e diga \"" + input.example() + L"\"", L""});
            else editor->tell(L"Comandos de voz desligados");
            return;
        }
        const auto action = command == Command::confirm ? Action::confirm :
            command == Command::main && input.situation().opening ? Action::cancel : Action::pause;
        if (command == Command::recover) input.recover();
        else if (allowed(action)) execute(action);
        update_worker();
        explain_refusal();
    }

    void configure(const Settings& next) {
        settings = next;
        input.enable(icon.hWnd, settings);
        if (sleeping) input.suspend();
        update_worker();
    }

    bool install() {
        // A simulated TaskbarCreated can arrive while the icon still exists.
        shell.notify(NIM_DELETE, &icon);
        if (closing || !shell.notify(NIM_ADD, &icon)) return false;
        icon.uVersion = NOTIFYICON_VERSION_4;
        return !closing && shell.notify(NIM_SETVERSION, &icon);
    }

    void close(int code) {
        closing = true;
        input.disable();
        result = code;
        if (menu_open) EndMenu();
        PostQuitMessage(code);
    }

    void menu(POINT point) {
        if (menu_open) return;
        if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            failed = !pending.get();
            settings.startup = preferences->current().startup;
            if (!preferences->writable()) input.disable();
        }
        const bool busy = pending.valid();
        const bool blocked = !busy && preferences && !preferences->writable();
        const UINT flags = busy || blocked ? MF_GRAYED : MF_STRING;
        const bool suspended = settings.suspended;
        // Com um ditado aberto, os rascunhos já estão na janela.
        const auto kept = input.situation().active ? 0 : input.drafts().size();
        const UINT lit = input.enabled() ? MF_STRING : MF_GRAYED;
        const auto popup = CreatePopupMenu();
        // Pertence ao menu e é destruído com ele.
        HMENU theme = editor ? CreatePopupMenu() : nullptr;
        if (theme) {
            AppendMenuW(theme, MF_STRING, themes, L"Seguir o &Windows");
            AppendMenuW(theme, MF_STRING, themes + 1, L"&Claro");
            AppendMenuW(theme, MF_STRING, themes + 2, L"&Escuro");
            const auto chosen = themes + static_cast<UINT>(editor->look().theme);
            CheckMenuRadioItem(theme, themes, themes + 2, chosen, MF_BYCOMMAND);
        }
        if (!popup ||
            !AppendMenuW(popup, MF_GRAYED, 0, local() ? title().c_str() : shell.source ?
                L"Enuncy — teste local com microfone, sem envio" : L"Enuncy — teste sem áudio ou envio") ||
            !AppendMenuW(popup, MF_GRAYED, 0, input.status()) ||
            !AppendMenuW(popup, MF_SEPARATOR, 0, nullptr) ||
            (busy && !AppendMenuW(popup, MF_GRAYED, 0, L"Salvando preferências…")) ||
            (blocked && !AppendMenuW(popup, MF_GRAYED, 0, L"Configuração indisponível ou incompatível")) ||
            (failed && !AppendMenuW(popup, MF_GRAYED, 0, L"Falha ao salvar preferências")) ||
            !AppendMenuW(popup, flags, toggle, suspended ?
                L"&Retomar atalhos" : L"&Suspender atalhos") ||
            !AppendMenuW(popup, flags | (settings.require_pause ? MF_CHECKED : 0),
                         pause, L"Exigir &pausa para confirmar") ||
            (shell.source && !AppendMenuW(popup, MF_STRING | (shell.preview ? MF_CHECKED : 0),
                                          preview, L"&Mostrar prévia durante a fala")) ||
            (theme && !AppendMenuW(popup, MF_POPUP, reinterpret_cast<UINT_PTR>(theme), L"&Tema")) ||
            !AppendMenuW(popup, flags | (shell.test_profile ? MF_GRAYED : 0) | (settings.startup ? MF_CHECKED : 0),
                         startup, L"&Iniciar com Windows") ||
            (input.recoverable() && !AppendMenuW(popup, MF_STRING, recover, L"Transcrever trecho sem &detector de fala")) ||
            ((input.retained() || input.omitted()) && !AppendMenuW(popup, MF_STRING, discard, L"&Descartar trecho sem texto")) ||
            (kept && !AppendMenuW(popup, lit, drafts, (L"Abrir rasc&unhos (" + std::to_wstring(kept) + L")").c_str())) ||
            (input.undoable() && !AppendMenuW(popup, lit, withdraw, L"Desfa&zer última inserção")) ||
            (input.closed() && (!AppendMenuW(popup, lit, reopen, L"Rea&brir último ditado") ||
                !AppendMenuW(popup, MF_STRING, erase, L"Apagar últim&o ditado da memória"))) ||
            !AppendMenuW(popup, MF_STRING, unload, L"&Liberar auxiliares") ||
            !AppendMenuW(popup, MF_STRING, quit, L"S&air")) {
            if (popup) DestroyMenu(popup);
            close(1);
            return;
        }
        menu_open = true;
        if (point.x == -1 && point.y == -1) {
            NOTIFYICONIDENTIFIER id{sizeof(id), icon.hWnd, icon.uID, {}};
            RECT rect{};
            if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &rect))) {
                point = {rect.left, rect.top};
            } else {
                GetCursorPos(&point);
            }
        }
        SetForegroundWindow(icon.hWnd);
        const auto choice = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                           point.x, point.y, 0, icon.hWnd, nullptr);
        DestroyMenu(popup);
        menu_open = false;
        if (closing) return;
        PostMessageW(icon.hWnd, WM_NULL, 0, 0);
        if (choice == unload) {
            input.unload();
            update_worker();
        }
        if (choice == discard) {
            input.discard();
            update_worker();
        }
        if (choice == recover) {
            input.recover();
            update_worker();
        }
        if (choice == reopen || choice == drafts || choice == withdraw) {
            if (choice == reopen) input.reopen();
            else if (choice == withdraw) input.withdraw(input.closed());
            else input.open_drafts();
            update_worker();
            explain_refusal();
        }
        if (choice == erase) {
            input.forget_closed();
            update_worker();
        }
        if (choice == preview) {
            shell.preview = !shell.preview;
            input.use_preview(shell.preview);
        }
        if (editor && choice >= static_cast<BOOL>(themes) && choice <= static_cast<BOOL>(themes + 2)) {
            editor->theme(static_cast<Theme>(choice - themes));
            failed = false;
            remember(editor->look());
        }
        if (choice == quit) {
            close(0);
            return;
        }
        if (!busy && !blocked && (preferences || shell.test_profile) &&
            (choice == toggle || choice == startup || choice == pause)) {
            auto next = settings;
            if (choice == toggle) next.suspended = !suspended;
            if (choice == startup) next.startup = !settings.startup;
            if (choice == pause) next.require_pause = !settings.require_pause;
            if (choice != startup) configure(next);
            if (!preferences) return;
            try {
                pending = std::async(std::launch::async, &Preferences::save, preferences, next);
                failed = false;
            } catch (const std::system_error&) {
                failed = true;
            }
        }
        shell.notify(NIM_SETFOCUS, &icon);
    }
};

// WH_MOUSE_LL é chamado na thread que instalou o hook.
thread_local Host* receiver = nullptr;

LRESULT CALLBACK mouse_event_proc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && receiver && !receiver->closing &&
        (w == WM_XBUTTONDOWN || w == WM_XBUTTONUP)) {
        const auto button = HIWORD(reinterpret_cast<MSLLHOOKSTRUCT*>(l)->mouseData);
        auto& host = *receiver;
        if ((button == XBUTTON1 || button == XBUTTON2) &&
            host.buttons.event(button, w == WM_XBUTTONDOWN, [&] {
                if (host.menu_open) return false;
                auto held = [](int key) { return GetAsyncKeyState(key) < 0; };
                auto action = host.input.mouse(button, held(VK_CONTROL),
                    held(VK_MENU) || held(VK_SHIFT) || held(VK_LWIN) || held(VK_RWIN));
                if (!action) return false;
                const auto token = static_cast<WPARAM>(host.input.generation()) << 8;
                return PostMessageW(host.icon.hWnd, shortcut, token | static_cast<unsigned>(*action),
                                    reinterpret_cast<LPARAM>(host.shell.foreground())) != FALSE;
            })) return 1;
    }
    return CallNextHookEx(nullptr, code, w, l);
}

LRESULT CALLBACK dispatch(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        const auto params = reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(params->lpCreateParams));
    }
    auto host = reinterpret_cast<Host*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (host && !host->closing) {
        if (message == shortcut || message == WM_HOTKEY) {
            if (host->menu_open) return 0;
            const auto focus = host->shell.foreground();
            if (message == WM_HOTKEY && host->editor && host->input.summoned(w, l)) {
                if (focus == host->editor->window()) host->editor->leave();
                else host->editor->enter();
                return 0;
            }
            auto action = message == WM_HOTKEY ? host->input.keyboard(w, l) :
                std::optional<Action>{static_cast<Action>(w & 255)};
            if (message == shortcut && ((w >> 8) != host->input.generation() ||
                reinterpret_cast<HWND>(l) != focus)) return 0;
            // Esc fecha primeiro a consulta aberta e só depois cancela.
            if (action == Action::cancel && host->editor && host->editor->dismiss()) return 0;
            if (action && host->allowed(*action)) {
                host->execute(*action);
                host->update_worker();
                host->explain_refusal();
            }
            return 0;
        }
        if (message == request) {
            const auto command = static_cast<Command>(w & 255);
            if (command >= Command::add) host->manage(command, static_cast<Id>(w >> 8), static_cast<unsigned>(l));
            else host->obey(command, static_cast<unsigned>(l));
            return 0;
        }
        if (message == delivered) {
            if (host->input.delivering()) host->input.poll(host->focus());
            host->update_worker();
            return 0;
        }
        if (message == WM_TIMER && w == 1) {
            // Sem indicador, uma retomada que espera a drenagem não abre a fonte.
            if (host->input.resuming() && !host->display()) host->input.stay();
            if (host->input.busy()) host->input.poll(host->focus());
            host->update_worker();
            return 0;
        }
        if (message == WM_POWERBROADCAST) {
            if (w == PBT_APMSUSPEND) {
                host->sleeping = true;
                host->input.suspend();
                host->update_worker();
            } else if (w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND) {
                host->sleeping = false;
                host->input.wake();
                host->update_worker();
            }
            return TRUE;
        }
        if (message == WM_QUERYENDSESSION) return TRUE;
        if (message == WM_ENDSESSION) {
            if (w) host->close(0);
            return 0;
        }
        if (message == WM_CLOSE) {
            host->close(0);
            return 0;
        }
        if (message == host->taskbar && host->icon.hWnd) {
            if (!host->install() && !host->closing) host->close(1);
            return 0;
        }
        if (message == callback && HIWORD(l) == host->icon.uID) {
            switch (LOWORD(l)) {
            case WM_CONTEXTMENU:
            case NIN_SELECT:
            case NIN_KEYSELECT:
                host->menu({GET_X_LPARAM(w), GET_Y_LPARAM(w)});
                break;
            }
            return 0;
        }
    }
    return DefWindowProcW(window, message, w, l);
}

int serve(Host& host, HINSTANCE module) {
    // A hidden top-level window receives Explorer broadcasts, unlike HWND_MESSAGE.
    HWND window = CreateWindowExW(0, window_class, L"Enuncy", WS_POPUP,
                                 0, 0, 0, 0, nullptr, nullptr, module, &host);
    if (!window) return 1;
    auto& icon = host.icon;
    icon.cbSize = sizeof(icon);
    icon.hWnd = window;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    icon.uCallbackMessage = callback;
    icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(icon.szTip, L"Enuncy");
    HHOOK hook{};
    if (icon.hIcon && host.install()) {
        if (host.shell.test_profile && host.local()) {
            host.look = LookFile(host.shell.look);
            host.profiles = Profiles(host.shell.profiles);
            host.editor = std::make_unique<EditorWindow>();
            host.editor->ask = [window](Command command, unsigned generation) { PostMessageW(window, request, static_cast<WPARAM>(command), generation); };
            host.editor->manage = [window](Command command, Id id, unsigned generation) {
                PostMessageW(window, request, static_cast<WPARAM>(command) | static_cast<WPARAM>(id) << 8, generation);
            };
            host.destinations = std::make_unique<Destinations>(host.shell.foreground, host.shell.aiming);
            host.composer.place = [&host](Id serial) { return host.aim(serial); };
            host.composer.strayed = [&host] {
                const auto front = host.shell.foreground();
                return front && front != host.editor->window() && front != host.icon.hWnd && reinterpret_cast<Id>(front) != host.input.draft().destination;
            };
            auto hands = host.shell.hands;
            hands.front = host.shell.foreground;
            host.insertion = std::make_unique<Insertion>(hands, host.shell.inserting, [window] { PostMessageW(window, delivered, 0, 0); });
            host.insertion->where = [&host](Id serial) { return host.destinations->find(serial); };
            host.insertion->editor = [&host] { return host.editor->window(); };
            // O botão passa a oferecer a cópia sem esperar a próxima conferência.
            host.input.declined = [&host](Id serial, Barrier barrier) {
                if (planned({.checked = true, .barrier = barrier}, L"") == Act::copy) host.destinations->report(serial, barrier);
            };
            host.editor->edit = [&host](Range range, std::wstring_view text, bool typed) {
                if (!host.input.replace(range, text, typed)) return false;
                host.update_worker();
                return true;
            };
            host.editor->pick = [&host](Range range) { host.input.select(range); };
            host.editor->choose = [&host](const Aim& at, Wish wish) { host.choose(at, wish); };
            host.input.use_summon(true);
            host.editor->keep = [&host](const Look& look) { host.remember(look); };
            if (host.editor->create(host.look.current())) host.indicator = host.editor->window();
            else host.close(1);
        } else if (host.shell.test_profile) {
            host.indicator = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                L"STATIC", L"", WS_POPUP | WS_VISIBLE | WS_BORDER | SS_CENTER |
                    (host.shell.source ? SS_NOPREFIX : SS_CENTERIMAGE),
                20, 20, host.shell.source ? 900 : 500, host.shell.source ? 84 : 44, nullptr, nullptr, module, nullptr);
            if (!host.indicator) host.close(1);
        }
        if (!host.closing && (host.shell.test_profile || (host.preferences && host.preferences->writable()))) {
            // No modo local, só revisa com o modelo pedido por argumento. O fictício mudaria o texto de verdade.
            host.input.use_workers(host.shell.test_profile && (!host.local() || host.shell.speech.review.present), host.shell.source != nullptr);
            // Sem a janela do editor não há como reabrir, então nada é guardado.
            host.input.use_drafts(host.editor != nullptr);
            if (host.insertion) host.input.use_target(*host.insertion);
            if (host.editor) host.input.use_rules(host.editor->look().review);
            if (host.editor) host.input.use_commands({});
            if (host.editor && host.editor->look().voice) host.muted = host.listen();
            if (host.shell.source) host.input.use_source(host.shell.source, {}, host.shell.warm);
            host.input.use_preview(host.shell.preview);
            receiver = &host;
            if (host.shell.mouse) hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_event_proc, module, 0);
            if (host.shell.mouse && !hook) host.close(1);
            else host.configure(host.settings);
        }
        MSG msg{};
        while (!host.closing) {
            const auto status = GetMessageW(&msg, nullptr, 0, 0);
            if (status == -1) {
                host.result = 1;
                break;
            }
            if (!status) break;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    } else if (!host.closing) {
        host.result = 1;
    }
    host.closing = true;
    receiver = nullptr;
    if (hook) UnhookWindowsHookEx(hook);
    host.input.disable();
    host.insertion.reset();
    host.destinations.reset();
    if (host.editor) host.editor.reset();
    else if (host.indicator) DestroyWindow(host.indicator);
    host.shell.notify(NIM_DELETE, &icon);
    DestroyWindow(window);
    return host.result;
}
} // namespace

int run_host(Shell shell, Preferences* preferences) {
    HANDLE lock = CreateMutexW(nullptr, FALSE, shell.instance);
    if (!lock) return 1;
    int result = 0;
    if (GetLastError() != ERROR_ALREADY_EXISTS) {
        // A janela do editor segue a escala de cada monitor. Vale para as janelas criadas daqui em diante.
        const auto before = shell.speech.model.empty() ? nullptr : SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Host host{shell, shell.register_message(L"TaskbarCreated")};
        host.preferences = preferences;
        if (preferences) host.settings = preferences->current();
        WNDCLASSW wc{};
        wc.lpfnWndProc = dispatch;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = window_class;
        result = 1;
        if (host.taskbar && RegisterClassW(&wc)) {
            Core core;
            core.start();
            result = serve(host, wc.hInstance);
            if (host.pending.valid() && !host.pending.get()) result = 1;
            core.stop();
            UnregisterClassW(window_class, wc.hInstance);
        }
        if (before) SetThreadDpiAwarenessContext(before);
    }
    CloseHandle(lock);
    return result;
}
} // namespace enuncy
