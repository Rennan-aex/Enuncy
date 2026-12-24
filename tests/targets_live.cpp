// Roteiro de E2 na tela em uso. Só roda com autorização e com a pessoa avisada, porque escreve em outros programas.
// Enter nunca é enviado: a lista de teclas aceitas não o contém. Se outra janela ficar na frente, nada é digitado.
#include "targets.hpp"

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <map>
#include <tlhelp32.h>
#include <psapi.h>

namespace proof {
namespace {
std::map<std::wstring, std::wstring> options;
std::wstring option(const wchar_t* key, const wchar_t* missing = L"") {
    const auto found = options.find(key);
    return found == options.end() ? missing : found->second;
}
int number(const wchar_t* key, int missing) { const auto value = option(key); return value.empty() ? missing : _wtoi(value.c_str()); }
std::vector<std::wstring> split(const std::wstring& text, wchar_t by) {
    std::vector<std::wstring> parts;
    for (std::size_t at = 0; at <= text.size();) {
        const auto end = std::min(text.find(by, at), text.size());
        if (end > at) parts.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return parts;
}
void wait(DWORD ms) { for (const auto end = Clock::now() + std::chrono::milliseconds(ms); Clock::now() < end; Sleep(2)) pump(); }

bool allowed(WORD code) {
    constexpr WORD keys[] = {VK_CONTROL, VK_SHIFT, VK_LEFT, VK_RIGHT, VK_HOME, VK_END, VK_DELETE, VK_BACK, 'A', 'L', 'V', 'U', 'K'};
    return std::find(std::begin(keys), std::end(keys), code) != std::end(keys);
}
INPUT stroke(WORD code, bool up) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = code;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (code >= VK_PRIOR && code <= VK_DELETE ? KEYEVENTF_EXTENDEDKEY : 0);
    return input;
}
bool loose() {
    const auto start = Clock::now();
    for (;;) {
        bool held = false;
        for (const int code : {VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN}) held |= (GetAsyncKeyState(code) & 0x8000) != 0;
        if (!held) return true;
        if (since(start) > 1000) return false;
        Sleep(5);
    }
}
bool press(HWND window, std::initializer_list<WORD> codes, int times = 1) {
    std::vector<INPUT> inputs;
    for (const auto code : codes) if (!allowed(code)) return false;
    for (const auto code : codes) inputs.push_back(stroke(code, false));
    for (auto it = std::rbegin(codes); it != std::rend(codes); ++it) inputs.push_back(stroke(*it, true));
    for (int i = 0; i < times; ++i) {
        if (!loose() || GetForegroundWindow() != window) return false;
        if (SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) != inputs.size()) return false;
        Sleep(4);
    }
    return true;
}
bool type(HWND window, std::wstring_view text) {
    if (text.find_first_of(L"\r\n") != std::wstring_view::npos || !loose()) return false;
    for (std::size_t at = 0; at < text.size(); at += 40) {
        if (GetForegroundWindow() != window) return false;
        std::vector<INPUT> inputs;
        for (const auto c : text.substr(at, 40)) for (const DWORD up : {0ul, static_cast<DWORD>(KEYEVENTF_KEYUP)}) {
            INPUT input{};
            input.type = INPUT_KEYBOARD;
            input.ki.wScan = c;
            input.ki.dwFlags = KEYEVENTF_UNICODE | up;
            inputs.push_back(input);
        }
        if (SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) != inputs.size()) return false;
        Sleep(1);
    }
    return true;
}
bool front(HWND window) {
    if (GetForegroundWindow() == window) return true;
    if (IsIconic(window)) ShowWindow(window, SW_RESTORE);
    // Uma tecla sem função dá a este processo o direito de pedir a frente, como o botão do mouse dá ao Enuncy.
    INPUT nothing[2] = {stroke(0xE8, false), stroke(0xE8, true)};
    SendInput(2, nothing, sizeof(INPUT));
    SetForegroundWindow(window);
    for (const auto start = Clock::now(); since(start) < 1000; Sleep(2)) { pump(); if (GetForegroundWindow() == window) return true; }
    return false;
}
HWND focus_of(HWND window) {
    GUITHREADINFO info{sizeof(info)};
    return GetGUIThreadInfo(GetWindowThreadProcessId(window, nullptr), &info) && info.hwndFocus ? info.hwndFocus : window;
}

