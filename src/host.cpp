#include "host.hpp"
#include "core.hpp"
#include "editor_window.hpp"
#include "panel_window.hpp"
#include "transfer.hpp"
#include "tray.hpp"
#include "welcome_window.hpp"
#include "engine_check.hpp"
#include "keeper.hpp"
#include "settings.hpp"
#include "shortcuts.hpp"
#include "word_file.hpp"
#include <algorithm>
#include <cmath>
#include <future>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <wtsapi32.h>

namespace enuncy {
namespace {
constexpr wchar_t window_class[] = L"Enuncy.Host";
constexpr UINT callback = WM_APP + 1;
constexpr UINT shortcut = WM_APP + 2;
// Botão da janela do editor. wParam traz o pedido e lParam a geração da cena.
constexpr UINT request = WM_APP + 3;
// O destino respondeu.
constexpr UINT delivered = WM_APP + 4;
// Uma gravação das preferências terminou. wParam diz qual.
constexpr UINT stored = WM_APP + 5;
// A conferência de uma pasta terminou.
constexpr UINT checked = WM_APP + 6;
// Um controle dos painéis. wParam é o PanelAct.
constexpr UINT panel_request = WM_APP + 7;
// O botão do mouse que segurava a gravação subiu. wParam é o VK_.
constexpr UINT released = WM_APP + 8;
// Uma combinação apertada enquanto a pessoa troca uma tecla. wParam é a tecla, e lParam, os modificadores.
constexpr UINT chorded = WM_APP + 9;
// Chegou a lista de microfones.
constexpr UINT listed = WM_APP + 10;
// Chegou a memória do computador.
constexpr UINT weighed = WM_APP + 11;
// O disco terminou um pedido de keeper.
constexpr UINT stowed = WM_APP + 12;
// A pessoa concluiu as boas-vindas. wParam tem o que ela ligou, e lParam diz se os painéis abrem.
constexpr UINT greeted = WM_APP + 13;
// O andamento da conferência nos painéis, e a folga devolvida depois de fechar.
constexpr UINT_PTR progress_timer = 2, spare_timer = 3;
// O desenho do teste de nível, e a conferência dos microfones com a página aberta.
constexpr UINT_PTR level_timer = 4, list_timer = 5;
// A memória do computador, só com Desempenho à vista.
constexpr UINT_PTR burden_timer = 6;
// O prazo do que está guardado, para quem deixa o programa aberto por dias.
constexpr UINT_PTR day_timer = 7;
// A meia-noite, só com Estatísticas à vista.
constexpr UINT_PTR midnight_timer = 8;
// Só para perguntar ao Windows se outro programa já usa uma combinação.
constexpr int probe_id = 9;
// Tempo para a pessoa ver que vai enviar antes de a confirmação valer como envio.
constexpr Id noticed = 200;

const wchar_t* explain(Phrases::Flaw flaw) {
    switch (flaw) {
    case Phrases::Flaw::empty: return L"Comandos de voz desligados. Há uma frase vazia na lista";
    case Phrases::Flaw::repeated: return L"Comandos de voz desligados. Há uma frase repetida na lista";
    default: return L"Comandos de voz desligados. A lista de frases não foi entendida";
    }
}
// Como a frase fica guardada: letras compostas, minúsculas e um espaço só entre as palavras.
std::wstring tidy(const std::wstring& typed, bool low = true) {
    std::wstring text(typed.size() * 3 + 1, L'\0');
    const int size = typed.empty() ? 0 : NormalizeString(NormalizationC, typed.data(), static_cast<int>(typed.size()), text.data(), static_cast<int>(text.size()));
    text = size > 0 ? text.substr(0, static_cast<std::size_t>(size)) : typed;
    std::wstring clean;
    for (const auto c : text) {
        if (!iswspace(c)) clean += c;
        else if (!clean.empty() && clean.back() != L' ') clean += L' ';
    }
    while (!clean.empty() && clean.back() == L' ') clean.pop_back();
    if (low && !clean.empty()) LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, clean.c_str(), static_cast<int>(clean.size()), clean.data(), static_cast<int>(clean.size()), nullptr, nullptr, 0);
    return clean;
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

// Título e explicação de uma pasta do motor que não serve agora.
Card explain(const FolderCheck& folder) {
    switch (folder.state()) {
    case FolderState::none: return {L"Motor de fala não escolhido", L"Escolha a pasta em Painéis, no ícone da bandeja."};
    case FolderState::foreign: return {L"Pasta do motor recusada", L"Use o caminho completo de uma pasta deste computador, fora da rede."};
    case FolderState::waiting: case FolderState::checking:
        return {L"Conferindo o motor: " + std::to_wstring(folder.percent()) + L"%", folder.repeats() ? L"Fora de Arquivos de Programas, isso se repete a cada abertura. Espere e tente de novo." :
            L"Isso só se repete se os arquivos mudarem. Espere e tente de novo."};
    case FolderState::ready: return {L"Motor de fala conferido", L"Já pode falar."};
    case FolderState::cancelled: return {L"Conferência interrompida", L"Tente de novo para recomeçar."};
    default: return {L"Motor de fala recusado", L"Falta um arquivo, ou ele não é o esperado. Confira a pasta e tente de novo."};
    }
}
std::wstring explain_reviewer(FolderState state) {
    switch (state) {
    case FolderState::none: return L"Revisor sem pasta escolhida";
    case FolderState::foreign: case FolderState::refused: return L"Pasta do revisor recusada";
    case FolderState::waiting: case FolderState::checking: return L"Conferindo o revisor";
    default: return {};
    }
}

// O mesmo, no espaço do menu da bandeja, que leva aos painéis.
Card shorten(const FolderCheck& folder) {
    switch (folder.state()) {
    case FolderState::none: return {L"Falta o motor de fala", L"Escolha a pasta nos Painéis"};
    case FolderState::waiting: case FolderState::checking: return {L"Conferindo o motor", std::to_wstring(folder.percent()) + L"%. O microfone abre depois disso"};
    case FolderState::cancelled: return {L"Motor sem conferência", L"Confira a pasta nos Painéis"};
    default: return {folder.flaw() == FolderFlaw::absent ? L"Motor não encontrado" : L"Motor de fala recusado", L"Escolha a pasta nos Painéis"};
    }
}
FolderFacts describe_folder(const FolderCheck* folder, const std::filesystem::path& given) {
    using Stand = FolderFacts::Stand;
    if (!folder) return {Stand::given, given.wstring()};
    FolderFacts facts{Stand::none, folder->folder().wstring(), folder->percent()};
    switch (folder->state()) {
    case FolderState::none: facts.stand = Stand::none; break;
    case FolderState::foreign: facts.stand = Stand::foreign; break;
    case FolderState::waiting: facts.stand = Stand::waiting; break;
    case FolderState::checking: facts.stand = Stand::checking; break;
    case FolderState::ready: facts.stand = Stand::ready; break;
    case FolderState::cancelled: facts.stand = folder->changed() ? Stand::changed : Stand::stopped; break;
    case FolderState::refused: facts.stand = folder->flaw() == FolderFlaw::absent ? Stand::absent : folder->flaw() == FolderFlaw::lacking ? Stand::lacking : Stand::other; break;
    }
    if (facts.stand != Stand::waiting && facts.stand != Stand::checking) facts.percent = 0;
    if (const auto when = folder->when(); when && facts.stand == Stand::ready) {
        SYSTEMTIME today{};
        GetLocalTime(&today);
        wchar_t text[64]{};
        if (when->wYear == today.wYear && when->wMonth == today.wMonth && when->wDay == today.wDay) swprintf_s(text, L"hoje às %02u:%02u", when->wHour, when->wMinute);
        else swprintf_s(text, L"em %02u/%02u às %02u:%02u", when->wDay, when->wMonth, when->wHour, when->wMinute);
        facts.when = text;
    }
    return facts;
}

// A escolha de pasta do Windows. Vazio se a pessoa desistiu.
std::optional<std::filesystem::path> pick_folder(HWND owner) {
    const auto started = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::optional<std::filesystem::path> chosen;
    {
        ComPtr<IFileOpenDialog> dialog;
        ComPtr<IShellItem> item;
        FILEOPENDIALOGOPTIONS options = 0;
        PWSTR path = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && SUCCEEDED(dialog->GetOptions(&options)) &&
            // Não entra nos arquivos recentes do Windows.
            SUCCEEDED(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT)) &&
            SUCCEEDED(dialog->SetTitle(L"Escolher a pasta")) && SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item)) &&
            SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            chosen = path;
            CoTaskMemFree(path);
        }
    }
    if (SUCCEEDED(started)) CoUninitialize();
    return chosen;
}

// Um arquivo para abrir, ou onde salvar um com este nome. Começa em Documentos. Vazio se a pessoa desistiu.
std::optional<std::filesystem::path> pick_file(HWND owner, const std::wstring& name, const std::filesystem::path& start) {
    const auto started = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::optional<std::filesystem::path> chosen;
    {
        const bool saving = !name.empty(), text = name.ends_with(L".txt");
        ComPtr<IFileDialog> dialog;
        ComPtr<IShellItem> item, home;
        FILEOPENDIALOGOPTIONS options = 0;
        PWSTR path = nullptr;
        const COMDLG_FILTERSPEC kinds[]{text ? COMDLG_FILTERSPEC{L"Texto", L"*.txt"} : COMDLG_FILTERSPEC{L"Arquivo do Enuncy", L"*.json"}};
        if (SUCCEEDED(CoCreateInstance(saving ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && SUCCEEDED(dialog->GetOptions(&options)) &&
            // Não entra nos arquivos recentes do Windows.
            SUCCEEDED(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT | (saving ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST))) &&
            SUCCEEDED(dialog->SetFileTypes(1, kinds)) && SUCCEEDED(dialog->SetDefaultExtension(text ? L"txt" : L"json")) && SUCCEEDED(dialog->SetTitle(saving ? L"Salvar arquivo" : L"Escolher arquivo"))) {
            if (saving) dialog->SetFileName(name.c_str());
            if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&home)))) dialog->SetDefaultFolder(home.Get());
            if (ComPtr<IShellItem> given; !start.empty() && SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&given)))) dialog->SetFolder(given.Get());
            if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                chosen = path;
                CoTaskMemFree(path);
            }
        }
    }
    if (SUCCEEDED(started)) CoUninitialize();
    return chosen;
}
// "Documentos\enuncy-26-12.json", com o nome da pasta como o Windows mostra.
std::wstring short_path(const std::filesystem::path& path) {
    SHFILEINFOW info{};
    const auto folder = path.parent_path();
    const bool known = SHGetFileInfoW(folder.c_str(), 0, &info, sizeof(info), SHGFI_DISPLAYNAME) && *info.szDisplayName;
    return (known ? std::wstring(info.szDisplayName) : folder.filename().wstring()) + L"\\" + path.filename().wstring();
}

// A barra de tarefas e as partes do Windows que passam pela frente antes do menu. Nenhuma delas recebe texto.
bool passing(HWND window) {
    wchar_t name[64]{};
    GetClassNameW(window, name, 64);
    for (const auto* known : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"NotifyIconOverflowWindow", L"TopLevelWindowForOverflowXamlIsland",
             L"XamlExplorerHostIslandWindow", L"Windows.UI.Core.CoreWindow", L"#32768"})
        if (!wcscmp(name, known)) return true;
    return false;
}

// "Ctrl+Mouse4" como nos outros textos do programa.
std::wstring spaced(std::wstring_view key) {
    std::wstring made;
    for (const auto c : key) c == L'+' && !made.empty() && made.back() != L' ' ? made += L" + " : made += c;
    return made;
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

// A fonte em uso. A thread da captura lê, e a escolha da pessoa troca para a próxima abertura.
struct Line {
    std::mutex mutex;
    SourceFactory factory;
    void set(SourceFactory next) {
        std::lock_guard lock(mutex);
        factory = std::move(next);
    }
    SourceFactory get() {
        std::lock_guard lock(mutex);
        return factory;
    }
};
// Pergunta os microfones ao Windows em outra thread, uma vez por vez. Ele pode demorar, e a janela não espera.
struct Lister {
    std::mutex mutex;
    bool busy = false, again = false;
    std::string chosen;
    Microphones found;
};

// A mesma ideia para a memória do computador.
struct Scale {
    std::mutex mutex;
    bool busy = false;
    Burden found;
};

struct Host {
    Shell shell;
    UINT taskbar;
    NOTIFYICONDATAW icon{};
    Preferences* preferences = nullptr;
    Settings settings{};
    // Uma gravação por vez, fora da thread da janela. O que mudar durante ela vai na próxima.
    std::future<bool> pending{};
    unsigned saves = 0;
    bool queued = false;
    // O arquivo não foi entendido ao abrir. Fica como está, e o que mudar vale até fechar.
    bool unread = false;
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
    // Nasce e some com cada abertura. Usa o desenho de editor, então sai antes dele.
    std::unique_ptr<PanelWindow> panel{};
    std::unique_ptr<WelcomeWindow> welcome{};
    // O pedido de quem abriu o programa de novo.
    UINT show = 0;
    // O menu aberto, só no modo local.
    std::unique_ptr<TrayMenu> popup{};
    // A última janela de outro programa que esteve em uso. O menu da bandeja e os painéis passam na frente dela.
    HWND last{};
    // O ícone que está na bandeja, e a barra em que ele foi desenhado.
    struct Badge { TrayIcon icon; int size; bool dark; bool operator==(const Badge&) const = default; };
    std::optional<Badge> badge{};
    HICON drawn{};
    int bar_size = 16;
    bool bar_dark = true;
    // Escolher uma pasta abre uma janela do Windows, uma de cada vez.
    bool picking = false;
    // A próxima gravação veio de um controle dos painéis, que confirma quando ela termina.
    bool telling = false;
    // A aparência ou a escolha de um programa não foi guardada. failed é só de settings.json.
    bool unkept = false, unlisted = false;
    // O Windows recusou mudar o início junto com ele. Volta em outra tentativa.
    std::optional<bool> startup_wanted{};
    // A pessoa parou a conferência do revisor. Ela não recomeça sozinha.
    bool halted = false;
    // O que a pessoa pediu nos painéis e ainda não acabou. O som do fim é só para o que ela pediu.
    bool asked_engine = false, asked_reviewer = false, asked_models = false;
    void done_waiting() {
        const auto over = [&](bool& asked, const std::shared_ptr<FolderCheck>& folder) {
            if (!asked || !folder || folder->state() == FolderState::waiting || folder->state() == FolderState::checking) return;
            asked = false;
            if (folder->state() == FolderState::cancelled) return;
            click(folder->state() == FolderState::ready ? Cue::finished : Cue::attention);
        };
        over(asked_engine, shell.engine);
        over(asked_reviewer, shell.reviewer);
        if (asked_models && input.loaded()) asked_models = false, click(Cue::finished);
    }
    // A última revisão não coube na memória.
    bool cramped = false;
    std::shared_ptr<Line> line = std::make_shared<Line>();
    std::shared_ptr<Lister> lister = std::make_shared<Lister>();
    std::optional<Microphones> heard{};
    LevelTest meter{shell.testing};
    std::shared_ptr<Scale> scale = std::make_shared<Scale>();
    Burden burden{};
    CuePlayer speaker{shell.sound};
    CueWatch watch{};
    // Falta carregar a fala que o perfil pede ao abrir o programa.
    bool warming = false;
    CaptureError trouble = CaptureError::none;
    bool testing = false;
    // Qual tecla a pessoa está trocando, e por que a última não serviu.
    int capturing = -1;
    std::wstring refused{};
    // As teclas mudaram com um ditado aberto, e valem no próximo.
    bool rebinding = false;
    // As teclas de antes de restaurar as padrão, para desfazer.
    struct Kept { std::array<std::string, 4> keys; Starting starting; };
    std::optional<Kept> restored{};
    int spares = 0;
    Composer composer{};
    LookFile look{};
    Profiles profiles{};
    PhraseFile phrases{};
    WordFile words{};
    // Trocas feitas desde a última gravação do dicionário. Vão para o disco sem ditado aberto, uma tentativa por ditado.
    bool counting = false;
    // A ação que ganha uma frase nos painéis, e por que a que a pessoa escreveu não serviu.
    int adding = -1;
    std::wstring misfit{};
    // Desfaz a última frase ou o último destino que saiu.
    std::function<void()> back{};
    // Se cada programa era um terminal na última vez em que foi conferido.
    std::vector<std::pair<std::wstring, bool>> grids{};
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
    // O que a pessoa mandou guardar no disco. Só existe com a janela do editor.
    std::unique_ptr<Keeper> keeper{};
    // Quem escreve no destino. Usa destinations e editor, então sai antes deles.
    std::unique_ptr<Insertion> insertion{};

    bool local() const { return shell.mode == Mode::local; }
    // O que falta no computador e não muda com o programa aberto. A falta de memória só é dita ao abrir e ao falar, porque passa.
    std::optional<Card> unfit() const {
        const auto lack = input.lack();
        return lack && lasting(*lack) ? explain(*lack) : std::nullopt;
    }
    // O modelo em uso, ou por que ele não serve agora.
    std::wstring engine_name() const {
        if (unfit()) return L"computador sem suporte ao motor";
        if (!shell.engine || shell.engine->state() == FolderState::ready) return shell.speech.model;
        switch (shell.engine->state()) {
        case FolderState::waiting: case FolderState::checking: return L"conferindo o motor " + std::to_wstring(shell.engine->percent()) + L"%";
        case FolderState::cancelled: return L"conferência interrompida";
        case FolderState::none: return L"sem motor de fala";
        default: return L"motor de fala recusado";
        }
    }
    std::wstring title() const { return L"Enuncy LOCAL | " + engine_name() + L" | nada é enviado"; }

    // Guarda settings sem parar a janela. Um arquivo que não foi entendido não é tocado.
    void persist() {
        if (!preferences || unread) return;
        if (pending.valid()) {
            queued = true;
            return;
        }
        queued = false;
        try {
            pending = std::async(std::launch::async, [store = preferences, next = settings, window = icon.hWnd, number = ++saves] {
                const bool kept = store->save(next);
                PostMessageW(window, stored, number, 0);
                return kept;
            });
            failed = false;
        } catch (const std::system_error&) {
            failed = true;
        }
    }
    void saved() {
        failed = !pending.get();
        if (queued) return persist();
        // Recusado o registro do início com Windows, vale o que está lá.
        startup_wanted.reset();
        if (failed && settings.startup != preferences->current().startup) startup_wanted = settings.startup;
        settings.startup = preferences->current().startup;
        if (std::exchange(telling, false) && !failed && panel) panel->saved();
        push();
    }

    // A estrela suspende e religa o modo escolhido nos painéis. Em Direto, ela não tem o que ligar.
    Reviewing reviewing() const { return editor && editor->look().review ? settings.review : Reviewing::direct; }
    // O modo e a estrela mudam juntos, venha de onde vier. Escolher um modo sempre o liga.
    void choose_mode(Reviewing mode) {
        const bool on = mode != Reviewing::direct, fresh = settings.review != mode;
        if (editor->look().review != on) {
            editor->review(on);
            remember(editor->look());
        }
        settings.review = mode;
        halted = false;
        if (fresh) persist();
        else if (panel && !unkept) panel->saved();
        apply_review();
        update_worker();
    }
    // Vale para a próxima fala. Sem o modelo, a revisão em curso para e o auxiliar sai.
    void apply_review() {
        const auto mode = reviewing();
        input.use_rules(mode != Reviewing::direct);
        const bool wanted = shell.speech.review.present && (shell.insist || mode == Reviewing::model);
        if (shell.reviewer) wanted ? static_cast<void>(shell.reviewer->ready()) : shell.reviewer->cancel();
        if (wanted != std::exchange(modeling, wanted)) input.use_review(wanted);
    }
    bool modeling = false;

    // Uma conferência aceita fica guardada, para a próxima abertura olhar só tamanhos e datas, se a pasta é protegida.
    void adopt() {
        bool fresh = false;
        for (const auto& [folder, kept] : {std::pair{shell.engine.get(), &settings.engine}, std::pair{shell.reviewer.get(), &settings.reviewer}}) {
            if (!folder || folder->state() != FolderState::ready || folder->seal() == kept->seal) continue;
            kept->seal = folder->seal();
            fresh = true;
        }
        // Lida de novo a pedido, a pasta não era a esperada, mesmo com as datas de antes. O que valia não vale mais.
        for (const auto& [folder, kept] : {std::pair{shell.engine.get(), &settings.engine}, std::pair{shell.reviewer.get(), &settings.reviewer}}) {
            if (!folder || folder->state() != FolderState::refused || !folder->seal().empty() || kept->seal.empty()) continue;
            kept->seal.clear();
            fresh = true;
        }
        if (fresh) persist();
        // Trocada antes de a conferência anterior parar.
        if (shell.engine && shell.engine->state() == FolderState::waiting) shell.engine->ready();
        if (modeling && shell.reviewer && (shell.reviewer->state() == FolderState::waiting || (shell.reviewer->state() == FolderState::cancelled && !halted))) shell.reviewer->ready();
        announce();
        update_worker();
    }
    // Um aviso do Windows, uma vez, se o computador não serve. Verdadeiro enquanto isso vale mais do que o estado da pasta:
    // não adianta mandar buscar um motor que não vai funcionar.
    bool measured = false;
    bool fitness() {
        const auto lack = input.lack();
        // Ainda não se sabe. O aviso chega quando a conferência terminar.
        if (!lack) return true;
        // Sem uma pasta aceita, é ela que falta primeiro. A memória pode voltar até lá.
        const auto state = shell.engine ? shell.engine->state() : FolderState::ready;
        const bool later = !lasting(*lack) && (state == FolderState::none || state == FolderState::foreign || state == FolderState::refused);
        if (!std::exchange(measured, true) && !later) if (const auto why = explain(*lack); why && !input.situation().active && !(panel && panel->window()))
            balloon(why->title, why->body + (lasting(*lack) ? L" O microfone não abre." : L" Até lá, o microfone não abre."));
        if (lasting(*lack)) badging();
        return lasting(*lack);
    }
    // O ícone diz como está o motor. Sem ele, um aviso do Windows aparece uma vez, porque não há janela aberta.
    void announce() {
        if (!local() || fitness()) return;
        if (!shell.engine) return;
        const auto state = shell.engine->state();
        const bool lacking = state == FolderState::none || state == FolderState::foreign || state == FolderState::refused;
        // Com um ditado aberto, o motivo já está na janela.
        badging();
        // Com os painéis abertos, também.
        if (std::exchange(warned, state) != state && lacking && !input.situation().active && !(panel && panel->window())) {
            const auto why = lack();
            balloon(why.title, why.body + L" O microfone não abre.");
        }
    }
    void balloon(const std::wstring& title, const std::wstring& body) {
        icon.uFlags |= NIF_INFO;
        icon.dwInfoFlags = NIIF_WARNING | NIIF_RESPECT_QUIET_TIME;
        wcsncpy_s(icon.szInfoTitle, title.c_str(), _TRUNCATE);
        wcsncpy_s(icon.szInfo, body.c_str(), _TRUNCATE);
        shell.notify(NIM_MODIFY, &icon);
        icon.uFlags &= ~NIF_INFO;
    }

    TrayFacts tray_facts() {
        TrayFacts facts;
        const auto now = input.situation();
        const auto* capture = input.capture();
        facts.active = now.active;
        facts.recording = input.draft().phase == Phase::dictating && capture && capture->active();
        if (facts.recording) {
            const auto seconds = capture->view().samples / sample_rate;
            wchar_t clock[32]{};
            swprintf_s(clock, L"%llu:%02llu", seconds / 60, seconds % 60);
            facts.clock = clock;
            facts.place = place_of(aim(input.draft().serial));
        }
        facts.suspended = settings.suspended;
        facts.enabled = input.enabled();
        if (auto why = unfit()) facts.engine = std::move(why);
        else if (shell.engine && shell.engine->state() != FolderState::ready) {
            facts.engine = shorten(*shell.engine);
            facts.checking = shell.engine->state() == FolderState::waiting || shell.engine->state() == FolderState::checking;
        }
        facts.recoverable = input.recoverable();
        facts.stuck = input.retained() || input.omitted();
        facts.conflicted = now.conflict;
        facts.drafts = now.active ? 0 : input.drafts().size();
        facts.closed = input.closed() != 0;
        facts.undoable = input.undoable();
        if (learned) facts.learned = learned->pairs.size() > 1 ? std::to_wstring(learned->pairs.size()) + L" palavras" : learned->pairs.front().fixed;
        if (doubted) facts.asked = swap_name(doubted->pairs.front());
        if (stopped) facts.paused = stopped->pairs.front().said;
        facts.loaded = input.loaded();
        facts.loadable = input.loadable();
        facts.review = reviewing();
        facts.key = spaced(input.key(Action::start));
        facts.failed = failed || unkept || unlisted;
        facts.unread = unread;
        return facts;
    }
    // A barra de tarefas mudou de cor, de tamanho ou de monitor.
    void measure_bar() {
        bar_dark = dark_taskbar();
        const auto bar = FindWindowW(L"Shell_TrayWnd", nullptr);
        const UINT dpi = bar ? GetDpiForWindow(bar) : GetDpiForSystem();
        bar_size = GetSystemMetricsForDpi(SM_CXSMICON, dpi ? dpi : 96);
    }
    // O ícone e o texto dele dizem o estado. Só fala com o Windows quando algo mudou.
    void badging() {
        if (!local() || closing || !editor) return;
        const auto made = compose_tray(tray_facts());
        const Badge next{made.icon, bar_size, bar_dark};
        const bool renamed = made.tip != icon.szTip;
        if (badge == next && !renamed) return;
        HICON fresh{};
        if (badge != next) fresh = make_tray_icon(editor->kit(), next.icon, next.size, next.dark);
        if (fresh) {
            icon.hIcon = fresh;
            badge = next;
        }
        wcsncpy_s(icon.szTip, made.tip.c_str(), _TRUNCATE);
        shell.notify(NIM_MODIFY, &icon);
        if (fresh) if (const auto old = std::exchange(drawn, fresh)) DestroyIcon(old);
    }
    std::optional<FolderState> warned{};
    Card lack() const {
        if (unread && shell.engine->state() == FolderState::none)
            return {L"Preferências não entendidas", L"O arquivo settings.json ficou como estava. Veja em Painéis, no ícone da bandeja."};
        return explain(*shell.engine);
    }
    Aim aim(Id serial) const {
        const auto* at = destinations ? destinations->find(serial) : nullptr;
        if (!at) return {};
        const auto kept = profiles.action(at->program, at->site.name);
        return {at->name, at->checked, !at->field.empty(), at->barrier, at->terminal, longest_paste(at->program), at->program,
            held && held->serial == serial ? held->wanted : kept, kept, profiles.lasting(), at->site, at->dozing};
    }

    // Se o texto de um ditado pode ir para o disco.
    Sight sight(Id serial) const {
        const auto* at = destinations ? destinations->find(serial) : nullptr;
        // Voltou do disco, e ainda não vale para janela nenhuma.
        if (!at) return {std::ranges::any_of(input.drafts(), [&](const DraftView& d) { return d.serial == serial && !d.destination; })};
        return {at->plain || at->away, at->secret || at->barrier == Barrier::secret, at->name.empty() ? at->program : at->name};
    }
    void stow() {
        if (keeper) keeper->follow(input, [this](Id serial) { return sight(serial); }, GetTickCount64());
    }
    // Os rascunhos vão para o disco antes de saírem da memória. Uma vez só.
    void put_away(bool asked) {
        let_go();
        words.settle();
        if (std::exchange(keeping, false) && keeper) keeper->leave(input, [this](Id serial) { return sight(serial); }, asked);
    }
    bool keeping = true;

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
        auto scene = opening_scene();
        scene.keys = {input.key(Action::pause), input.key(Action::confirm), input.key(Action::cancel)};
        return describe() && editor->show(scene);
    }
    // As janelas do Enuncy, e as que elas abrem.
    bool mine(HWND window) const {
        if (!window) return false;
        if (window == icon.hWnd || (editor && window == editor->window())) return true;
        if (welcome && window == welcome->window()) return true;
        return panel && panel->window() && (window == panel->window() || GetAncestor(window, GA_ROOTOWNER) == panel->window());
    }
    // Uma janela de outro programa passou para a frente.
    void noticed_front(HWND window) { if (window && !mine(window) && !passing(window)) last = window; }
    // A janela em que a pessoa estava antes de o menu ou os painéis passarem na frente.
    HWND before() const {
        const auto front = shell.foreground();
        if (front && !mine(front) && !passing(front)) return front;
        return last && IsWindow(last) ? last : nullptr;
    }
    // O Enuncy na frente não é um destino. Vale o que o ditado memorizou.
    Id focus() const {
        const auto front = shell.foreground();
        if (!editor || !mine(front)) return reinterpret_cast<Id>(front);
        if (input.situation().active) return input.draft().destination;
        return reinterpret_cast<Id>(front == editor->window() ? editor->origin() : before());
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
        // Um rascunho que voltou do disco vale para a janela em que a pessoa estava ao abri-lo.
        if (active && !draft.destination && editor) if (const auto window = before()) input.move(reinterpret_cast<Id>(window));
        if (active) destinations->follow(draft.serial, reinterpret_cast<HWND>(draft.destination), fresh);
        std::vector<Id> alive{active ? draft.serial : 0, input.closed_serial()};
        for (const auto& kept : input.drafts()) alive.push_back(kept.serial);
        destinations->keep(alive);
        // Durante a entrega, só ela pergunta ao destino.
        destinations->poll(active && !input.delivering() ? draft.serial : 0, GetTickCount64());
        plan();
        if (insertion) insertion->tend(GetTickCount64());
    }
    void execute(Action action) { execute(action, focus()); }
    void execute(Action action, Id focused, bool key = false) {
        const auto dictating = [&] { return input.draft().phase == Phase::dictating; };
        // Só uma fonte aberta por vez. O teste de nível dá lugar ao ditado.
        if (action == Action::start || action == Action::pause) {
            hush();
            speaker.hush();
        }
        // Um rascunho ainda vazio vale para o campo em que a pessoa começar a falar.
        const bool blank = !dictating() && (action == Action::start || input.pristine());
        // A confirmação pode criar o pedido na mesma hora.
        if (action == Action::confirm && destinations) plan();
        if (key) input.press(action, focused, GetTickCount64());
        else input.execute(action, focused, GetTickCount64());
        if (blank && dictating()) follow(true);
    }

    // Fecha o teste de nível, se houver um.
    void hush() {
        if (!testing) return;
        testing = false;
        trouble = CaptureError::none;
        meter.stop();
        KillTimer(icon.hWnd, level_timer);
        push();
    }
    void test_level() {
        const auto facts = audio_facts();
        if (testing || facts.missing() || input.situation().active || input.busy() || !shell.source) return;
        trouble = CaptureError::none;
        speaker.hush();
        if (praised && editor) editor->answered(praised->id);
        testing = true;
        meter.start(line->get());
        SetTimer(icon.hWnd, level_timer, 30, nullptr);
    }
    void read_level() {
        if (!testing) return;
        const auto now = meter.view();
        if (!now.running) {
            hush();
            trouble = now.error;
            if (trouble == CaptureError::missing || trouble == CaptureError::lost) list_microphones();
        } else if (panel) panel->level(now.peak > 0 ? std::clamp(1.f + 20.f * std::log10(now.peak) / 48.f, 0.f, 1.f) : 0.f);
        push();
    }
    // Só enquanto a página está à vista. Nenhum microfone abre por causa disto.
    bool listening() const { return panel && panel->window() && panel->page() == PanelPage::audio; }
    void list_microphones() {
        if (!shell.microphones) return;
        std::lock_guard lock(lister->mutex);
        lister->chosen = settings.microphone;
        if (lister->busy) { lister->again = true; return; }
        lister->busy = true;
        try {
            std::thread([state = lister, ask = shell.microphones, window = icon.hWnd] {
                for (bool more = true; more;) {
                    std::string chosen;
                    { std::lock_guard lock(state->mutex); chosen = state->chosen; state->again = false; }
                    Microphones found;
                    try { found = ask(chosen); }
                    catch (...) {}
                    std::lock_guard lock(state->mutex);
                    state->found = std::move(found);
                    more = state->again;
                    if (!more) state->busy = false;
                }
                PostMessageW(window, listed, 0, 0);
            }).detach();
        } catch (const std::system_error&) { lister->busy = false; }
    }
    // Vale da próxima abertura em diante. Uma gravação em curso continua no microfone dela.
    void use_microphone(const std::string& chosen) {
        if (unread || !shell.sources) return;
        hush();
        trouble = CaptureError::none;
        if (settings.microphone != chosen) {
            settings.microphone = chosen;
            line->set(shell.sources(chosen));
            telling = true;
            persist();
            list_microphones();
        }
        push();
    }
    // As teclas novas valem agora, ou quando o ditado aberto terminar.
    void rebind() {
        rebinding = input.situation().active;
        if (!rebinding) configure(settings);
    }
    void stop_capturing() {
        capturing = -1;
        refused.clear();
        stop_adding();
        push();
    }
    // A combinação que a pessoa apertou para uma das teclas.
    void take_key(const Chord& chord) {
        if (capturing < 0 || unread) return;
        const auto which = static_cast<std::size_t>(capturing);
        const auto name = write_chord(chord);
        if (settings.shortcuts[which] == name) return stop_capturing();
        auto why = objection(chord, which, settings.shortcuts, settings.starting);
        // O Windows só diz que está ocupada para quem tenta registrar.
        if (why.empty() && !chord.mouse() && !input.owns(chord)) {
            if (shell.bind(icon.hWnd, probe_id, MOD_NOREPEAT | chord.mods, chord.key)) shell.release(icon.hWnd, probe_id);
            else why = L"Outro programa já usa " + show_chord(chord) + L". A tecla de antes continua valendo.";
        }
        if (!why.empty()) {
            refused = std::move(why);
            return push();
        }
        settings.shortcuts[which] = name;
        capturing = -1;
        refused.clear();
        telling = true;
        persist();
        rebind();
        update_worker();
    }
    void set_keys(const Kept& next) {
        capturing = -1;
        refused.clear();
        if (settings.shortcuts != next.keys || settings.starting != next.starting) {
            settings.shortcuts = next.keys;
            settings.starting = next.starting;
            telling = true;
            persist();
        }
        rebind();
    }
    // A tecla presa subiu, ou não dá mais para saber dela.
    void watch_hold() {
        const auto* chord = input.held();
        if (!chord) return;
        const bool up = !chord->mouse() && shell.hands.key(static_cast<int>(chord->key)) >= 0;
        if (up || !shell.reachable()) input.let_go(GetTickCount64());
    }

    // Um microfone está ou pode estar aberto. Nenhum som toca, para não entrar na gravação.
    bool open_microphone() const { return testing || (input.capture() && input.capture()->engaged()); }
    bool wants(Cue cue) const { return editor && editor->look().sounds && editor->look().groups[static_cast<std::size_t>(group_of(cue))]; }
    void sound(Cue cue) { if (shell.sound) speaker.play(cue); }
    // Um acontecimento dos painéis. Com o microfone aberto, fica em silêncio.
    void click(Cue cue) { if (!closing && wants(cue) && !open_microphone()) sound(cue); }
    // Os sons do ditado e da janela saem do que ela mostra, um por acontecimento, e só se a pessoa ligou.
    void cues() {
        const auto* capture = input.capture();
        if (!editor || !capture) return;
        const auto now = input.situation();
        const auto& view = capture->view();
        CueMoment moment{.run = capture->runs(), .heard = view.state == CaptureState::recording && view.latency.has_value(), .open = open_microphone(), .undone = input.undone(), .reviewed = input.reviewed(), .active = now.active, .compact = editor->little(), .alone = editor->alone(), .leaving = input.confirming()};
        moment.draft = input.draft().serial;
        if (const auto& done = input.conclusion()) {
            moment.ended = done->closed;
            moment.fine = outcome_note(*done, aim(done->serial), {}).fine;
        }
        if (now.active) moment.trouble = static_cast<std::uint64_t>(now.capture) | static_cast<std::uint64_t>(now.failure) << 8 | static_cast<std::uint64_t>(now.refused) << 16 |
            static_cast<std::uint64_t>(now.unsure) << 24 | static_cast<std::uint64_t>(now.silent) << 25 | static_cast<std::uint64_t>(now.limited && !input.confirming()) << 26;
        moment.soon = editor->ending();
        if (const auto cue = watch.next(moment, [this](Cue one) { return wants(one); })) sound(*cue);
    }
    // O modelo da primeira fala, se o perfil pede. Sem memória ou sem motor conferido, a fala carrega como sempre.
    void warm() {
        if (warming && local() && !sleeping && (!shell.engine || shell.engine->state() == FolderState::ready) && input.warm()) warming = false;
    }

    void update_worker() {
        if (rebinding && !input.situation().active && !input.delivering()) {
            rebinding = false;
            input.enable(icon.hWnd, settings);
            if (sleeping) input.suspend();
        }
        // Vale para o próximo ditado, não para o que está aberto.
        if (!input.situation().active) input.require_pause(settings.require_pause);
        warm();
        const bool monitor = input.maintain(GetTickCount64());
        if (input.take_load_failure()) {
            balloon(L"Não deu para carregar os modelos", L"Pode faltar memória na placa de vídeo. O próximo ditado tenta de novo.");
            if (std::exchange(asked_models, false)) click(Cue::attention);
        }
        done_waiting();
        if (const auto waived = input.situation().waived; waived == Failure::memory || waived == Failure::resources) cramped = true;
        else if (input.reviewing()) cramped = false;
        follow();
        // Primeiro o dicionário: a nota dele vem antes, e o termo novo já conta para os cem.
        const bool learning = attend();
        stow();
        praise();
        if (shell.engine && warned && warned != shell.engine->state()) announce();
        const bool soon = input.busy() || (destinations && destinations->busy()) || (insertion && insertion->lending()) || input.held();
        // Com um ditado aberto, o destino continua sendo conferido.
        const bool later = monitor || (destinations && input.situation().active) || (keeper && keeper->pending());
        const bool waiting = later || learning;
        if (!soon && !waiting) KillTimer(icon.hWnd, 1);
        else if (!SetTimer(icon.hWnd, 1, soon ? 20 : 500, nullptr)) close(1);
        if (!display() && shell.source) input.interrupt(CaptureError::indicator);
        if (muted && editor && input.situation().active && IsWindowVisible(editor->window())) editor->tell(std::exchange(muted, nullptr));
        cues();
        badging();
        recall_grid();
        if (counting && !input.situation().active && !input.busy()) {
            counting = false;
            words.settle();
            follow_words();
        }
        push();
        regret();
    }

    bool allowed(Action action) {
        // Não abre o microfone sem indicador. Pausar e cancelar continuam disponíveis.
        const auto* capture = input.capture();
        const bool opens = action == Action::start || action == Action::pause;
        return !capture || capture->active() || !opens || reveal();
    }

    void remember(const Look& next) { unkept = !look.save(next); }

    // ---------- painéis ----------

    PanelFacts panel_facts() {
        PanelFacts facts;
        facts.startup = settings.startup;
        facts.suspended = settings.suspended;
        facts.preview = settings.preview;
        facts.require_pause = settings.require_pause;
        facts.review = settings.review;
        facts.resting = settings.review != Reviewing::direct && !editor->look().review;
        facts.engine = describe_folder(shell.engine.get(), shell.engine_given);
        facts.reviewer = describe_folder(shell.reviewer.get(), shell.reviewer_given);
        facts.unfit = unfit();
        facts.reviewing = input.reviewing();
        facts.cramped = cramped;
        facts.visible = input.situation().active || input.enabled();
        facts.locked = unread;
        facts.failed = failed || unkept || !phrases.lasting() || !words.lasting() || (profiles.readable() && !profiles.lasting());
        facts.dictating = input.situation().active;
        facts.audio = audio_facts();
        facts.look = {!look.writable(), editor->look(), open_microphone()};
        facts.power = {settings.power, settings.preload, settings.keep_reviewer, settings.idle_seconds, input.loaded(), input.loadable() && (!shell.engine || shell.engine->state() == FolderState::ready), burden};
        facts.voice.locked = !phrases.current();
        facts.voice.on = input.commands().value_or(false);
        if (phrases.current()) facts.voice.phrases = phrases.current()->written();
        facts.voice.adding = adding;
        facts.voice.refused = misfit;
        facts.words = {!words.current(), words.current(), known_programs(), settings.learning, today()};
        facts.privacy.terms = words.current() ? words.current()->list().size() : 0;
        facts.places.locked = !profiles.readable();
        const Settings& kept = settings;
        facts.privacy.on = {kept.history, kept.drafts, kept.recovery, kept.learning, kept.statistics};
        facts.privacy.asking = asking;
        facts.privacy.days = facts.history.days = kept.history_days;
        facts.privacy.weeks = kept.statistics_days;
        facts.history.on = kept.history;
        facts.history.today = facts.figures.today = today();
        facts.figures.on = kept.statistics;
        facts.figures.telling = kept.prizes;
        if (keeper) {
            const auto& shelf = keeper->shelf();
            facts.history.list = seen_history(shelf.history);
            facts.privacy.stock = shelf.stock;
            // Os termos aprendidos ficam no dicionário, e a contagem, no arquivo dela.
            auto& taught = facts.privacy.stock[static_cast<std::size_t>(Keep::learning)];
            taught.items = lore().items;
            taught.bytes += lore().bytes;
            facts.privacy.sizes = shelf.sizes;
            facts.privacy.busy = shelf.busy;
            facts.privacy.failed = shelf.failed;
            facts.privacy.unsaved = facts.figures.unsaved = shelf.unsaved;
            facts.figures.numbers = seen_figures();
            const auto& stock = shelf.stock[static_cast<std::size_t>(Keep::statistics)];
            // A lista do histórico só existe depois de o disco responder.
            facts.figures.known = shelf.history != nullptr;
            facts.figures.stored = stock.bytes > 0;
            facts.figures.shut = stock.shut > 0;
        }
        facts.transfer = transfer_facts();
        if (profiles.readable()) for (const auto& one : profiles.places()) facts.places.list.push_back({one.name, one.site, one.wish, unsendable_there(one.name, one.site)});
        return facts;
    }
    // Os números que a página mostra, copiados só quando mudam.
    std::shared_ptr<const Figures> shown_figures;
    std::shared_ptr<const Figures> seen_figures() {
        const auto* now = keeper->figures();
        if (!now) shown_figures.reset();
        else if (!shown_figures || *shown_figures != *now) shown_figures = std::make_shared<const Figures>(*now);
        return shown_figures;
    }
    // Onde um termo pode valer: os programas dos destinos, os dos outros termos e os que já receberam um ditado.
    std::vector<std::wstring> known_programs() const {
        const auto before = [](const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN; };
        std::set<std::wstring, decltype(before)> names(before);
        if (profiles.readable()) for (const auto& one : profiles.places()) if (!one.site) names.insert(one.name);
        for (const auto& one : grids) names.insert(one.first);
        if (words.current()) for (const auto& one : words.current()->list()) if (!one.program.empty()) names.insert(one.program);
        return {names.begin(), names.end()};
    }
    // O mesmo motivo que a janela do ditado dá, com o que já se sabe do lugar.
    std::wstring unsendable_there(const std::wstring& name, bool site) const {
        if (site) return {};
        Aim at;
        at.program = name;
        const auto seen = std::ranges::find_if(grids, [&](const auto& one) { return !_wcsicmp(one.first.c_str(), name.c_str()); });
        at.terminal = seen != grids.end() && seen->second;
        const auto* why = unsendable(at);
        return why ? why : L"";
    }
    void recall_grid() {
        if (!input.situation().active) return;
        const auto at = aim(input.draft().serial);
        if (!at.checked || at.program.empty()) return;
        const auto seen = std::ranges::find_if(grids, [&](const auto& one) { return !_wcsicmp(one.first.c_str(), at.program.c_str()); });
        if (seen == grids.end()) grids.push_back({at.program, at.terminal});
        else seen->second = at.terminal;
    }
    Moment moment() const { return shell.vault.clock ? shell.vault.clock() : local_moment(); }
    int today() const { return moment().day; }
    // Uma chave do que fica no disco. Desligar com algo guardado pergunta o que fazer com ele.
    void switch_keep(Keep kind) {
        constexpr bool Settings::* fields[]{&Settings::history, &Settings::drafts, &Settings::recovery, &Settings::learning, &Settings::statistics};
        const auto i = static_cast<std::size_t>(kind);
        const bool on = !(settings.*fields[i]);
        change(fields[i], on);
        if (keeper) keeper->apply(settings, input);
        asking[i] = !on;
        if (kind == Keep::learning && !on) forget_lessons();
        if (keeper) keeper->look();
    }
    void use_term(int days) {
        change(&Settings::history_days, days);
        if (keeper) {
            keeper->apply(settings, input);
            keeper->expire();
        }
        update_worker();
    }
    // Um prazo menor pode apagar o que já existe, então pergunta antes.
    void choose_term(int days) {
        if (unread || days == settings.history_days || std::ranges::find(history_terms, days) == std::end(history_terms)) return;
        const auto out = keeper ? keeper->beyond(days) : 0;
        if (!out) return use_term(days);
        shorter = days;
        panel->confirm({L"Guardar só os últimos " + std::to_wstring(days) + L" dias?", {{std::to_wstring(out) + (out == 1 ? L" ditado mais antigo sai agora." : L" ditados mais antigos saem agora.") + L" Não há como desfazer."}}, L"Apagar e mudar", PanelAct::shorten});
    }
    // O prazo do resumo de cada semana. O total e os recordes não mudam, então não pergunta.
    void choose_weeks(int days) {
        if (unread || days == settings.statistics_days || std::ranges::find(statistics_terms, days) == std::end(statistics_terms)) return;
        change(&Settings::statistics_days, days);
        // De volta a “Até eu apagar”, o aviso deixou de valer.
        if (panel) days ? panel->toast(L"Semanas com mais de um ano saem do desenho. O total não muda") : panel->untoast();
        if (keeper) {
            keeper->apply(settings, input);
            keeper->expire();
        }
        update_worker();
    }
    // Histórico e Privacidade. Falso se act é de outra página.
    bool choose_keep(PanelAct act) {
        const auto which = [&](PanelAct first) -> std::optional<Keep> {
            const int i = static_cast<int>(act) - static_cast<int>(first);
            return i >= 0 && i < static_cast<int>(keep_count) ? std::optional(static_cast<Keep>(i)) : std::nullopt;
        };
        if (act == PanelAct::history_on) { if (!settings.history) switch_keep(Keep::history); }
        else if (act == PanelAct::figures_on) { if (!settings.statistics) switch_keep(Keep::statistics); }
        else if (const auto kind = which(PanelAct::keep_history)) switch_keep(*kind);
        else if (which(PanelAct::folder_history)) respond(PanelAct::open_folder);
        else if (const auto wiped = which(PanelAct::wipe_history)) {
            asking[static_cast<std::size_t>(*wiped)] = false;
            if (*wiped == Keep::learning) wipe_learned();
            if (keeper) keeper->erase(*wiped);
        } else if (const auto left = which(PanelAct::leave_history)) asking[static_cast<std::size_t>(*left)] = false;
        else if (act == PanelAct::wipe_all) {
            asking = {};
            forget_lessons();
            if (keeper) keeper->erase_all();
            wipe_words();
        } else if (act == PanelAct::wipe_again || act == PanelAct::keep_again) { if (keeper) keeper->retry(); }
        else if (act == PanelAct::shorten) { if (const auto days = std::exchange(shorter, std::nullopt)) use_term(*days); }
        else return false;
        update_worker();
        return true;
    }
    // O que a pessoa apagou no Histórico sai da lista na hora, e do disco quando Desfazer deixa de valer.
    struct Withheld { History list; std::optional<int> day; };
    std::optional<Withheld> withheld;
    // Já pedidos ao disco, até a lista dele chegar sem eles.
    std::set<Id> leaving;
    bool quiet = false;
    // A lista que a página mostra, refeita só quando algo muda.
    std::shared_ptr<const History> whole_list, shown_list;
    std::set<Id> hidden_from;
    std::shared_ptr<const History> seen_history(const std::shared_ptr<const History>& all) {
        if (!all) return all;
        if (all != whole_list) std::erase_if(leaving, [&](Id id) { return std::ranges::find(*all, id, &Entry::id) == all->end(); });
        auto hidden = leaving;
        if (withheld) for (const auto& one : withheld->list) hidden.insert(one.id);
        if (all != whole_list || hidden != hidden_from || !shown_list) {
            whole_list = all;
            hidden_from = hidden;
            if (hidden.empty()) shown_list = all;
            else {
                auto rest = std::make_shared<History>();
                for (const auto& one : *all) if (!hidden.contains(one.id)) rest->push_back(one);
                shown_list = std::move(rest);
            }
        }
        return shown_list;
    }
    void let_go() {
        const auto gone = std::exchange(withheld, std::nullopt);
        if (!gone || !keeper) return;
        quiet = true;
        std::set<Id> ids;
        for (const auto& one : gone->list) ids.insert(one.id);
        leaving.insert(ids.begin(), ids.end());
        if (gone->day) keeper->drop_day(*gone->day, std::move(ids));
        else for (const auto& one : gone->list) keeper->drop(one);
    }
    void withhold(Withheld next, const wchar_t* said) {
        if (next.list.empty()) return;
        let_go();
        panel->untoast();
        withheld = std::move(next);
        update_worker();
        panel->toast(said, PanelAct::undo_wipe);
        click(Cue::erased);
    }
    void withhold_day(int day) {
        Withheld next{{}, day};
        if (shown_list) std::ranges::copy_if(*shown_list, std::back_inserter(next.list), [&](const Entry& e) { return e.day == day; });
        withhold(std::move(next), L"Dia apagado");
    }
    // Um ditado do histórico, a pedido da pessoa. Nada disto confirma, insere ou envia.
    void recall(const Entry& entry, PanelWindow::Past what) {
        if (!keeper || closing || menu_open) return;
        if (what == PanelWindow::Past::erase) withhold({{entry}, {}}, L"Ditado apagado");
        else if (what == PanelWindow::Past::copy) shell.hands.copy(panel->window(), entry.text) ? panel->saved(L"Copiado") : panel->toast(L"Não deu para copiar");
        else if (!input.enabled()) panel->toast(L"Retome os atalhos para reabrir");
        else if (const auto why = input.recall(entry.text); why != Refusal::none) {
            const auto* reason = explain(why);
            panel->toast(reason ? reason : L"Não deu para reabrir");
        } else {
            follow(true);
            update_worker();
            if (input.situation().active) editor->enter();
            editor->tell(L"Reaberto. Nada é enviado");
        }
        update_worker();
    }
    std::array<bool, keep_count> asking{};
    std::optional<int> shorter;
    void stop_adding() {
        adding = -1;
        misfit.clear();
    }
    // A pessoa pode ter mudado os arquivos com o programa aberto.
    void look_again() {
        const auto was = phrases.current();
        if (phrases.reload() && phrases.current() != was) follow_phrases();
        profiles.reload();
        words.reload();
        follow_words();
    }
    // Com os comandos ligados, a lista nova vale para o texto que ainda não chegou.
    void follow_phrases() { if (input.commands().value_or(false) && phrases.current()) input.use_commands(phrases.current()); }
    // Falso se o arquivo não se entende mais, ou se não havia o que mudar.
    bool change_phrases(const std::function<bool(Phrases&)>& edit) {
        const bool changed = phrases.change(edit);
        if (changed) {
            follow_phrases();
            if (phrases.lasting() && panel) panel->saved();
        } else if (!phrases.current() && panel) panel->tell(L"O arquivo de frases mudou e não foi entendido. Nada foi alterado nele");
        return changed;
    }
    void add_phrase(std::wstring typed) {
        if (adding < 0 || !phrases.current()) return;
        const auto say = static_cast<Say>(adding);
        const auto text = tidy(typed);
        // A mesma palavra não pode ser um comando e um termo.
        if (words.current() && words.current()->find(text)) {
            misfit = L"Esta palavra está no dicionário.";
            update_worker();
            if (panel) panel->tell(misfit);
            return;
        }
        auto flaw = Phrases::Flaw::none;
        std::optional<Say> owner;
        const bool added = change_phrases([&](Phrases& list) {
            owner = list.owner(text);
            return (flaw = list.add(text, say)) == Phrases::Flaw::none;
        });
        if (added) stop_adding();
        else switch (flaw) {
        case Phrases::Flaw::none: break;
        case Phrases::Flaw::empty: misfit = L"A frase está vazia."; break;
        case Phrases::Flaw::repeated: misfit = L"“" + text + L"” já é de " + (owner ? say_name(*owner) : L"outro comando") + L"."; break;
        case Phrases::Flaw::reserved: misfit = L"“Literalmente” pede para escrever a frase, então não pode começar um comando."; break;
        default: misfit = L"Só letras, números e espaços. A pontuação vem do motor de fala.";
        }
        update_worker();
        if (!added && !misfit.empty() && panel) panel->tell(misfit);
    }
    void remove_phrase(std::wstring text) {
        std::optional<std::size_t> at;
        std::optional<Say> say;
        if (change_phrases([&](Phrases& list) { say = list.owner(text); return (at = list.remove(text)).has_value(); })) {
            back = [this, text, say = *say, at = *at] { change_phrases([&](Phrases& list) { return list.add(text, say, at) == Phrases::Flaw::none; }); };
            panel->toast(L"“" + text + L"” removida", PanelAct::undo_change);
            click(Cue::erased);
        }
        update_worker();
    }
    void usual_phrases() {
        std::optional<Phrases> was;
        stop_adding();
        if (change_phrases([&](Phrases& list) {
                if (list == Phrases::standard()) return false;
                was = std::exchange(list, Phrases::standard());
                return true;
            })) {
            back = [this, was = *was] { change_phrases([&](Phrases& list) { list = was; return true; }); };
            panel->toast(L"Frases padrão de volta", PanelAct::undo_change);
        } else if (phrases.current()) panel->tell(L"As frases já são as padrão");
    }
    // O dicionário novo vale para o texto que ainda não chegou.
    void follow_words() {
        if (!editor || words.speller() == spelling) return;
        spelling = words.speller();
        input.use_words({spelling, [this](Id serial) { return aim(serial).program; }, [this](const std::vector<std::wstring>& done) {
            words.used(done);
            counting = true;
        }});
    }
    std::shared_ptr<const Speller> spelling{};
    // Falso se o arquivo não se entende mais, ou se não havia o que mudar.
    bool change_words(const std::function<bool(Words&)>& edit) {
        const bool changed = words.change(edit);
        follow_words();
        if (changed && words.lasting() && panel) panel->saved();
        if (!words.current() && panel) panel->tell(L"O arquivo do dicionário mudou e não foi entendido. Nada foi alterado nele");
        return changed;
    }
    // ---------- aprender com as correções ----------

    // Um aviso que ainda pode ser respondido. Só o último de cada tipo.
    struct Lesson {
        Id id = 0;
        std::vector<Pair> pairs{};
        // Quais viraram um termo novo, e não uma variante de outro.
        std::vector<bool> whole{};
    };
    std::optional<Lesson> learned, doubted, stopped;
    // As que uma mais nova tirou da bandeja, e cuja nota ainda pode estar à vista.
    std::vector<Lesson> earlier;
    Id lesson = 0;
    // O ditado que acabou de sair e ainda não foi olhado, e até quando esperar pelo que se sabe do campo dele.
    struct Class { Id serial = 0, closed = 0, limit = 0; };
    std::optional<Class> class_;
    Id attended = 0;

    void forget_lessons() {
        class_.reset();
        for (const auto& one : std::exchange(earlier, {})) if (editor) editor->answered(one.id);
        for (auto* one : {&learned, &doubted, &stopped}) if (const auto was = std::exchange(*one, std::nullopt); was && editor) editor->answered(was->id);
    }
    // Só os termos aprendidos, e quanto do arquivo é deles.
    const Stock& lore() {
        if (const auto now = words.current(); now != weighed_words) {
            weighed_words = now;
            lore_ = {};
            std::vector<Term> list;
            if (now) std::ranges::copy_if(now->list(), std::back_inserter(list), [](const Term& t) { return t.learned != 0; });
            lore_.items = list.size();
            if (!list.empty()) if (const auto own = Words::of(std::move(list))) if (const auto text = encode_words(*own)) lore_.bytes = text->size();
        }
        return lore_;
    }
    std::shared_ptr<const Words> weighed_words{};
    Stock lore_{};
    void wipe_learned() {
        forget_lessons();
        if (!lore().items) return;
        change_words([](Words& list) {
            bool any = false;
            for (std::size_t i = list.list().size(); i-- > 0;) if (list.list()[i].learned) list.remove(i), any = true;
            return any;
        });
    }
    // Depois da entrega, uma vez por ditado. Desligado, não há nada a olhar. Verdadeiro enquanto espera.
    bool attend() {
        if (const auto& done = input.conclusion(); done && done->closed != attended) {
            attended = done->closed;
            class_.reset();
            if (settings.learning && keeper && editor) class_ = Class{done->serial, done->closed, GetTickCount64() + 10000};
        }
        if (!class_) return false;
        if (!settings.learning || input.closed() != class_->closed) { class_.reset(); return false; }
        const auto at = sight(class_->serial);
        // Sem saber se o campo era de senha, nada se aprende.
        if (!at.ready && !at.secret && GetTickCount64() < class_->limit) return true;
        class_.reset();
        if (at.ready && !at.secret) study(input.lessons());
        return false;
    }
    void study(const Lessons& found) {
        if (!words.current() || (found.corrections.empty() && found.restored.empty())) return;
        const Phrases& commands = phrases.current() ? *phrases.current() : Phrases::standard();
        auto ledger = keeper->ledger();
        const auto day = keeper->day();
        std::vector<Pair> sure, doubts, tired;
        for (const auto& one : found.corrections) {
            const Pair pair{one.said, one.fixed};
            if (ledger.refused(pair) || commands.reserves(pair.said) || commands.reserves(pair.fixed)) continue;
            const auto verdict = judge(found.text, one);
            if (verdict == Verdict::none) continue;
            // O que não caberia no dicionário não vira pergunta.
            if (auto trial = *words.current(); admit(trial, pair, today()) == Admitted::no) continue;
            if (verdict == Verdict::learn) { if (std::ranges::find(sure, pair) == sure.end()) sure.push_back(pair); }
            else if (ledger.add(Ledger::What::corrected, pair, day) == enough_times) doubts.push_back(pair);
        }
        for (const auto& one : found.restored) {
            const Pair pair{one.said, one.fixed};
            if (auto trial = *words.current(); !expel(trial, pair, false)) continue;
            if (ledger.add(Ledger::What::restored, pair, day) >= enough_times) tired.push_back(pair);
        }
        if (!sure.empty()) learn(std::move(sure));
        for (const auto& pair : tired) {
            if (!change_words([&](Words& list) { return expel(list, pair, false); })) continue;
            ledger.forget(Ledger::What::restored, pair);
            ledger.refuse(pair, day);
            announce_lesson(stopped, {.pairs = {pair}}, {.glyph = Glyph::book, .title = pair.said + L" não será mais trocado", .detail = L"Você restaurou o original duas vezes", .button = L"Voltar a trocar", .command = Command::resume});
        }
        for (const auto& pair : doubts)
            announce_lesson(doubted, {.pairs = {pair}}, {.glyph = Glyph::book, .title = L"Sempre trocar " + swap_name(pair) + L"?", .detail = L"Você já corrigiu isso duas vezes", .button = L"Trocar sempre", .command = Command::always, .other = L"Não", .second = Command::never});
        keeper->teach(std::move(ledger));
    }
    static std::wstring swap_name(const Pair& pair) { return L"“" + pair.said + L"” por “" + pair.fixed + L"”"; }
    void announce_lesson(std::optional<Lesson>& slot, Lesson next, Note note) {
        next.id = ++lesson;
        if (slot) earlier.push_back(std::move(*slot));
        if (earlier.size() > 16) earlier.erase(earlier.begin());
        slot = std::move(next);
        editor->after(note, lesson);
    }
    // Põe os pares no dicionário e avisa. Falso se nenhum coube.
    bool learn(std::vector<Pair> pairs) {
        Lesson next;
        change_words([&](Words& list) {
            next = {};
            for (const auto& pair : pairs) if (const auto how = admit(list, pair, today()); how != Admitted::no) {
                next.pairs.push_back(pair);
                next.whole.push_back(how == Admitted::term);
            }
            return !next.pairs.empty();
        });
        if (next.pairs.empty()) return false;
        const auto& first = next.pairs.front();
        Note note{.glyph = Glyph::book, .detail = L"As próximas vezes já saem assim", .button = L"Desfazer", .command = Command::unlearn, .fine = true};
        if (next.pairs.size() > 1) {
            note.title = std::to_wstring(next.pairs.size()) + L" palavras adicionadas ao dicionário";
            note.brief = std::to_wstring(next.pairs.size()) + L" palavras no dicionário";
            note.detail = first.fixed;
            for (std::size_t i = 1; i < std::min<std::size_t>(next.pairs.size(), 3); ++i) note.detail += L", " + next.pairs[i].fixed;
            if (next.pairs.size() > 3) note.detail += L" e mais " + std::to_wstring(next.pairs.size() - 3);
        } else if (next.whole.front()) {
            note.title = first.fixed + L" adicionado ao dicionário";
            note.brief = first.fixed + L" no dicionário";
        } else note.title = L"“" + first.said + L"” agora sai como “" + first.fixed + L"”";
        announce_lesson(learned, std::move(next), std::move(note));
        return true;
    }
    // A conquista do último ditado. A nota dela só existe logo depois do resultado, e nunca com um microfone aberto.
    struct Praise { Id id = 0; Keeper::Award award; std::uint64_t run = 0; Id closed = 0; bool shown = false; };
    std::optional<Praise> praised;
    Id withdrawn = 0;
    std::uint64_t microphone_run() const { return input.capture() ? input.capture()->runs() : 0; }
    // Com os painéis à vista, a página já mostra o que mudou.
    bool can_praise() const {
        return settings.prizes && !closing && !input.situation().active && !open_microphone() && !(panel && panel->window() && IsWindowVisible(panel->window()) && !IsIconic(panel->window()));
    }
    void praise() {
        const auto award = keeper ? keeper->take_award() : std::nullopt;
        if (!award || !editor) return;
        praised = Praise{++lesson, *award, microphone_run(), input.closed()};
        editor->after(prize_note(award->prize, award->words, award->today), lesson);
    }
    // A nota id vai aparecer agora. A de uma conquista ainda pode ser descartada.
    bool still_welcome(Id id) {
        if (!praised || praised->id != id) return true;
        if (can_praise() && praised->run == microphone_run() && praised->closed == input.closed()) return true;
        praised.reset();
        return false;
    }
    // Duas notas do mesmo ditado têm um som só, o da conquista, que vem por último.
    void chime(Id id) {
        if (praised && praised->id == id) praised->shown = true, click(Cue::achieved);
        else if (learned && learned->id == id && !(praised && !praised->shown && praised->closed == input.closed())) click(Cue::learned);
    }
    // Desfazer a inserção leva a conquista junto. Quem viu a nota fica sabendo.
    void regret() {
        if (withdrawn == input.undone()) return;
        withdrawn = input.undone();
        if (!praised || praised->award.serial != input.draft().serial) return;
        const auto was = *std::exchange(praised, std::nullopt);
        if (!editor) return;
        editor->answered(was.id);
        if (was.shown && keeper && !keeper->holds(was.award)) editor->notice({.glyph = Glyph::undo, .title = L"Inserção desfeita", .detail = L"As palavras e a conquista saíram da conta"});
    }
    void refuse_pairs(const std::vector<Pair>& pairs, bool on = true) {
        if (!settings.learning || !keeper) return;
        auto ledger = keeper->ledger();
        for (const auto& pair : pairs) if (on) ledger.refuse(pair, keeper->day()); else ledger.forget(Ledger::What::refused, pair);
        keeper->teach(std::move(ledger));
    }
    // A resposta a um aviso, pela nota ou pela bandeja.
    void answer_lesson(Command command, Id id) {
        auto& slot = command == Command::unlearn ? learned : command == Command::resume ? stopped : doubted;
        if (closing) return;
        Lesson was;
        if (slot && slot->id == id) was = *std::exchange(slot, std::nullopt);
        else if (const auto old = std::ranges::find(earlier, id, &Lesson::id); old != earlier.end()) was = std::move(*old), earlier.erase(old);
        else return;
        editor->answered(id);
        const auto& pair = was.pairs.front();
        const auto reply = [&](std::wstring title, std::wstring detail) { editor->after({.glyph = Glyph::check, .title = std::move(title), .detail = std::move(detail)}, ++lesson); };
        const auto stuck = [&] { editor->after({.glyph = Glyph::warn, .title = L"O dicionário não mudou", .detail = L"O arquivo ou o termo mudou. Veja a página Dicionário", .attention = true}, ++lesson); };
        if (command == Command::unlearn) {
            const bool changed = change_words([&](Words& list) {
                bool any = false;
                for (std::size_t i = 0; i < was.pairs.size(); ++i) any |= expel(list, was.pairs[i], was.whole[i]);
                return any;
            });
            refuse_pairs(was.pairs);
            if (!changed) return stuck();
            reply(was.pairs.size() > 1 ? L"As palavras saíram do dicionário" : was.whole.front() ? pair.fixed + L" saiu do dicionário" : L"“" + pair.said + L"” não será mais trocado", L"Não volta sozinho");
        } else if (command == Command::always) {
            if (!learn({pair})) stuck();
        } else if (command == Command::never) {
            refuse_pairs({pair});
            reply(L"Certo", L"Não pergunto de novo sobre este par");
        } else {
            if (!change_words([&](Words& list) { return readmit(list, pair); })) return stuck();
            refuse_pairs({pair}, false);
            reply(L"A troca voltou a valer", L"“" + pair.said + L"” sai como “" + pair.fixed + L"”");
        }
    }
    // Os pares de um termo aprendido, ou de uma variante dele, que a pessoa tirou na página.
    static std::vector<Pair> pairs_of(const Term& term) {
        std::vector<Pair> list;
        if (term.learned) for (const auto& heard : term.heard) list.push_back({heard, term.spelling});
        return list;
    }
    void wipe_words() {
        if (words.current() && !words.current()->list().empty()) words.change([](Words& list) { list.clear(); return true; });
        follow_words();
    }
    // Uma mudança pedida na página. Vazio se foi feita, ou por que não foi.
    std::optional<std::wstring> edit_word(const PanelWindow::WordEdit& wish) {
        using What = PanelWindow::WordEdit::What;
        using Flaw = Words::Flaw;
        if (closing || menu_open || !words.current()) return L"";
        const auto text = tidy(wish.text, false);
        const bool spelled = wish.what == What::add || wish.what == What::spell || wish.what == What::hear;
        const Phrases& commands = phrases.current() ? *phrases.current() : Phrases::standard();
        if (spelled && commands.reserves(text)) return L"Esta é uma frase de comando de voz. Escolha outra grafia.";
        auto flaw = Flaw::none;
        bool gone = false;
        std::wstring rival;
        // O que Desfazer devolve.
        std::vector<Term> out;
        std::size_t place = 0;
        const bool changed = change_words([&](Words& list) {
            if (wish.what == What::add) return (flaw = list.put({}, {.spelling = text}, &rival)) == Flaw::none;
            if (wish.what == What::clear) {
                out = list.list();
                list.clear();
                return !out.empty();
            }
            const auto at = list.find(wish.word);
            if (!at) { gone = true; return false; }
            auto next = list.list()[*at];
            if (wish.what == What::remove) {
                out = {next};
                place = *at;
                list.remove(*at);
                return true;
            }
            const auto was = next;
            if (wish.what == What::spell) next.spelling = text;
            if (wish.what == What::hear) next.heard.push_back(text);
            if (wish.what == What::place) next.program = wish.text;
            if (wish.what == What::pause) next.paused = !next.paused;
            if (wish.what == What::unhear) {
                const auto heard = std::ranges::find(next.heard, wish.text);
                if (heard == next.heard.end()) return false;
                place = heard - next.heard.begin();
                next.heard.erase(heard);
            }
            return next != was && (flaw = list.put(at, std::move(next), &rival)) == Flaw::none;
        });
        if (changed && !out.empty()) {
            const bool all = wish.what == What::clear;
            // O que saiu de propósito não volta sozinho.
            if (!all) refuse_pairs(pairs_of(out.front()));
            back = [this, out, place, all] {
                // O que entrou depois continua lá.
                bool whole = true;
                if (!all) refuse_pairs(pairs_of(out.front()), false);
                change_words([&](Words& list) {
                    std::size_t at = all ? 0 : (std::min)(place, list.list().size());
                    bool any = false;
                    for (const auto& one : out) if (list.insert(at, one) == Words::Flaw::none) ++at, any = true; else whole = false;
                    return any;
                });
                if (!whole && panel) panel->tell(all ? L"Alguns termos não voltaram, porque outros já usam as mesmas palavras" : L"O termo não voltou, porque outro já usa a mesma palavra");
            };
            panel->toast(all ? std::wstring(L"Dicionário limpo") : out.front().spelling + L" saiu do dicionário", PanelAct::undo_change);
            click(Cue::erased);
        } else if (changed && wish.what == What::unhear) {
            back = [this, word = wish.word, heard = wish.text, place] {
                bool whole = false;
                change_words([&](Words& list) {
                    const auto at = list.find(word);
                    if (!at) return false;
                    auto next = list.list()[*at];
                    next.heard.insert(next.heard.begin() + (std::min)(place, next.heard.size()), heard);
                    return whole = list.put(at, std::move(next)) == Words::Flaw::none;
                });
                if (!whole && panel) panel->tell(L"A variante não voltou, porque outro termo já usa a mesma palavra");
            };
            panel->toast(L"“" + wish.text + L"” removida", PanelAct::undo_change);
            click(Cue::erased);
        }
        update_worker();
        if (changed) return {};
        if (gone && words.current()) return L"Este termo não está mais no dicionário.";
        switch (flaw) {
        case Flaw::none: return L"";
        case Flaw::empty: return wish.what == What::hear ? L"Escreva a variante com letras ou números." : L"Escreva a grafia certa.";
        case Flaw::longer: return L"Até " + std::to_wstring(term_letters) + L" letras.";
        case Flaw::marks: return L"Aspas não cabem em um termo.";
        case Flaw::known: return wish.what == What::hear ? L"“" + text + L"” já é de " + rival + L"." : L"Este termo já está no dicionário.";
        case Flaw::repeated: return L"“" + text + L"” já é deste termo.";
        case Flaw::crowded: return L"Limite de " + std::to_wstring(heard_limit) + L" variantes por termo.";
        case Flaw::full: return L"O dicionário está cheio. Remova um termo para adicionar outro.";
        default: return spelled ? L"“" + text + L"” já é de " + rival + L"." : L"Uma palavra deste termo já é de " + rival + L".";
        }
    }
    // Um destino mudou nos painéis. Vazio o tira da lista.
    void change_place(PlaceFacts at, std::optional<Wish> wish) {
        if (!profiles.readable() || (wish && wish->act == Act::send && !at.unsendable.empty())) return;
        const bool kept = settle(at.site ? std::wstring() : at.name, at.site ? at.name : std::wstring(), wish);
        if (kept) panel->saved();
        else if (!profiles.readable()) panel->tell(L"O arquivo de destinos mudou e não foi entendido. Nada foi alterado nele");
        if (!wish && profiles.readable()) {
            back = [this, at] { settle(at.site ? std::wstring() : at.name, at.site ? at.name : std::wstring(), at.wish); };
            // Um site fora da lista segue a escolha do navegador, se houver uma.
            const bool led = at.site && std::ranges::any_of(profiles.places(), [](const Profiles::Place& one) { return !one.site && browses(one.name) && one.wish.act != Act::insert; });
            panel->toast(at.name + (led ? L" volta a seguir o navegador" : L" volta a usar Inserir"), PanelAct::undo_change);
            click(Cue::erased);
        }
    }
    AudioFacts audio_facts() const {
        AudioFacts facts;
        facts.known = heard.has_value();
        if (heard) facts.microphones = *heard;
        facts.chosen = settings.microphone;
        facts.keys = settings.shortcuts;
        facts.starting = settings.starting;
        facts.capturing = capturing;
        facts.refused = refused;
        facts.clash = input.situation().conflict ? input.clash() : -1;
        facts.testing = testing;
        facts.left = testing ? meter.view().left : 0;
        facts.trouble = trouble;
        return facts;
    }
    // Só enquanto a página está à vista. Perguntar à placa de vídeo pode demorar, e a janela não espera.
    bool weighing() const { return panel && panel->window() && panel->page() == PanelPage::power && !IsIconic(panel->window()); }
    void weigh() {
        if (!shell.burden) return;
        std::lock_guard lock(scale->mutex);
        if (std::exchange(scale->busy, true)) return;
        try {
            std::thread([state = scale, ask = shell.burden, window = icon.hWnd] {
                Burden found;
                try { found = ask(); }
                catch (...) {}
                {
                    std::lock_guard inner(state->mutex);
                    state->found = found;
                    state->busy = false;
                }
                PostMessageW(window, weighed, 0, 0);
            }).detach();
        } catch (const std::system_error&) { scale->busy = false; }
    }
    void push() {
        const bool open = panel && panel->window();
        bool reading = false;
        if (open) {
            const auto facts = panel_facts();
            for (const auto* folder : {&facts.engine, &facts.reviewer}) reading |= folder->stand == FolderFacts::Stand::waiting || folder->stand == FolderFacts::Stand::checking;
            panel->show(facts);
        }
        if (reading) SetTimer(icon.hWnd, progress_timer, 100, nullptr);
        else KillTimer(icon.hWnd, progress_timer);
        const bool looking = listening();
        if (looking && !std::exchange(looked, looking)) {
            list_microphones();
            SetTimer(icon.hWnd, list_timer, 2000, nullptr);
        } else if (!looking && std::exchange(looked, looking)) KillTimer(icon.hWnd, list_timer);
        const bool heavy = panel && panel->window() && panel->page() == PanelPage::power;
        if (heavy && !std::exchange(weighted, heavy)) {
            weigh();
            SetTimer(icon.hWnd, burden_timer, 2000, nullptr);
        } else if (!heavy && std::exchange(weighted, heavy)) KillTimer(icon.hWnd, burden_timer);
        const bool figures = open && panel->window() && panel->page() == PanelPage::figures;
        // O dia vira na hora, e não na próxima volta de day_timer.
        if (figures) SetTimer(icon.hWnd, midnight_timer, static_cast<UINT>(24 * 60 - moment().minute) * 60'000, nullptr);
        else KillTimer(icon.hWnd, midnight_timer);
        if (keeper) {
            keeper->watch(figures || (panel && panel->window() && (panel->page() == PanelPage::history || panel->page() == PanelPage::privacy)));
            if (const auto read = keeper->take_read(); read && panel && panel->window()) {
                if (*read) panel->saved(L"Arquivo lido");
                else panel->tell(L"O arquivo ainda não foi entendido");
            }
            // Só depois de o disco aceitar. O leitor de tela já disse o resultado.
            if (keeper->take_tested() && panel && panel->window() && panel->page() == PanelPage::figures) panel->saved(L"Guardado", false);
            if (const auto gone = keeper->take_erased(); gone && panel && panel->window()) {
                // O que não saiu volta para a lista.
                if (!*gone) leaving.clear();
                if (std::exchange(quiet, false) && *gone) {}
                else if (*gone) panel->saved(L"Apagado");
                else panel->tell(L"Outro programa está usando um arquivo. Ele não foi apagado");
            }
        }
    }
    bool looked = false, weighted = false;
    // Só na primeira abertura. settings.json passa a existir agora, então ela não volta, mesmo se a pessoa fechar no meio.
    void greet() {
        if (!editor || closing) return;
        welcome = std::make_unique<WelcomeWindow>(editor->kit());
        welcome->done = [window = icon.hWnd](unsigned chosen, bool panels) { PostMessageW(window, greeted, chosen, panels); };
        welcome->home = [this]() -> std::optional<POINT> {
            NOTIFYICONIDENTIFIER id{sizeof(id), icon.hWnd, icon.uID, {}};
            RECT at{};
            if (FAILED(Shell_NotifyIconGetRect(&id, &at))) return {};
            return POINT{(at.left + at.right) / 2, (at.top + at.bottom) / 2};
        };
        welcome->closed = [this] {
            spares = 2;
            SetTimer(icon.hWnd, spare_timer, 1000, nullptr);
        };
        if (!welcome->open(editor->look().theme, editor->look().still)) return welcome.reset();
        persist();
    }
    // O que a pessoa ligou nas boas-vindas. O resto continua desligado.
    void accept(unsigned chosen) {
        if (unread) return;
        const auto has = [&](WelcomeWindow::Gift gift) { return (chosen >> gift & 1) != 0; };
        constexpr std::tuple<WelcomeWindow::Gift, Keep, bool Settings::*> kept[]{{WelcomeWindow::history, Keep::history, &Settings::history}, {WelcomeWindow::statistics, Keep::statistics, &Settings::statistics},
            {WelcomeWindow::drafts, Keep::drafts, &Settings::drafts}, {WelcomeWindow::learning, Keep::learning, &Settings::learning}};
        for (const auto& [gift, kind, field] : kept) if (has(gift) && !(settings.*field)) switch_keep(kind);
        if (has(WelcomeWindow::statistics)) change(&Settings::prizes, has(WelcomeWindow::prizes));
        if (has(WelcomeWindow::startup) && preferences) change(&Settings::startup, true);
        update_worker();
    }
    // O programa foi aberto de novo pelo menu Iniciar.
    void summon() {
        if (menu_open || closing || !editor) return;
        if (welcome && welcome->present_to_person()) return welcome->raise();
        open_panels(PanelPage::general);
    }
    void open_panels(PanelPage page) {
        if (!editor || closing) return;
        if (!panel) {
            panel = std::make_unique<PanelWindow>(editor->kit());
            panel->ask = [window = icon.hWnd](PanelAct act) { PostMessageW(window, panel_request, static_cast<WPARAM>(act), 0); };
            panel->typed_speed = [this](std::uint64_t speed) { if (keeper && !closing && keeper->test(speed)) update_worker(); };
            panel->pick = [this](const std::string& chosen) { use_microphone(chosen); };
            panel->add_phrase = [this](const std::wstring& text) { add_phrase(text); };
            panel->drop_phrase = [this](const std::wstring& text) { remove_phrase(text); };
            panel->change_place = [this](const PlaceFacts& at, std::optional<Wish> wish) { change_place(at, wish); };
            panel->change_word = [this](const PanelWindow::WordEdit& wish) { return edit_word(wish); };
            panel->set = [this](int id, int value, bool settled) {
                if (id == PanelWindow::opacity) restyle(&Look::opacity, value, settled);
                else if (id == PanelWindow::term) choose_term(value);
                else if (id == PanelWindow::week_term) choose_weeks(value);
                else if (id == PanelWindow::idle && !unread) {
                    tune([&] { settings.idle_seconds = value; });
                    update_worker();
                }
            };
            panel->past = [this](const Entry& entry, PanelWindow::Past what) { recall(entry, what); };
            panel->drop_day = [this](int day) { if (keeper && !closing) withhold_day(day); };
            panel->chime = [this](Cue cue) { click(cue); };
            panel->lapsed = [this] { if (withheld) { let_go(); update_worker(); } };
            // Depois de a janela terminar a mensagem dela.
            panel->pressed = [window = icon.hWnd](const Chord& chord) { PostMessageW(window, chorded, chord.key, chord.mods); };
            panel->turned = [this, window = icon.hWnd] {
                hush();
                capturing = -1;
                refused.clear();
                stop_adding();
                asking = {};
                shorter.reset();
                if (withheld) { let_go(); panel->untoast(); }
                forget_transfer();
                look_again();
                trouble = CaptureError::none;
                PostMessageW(window, WM_TIMER, progress_timer, 0);
            };
            panel->closed = [this] {
                hush();
                capturing = -1;
                refused.clear();
                stop_adding();
                asking = {};
                shorter.reset();
                let_go();
                forget_transfer();
                if (keeper) keeper->watch(false);
                whole_list = shown_list = {};
                shown_figures.reset();
                KillTimer(icon.hWnd, midnight_timer);
                back = {};
                trouble = CaptureError::none;
                looked = false;
                weighted = false;
                KillTimer(icon.hWnd, list_timer);
                KillTimer(icon.hWnd, burden_timer);
                click(Cue::panel_closed);
                spares = 2;
                SetTimer(icon.hWnd, spare_timer, 1000, nullptr);
            };
        }
        KillTimer(icon.hWnd, spare_timer);
        const bool there = panel->window() != nullptr;
        if (!there) look_again();
        const bool open = panel->open(page, panel_facts(), editor->look().theme);
        if (!there && panel->window()) click(Cue::panel_opened);
        if (!open && !panel->window()) balloon(L"Os painéis não abriram", L"Feche outros programas e tente de novo.");
        push();
    }
    // Duas vezes, porque parte da memória do desenho só se solta depois. Um ditado aberto vem antes.
    void spare() {
        if ((panel && panel->window()) || (welcome && welcome->window())) spares = 0;
        else if (input.situation().active || input.busy()) return;
        else if (spares-- > 0) PanelWindow::spare(editor->kit());
        if (spares <= 0) KillTimer(icon.hWnd, spare_timer);
    }
    // Uma preferência simples mudou nos painéis.
    template<class T> void change(T Settings::* field, T value) {
        if (settings.*field == value) return;
        settings.*field = value;
        telling = true;
        persist();
    }
    // Um dos quatro valores que o perfil define. O nome dele acompanha.
    template<class Change> void tune(Change&& change) {
        const auto was = settings;
        change();
        if (settings == was) return;
        settings.power = power_of(settings);
        follow_power();
        telling = true;
        persist();
    }
    void follow_power() {
        input.use_preview(settings.preview);
        input.use_idle(settings.idle_seconds, settings.keep_reviewer);
    }
    void choose_power(Power power) {
        const auto was = settings;
        use_power(settings, power);
        if (settings == was) return;
        follow_power();
        telling = true;
        persist();
    }
    // Uma escolha de aparência. Vale na hora, e só o valor em que a pessoa parou vai para o arquivo.
    template<class T> void restyle(T Look::* field, T value, bool settled = true) {
        if (!look.writable()) return;
        auto next = editor->look();
        next.*field = value;
        if (!valid(next)) return;
        editor->restyle(next);
        if (panel) panel->theme(next.theme);
        if (settled && !(next == look.current())) {
            remember(next);
            if (!unkept && panel) panel->saved();
        }
        push();
    }
    // O arquivo de aparência, corrigido ou não.
    void read_look() {
        if (look.writable()) return;
        if (!look.reload()) return panel->tell(L"O arquivo ainda não foi entendido");
        const auto was = editor->look();
        editor->restyle(look.current());
        panel->theme(look.current().theme);
        unkept = false;
        if (const wchar_t* wrong = look.current().voice == was.voice ? nullptr : look.current().voice ? listen() : (input.use_commands({}), nullptr)) muted = wrong;
        migrate();
        apply_review();
        panel->tell(L"Preferências lidas");
        update_worker();
    }
    void suspend(bool on) {
        auto next = settings;
        next.suspended = on;
        configure(next);
    }
    // A pasta que a pessoa mostrou passa a valer, ainda sem conferir.
    void choose_folder(FolderCheck& folder, EngineFolder& kept) {
        if (picking) return;
        picking = true;
        const auto owner = panel->window();
        const auto chosen = shell.pick ? shell.pick(owner) : pick_folder(owner);
        picking = false;
        if (closing || !chosen) return;
        kept = {chosen->wstring(), {}};
        folder.choose(*chosen);
        (&folder == shell.engine.get() ? asked_engine : asked_reviewer) = true;
        folder.ready();
        telling = true;
        persist();
        // O que está na memória veio da pasta anterior.
        input.unload();
    }
    // ---------- importar e exportar ----------

    std::array<bool, cargo_count> packing{true, true, true, true};
    // Onde o arquivo ficou, ou por que não ficou.
    std::wstring packed_at;
    bool unpacked = false;
    // O arquivo que a pessoa escolheu, à espera da confirmação, e como a última escolha terminou.
    struct Incoming { Belongings theirs; std::wstring name; bool replace = false; Plan plan{}; std::array<std::wstring, cargo_count> rows{}; };
    std::optional<Incoming> incoming;
    struct Ending { bool fine; std::wstring title, told; };
    std::optional<Ending> ending;

    Belongings belongings() const {
        Belongings here;
        if (preferences && !unread) here.settings = settings;
        if (look.writable()) here.look = editor->look();
        here.phrases = phrases.current();
        if (profiles.readable()) here.places = profiles.places();
        here.words = words.current();
        return here;
    }
    TransferFacts transfer_facts() const {
        TransferFacts facts;
        facts.chosen = packing;
        facts.broken = {!preferences || unread || !look.writable(), !phrases.current(), !profiles.readable(), !words.current()};
        facts.terms = words.current() ? words.current()->list().size() : 0;
        facts.places = profiles.readable() ? profiles.places().size() : 0;
        facts.saved = packed_at;
        facts.unsaved = unpacked;
        using Stage = TransferFacts::Stage;
        if (incoming) {
            facts.stage = Stage::preview;
            facts.name = incoming->name;
            facts.replace = incoming->replace;
            facts.rows = incoming->rows;
            facts.empty = incoming->plan.files.empty();
        } else if (ending) {
            facts.stage = ending->fine ? Stage::done : Stage::refused;
            facts.title = ending->title;
            facts.told = ending->told;
        }
        return facts;
    }
    void forget_transfer() {
        packed_at.clear();
        unpacked = false;
        incoming.reset();
        ending.reset();
    }
    // Uma janela do Windows por vez. Vazio se a pessoa desistiu, ou se os painéis fecharam enquanto isso.
    std::optional<std::filesystem::path> choose_file(const std::wstring& name) {
        if (std::exchange(picking, true)) return {};
        const auto owner = panel->window();
        auto chosen = name.empty() ? shell.open_file ? shell.open_file(owner) : pick_file(owner, name, shell.files) : shell.save_file ? shell.save_file(owner, name) : pick_file(owner, name, shell.files);
        picking = false;
        return closing || !panel->window() ? std::nullopt : chosen;
    }
    void pack_file() {
        look_again();
        const auto bytes = pack(belongings(), packing);
        const auto date = date_of(today());
        wchar_t name[40]{};
        swprintf_s(name, L"enuncy-%02u-%02u.json", date.day, date.month);
        unpacked = !bytes;
        if (!bytes) {
            packed_at = L"Nada foi salvo. O arquivo passaria de 5 MB, ou teria um caractere que não pode ir. Tente sem o dicionário.";
            return;
        }
        packed_at.clear();
        const auto path = choose_file(name);
        if (!path) return;
        unpacked = !save_file(*path, *bytes, shell.directory);
        packed_at = unpacked ? L"Nada foi salvo. Não deu para gravar neste lugar. Escolha outro." : L"Salvo em " + short_path(*path) + L", com " + size_text(bytes->size()) + L".";
        if (unpacked) panel->tell(packed_at);
        else panel->saved(L"Arquivo salvo");
    }
    void replan() {
        incoming->plan = plan_import(incoming->theirs, belongings(), incoming->replace);
        for (std::size_t i = 0; i < cargo_count; ++i) incoming->rows[i] = enuncy::describe(incoming->plan, static_cast<Cargo>(i));
    }
    void unpack_chosen() {
        const auto path = choose_file({});
        if (!path) return;
        look_again();
        incoming.reset();
        ending.reset();
        auto why = Refused::none;
        auto theirs = unpack_file(*path, why);
        if (!theirs) {
            ending = Ending{false, L"Arquivo recusado", std::wstring(why == Refused::newer ? L"Ele foi feito por uma versão mais nova do Enuncy." : why == Refused::large ? L"Ele passa de 5 MB, o limite de um arquivo do Enuncy." :
                why == Refused::unread ? L"Não deu para ler este arquivo." : L"Ele está incompleto, foi alterado ou não é do Enuncy.") + L" Nada mudou aqui."};
            click(Cue::attention);
            return;
        }
        incoming = Incoming{std::move(*theirs), path->filename().wstring()};
        replan();
    }
    void import_chosen() {
        if (!incoming) return;
        // A última escolha da pessoa chega ao disco antes.
        while (pending.valid()) saved();
        words.settle();
        look_again();
        const auto shown = incoming->plan;
        const auto touches = [&](Store id) { return std::ranges::find(shown.files, id, &std::pair<Store, std::string>::first) != shown.files.end(); };
        if (failed || unkept || !phrases.lasting() || !words.lasting() || (profiles.readable() && !profiles.lasting()) || (touches(Store::settings) && !preferences->replaceable()) || (touches(Store::look) && !look.replaceable()))
            return panel->toast(L"Nada foi importado. Uma mudança daqui ainda não foi guardada");
        replan();
        if (incoming->plan != shown) return panel->toast(L"Algo mudou aqui. Confira a lista de novo");
        const auto carried = carry_out(shell.directory, shown.files);
        incoming.reset();
        if (carried != Carried::done) {
            ending = carried == Carried::undone ? Ending{false, L"Nada foi importado", L"O disco recusou a gravação, e tudo voltou a ser como antes."} :
                Ending{false, L"A importação não terminou", L"Outro programa está usando um arquivo do Enuncy. Feche e abra o Enuncy, e tudo volta a ser como antes."};
            click(Cue::attention);
            return;
        }
        ending = Ending{true, L"Importado", conclude(shown)};
        // Desfazer uma mudança de antes misturaria as duas listas.
        back = {};
        restored.reset();
        panel->untoast();
        if (touches(Store::settings) && preferences->reload()) {
            const auto was = std::exchange(settings, preferences->current());
            if (settings.shortcuts != was.shortcuts || settings.starting != was.starting) rebind();
            follow_power();
        }
        if (touches(Store::look) && look.reload()) {
            editor->restyle(look.current());
            panel->theme(look.current().theme);
        }
        if (touches(Store::profiles)) unlisted = false;
        look_again();
        if (keeper) keeper->look();
        panel->saved(L"Importado");
        click(Cue::finished);
    }
    void save_history() {
        const auto list = keeper ? seen_history(keeper->shelf().history) : nullptr;
        if (!list || list->empty()) return;
        const auto path = choose_file(L"historico-enuncy.txt");
        if (!path) return;
        if (save_file(*path, history_text(*list), shell.directory)) panel->toast(L"Salvo em " + short_path(*path));
        else panel->toast(L"Nada foi salvo. Escolha outro lugar");
    }
    // Falso se act é de outra página.
    bool choose_transfer(PanelAct act) {
        const int which = static_cast<int>(act) - static_cast<int>(PanelAct::pack_preferences);
        if (which >= 0 && which < static_cast<int>(cargo_count)) {
            packing[which] = !packing[which];
            packed_at.clear();
            unpacked = false;
        } else if (act == PanelAct::save_transfer) pack_file();
        else if (act == PanelAct::open_transfer) unpack_chosen();
        else if (act == PanelAct::join_items || act == PanelAct::replace_items) {
            if (!incoming) return true;
            incoming->replace = act == PanelAct::replace_items;
            replan();
        } else if (act == PanelAct::import_items) import_chosen();
        else if (act == PanelAct::leave_import) {
            incoming.reset();
            ending.reset();
        } else if (act == PanelAct::save_history_text) save_history();
        else return false;
        update_worker();
        return true;
    }
    // Arquivo corrigido, ou não. Só o que mudou é aplicado, para não fechar um ditado sem motivo.
    void read_again() {
        if (!preferences || !unread) return;
        if (!preferences->reload()) {
            if (panel) panel->tell(L"O arquivo ainda não foi entendido");
            return;
        }
        unread = false;
        const auto next = preferences->current();
        const bool rebind = next.shortcuts != settings.shortcuts || next.starting != settings.starting || next.suspended != settings.suspended;
        if (shell.engine) shell.engine->choose(next.engine.path, next.engine.seal);
        if (shell.reviewer) shell.reviewer->choose(next.reviewer.path, next.reviewer.seal);
        if (shell.sources && next.microphone != settings.microphone) line->set(shell.sources(next.microphone));
        settings = next;
        if (keeper) keeper->apply(settings, input);
        if (rebind) configure(next);
        follow_power();
        migrate();
        apply_review();
        if (shell.engine) shell.engine->ready();
        input.unload();
        if (panel) panel->tell(L"Preferências lidas");
        adopt();
    }
    // Antes dos painéis, a estrela ligada sem modo escolhido valia as regras locais. Agora o modo fica escrito.
    void migrate() {
        if (unread || !editor || !editor->look().review || settings.review != Reviewing::direct) return;
        settings.review = Reviewing::rules;
        persist();
    }
    // Falso se o pedido não é da página de aparência.
    bool choose_look(PanelAct act) {
        switch (act) {
        case PanelAct::theme_system: restyle(&Look::theme, Theme::system); break;
        case PanelAct::theme_light: restyle(&Look::theme, Theme::light); break;
        case PanelAct::theme_dark: restyle(&Look::theme, Theme::dark); break;
        case PanelAct::narrow_width: restyle(&Look::width, 380); break;
        case PanelAct::usual_width: restyle(&Look::width, 660); break;
        case PanelAct::wide_width: restyle(&Look::width, 900); break;
        case PanelAct::place_fixed: restyle(&Look::placing, Placing::fixed); break;
        case PanelAct::place_field: restyle(&Look::placing, Placing::field); break;
        case PanelAct::place_pointer: restyle(&Look::placing, Placing::pointer); break;
        case PanelAct::follow_motion: restyle(&Look::still, false); break;
        case PanelAct::no_motion: restyle(&Look::still, true); break;
        case PanelAct::small_first: restyle(&Look::as_left, false); break;
        case PanelAct::as_left: restyle(&Look::as_left, true); break;
        case PanelAct::notes: restyle(&Look::notes, !editor->look().notes); break;
        case PanelAct::sounds: {
            // Ligar sem nenhum grupo escolhido não mudaria nada. Então liga todos.
            auto groups = editor->look().groups;
            const bool on = !editor->look().sounds;
            if (on && std::ranges::count(groups, true) == 0) groups.fill(true);
            restyle(&Look::sounds, on, false);
            restyle(&Look::groups, groups);
            break;
        }
        case PanelAct::sound_dictation: case PanelAct::sound_window: case PanelAct::sound_warnings: case PanelAct::sound_panels: {
            if (!editor->look().sounds) break;
            auto groups = editor->look().groups;
            auto& one = groups[static_cast<int>(act) - static_cast<int>(PanelAct::sound_dictation)];
            one = !one;
            restyle(&Look::groups, groups);
            break;
        }
        default: {
            const int which = static_cast<int>(act) - static_cast<int>(PanelAct::hear);
            if (which < 0 || which >= cue_count) return false;
            if (open_microphone()) break;
            const auto cue = static_cast<Cue>(which);
            if (shell.sound) speaker.play(cue, true);
            panel->sounding(cue);
        }
        }
        return true;
    }
    // Como está a chave que act muda. Vazio se act não é uma chave.
    std::optional<bool> switched(PanelAct act) const {
        const auto& now = editor->look();
        switch (act) {
        case PanelAct::startup: return settings.startup;
        case PanelAct::suspend: return settings.suspended;
        case PanelAct::preview: return settings.preview;
        case PanelAct::require_pause: return settings.require_pause;
        case PanelAct::preload: return settings.preload;
        case PanelAct::keep_reviewer: return settings.keep_reviewer;
        case PanelAct::voice: return input.commands();
        case PanelAct::keep_history: case PanelAct::history_on: return settings.history;
        case PanelAct::keep_drafts: return settings.drafts;
        case PanelAct::keep_recovery: return settings.recovery;
        case PanelAct::figures_on: return settings.statistics;
        case PanelAct::tell_prizes: return settings.prizes;
        case PanelAct::pack_preferences: case PanelAct::pack_commands: case PanelAct::pack_places: case PanelAct::pack_dictionary:
            return packing[static_cast<int>(act) - static_cast<int>(PanelAct::pack_preferences)];
        case PanelAct::notes: return now.notes;
        case PanelAct::sounds: return now.sounds;
        case PanelAct::sound_dictation: case PanelAct::sound_window: case PanelAct::sound_warnings: case PanelAct::sound_panels:
            return now.groups[static_cast<int>(act) - static_cast<int>(PanelAct::sound_dictation)];
        default: return {};
        }
    }
    // Comandos de voz e Destinos. Cada um tem o próprio arquivo, então não dependem de settings.json. Falso se act é de outra página.
    bool choose_list(PanelAct act) {
        const int which = static_cast<int>(act) - static_cast<int>(PanelAct::add_phrase);
        if (act == PanelAct::voice) {
            if (phrases.current() && input.commands()) if (const auto* wrong = switch_voice()) panel->tell(wrong);
        } else if (which >= 0 && which < say_count) {
            // Escolher de novo a mesma não apaga o motivo que está à vista.
            if (phrases.current() && adding != which) {
                adding = which;
                misfit.clear();
            }
        } else if (act == PanelAct::default_phrases) {
            if (phrases.current()) usual_phrases();
        } else if (act == PanelAct::undo_wipe) {
            if (withheld) click(Cue::restored);
            withheld.reset();
            panel->untoast();
        } else if (act == PanelAct::undo_change) {
            if (const auto undo = std::exchange(back, {})) undo(), click(Cue::restored);
            panel->untoast();
        } else if (act == PanelAct::save_again) {
            if (!phrases.lasting()) phrases.save();
            if (!words.lasting()) words.save();
            follow_words();
            if (profiles.readable() && !profiles.lasting()) unlisted = !profiles.save();
            // O resto é das preferências e da aparência.
            if (unread && unkept) remember(editor->look());
            if (!unread) return false;
            if (phrases.lasting() && words.lasting() && profiles.lasting() && !unkept) panel->saved();
        } else return false;
        update_worker();
        return true;
    }
    // O arquivo de frases, o do dicionário ou o de destinos, corrigido ou não.
    void read_lists() {
        const bool voice = panel->page() == PanelPage::voice, places = panel->page() == PanelPage::places;
        const bool read = voice ? phrases.reload() : places ? profiles.reload() : words.reload();
        follow_words();
        if (!read) return panel->tell(L"O arquivo ainda não foi entendido");
        // Os comandos que não ligaram por causa do arquivo ligam agora.
        if (voice && editor->look().voice) listen();
        if (places) unlisted = false;
        panel->tell(L"Arquivo lido");
        update_worker();
    }
    void answer(PanelAct act) {
        const auto before = switched(act);
        respond(act);
        if (const auto after = switched(act); after != before) click(*after ? Cue::switched_on : Cue::switched_off);
    }
    void respond(PanelAct act) {
        if (!panel || !panel->window() || menu_open) return;
        if (act == PanelAct::read_again) switch (panel->page()) {
        case PanelPage::look: return read_look();
        case PanelPage::voice: case PanelPage::words: case PanelPage::places: return read_lists();
        // Com settings.json também sem se entender, ele vem primeiro.
        case PanelPage::figures:
            if (!unread && keeper) return keeper->reread();
            return read_again();
        default: return read_again();
        }
        if (act == PanelAct::open_folder) {
            if (shell.browse) shell.browse(shell.directory);
            else ShellExecuteW(panel->window(), L"open", shell.directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        if (choose_look(act) || choose_transfer(act) || choose_list(act)) return;
        if (unread || choose_keep(act)) return;
        switch (act) {
        case PanelAct::power_economy: choose_power(Power::economy); break;
        case PanelAct::power_balanced: choose_power(Power::balanced); break;
        case PanelAct::power_custom: choose_power(Power::custom); break;
        case PanelAct::preload: tune([&] { settings.preload = !settings.preload; }); break;
        case PanelAct::keep_reviewer: tune([&] { settings.keep_reviewer = !settings.keep_reviewer; }); break;
        case PanelAct::load:
            if (input.load()) asked_models = !input.loaded(), panel->tell(L"Carregando os modelos. O microfone continua fechado");
            weigh();
            break;
        case PanelAct::release:
            asked_models = false;
            input.unload();
            panel->tell(L"Modelos liberados");
            weigh();
            break;
        case PanelAct::direct: case PanelAct::rules: case PanelAct::model:
            telling = true;
            choose_mode(act == PanelAct::direct ? Reviewing::direct : act == PanelAct::rules ? Reviewing::rules : Reviewing::model);
            return;
        case PanelAct::resume_review:
            if (settings.review != Reviewing::direct) choose_mode(settings.review);
            return;
        case PanelAct::startup: if (preferences) change(&Settings::startup, !settings.startup); break;
        case PanelAct::suspend:
            suspend(!settings.suspended);
            telling = true;
            persist();
            break;
        case PanelAct::preview:
            tune([&] { settings.preview = !settings.preview; });
            break;
        case PanelAct::tell_prizes: change(&Settings::prizes, !settings.prizes); break;
        case PanelAct::require_pause: change(&Settings::require_pause, !settings.require_pause); break;
        case PanelAct::engine_stop: if (shell.engine) shell.engine->cancel(); break;
        case PanelAct::engine_check: if (shell.engine) shell.engine->again(), asked_engine = true; break;
        case PanelAct::engine_choose: if (shell.engine) choose_folder(*shell.engine, settings.engine); break;
        case PanelAct::reviewer_stop:
            halted = true;
            if (shell.reviewer) shell.reviewer->cancel();
            break;
        case PanelAct::reviewer_check:
            halted = false;
            if (shell.reviewer) shell.reviewer->again(), asked_reviewer = true;
            break;
        case PanelAct::reviewer_choose:
            halted = false;
            if (shell.reviewer) choose_folder(*shell.reviewer, settings.reviewer);
            break;
        case PanelAct::see_star: see_editor(); return;
        case PanelAct::usual: use_microphone({}); break;
        case PanelAct::test: test_level(); break;
        case PanelAct::test_stop: hush(); break;
        case PanelAct::key_start: case PanelAct::key_pause: case PanelAct::key_confirm: case PanelAct::key_cancel:
            hush();
            // Escolher de novo a mesma não apaga o motivo que está à vista.
            if (const int which = static_cast<int>(act) - static_cast<int>(PanelAct::key_start); capturing != which) {
                capturing = which;
                refused.clear();
            }
            break;
        case PanelAct::give_up: stop_capturing(); break;
        case PanelAct::tap: case PanelAct::hold: case PanelAct::twice: {
            const auto next = act == PanelAct::tap ? Starting::tap : act == PanelAct::hold ? Starting::hold : Starting::twice;
            if (next != settings.starting && fit(settings.shortcuts, next)) set_keys({settings.shortcuts, next});
            break;
        }
        case PanelAct::default_keys:
            restored = Kept{settings.shortcuts, settings.starting};
            set_keys({Settings{}.shortcuts, Settings{}.starting});
            panel->toast(L"Teclas padrão de volta", PanelAct::undo_keys);
            break;
        case PanelAct::undo_keys:
            if (const auto was = std::exchange(restored, std::nullopt)) set_keys(*was), click(Cue::restored);
            panel->untoast();
            break;
        case PanelAct::save_again:
            if (startup_wanted) settings.startup = *startup_wanted;
            if (unkept) remember(editor->look());
            telling = true;
            persist();
            break;
        default: return;
        }
        update_worker();
    }
    // Sem ditado aberto, um rascunho vazio mostra a janela. O microfone continua fechado.
    void see_editor() {
        if (!input.situation().active) open_blank(before());
        if (input.situation().active) editor->enter();
    }
    void open_blank(HWND window) {
        input.open_blank(reinterpret_cast<Id>(window));
        follow(true);
        update_worker();
        explain_refusal();
    }

    // Lê a lista de novo a cada vez, porque a pessoa pode ter mudado o arquivo. Nulo se ligou.
    const wchar_t* listen() {
        const bool on = phrases.reload();
        input.use_commands(phrases.current());
        return on ? nullptr : explain(phrases.flaw());
    }
    // A chave dos comandos, na janela e nos painéis. Diz por que não ligou.
    const wchar_t* switch_voice() {
        const bool on = !input.commands().value_or(false);
        const wchar_t* wrong = nullptr;
        if (on) wrong = listen();
        else input.use_commands({});
        if (wrong) return wrong;
        muted = nullptr;
        editor->voice(on);
        remember(editor->look());
        if (!unkept && panel) panel->saved();
        return nullptr;
    }
    // A ação que a pessoa escolheu para um site ou um programa. Vale da próxima confirmação em diante.
    void choose(const Aim& at, Wish wish) {
        // O campo pode ter mudado com a escolha aberta.
        if (wish.act == Act::send && unsendable(at)) return;
        const bool kept = settle(at.program, at.site.name, wish);
        if (!kept && editor) editor->tell(L"Escolha não guardada. Vale até o Enuncy fechar");
    }

    // Guarda ou tira a ação de um lugar. Falso se não ficou no arquivo.
    bool settle(const std::wstring& program, const std::wstring& site, std::optional<Wish> wish) {
        const bool kept = wish ? profiles.choose(program, site, *wish) : profiles.remove(program, site);
        // O motivo da última recusa era da outra ação.
        if (const auto now = aim(input.draft().serial); !input.delivering() && input.situation().active && now.site.name == site && (!site.empty() || !_wcsicmp(now.program.c_str(), program.c_str()))) input.excuse();
        unlisted = !kept;
        update_worker();
        return kept;
    }

    // Diz por que o último comando não teve efeito.
    void explain_refusal() {
        if (const auto* reason = explain(input.take_refusal()); reason && editor) editor->tell(reason);
    }
    // Pedidos sobre rascunhos. O ID é do rascunho, ou o número do ditado encerrado.
    void manage(Command command, Id id, unsigned generation) {
        if (menu_open) return;
        if (command == Command::panels) return open_panels(PanelPage::review);
        if (command == Command::microphones) return open_panels(PanelPage::audio);
        if (command >= Command::unlearn) {
            answer_lesson(command, id);
            return update_worker();
        }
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
        const bool ours = mine(front);
        if (!input.move(reinterpret_cast<Id>(front == editor->window() ? editor->origin() : ours ? before() : front))) return;
        // Com o editor na frente, o campo só pode ser visto depois que a janela dele voltar.
        if (ours) editor->leave();
        destinations->forget(input.draft().serial);
        follow(true);
    }
    // Os botões da janela pedem as mesmas ações dos atalhos, com as mesmas regras.
    void obey(Command command, unsigned generation) {
        if (command == Command::microphones) return open_panels(PanelPage::audio);
        if (generation != input.generation() || menu_open || !input.situation().active) return;
        if (command == Command::undo || command == Command::redo) {
            if (command == Command::undo ? input.undo() : input.redo()) update_worker();
            return;
        }
        if (command == Command::copy || command == Command::noted) {
            if (command == Command::noted) input.noted();
            else input.excuse();
            update_worker();
            return;
        }
        if (command == Command::rules) {
            if (!editor || !input.rules()) return;
            if (settings.review == Reviewing::direct) {
                editor->notice({Glyph::spark, L"A revisão está em Direto", L"Não há modo para ligar. Escolha um nos painéis", L"Escolher modo", false, {}, Command::panels});
                return;
            }
            const bool on = !editor->look().review;
            editor->review(on);
            remember(editor->look());
            halted = false;
            apply_review();
            update_worker();
            // Dito já ao ligar, para a pessoa não esperar por um revisor que não vem.
            const auto lacking = on && modeling && shell.reviewer ? explain_reviewer(shell.reviewer->state()) : std::wstring{};
            editor->tell(!on ? L"Revisão suspensa. Vale o texto direto" : lacking.empty() ? mode_name(settings.review) + std::wstring(L", para a próxima fala") : lacking + L". Valem as regras locais");
            return;
        }
        if (command == Command::voice) {
            if (!editor || !input.commands()) return;
            const bool on = !*input.commands();
            const auto* wrong = switch_voice();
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
        rebinding = false;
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

    void close(int code, bool asked = true) {
        put_away(asked);
        closing = true;
        input.disable();
        result = code;
        if (menu_open) EndMenu();
        PostQuitMessage(code);
    }

    // O que só existe na tela ou na memória sai pela mão da pessoa, e nunca porque um instalador pediu.
    bool leavable() const {
        return !input.situation().active && input.drafts().empty() && !input.confirming() && !(panel && panel->window() && IsWindowVisible(panel->window())) && !(welcome && welcome->window());
    }

    // Sem a janela do editor, só nos testes manuais dos atalhos e do microfone.
    HMENU plain_menu() const {
        const bool busy = pending.valid();
        const UINT flags = unread ? MF_GRAYED : MF_STRING;
        const auto made = CreatePopupMenu();
        const auto add = [&](bool wanted, UINT state, UINT id, const wchar_t* text) { return !wanted || AppendMenuW(made, state, id, text); };
        if (made && add(true, MF_GRAYED, 0, shell.source ? L"Enuncy — teste local com microfone, sem envio" : L"Enuncy — teste sem áudio ou envio") &&
            add(true, MF_GRAYED, 0, input.status()) && add(true, MF_SEPARATOR, 0, nullptr) && add(busy, MF_GRAYED, 0, L"Salvando preferências…") &&
            add(unread, MF_GRAYED, 0, L"Configuração indisponível ou incompatível") && add(failed, MF_GRAYED, 0, L"Falha ao salvar preferências") &&
            add(true, flags, tray::toggle, settings.suspended ? L"&Retomar atalhos" : L"&Suspender atalhos") &&
            add(true, flags | (settings.require_pause ? MF_CHECKED : 0), tray::pause, L"Exigir &pausa para confirmar") &&
            add(shell.source != nullptr, settings.preview ? MF_CHECKED : MF_STRING, tray::preview, L"&Mostrar prévia durante a fala") &&
            add(true, (preferences && !unread ? MF_STRING : MF_GRAYED) | (settings.startup ? MF_CHECKED : 0), tray::startup, L"&Iniciar com Windows") &&
            add(input.recoverable(), MF_STRING, tray::recover, L"Transcrever trecho sem &detector de fala") &&
            add(input.retained() || input.omitted(), MF_STRING, tray::discard, L"&Descartar trecho sem texto") &&
            add(true, MF_STRING, tray::unload, L"&Liberar auxiliares") && add(true, MF_STRING, tray::quit, L"S&air")) return made;
        if (made) DestroyMenu(made);
        return nullptr;
    }
    void menu(POINT point) {
        if (menu_open) return;
        if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) saved();
        // Antes de o menu passar para a frente.
        const auto origin = before();
        if (point.x == -1 && point.y == -1) {
            NOTIFYICONIDENTIFIER id{sizeof(id), icon.hWnd, icon.uID, {}};
            RECT rect{};
            if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &rect))) point = {rect.left, rect.top};
            else GetCursorPos(&point);
        }
        HMENU made{};
        if (editor) {
            UINT dpi = 96, across = 96;
            GetDpiForMonitor(MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &dpi, &across);
            popup = std::make_unique<TrayMenu>(editor->kit(), compose_tray(tray_facts()), choose_palette(editor->look().theme), dpi);
            made = popup->handle();
        } else made = plain_menu();
        if (!made) {
            popup.reset();
            close(1);
            return;
        }
        menu_open = true;
        SetForegroundWindow(icon.hWnd);
        // Sem a animação do Windows. Quando ela falha, e isso dura até o computador reiniciar, todo menu animado fica branco.
        const auto choice = static_cast<UINT>(TrackPopupMenu(made, TPM_NOANIMATION | TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, icon.hWnd, nullptr));
        if (popup) popup.reset();
        else DestroyMenu(made);
        menu_open = false;
        if (closing) return;
        PostMessageW(icon.hWnd, WM_NULL, 0, 0);
        if (choice == tray::quit) return close(0);
        if (!obey_menu(choice, origin)) shell.notify(NIM_SETFOCUS, &icon);
    }
    // Verdadeiro quando outra janela fica com o teclado.
    bool obey_menu(UINT choice, HWND origin) {
        switch (choice) {
        case tray::begin: case tray::blank:
            if (!editor) return false;
            // O campo em que a pessoa estava volta para a frente antes de qualquer coisa.
            if (origin) shell.hands.raise(origin);
            if (choice == tray::blank) open_blank(origin);
            else if (allowed(Action::start)) {
                execute(Action::start, reinterpret_cast<Id>(origin));
                update_worker();
                explain_refusal();
            }
            return origin != nullptr;
        case tray::panels: open_panels(PanelPage::general); return true;
        case tray::load: input.load(); break;
        case tray::unload: input.unload(); break;
        case tray::discard: input.discard(); break;
        case tray::recover: input.recover(); break;
        case tray::erase: input.forget_closed(); break;
        case tray::unlearn: if (learned) answer_lesson(Command::unlearn, learned->id); break;
        case tray::always: if (doubted) answer_lesson(Command::always, doubted->id); break;
        case tray::never: if (doubted) answer_lesson(Command::never, doubted->id); break;
        case tray::resume: if (stopped) answer_lesson(Command::resume, stopped->id); break;
        case tray::reopen: case tray::withdraw: case tray::drafts:
            if (choice == tray::reopen) input.reopen();
            else if (choice == tray::withdraw) input.withdraw(input.closed());
            else input.open_drafts();
            update_worker();
            explain_refusal();
            return false;
        case tray::preview:
            tune([&] { settings.preview = !settings.preview; });
            break;
        case tray::toggle: case tray::startup: case tray::pause: {
            if (shell.mode == Mode::tray && (!preferences || unread)) return false;
            auto next = settings;
            if (choice == tray::toggle) next.suspended = !settings.suspended;
            if (choice == tray::startup) next.startup = !settings.startup;
            if (choice == tray::pause) next.require_pause = !settings.require_pause;
            if (choice != tray::startup) configure(next);
            else settings.startup = next.startup;
            persist();
            break;
        }
        default: return false;
        }
        update_worker();
        return false;
    }
};

// WH_MOUSE_LL é chamado na thread que instalou o hook.
thread_local Host* receiver = nullptr;

LRESULT CALLBACK mouse_event_proc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && receiver && !receiver->closing &&
        (w == WM_XBUTTONDOWN || w == WM_XBUTTONUP)) {
        const auto button = HIWORD(reinterpret_cast<MSLLHOOKSTRUCT*>(l)->mouseData);
        auto& host = *receiver;
        // Segurando, soltar fecha o microfone. Outra descida sem a subida quer dizer que ela se perdeu.
        const UINT key = button == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
        const auto* hold = host.input.held();
        // Uma troca do jeito de iniciar com a gravação aberta só vale no próximo ditado.
        const bool holding = hold || host.settings.starting == Starting::hold;
        const auto pressed = [](int vk) { return GetAsyncKeyState(vk) < 0; };
        const auto action = host.input.mouse(button, (pressed(VK_CONTROL) ? MOD_CONTROL : 0u) | (pressed(VK_MENU) ? MOD_ALT : 0u) |
            (pressed(VK_SHIFT) ? MOD_SHIFT : 0u) | (pressed(VK_LWIN) || pressed(VK_RWIN) ? MOD_WIN : 0u));
        // A tecla de pausar resolve sozinha a subida perdida. Soltar antes faria o mesmo aperto retomar.
        if (w == WM_XBUTTONUP ? holding : hold && hold->key == key && action != Action::pause) PostMessageW(host.icon.hWnd, released, key, 0);
        if ((button == XBUTTON1 || button == XBUTTON2) &&
            host.buttons.event(button, w == WM_XBUTTONDOWN, [&] {
                // Trocando uma tecla, o botão vai para a janela dos painéis.
                if (host.menu_open || host.capturing >= 0) return false;
                if (!action) return false;
                const auto token = static_cast<WPARAM>(host.input.generation()) << 8;
                return PostMessageW(host.icon.hWnd, shortcut, token | static_cast<unsigned>(*action),
                                    reinterpret_cast<LPARAM>(host.shell.foreground())) != FALSE;
            })) return 1;
    }
    return CallNextHookEx(nullptr, code, w, l);
}