std::wstring sample(const std::wstring& kind) {
    if (kind == L"short") return L"Teste do Enuncy com texto inventado";
    if (kind == L"accents") return L"Ação, coração, à tarde, três pães e um avô \xD83D\xDE00 \xD83D\xDC69\x200D\xD83D\xDCBB fim";
    if (kind == L"lines") return L"Primeira linha inventada\nSegunda linha\n\nQuarta linha depois de uma vazia";
    if (kind == L"middle") return L"trecho novo";
    if (kind == L"text") return option(L"text");
    constexpr const wchar_t* words[] = {L"vela", L"barco", L"manhã", L"pedra", L"café", L"janela", L"rio", L"lâmpada", L"nuvem", L"estação"};
    std::wstring text;
    // "300" pede 300 palavras. O texto longo tem 2.000.
    const int count = iswdigit(kind.front()) ? _wtoi(kind.c_str()) : 2000;
    for (int i = 0; i < count; ++i) { if (i) text += L' '; text += words[(i * 7 + i / 10) % 10]; }
    return text;
}
// Consulta de novo até aparecer um campo editável ou protegido.
Refusal settle(Automation& automation, HWND window, Field& field, int limit) {
    for (const auto start = Clock::now();;) {
        const auto refusal = identify(automation, window, focus_of(window), field);
        if (refusal != Refusal::none || field.editable() || since(start) > limit) return refusal;
        wait(25);
    }
}
// Um terminal só mostra a tela inteira. Sem espaços e molduras, conta quantas vezes o texto aparece nela.
std::size_t appears(std::wstring_view screen, std::wstring_view text) {
    const auto bare = [](std::wstring_view from) {
        std::wstring result;
        for (const auto c : from) if (!iswspace(c) && !(c >= 0x2500 && c <= 0x259F)) result += c;
        return result;
    };
    const auto all = bare(screen), one = bare(text);
    std::size_t count = 0;
    for (auto at = all.find(one); at != std::wstring::npos; at = all.find(one, at + one.size())) ++count;
    return count;
}
struct Attempt { std::wstring kind; Path path; std::string outcome; double write{}, taken{-1}, seen{-1}, back{-1}; bool stable = true, clip = true; };

class Bench {
public:
    Automation automation;
    Board board;
    Field field;
    std::wstring empty; // O que o campo vazio informa, como um texto de ajuda.
    bool readable{};
    int limit = number(L"limit", 3000);
    bool screen = number(L"screen", 0) != 0;