void CALLBACK front_event_proc(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
    if (object == OBJID_WINDOW && receiver) receiver->noticed_front(window);
}

LRESULT CALLBACK dispatch(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        const auto params = reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(params->lpCreateParams));
    }
    auto host = reinterpret_cast<Host*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (host && !host->closing) {
        if (host->popup) {
            if (message == WM_MEASUREITEM && host->popup->measure(*reinterpret_cast<MEASUREITEMSTRUCT*>(l))) return TRUE;
            if (message == WM_DRAWITEM && host->popup->draw(*reinterpret_cast<const DRAWITEMSTRUCT*>(l))) return TRUE;
            if (message == WM_MENUCHAR) if (const auto found = host->popup->letter(LOWORD(w), reinterpret_cast<HMENU>(l))) return *found;
        }
        if (message == released) {
            const auto now = GetTickCount64();
            // O instante em que o botão subiu, e não o em que a mensagem foi atendida.
            if (const auto* hold = host->input.held(); hold && hold->key == w) {
                host->input.let_go(now - std::min<Id>(GetTickCount() - static_cast<DWORD>(GetMessageTime()), 5000));
                host->update_worker();
            }
            return 0;
        }
        if (message == chorded) {
            host->take_key({static_cast<UINT>(l), static_cast<UINT>(w)});
            return 0;
        }
        if (message == listed) {
            {
                std::lock_guard lock(host->lister->mutex);
                host->heard = host->lister->found;
            }
            host->push();
            return 0;
        }
        if (message == stowed) {
            host->update_worker();
            return 0;
        }
        if (message == WM_TIMECHANGE || (message == WM_TIMER && (w == day_timer || w == midnight_timer))) {
            if (host->keeper) host->keeper->daily();
            host->update_worker();
            return 0;
        }
        if (message == weighed) {
            {
                std::lock_guard lock(host->scale->mutex);
                host->burden = host->scale->found;
            }
            host->push();
            return 0;
        }
        if (message == WM_TIMER && w == burden_timer) {
            if (host->weighing()) host->weigh();
            return 0;
        }
        if (message == WM_TIMER && w == level_timer) {
            host->read_level();
            return 0;
        }
        if (message == WM_TIMER && w == list_timer) {
            if (host->listening() && !IsIconic(host->panel->window())) host->list_microphones();
            return 0;
        }
        // Com a tela bloqueada, ninguém vê o microfone aberto por uma tecla presa.
        if (message == WM_WTSSESSION_CHANGE && (w == WTS_SESSION_LOCK || w == WTS_CONSOLE_DISCONNECT || w == WTS_REMOTE_DISCONNECT)) {
            host->hush();
            host->input.let_go(GetTickCount64());
            host->update_worker();
            return 0;
        }
        if (message == shortcut || message == WM_HOTKEY) {
            if (host->menu_open) return 0;
            // Trocando uma tecla, nem as do Enuncy agem. Esc continua com o caminho de baixo.
            if (message == WM_HOTKEY && host->capturing >= 0 && HIWORD(l) != VK_ESCAPE) {
                host->take_key({LOWORD(l), HIWORD(l)});
                return 0;
            }
            const auto focus = host->shell.foreground();
            // A ação vale para a janela em que a tecla chegou, mesmo que a pessoa troque de janela enquanto o Enuncy responde.
            const Id where = host->focus();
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
            // Com os painéis ou as boas-vindas na frente, Esc é deles, e o ditado continua.
            if (message == WM_HOTKEY && action == Action::cancel && focus && ((host->panel && host->panel->window() == focus) || (host->welcome && host->welcome->window() == focus))) {
                PostMessageW(focus, WM_KEYDOWN, VK_ESCAPE, 1);
                return 0;
            }
            if (action && host->allowed(*action)) {
                host->execute(*action, where, true);
                host->update_worker();
                host->explain_refusal();
            }
            return 0;
        }
        if (message == request) {
            const auto command = static_cast<Command>(w & 255);
            if (command >= Command::add && command != Command::noted) host->manage(command, static_cast<Id>(w >> 8), static_cast<unsigned>(l));
            else host->obey(command, static_cast<unsigned>(l));
            return 0;
        }
        if (message == delivered) {
            if (host->input.delivering()) host->input.poll(host->focus());
            host->update_worker();
            return 0;
        }
        if (message == stored) {
            // O menu pode ter recolhido o resultado antes.
            if (host->pending.valid() && w == host->saves) host->saved();
            return 0;
        }
        if (message == greeted) {
            host->accept(static_cast<unsigned>(w));
            if (l) host->open_panels(PanelPage::general);
            return 0;
        }
        if (host->show && message == host->show) {
            host->summon();
            return 0;
        }
        if (message == panel_request) {
            host->answer(static_cast<PanelAct>(w));
            return 0;
        }
        if (message == WM_TIMER && w == progress_timer) {
            host->push();
            return 0;
        }
        if (message == WM_TIMER && w == spare_timer) {
            host->spare();
            return 0;
        }
        // A cor ou o tamanho da barra de tarefas pode ter mudado.
        if (host->local() && (message == WM_SETTINGCHANGE || message == WM_DISPLAYCHANGE || message == WM_DPICHANGED || message == WM_SYSCOLORCHANGE)) {
            host->measure_bar();
            host->badging();
        }
        if (message == checked) {
            host->adopt();
            return 0;
        }
        if (message == WM_TIMER && w == 1) {
            host->watch_hold();
            // Sem indicador, uma retomada que espera a drenagem não abre a fonte.
            if (host->input.resuming() && !host->display()) host->input.stay();
            if (host->input.busy()) host->input.poll(host->focus());
            host->update_worker();
            return 0;
        }
        if (message == WM_POWERBROADCAST) {
            if (w == PBT_APMSUSPEND) {
                host->sleeping = true;
                host->hush();
                host->input.suspend();
                host->update_worker();
            } else if (w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND) {
                host->sleeping = false;
                host->input.wake();
                host->warming = host->settings.preload;
                // O dia pode ter virado enquanto o computador dormia.
                if (host->keeper) host->keeper->daily();
                host->update_worker();
            }
            return TRUE;
        }
        if (message == WM_QUERYENDSESSION) return TRUE;
        if (message == WM_ENDSESSION) {
            if (w) host->close(0, false);
            return 0;
        }
        if (message == WM_CLOSE) {
            host->close(0);
            return 0;
        }
        if (static const auto leave = RegisterWindowMessageW(leave_message); leave && message == leave) {
            if (!host->leavable()) return static_cast<LRESULT>(Leave::staying);
            if (w == 1) host->close(0);
            return static_cast<LRESULT>(Leave::leaving);
        }
        if (message == host->taskbar && host->icon.hWnd) {
            if (host->local()) host->measure_bar();
            if (!host->install() && !host->closing) host->close(1);
            host->badging();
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
    icon.hIcon = LoadIconW(module, MAKEINTRESOURCEW(1));
    if (!icon.hIcon) icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(icon.szTip, L"Enuncy");
    if (host.local()) {
        // O ícone próprio já na primeira vez. O desenho das janelas ainda não existe.
        host.measure_bar();
        Kit kit;
        if (kit.create()) host.drawn = make_tray_icon(kit, TrayIcon::idle, host.bar_size, host.bar_dark);
        if (host.drawn) {
            icon.hIcon = host.drawn;
            host.badge = Host::Badge{TrayIcon::idle, host.bar_size, host.bar_dark};
        }
    }
    HHOOK hook{};
    HWINEVENTHOOK front{};
    bool locked = false;
    if (icon.hIcon && host.install()) {
        if (host.local()) {
            host.look = LookFile(host.shell.look);
            host.profiles = Profiles(host.shell.profiles);
            host.phrases = PhraseFile(host.shell.phrases);
            host.words = WordFile(host.shell.words);
            host.editor = std::make_unique<EditorWindow>();
            host.editor->ask = [window](Command command, unsigned generation) { PostMessageW(window, request, static_cast<WPARAM>(command), generation); };
            host.editor->manage = [window](Command command, Id id, unsigned generation) {
                PostMessageW(window, request, static_cast<WPARAM>(command) | static_cast<WPARAM>(id) << 8, generation);
            };
            // O som é só da palavra que entrou ou da conquista, e nunca com o microfone aberto.
            host.editor->appeared = [&host](Id id) { host.chime(id); };
            host.editor->welcome = [&host](Id id) { return host.still_welcome(id); };
            host.destinations = std::make_unique<Destinations>(host.shell.foreground, host.shell.aiming);
            host.composer.picked = [&host] { return !host.settings.microphone.empty(); };
            host.composer.mode = [&host] { return host.settings.review; };
            host.composer.place = [&host](Id serial) { return host.aim(serial); };
            if (host.shell.engine) host.composer.engine = [&host] { return std::optional(host.lack()); };
            if (host.shell.reviewer) host.composer.reviewer = [&host] {
                const auto why = explain_reviewer(host.shell.reviewer->state());
                return why.empty() ? why : why + L". Vale o texto direto";
            };
            host.composer.strayed = [&host] {
                const auto front = host.shell.foreground();
                return front && !host.mine(front) && reinterpret_cast<Id>(front) != host.input.draft().destination;
            };
            auto hands = host.shell.hands;
            hands.front = host.shell.foreground;
            host.insertion = std::make_unique<Insertion>(hands, host.shell.inserting, [window] { PostMessageW(window, delivered, 0, 0); });
            host.insertion->where = [&host](Id serial) { return host.destinations->find(serial); };
            // Os painéis também saem da frente para o texto chegar ao destino.
            host.insertion->editor = [&host] {
                const auto front = host.shell.foreground();
                return host.panel && front == host.panel->window() && front ? front : host.editor->window();
            };
            // O botão passa a oferecer a cópia sem esperar a próxima conferência.
            host.input.declined = [&host](Id serial, Barrier barrier) {
                if (barrier == Barrier::secret && host.keeper) host.keeper->refuse(serial);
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
            host.editor->keep = [&host](const Look& look) {
                // Antes de gravar, para o som sair junto com a mudança. A próxima volta do relógio pode demorar meio segundo.
                host.cues();
                host.remember(look);
                host.push();
            };
            host.editor->locate = [&host] { return host.destinations->locate(reinterpret_cast<HWND>(host.focus()), 150); };
            if (host.editor->create(host.look.current())) host.indicator = host.editor->window();
            else host.close(1);
        } else if (host.shell.mode == Mode::test) {
            host.indicator = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                L"STATIC", L"", WS_POPUP | WS_VISIBLE | WS_BORDER | SS_CENTER |
                    (host.shell.source ? SS_NOPREFIX : SS_CENTERIMAGE),
                20, 20, host.shell.source ? 900 : 500, host.shell.source ? 84 : 44, nullptr, nullptr, module, nullptr);
            if (!host.indicator) host.close(1);
        }
        if (!host.closing && (host.shell.mode != Mode::tray || (host.preferences && !host.unread))) {
            // No modo local, o revisor fictício nunca entra, porque mudaria o texto de verdade. apply_review decide o real.
            host.input.use_workers(host.shell.mode == Mode::test, host.shell.source != nullptr);
            // Sem a janela do editor não há como reabrir, então nada é guardado.
            host.input.use_drafts(host.editor != nullptr);
            if (host.insertion) host.input.use_target(*host.insertion);
            if (host.editor) host.migrate();
            if (host.editor) host.apply_review();
            if (host.editor) host.follow_words();
            if (host.editor) host.input.use_commands({});
            if (host.editor && host.editor->look().voice) host.muted = host.listen();
            if (host.shell.source) {
                host.line->set(host.shell.source);
                host.input.use_source([line = host.line]() -> std::unique_ptr<CaptureSource> {
                    const auto open = line->get();
                    return open ? open() : nullptr;
                }, {}, host.shell.warm);
            }
            host.follow_power();
            // Sem preferências não há perfil para seguir.
            host.input.use_upkeep(host.local() && host.preferences);
            host.warming = host.settings.preload;
            receiver = &host;
            if (host.editor) {
                host.noticed_front(host.shell.foreground());
                front = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, front_event_proc, 0, 0, WINEVENT_OUTOFCONTEXT);
            }
            if (host.shell.mouse) hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_event_proc, module, 0);
            locked = WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION) != FALSE;
            if (host.shell.mouse && !hook) host.close(1);
            else {
                if (host.editor) {
                    host.keeper = std::make_unique<Keeper>(host.shell.directory, host.shell.vault, [window] { PostMessageW(window, stowed, 0, 0); });
                    host.keeper->learned = [&host] { return host.lore().items; };
                    host.keeper->welcome = [&host] { return host.can_praise(); };
                    // Os rascunhos do disco voltam aqui, sem abrir a janela.
                    host.keeper->apply(host.settings, host.input);
                    SetTimer(window, day_timer, 30 * 60 * 1000, nullptr);
                }
                host.configure(host.settings);
            }
        }
        if (!host.closing && host.local()) {
            for (const auto& folder : {host.shell.engine, host.shell.reviewer})
                if (folder) folder->watch([window] { PostMessageW(window, checked, 0, 0); });
            host.input.inspect([window] { PostMessageW(window, checked, 0, 0); });
            // Só olha tamanhos e datas. Ler tudo, que fora de uma pasta protegida acontece a cada abertura, é de outra thread, e o aviso chega depois.
            if (host.shell.engine) host.shell.engine->ready();
            host.adopt();
        }
        if (!host.closing && host.shell.greet) host.greet();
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
    host.put_away(true);
    host.closing = true;
    receiver = nullptr;
    // A leitura de alguns GB não segura a saída.
    for (const auto& folder : {host.shell.engine, host.shell.reviewer}) if (folder) {
        folder->watch({});
        folder->cancel();
    }
    host.meter.stop();
    if (locked) WTSUnRegisterSessionNotification(window);
    if (hook) UnhookWindowsHookEx(hook);
    if (front) UnhookWinEvent(front);
    host.input.disable();
    host.keeper.reset();
    host.insertion.reset();
    host.destinations.reset();
    if (host.panel) host.panel->closed = {};
    host.panel.reset();
    host.welcome.reset();
    if (host.editor) host.editor.reset();
    else if (host.indicator) DestroyWindow(host.indicator);
    host.shell.notify(NIM_DELETE, &icon);
    if (host.drawn) DestroyIcon(host.drawn);
    DestroyWindow(window);
    return host.result;
}
} // namespace