    bool open(HWND window) {
        if (!front(window)) { puts("sem foco"); return false; }
        wait(150);
        const auto keys = option(L"focus");
        if (keys == L"ctrl+l" && !press(window, {VK_CONTROL, 'L'})) return false;
        if (keys == L"ctrl+k" && !press(window, {VK_CONTROL, 'K'})) return false;
        if (keys.starts_with(L"id:") && !by_id(window, keys.substr(3))) { puts("campo nao encontrado"); return false; }
        if (keys.starts_with(L"class:") && !by_id(window, keys.substr(6), UIA_ClassNamePropertyId)) { puts("campo nao encontrado"); return false; }
        if (keys.starts_with(L"name:") && !by_id(window, keys.substr(5), UIA_NamePropertyId)) { puts("campo nao encontrado"); return false; }
        wait(300);
        const auto start = Clock::now();
        auto refusal = settle(automation, window, field, 1500);
        // O Firefox só informa o campo certo depois de uma troca de foco com a acessibilidade já ligada.
        if (const auto other = reinterpret_cast<HWND>(static_cast<INT_PTR>(number(L"other", 0))); other && refusal == Refusal::none && !field.editable()) {
            printf("sem campo editavel em %.0f ms, saindo e voltando\n", since(start));
            front(other);
            wait(200);
            front(window);
            refusal = settle(automation, window, field, 3000);
        }
        const auto took = since(start);
        printf("campo: %s em %.0f ms, programa=%ls classe=%ls elemento=%ls tipo=%ld motor=%ls site=%ls documentos=%d texto=%d valor=%d soleitura=%d uia=%d ids=%zu\n",
               name(refusal), took, field.program.c_str(), field.window_class.c_str(), field.element_class.c_str(), field.type, field.framework.c_str(),
               field.site.c_str(), field.documents, field.text, field.value, field.read_only, field.automation, field.runtime.size());
        if (refusal != Refusal::none) return false;
        if (!field.editable()) { puts("nenhum campo editavel, nada foi escrito"); return false; }
        if (const auto program = option(L"exe"); !program.empty() && _wcsicmp(program.c_str(), field.program.c_str())) { puts("programa inesperado"); return false; }
        const auto begin = Clock::now();
        const auto now = content();
        readable = now.has_value();
        empty = now.value_or(L"");
        printf("leitura: %s em %.1f ms, %zu caracteres\n", readable ? "sim" : "nao", since(begin), empty.size());
        return true;
    }
    std::optional<std::wstring> content() { return read(automation, field, option(L"direct") == L"1"); }
    bool by_id(HWND window, const std::wstring& id, PROPERTYID property = UIA_AutomationIdPropertyId) {
        return automation.ask<bool>([=](IUIAutomation* api) {
            ComPtr<IUIAutomationElement> root, found;
            ComPtr<IUIAutomationCondition> condition;
            VARIANT value{};
            value.vt = VT_BSTR;
            value.bstrVal = SysAllocString(id.c_str());
            api->CreatePropertyConditionEx(property, value, PropertyConditionFlags_MatchSubstring, &condition);
            VariantClear(&value);
            return SUCCEEDED(api->ElementFromHandle(window, &root)) && root && SUCCEEDED(root->FindFirst(TreeScope_Descendants, condition.Get(), &found)) &&
                   found && SUCCEEDED(found->SetFocus());
        }, 8000).value_or(false);
    }
    bool clear() {
        const auto how = option(L"clear", L"all");
        if (how == L"none") return true;
        for (int round = 0; round < 3; ++round) {
            // O campo clássico de várias linhas não conhece Ctrl+A.
            if (how == L"message") { SendMessageW(field.focus, EM_SETSEL, 0, -1); replace(field, L""); }
            else if (how == L"line") { if (!press(field.window, {VK_END}) || !press(field.window, {VK_CONTROL, 'U'}, 3)) return false; }
            else if (!press(field.window, {VK_CONTROL, 'A'}) || !press(field.window, {VK_DELETE})) return false;
            if (!readable) { wait(200); return true; }
            for (const auto start = Clock::now(); since(start) < 1500; wait(15)) if (const auto now = content(); now == empty || (screen && now && appears(*now, L"Askanything"))) return true;
        }
        return false;
    }
    bool write(Path path, const std::wstring& text) {
        if (path == Path::message) return replace(field, text);
        if (path == Path::type) return type(field.window, text);
        return board.offer(text) && press(field.window, {VK_CONTROL, 'V'});
    }
    Attempt attempt(Path path, const std::wstring& kind) {
        Attempt a{kind, path, "", 0};
        auto text = sample(kind), expected = plain(text);
        const auto kept = path == Path::paste ? board.keep() : Kept{};
        if (kind == L"middle") {
            // "MEIO" é selecionado e trocado. O que está em volta precisa ficar.
            const std::wstring around = L"antes MEIO depois";
            if (!write(path, around)) { a.outcome = "sem preparo"; return a; }
            for (const auto begin = Clock::now(); readable && since(begin) < 1000 && content() != around;) wait(10);
            wait(100);
            if (!press(field.window, {VK_LEFT}, 7) || !press(field.window, {VK_SHIFT, VK_LEFT}, 4)) { a.outcome = "sem preparo"; return a; }
            wait(120);
            expected = L"antes " + text + L" depois";
        }
        if (const auto refusal = check(automation, field); refusal != Refusal::none) { a.outcome = std::string("recusado: ") + name(refusal); return a; }
        const auto before = content().value_or(L"");
        const auto start = Clock::now();
        if (!write(path, text)) { a.outcome = "nao escreveu"; if (path == Path::paste) board.give_back(kept); return a; }
        a.write = since(start);
        Match match = Match::lost;
        std::wstring last;
        for (const auto sent = Clock::now(); since(sent) < limit; wait(4)) {
            if (!readable) { if (since(sent) > 600) break; continue; }
            if (const auto now = content()) last = *now; else continue;
            match = screen ? (appears(last, expected) == 1 ? Match::whole : appears(last, expected) ? Match::twice : Match::lost) : compare(last, expected, before);
            if (match == Match::whole) { a.seen = since(start); break; }
        }
        if (path == Path::paste && board.taken()) a.taken = std::chrono::duration<double, std::milli>(board.taken_at() - start).count();
        // Uma segunda leitura pega o que muda ou se repete logo depois.
        wait(250);
        if (const auto now = readable ? content() : std::nullopt) {
            last = *now;
            match = screen ? (appears(last, expected) == 1 ? Match::whole : appears(last, expected) ? Match::twice : Match::lost) : compare(last, expected, before);
        }
        if (match != Match::whole) a.seen = -1;
        a.outcome = readable ? name(match) : "nao conferida";
        if (match == Match::other || match == Match::partial) {
            const auto at = static_cast<std::size_t>(std::mismatch(last.begin(), last.end(), expected.begin(), expected.end()).first - last.begin());
            a.outcome += " (" + std::to_string(last.size()) + " de " + std::to_string(expected.size()) + ", difere em " + std::to_string(at) + ")";
        }
        a.stable = check(automation, field) == Refusal::none;
        if (path == Path::paste) {
            const auto begin = Clock::now();
            a.clip = board.give_back(kept) && Board::same(kept, board.keep());
            a.back = since(begin);
        }
        return a;
    }
};

std::string times(std::vector<double> values) {
    std::erase_if(values, [](double v) { return v < 0; });
    if (values.empty()) return "-";
    std::sort(values.begin(), values.end());
    char text[64];
    snprintf(text, sizeof(text), "%.0f / %.0f", values[(values.size() - 1) / 2], values.back());
    return text;
}
Path path_of(const std::wstring& text) { return text == L"message" ? Path::message : text == L"type" ? Path::type : Path::paste; }

int run(HWND window) {
    Bench bench;
    if (!bench.open(window)) return 1;
    if (number(L"expect-empty", 1) && bench.empty.size() > static_cast<std::size_t>(number(L"hint", 0))) { puts("o campo nao esta vazio, nada foi escrito"); return 1; }
    const auto kinds = split(option(L"kinds", L"short,accents,lines,middle,long"), L',');
    int bad = 0;
    for (const auto& way : split(option(L"paths", L"paste"), L',')) {
        const auto path = path_of(way);
        std::map<std::string, int> outcomes;
        std::vector<double> write, taken, seen, back;
        int total = 0, moved = 0, clip = 0, refused = 0;
        for (const auto& kind : kinds) for (int i = 0; i < number(L"reps", 4); ++i) {
            if (path == Path::type && kind == L"lines") continue;
            const auto a = bench.attempt(path, kind);
            printf("%s;%ls;%s;escrita=%.0f;lida=%.0f;vista=%.0f;devolvida=%.0f;mesmo=%d;area=%d\n", name(path), kind.c_str(), a.outcome.c_str(), a.write, a.taken, a.seen, a.back, a.stable, a.clip);
            fflush(stdout);
            if (a.outcome.starts_with("recusado") && ++refused == 3) { puts("tres recusas, roteiro interrompido"); return 1; }
            ++total; ++outcomes[a.outcome]; moved += !a.stable; clip += !a.clip;
            write.push_back(a.write); taken.push_back(a.taken); seen.push_back(a.seen); back.push_back(a.back);
            if (number(L"keep", 0)) return 0;
            if (!bench.clear()) { puts("nao foi possivel limpar, roteiro interrompido"); return 1; }
        }
        printf("== %s: %d tentativas, campo mudou %d, area alterada %d, mediana/pior em ms: escrita %s, lida %s, vista %s, devolvida %s\n",
               name(path), total, moved, clip, times(write).c_str(), times(taken).c_str(), times(seen).c_str(), times(back).c_str());
        for (const auto& [what, count] : outcomes) { printf("   %s: %d\n", what.c_str(), count); bad += what != "inteira"; }
    }
    // Sair para outra janela e voltar ao mesmo campo.
    if (const auto other = reinterpret_cast<HWND>(static_cast<INT_PTR>(number(L"other", 0)))) {
        int same = 0, returned = 0;
        std::vector<double> took;
        for (int i = 0; i < 5; ++i) {
            if (!front(other)) continue;
            wait(200);
            const auto away = check(bench.automation, bench.field);
            const auto start = Clock::now();
            if (away != Refusal::changed || !front(window)) continue;
            ++returned;
            while (check(bench.automation, bench.field) != Refusal::none && since(start) < 1500) wait(5);
            if (check(bench.automation, bench.field) == Refusal::none) { ++same; took.push_back(since(start)); }
        }
        printf("volta: frente %d de 5, mesmo campo %d de 5, mediana/pior %s ms\n", returned, same, times(took).c_str());
    }
    printf("maior intervalo sem atender a janela da prova: %.0f ms, consultas abandonadas: %d\n", bench.automation.longest_gap, bench.automation.abandoned);
    return bad ? 2 : 0;
}