// Falha quando a área à vista é outra, como a de bloqueio e a do pedido de administrador.
bool desk_reachable() {
    const auto desk = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (desk) CloseDesktop(desk);
    return desk != nullptr;
}

std::wstring show_message(const wchar_t* instance) { return std::wstring(instance) + L".Show"; }

int run_host(Shell shell, Preferences* preferences) {
    HANDLE lock = CreateMutexW(nullptr, FALSE, shell.instance);
    if (!lock) return 1;
    int result = 0;
    if (GetLastError() != ERROR_ALREADY_EXISTS) {
        // A janela do editor segue a escala de cada monitor. Vale para as janelas criadas daqui em diante.
        const auto before = shell.mode != Mode::local ? nullptr : SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Host host{shell, shell.register_message(L"TaskbarCreated")};
        host.preferences = preferences;
        if (shell.mode == Mode::local) host.show = RegisterWindowMessageW(show_message(shell.instance).c_str());
        host.settings.preview = shell.preview;
        if (preferences) {
            host.settings = preferences->current();
            host.unread = !preferences->writable();
        }
        WNDCLASSW wc{};
        wc.lpfnWndProc = dispatch;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
        wc.lpszClassName = window_class;
        result = 1;
        if (host.taskbar && RegisterClassW(&wc)) {
            Core core;
            core.start();
            result = serve(host, wc.hInstance);
            if (host.pending.valid() && !host.pending.get()) result = 1;
            // O que mudou durante a última gravação ainda não está no arquivo.
            if (host.queued && !preferences->save(host.settings)) result = 1;
            core.stop();
            UnregisterClassW(window_class, wc.hInstance);
        }
        if (before) SetThreadDpiAwarenessContext(before);
    } else if (shell.mode == Mode::local) {
        // Já há um aberto nesta sessão. Só ele conhece este nome de mensagem.
        const auto show = RegisterWindowMessageW(show_message(shell.instance).c_str());
        for (HWND other = nullptr; show && (other = FindWindowExW(nullptr, other, window_class, nullptr)) != nullptr;) {
            DWORD process = 0;
            GetWindowThreadProcessId(other, &process);
            AllowSetForegroundWindow(process);
            PostMessageW(other, show, 0, 0);
        }
    }
    CloseHandle(lock);
    return result;
}
} // namespace enuncy