struct Usage { double cpu{}; double memory{}; int processes{}; };
Usage usage(const std::wstring& program) {
    Usage total;
    const auto list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL ok = Process32FirstW(list, &entry); ok; ok = Process32NextW(list, &entry)) {
        if (_wcsicmp(entry.szExeFile, program.c_str())) continue;
        const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process) continue;
        FILETIME made{}, end{}, kernel{}, user{};
        PROCESS_MEMORY_COUNTERS_EX memory{sizeof(memory)};
        if (GetProcessTimes(process, &made, &end, &kernel, &user))
            total.cpu += (ULARGE_INTEGER{{kernel.dwLowDateTime, kernel.dwHighDateTime}}.QuadPart + ULARGE_INTEGER{{user.dwLowDateTime, user.dwHighDateTime}}.QuadPart) / 1e4;
        if (GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory))) total.memory += memory.PrivateUsage / 1048576.0;
        ++total.processes;
        CloseHandle(process);
    }
    CloseHandle(list);
    return total;
}
// Custo da primeira consulta e das seguintes. Só vale em um programa recém-aberto, porque a acessibilidade não desliga depois.
int cost(HWND window) {
    const auto program = option(L"exe");
    const DWORD span = number(L"seconds", 5) * 1000;
    const auto a = usage(program);
    wait(span);
    const auto b = usage(program);
    printf("antes: %.0f ms de CPU em %lu s, %.0f MiB em %d processos\n", b.cpu - a.cpu, span / 1000, b.memory, b.processes);
    Bench bench;
    if (!bench.open(window)) return 1;
    wait(span);
    const auto c = usage(program);
    printf("ligando: %.0f ms de CPU, %.0f MiB\n", c.cpu - b.cpu, c.memory);
    std::vector<double> reads;
    for (int i = 0; i < 50; ++i) { const auto start = Clock::now(); bench.content(); reads.push_back(since(start)); wait(20); }
    const auto d = usage(program);
    wait(span);
    const auto e = usage(program);
    printf("50 leituras: %.0f ms de CPU, mediana/pior %s ms\ndepois: %.0f ms de CPU em %lu s, %.0f MiB em %d processos\n", d.cpu - c.cpu, times(reads).c_str(), e.cpu - d.cpu, span / 1000, e.memory, e.processes);
    return 0;
}
// Janelas de um programa. O título só aparece se contiver o trecho pedido.
int list() {
    EnumWindows([](HWND window, LPARAM) -> BOOL {
        if (!IsWindowVisible(window)) return TRUE;
        Field f;
        wchar_t type[128]{}, title[512]{};
        DWORD process{};
        GetWindowThreadProcessId(window, &process);
        const auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
        wchar_t path[1024]{};
        DWORD size = ARRAYSIZE(path);
        if (handle) { QueryFullProcessImageNameW(handle, 0, path, &size); CloseHandle(handle); }
        const std::wstring_view all(path);
        const auto program = std::wstring(all.substr(all.rfind(L'\\') + 1));
        if (_wcsicmp(program.c_str(), option(L"exe").c_str())) return TRUE;
        GetClassNameW(window, type, ARRAYSIZE(type));
        GetWindowTextW(window, title, ARRAYSIZE(title));
        const auto part = option(L"title");
        const bool matches = !part.empty() && std::wstring_view(title).find(part) != std::wstring_view::npos;
        printf("%lld %ls pid=%lu %s\n", static_cast<long long>(reinterpret_cast<INT_PTR>(window)), type, process, part.empty() ? "" : matches ? "titulo confere" : "outro titulo");
        return TRUE;
    }, 0);
    return 0;
}
// Campos editáveis da janela, sem conteúdo.
int tree(HWND window) {
    Automation automation;
    const auto lines = automation.ask<std::vector<std::wstring>>([window](IUIAutomation* api) {
        std::vector<std::wstring> result;
        ComPtr<IUIAutomationElement> root;
        ComPtr<IUIAutomationCondition> condition;
        ComPtr<IUIAutomationElementArray> all;
        VARIANT yes{};
        yes.vt = VT_BOOL;
        yes.boolVal = VARIANT_TRUE;
        api->CreatePropertyCondition(UIA_IsKeyboardFocusablePropertyId, yes, &condition);
        if (FAILED(api->ElementFromHandle(window, &root)) || !root || FAILED(root->FindAll(TreeScope_Descendants, condition.Get(), &all)) || !all) return result;
        int count{};
        all->get_Length(&count);
        for (int i = 0; i < count; ++i) {
            ComPtr<IUIAutomationElement> e;
            all->GetElement(i, &e);
            CONTROLTYPEID type{};
            e->get_CurrentControlType(&type);
            if (type != UIA_EditControlTypeId && type != UIA_ComboBoxControlTypeId && type != UIA_GroupControlTypeId && type != UIA_DocumentControlTypeId) continue;
            BOOL holds{};
            e->get_CurrentHasKeyboardFocus(&holds);
            BSTR id{}, kind{}, label{};
            e->get_CurrentAutomationId(&id);
            e->get_CurrentClassName(&kind);
            if (type != UIA_DocumentControlTypeId && type != UIA_GroupControlTypeId) e->get_CurrentName(&label);
            result.push_back(std::to_wstring(type) + (holds ? L" COM FOCO" : L"") + L" id=" + (id ? id : L"") + L" classe=" + std::wstring(kind ? kind : L"").substr(0, 60) + L" rotulo=" + std::wstring(label ? label : L"").substr(0, 60));
            SysFreeString(id); SysFreeString(kind); SysFreeString(label);
        }
        return result;
    }, 20000);
    if (!lines) { puts("sem resposta"); return 1; }
    for (const auto& line : *lines) printf("%ls\n", line.c_str());
    return 0;
}
// Só a consulta e a decisão, sem escrever. Serve para senha, administrador e programa travado.
int probe(HWND window) {
    Automation automation;
    Field f;
    const bool in_front = front(window);
    wait(100);
    const auto start = Clock::now();
    const auto refusal = settle(automation, window, f, 5000);
    const auto took = since(start);
    printf("%s em %.0f ms, na frente=%d elevado=%d senha=%d, leitura %s, maior intervalo %.0f ms\n", name(refusal), took, in_front, f.elevated, f.secret,
           read(automation, f) || read(automation, f, true) ? "feita" : "nao feita", automation.longest_gap);
    return 0;
}
// Um terminal de teste. Mostra o que chega ao colar, sem executar nada.
int terminal() {
    const auto input = GetStdHandle(STD_INPUT_HANDLE), output = GetStdHandle(STD_OUTPUT_HANDLE);
    const bool bracketed = number(L"bracketed", 1) != 0;
    SetConsoleTitleW(L"Enuncy terminal de teste");
    SetConsoleMode(input, ENABLE_VIRTUAL_TERMINAL_INPUT);
    SetConsoleMode(output, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    if (bracketed) WriteConsoleW(output, L"\x1b[?2004h", 8, nullptr, nullptr);
    puts("Terminal de teste do Enuncy. Nada e executado.");
    fflush(stdout);
    FILE* log{};
    _wfopen_s(&log, option(L"out").c_str(), L"w");
    if (!log) return 1;
    for (const auto end = Clock::now() + std::chrono::seconds(number(L"seconds", 60)); Clock::now() < end;) {
        if (WaitForSingleObject(input, 100) != WAIT_OBJECT_0) continue;
        INPUT_RECORD records[256];
        DWORD count{};
        ReadConsoleInputW(input, records, 256, &count);
        for (DWORD i = 0; i < count; ++i) if (records[i].EventType == KEY_EVENT && records[i].Event.KeyEvent.bKeyDown && records[i].Event.KeyEvent.uChar.UnicodeChar) {
            const auto c = records[i].Event.KeyEvent.uChar.UnicodeChar;
            fprintf(log, "%04x ", c);
            if (c >= 32) WriteConsoleW(output, &c, 1, nullptr, nullptr);
        }
        fflush(log);
    }
    fclose(log);
    return 0;
}
int board() {
    Board own;
    const auto kept = own.keep();
    printf("area: %zu formatos guardados em %.1f ms, %zu sem copia\n", kept.items.size(), kept.ms, kept.lost.size());
    for (const auto& lost : kept.lost) printf("  sem copia: %ls\n", lost.c_str());
    if (!own.offer(L"texto inventado")) return 1;
    wait(100);
    const auto start = Clock::now();
    const bool back = own.give_back(kept);
    const auto took = since(start);
    printf("devolvida=%d igual=%d em %.1f ms\n", back, Board::same(kept, own.keep()), took);
    return 0;
}
} // namespace

int live(int argc, wchar_t** argv) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const std::wstring_view command = argv[1];
    for (int i = 2; i < argc; ++i) if (const auto* cut = wcschr(argv[i], L'=')) options[std::wstring(argv[i], static_cast<std::size_t>(cut - argv[i]))] = cut + 1;
    const auto window = reinterpret_cast<HWND>(static_cast<INT_PTR>(number(L"window", 0)));
    int result = 2;
    if (command == L"live-list") result = list();
    else if (command == L"live-tree") result = tree(window);
    else if (command == L"live-run") result = run(window);
    else if (command == L"live-cost") result = cost(window);
    else if (command == L"live-probe") result = probe(window);
    else if (command == L"live-terminal") result = terminal();
    else if (command == L"live-board") result = board();
    fflush(stdout);
    return result;
}
} // namespace proof
