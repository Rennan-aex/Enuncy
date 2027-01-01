#include "settings.hpp"
#include "site.hpp"
#include <windows.h>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace enuncy;
using namespace std::literals;

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " #condition "\n"; return false; \
} } while (false)

std::string read_bytes(const fs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
}

bool verify(std::string_view scenario, const Profile& profile, HKEY key) {
    auto path = profile.directory / "settings.json";
    Preferences store(profile);
    Settings next;
    CHECK(store.writable() && store.current() == next && !fs::exists(path));
    next.suspended = next.require_pause = true;
    next.shortcuts[0] = "F9";
    next.idle_seconds = -1;
    // Um valor fora dos três perfis é Personalizado.
    next.power = Power::custom;

    // Tema, posição e tamanho da janela do editor, em arquivo separado.
    if (scenario == "look") {
        const auto file = profile.directory / "editor.json";
        CHECK(LookFile(file).current() == Look{} && !fs::exists(file));
        Look look;
        look.theme = Theme::dark;
        look.compact = look.as_left = true;
        look.anchor = std::array{-1200, 40};
        look.width = 720;
        look.height = 300;
        LookFile kept(file);
        CHECK(kept.save(look) && kept.current() == look && LookFile(file).current() == look && !fs::exists(path));
        const auto good = read_bytes(file);
        look.anchor.reset();
        look.theme = Theme::light;
        look.height = 0;
        CHECK(kept.save(look) && LookFile(file).current() == look);
        for (const auto width : {379, 901}) { auto bad = look; bad.width = width; CHECK(!kept.save(bad) && LookFile(file).current() == look); }
        // A revisão ligada fica guardada. Quem nunca ligou continua com o arquivo de antes, e um arquivo antigo vale.
        CHECK(!LookFile(file).current().review && read_bytes(file).find("review") == std::string::npos);
        look.review = true;
        CHECK(kept.save(look) && LookFile(file).current() == look && read_bytes(file).find(R"("review":true)") != std::string::npos);
        look.review = false;
        // Os comandos de voz, do mesmo jeito.
        CHECK(read_bytes(file).find("voice") == std::string::npos);
        look.voice = true;
        CHECK(kept.save(look) && LookFile(file).current() == look && read_bytes(file).find(R"("voice":true)") != std::string::npos);
        look.review = true;
        CHECK(kept.save(look) && LookFile(file).current() == look);
        look.review = look.voice = false;
        // Um arquivo que não se entende fica como está, e a janela usa o padrão.
        for (const auto& bad : {""s, good.substr(0, good.size() / 2), good + "!", std::string(good).replace(11, 1, "2"),
                                std::string(good).replace(good.find("dark"), 4, "azul"), std::string(good).insert(1, R"("unknown":0,)"), std::string(good).insert(1, R"("review":1,)"), std::string(good).insert(1, R"("voice":1,)")}) {
            std::ofstream(file, std::ios::binary) << bad;
            LookFile guarded(file);
            CHECK(guarded.current() == Look{} && !guarded.save(look) && read_bytes(file) == bad);
        }
        LookFile memory;
        CHECK(memory.save(look) && memory.current() == look);
        return true;
    }
    // Frases dos comandos de voz, em um arquivo que só a pessoa escreve.
    if (scenario == "voice") {
        const auto file = profile.directory / "commands.json";
        auto flaw = Phrases::Flaw::empty;
        const auto open = [&] { return read_phrases(file, flaw); };
        auto list = open();
        CHECK(list && flaw == Phrases::Flaw::none && list->all().size() == 8 && list->example() == L"novo parágrafo" && !fs::exists(file));
        CHECK(read_phrases({}, flaw)->all() == list->all());
        const auto write = [&](std::string_view text) { std::ofstream(file, std::ios::binary) << text; };
        const auto full = R"({"version":1,"commands":{"nova linha":"line","novo parágrafo":"paragraph","abre aspas":"open","fecha aspas":"close","novo item":"item","apagar frase":"erase","desfazer":"undo","selecionar tudo":"all"}})"s;
        for (const auto& text : {full, "\xEF\xBB\xBF" + full, full + "\r\n"}) {
            write(text);
            const auto same = open();
            CHECK(same && same->all() == list->all() && read_bytes(file) == text);
        }
        // Só valem as frases do arquivo, e várias podem levar ao mesmo comando.
        write(R"( { "version" : 1 , "commands" : { "Pula  Linha" : "line" , "próxima linha" : "line" } } )");
        list = open();
        CHECK(list && list->all().size() == 2 && list->all().at(L"pula linha") == Say::line && list->all().at(L"proxima linha") == Say::line && list->example() == L"Pula  Linha");
        const auto refused = [&](std::string_view text, Phrases::Flaw why) {
            write(text);
            flaw = Phrases::Flaw::none;
            return !open() && flaw == why && read_bytes(file) == text;
        };
        for (const auto* empty : {R"({"version":1,"commands":{"":"line"}})", R"({"version":1,"commands":{"   ":"line"}})", R"({"version":1,"commands":{"nova linha":"line","":"undo"}})"}) CHECK(refused(empty, Phrases::Flaw::empty));
        // A mesma frase com outra maiúscula, outro acento ou outro espaço, mesmo para o mesmo comando.
        for (const auto* again : {R"("nova linha":"line","nova linha":"undo")", R"("nova linha":"line","NOVA  linha":"line")", R"("novo parágrafo":"paragraph","novo paragrafo":"item")"})
            CHECK(refused(R"({"version":1,"commands":{)"s + again + "}}", Phrases::Flaw::repeated));
        for (const auto& bad : {""s, "{}"s, full + "!", full.substr(0, full.size() - 1), R"({"version":2,"commands":{"nova linha":"line"}})"s, R"({"version":1,"commands":{,}})"s, R"({"version":1,"commands":{"nova linha":"line",}})"s, R"({"version":1})"s,
                                R"({"version":1,"commands":{"enviar":"send"}})"s, R"({"version":1,"commands":{"confirmar":"confirm"}})"s, R"({"version":1,"commands":{"nova linha":line}})"s, R"({"version":1,"commands":{"nova, linha":"line"}})"s,
                                R"({"version":1,"commands":{"literalmente":"line"}})"s, R"({"version":1,"commands":{"nova \xC3":"line"}})"s, std::string(64 * 1024 + 1, ' ') + full}) CHECK(refused(bad, Phrases::Flaw::unreadable));
        // Preso por outro programa, os comandos não ligam com uma lista adivinhada.
        write(full);
        const auto held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(held != INVALID_HANDLE_VALUE && !open() && flaw == Phrases::Flaw::unreadable);
        CloseHandle(held);
        CHECK(open() && std::distance(fs::directory_iterator(profile.directory), {}) == 1);
        return true;
    }
    // Ação de cada programa, em arquivo próprio.
    if (scenario == "profiles") {
        const auto file = profile.directory / "profiles.json";
        Profiles fresh(file);
        CHECK(fresh.lasting() && fresh.action(L"notepad") == Act::insert && fresh.action(L"") == Act::insert && !fs::exists(file));
        CHECK(fresh.choose(L"notepad", {}, Act::copy) && fresh.action(L"notepad") == Act::copy && fresh.action(L"NOTEPAD") == Act::copy && fresh.action(L"notepad2") == Act::insert);
        CHECK(read_bytes(file) == R"({"version":2,"programs":{"notepad":"copy"},"sites":{}})" "\n" && !fs::exists(path));
        // Só o nome do programa e a ação. A escolha de inserir também fica.
        CHECK(fresh.choose(L"Notepad", {}, Act::insert) && fresh.choose(L"Gravação 1", {}, Act::copy) && Profiles(file).action(L"gravação 1") == Act::copy);
        const auto good = read_bytes(file);
        CHECK(good == "{\"version\":2,\"programs\":{\"Grava\xC3\xA7\xC3\xA3o 1\":\"copy\",\"notepad\":\"insert\"},\"sites\":{}}\n" && Profiles(file).lasting());
        // Desfazer nunca é escolha, e uma pasta, um título ou um endereço não são nome de programa.
        CHECK(!fresh.choose(L"notepad", {}, Act::undo) && fresh.action(L"notepad") == Act::insert);
        for (const auto& name : {L""s, LR"(C:\Pasta\notepad)"s, L"a/b"s, L"a:b"s, L"aspas\""s, L"linha\n"s, L"\xD800"s, std::wstring(256, L'a')}) CHECK(!fresh.choose(name, {}, Act::copy) && fresh.action(name) == Act::insert);
        CHECK(read_bytes(file) == good);
        // Outra ordem, espaços e uma lista vazia ainda são o mesmo arquivo.
        std::ofstream(file, std::ios::binary) << R"( { "programs" : { "code" : "copy" } , "version" : 1 } )";
        CHECK(Profiles(file).lasting() && Profiles(file).action(L"code") == Act::copy);
        std::ofstream(file, std::ios::binary) << R"({"version":1,"programs":{}})";
        CHECK(Profiles(file).lasting() && Profiles(file).action(L"code") == Act::insert);
        // O que a pessoa mudou no arquivo com o programa aberto continua lá, e o resto da sessão também.
        std::ofstream(file, std::ios::binary) << R"({"version":1,"programs":{"chrome":"copy"}})";
        CHECK(fresh.choose(L"code", {}, Act::copy) && fresh.action(L"chrome") == Act::copy && fresh.action(L"Gravação 1") == Act::copy);
        CHECK(read_bytes(file) == R"({"version":2,"programs":{"chrome":"copy","code":"copy"},"sites":{}})" "\n");
        // Um arquivo que não se entende fica como está. Tudo é inserir, e a escolha nova só vale até fechar.
        const auto one = R"({"version":1,"programs":{"notepad":"copy"}})"s;
        const auto with = [&](std::string_view from, std::string_view to) { return std::string(one).replace(one.find(from), from.size(), to); };
        for (const auto& bad : {""s, "{}"s, one.substr(0, one.size() - 1), one + "!", with("1", "2"), with("1", "\"1\""), with("copy", "send"), with("copy", "undo"), with("copy", "COPY"), with("\"copy\"", "copy"),
                                with("\"notepad\":\"copy\"", R"("notepad":"copy","Notepad":"insert")"), with("\"notepad\":\"copy\"", R"("chrome":"copy","notepad":"send")"),
                                with("notepad", ""), with("notepad", R"(C:\\notepad)"), with("notepad", "\xC3"), with("{\"version\"", R"({"unknown":0,"version")"), with("{\"version\":1", R"({"version":1,"version":1)"),
                                R"({"programs":{"notepad":"copy"}})"s, R"({"version":1})"s, "\xEF\xBB\xBF" + one, std::string(64 * 1024 + 1, ' ') + one}) {
            std::ofstream(file, std::ios::binary) << bad;
            Profiles guarded(file);
            CHECK(!guarded.lasting() && guarded.action(L"notepad") == Act::insert && guarded.action(L"chrome") == Act::insert);
            CHECK(!guarded.choose(L"code", {}, Act::copy) && !guarded.lasting() && guarded.action(L"code") == Act::copy && read_bytes(file) == bad);
            // Estragado com o programa aberto, também não é substituído.
            CHECK(!fresh.choose(L"code", {}, Act::insert) && !fresh.lasting() && fresh.action(L"chrome") == Act::copy && read_bytes(file) == bad);
            // Consertado, volta a valer.
            std::ofstream(file, std::ios::binary) << one;
            CHECK(guarded.choose(L"code", {}, Act::insert) && guarded.lasting() && guarded.action(L"notepad") == Act::copy);
        }
        // Um arquivo preso por outro programa não é perdido.
        std::ofstream(file, std::ios::binary) << one;
        const auto held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        Profiles waiting(file);
        CHECK(held != INVALID_HANDLE_VALUE && !waiting.lasting() && !waiting.choose(L"code", {}, Act::copy));
        CloseHandle(held);
        CHECK(read_bytes(file) == one && std::distance(fs::directory_iterator(profile.directory), {}) == 1);
        // Cheio, ele não cresce até deixar de ser lido.
        std::string many = R"({"version":1,"programs":{)";
        for (int i = 0; many.size() < 64 * 1024 - 60; ++i) many += "\"programa " + std::to_string(i) + "\":\"copy\",";
        many.back() = '}';
        many += '}';
        std::ofstream(file, std::ios::binary) << many;
        Profiles full(file);
        CHECK(full.lasting() && !full.choose(std::wstring(80, L'z'), {}, Act::copy) && read_bytes(file) == many && Profiles(file).lasting());
        Profiles memory;
        CHECK(memory.choose(L"notepad", {}, Act::copy) && memory.lasting() && memory.action(L"notepad") == Act::copy);
        return true;
    }
    // Sites e envio, na segunda versão do mesmo arquivo.
    if (scenario == "sites") {
        const auto file = profile.directory / "profiles.json";
        const Wish enter{Act::send}, ctrl{Act::send, SendKey::ctrl_enter}, alt{Act::send, SendKey::alt_enter};
        // Um arquivo da primeira versão vale, e só muda quando a pessoa escolhe algo.
        const auto old = R"({"version":1,"programs":{"notepad":"copy","slack":"insert"}})"s;
        std::ofstream(file, std::ios::binary) << old;
        Profiles kept(file);
        CHECK(kept.lasting() && kept.action(L"notepad") == Act::copy && kept.action(L"chrome", L"exemplo.com") == Act::insert && read_bytes(file) == old);
        CHECK(kept.choose(L"chrome", L"exemplo.com", ctrl) && kept.choose(L"slack", {}, alt) && kept.choose(L"chrome", L"127.0.0.1:8080", Act::copy));
        const auto good = R"({"version":2,"programs":{"notepad":"copy","slack":"send:alt+enter"},"sites":{"127.0.0.1:8080":"copy","exemplo.com":"send:ctrl+enter"}})" "\n"s;
        CHECK(read_bytes(file) == good);
        for (const auto& now : {Profiles(file), kept}) {
            // Só o nome exato. Um subdomínio, outra porta ou um nome que contém o outro são outros sites.
            CHECK(now.lasting() && now.action(L"chrome", L"exemplo.com") == ctrl && now.action(L"firefox", L"exemplo.com") == ctrl && now.action(L"chrome", L"127.0.0.1:8080") == Act::copy);
            for (const auto* site : {L"exemplo.com.outro.com", L"outro.exemplo.com", L"www.exemplo.com", L"exemplo.com:8080", L"exemplo.co", L"xexemplo.com", L"127.0.0.1", L"127.0.0.1:80", L"EXEMPLO.com", L""})
                CHECK(now.action(L"chrome", site) == Act::insert);
            CHECK(now.action(L"slack") == alt && now.action(L"slack", L"exemplo.com") == ctrl);
            // O envio de um programa não passa para uma página aberta nele.
            CHECK(now.action(L"slack", L"outro.com") == Act::insert && now.action(L"notepad", L"outro.com") == Act::copy);
        }
        // Um navegador só envia por site, mesmo que o arquivo diga outra coisa.
        CHECK(!kept.choose(L"chrome", {}, enter) && !kept.choose(L"MSEdge", {}, enter) && kept.action(L"chrome") == Act::insert && read_bytes(file) == good);
        std::ofstream(file, std::ios::binary) << R"({"version":2,"programs":{"chrome":"send:enter","notepad":"send:enter"},"sites":{}})";
        CHECK(Profiles(file).lasting() && Profiles(file).action(L"chrome") == Act::insert && Profiles(file).action(L"Chrome", L"exemplo.com") == Act::insert && Profiles(file).action(L"notepad") == enter);
        std::ofstream(file, std::ios::binary) << good;
        for (const auto* site : {L"Exemplo.com", L"exemplo.com/a", L"https://exemplo.com", L"exemplo..com", L".com", L"com.", L"exempl\x043E.com", L"a b", L"exemplo.com:", L"exemplo.com:x", L"exemplo.com:080", L"[::1]"})
            CHECK(!is_site(site) && !kept.choose(L"chrome", site, Act::copy) && kept.action(L"chrome", site) == Act::insert);
        CHECK(!kept.choose(L"chrome", L"exemplo.com", Act::undo) && read_bytes(file) == good);
        // Nada que não se entenda por inteiro vale, nem o envio escrito em um arquivo da primeira versão.
        const auto with = [&](std::string_view from, std::string_view to) { return std::string(good).replace(good.find(from), from.size(), to); };
        for (const auto& bad : {with("2", "1"), with("2", "3"), with("send:ctrl+enter", "send"), with("send:ctrl+enter", "send:enter+ctrl"), with("send:ctrl+enter", "send:shift+ctrl+enter"), with("send:ctrl+enter", "send:win+enter"), with("send:ctrl+enter", "Send:enter"), with("send:alt+enter", "undo"),
                                with("\"exemplo.com\"", "\"Exemplo.com\""), with("\"exemplo.com\"", "\"127.0.0.1:8080\""), with("\"exemplo.com\"", "\"https://exemplo.com\""), with("exemplo", "exempl\xD0\xBE"),
                                R"({"version":2,"programs":{"notepad":"copy"}})"s, R"({"version":2,"sites":{}})"s, R"({"version":2,"programs":{},"sites":{},"sites":{}})"s,
                                R"({"version":1,"programs":{},"sites":{}})"s, R"({"version":1,"programs":{"slack":"send:enter"}})"s, R"({"programs":{"slack":"send:enter"},"sites":{}})"s}) {
            std::ofstream(file, std::ios::binary) << bad;
            Profiles guarded(file);
            CHECK(!guarded.lasting() && guarded.action(L"slack") == Act::insert && guarded.action(L"chrome", L"exemplo.com") == Act::insert && guarded.action(L"notepad") == Act::insert);
            CHECK(!guarded.choose(L"chrome", L"exemplo.com", enter) && guarded.action(L"chrome", L"exemplo.com") == enter && read_bytes(file) == bad);
        }
        // O que está em volta do campo precisa ser uma página só.
        const auto of = [](std::vector<std::wstring> all) { return site_of(all); };
        const Site here{L"exemplo.com", false}, unsure{{}, true}, none{};
        CHECK(of({L"https://exemplo.com/a?b=https://outro.com#c"}) == here && of({L"HTTPS://Exemplo.COM"}) == here && of({L"https://exemplo.com/quadro", L"https://exemplo.com/"}) == here);
        CHECK(of({L"https://exemplo.com.outro.com/exemplo.com"}).name == L"exemplo.com.outro.com" && of({L"http://127.0.0.1:8080/x"}).name == L"127.0.0.1:8080" && of({L"https://exemplo.com:8443/"}) != here);
        for (const auto& all : std::vector<std::vector<std::wstring>>{{L"https://outro.com/", L"https://exemplo.com/"}, {L"https://exemplo.com/", L"https://outro.com/", L"https://exemplo.com/"}, {L"about:srcdoc", L"https://exemplo.com/"},
                {L"about:blank"}, {L"blob:https://exemplo.com/1"}, {L"data:text/html,a", L"https://exemplo.com/"}, {L"javascript:0"}, {L"view-source:https://exemplo.com"}, {L"exemplo.com"}, {L"https:exemplo.com"}, {L"https://"},
                {L"https://exemplo.com@outro.com/"}, {L"https://exemplo.com\\@outro.com/", L"https://outro.com/"}, {L"https://exempl\x043E.com/"}, {L"https://[::1]/"}, {L"app://tela", L"https://exemplo.com/"}, {L"https://exemplo.com/", L"app://tela"}})
            CHECK(of(all) == unsure);
        CHECK(of({L"app://-/index.html"}) == none && of({}) == none);
        for (const auto* name : {L"chrome", L"MSEDGE", L"Firefox", L"brave"}) CHECK(browses(name));
        for (const auto* name : {L"", L"notepad", L"chrome2", L"slack"}) CHECK(!browses(name));
        return true;
    }
    if (scenario == "legacy") {
        auto old = R"({"suspended":true, "version":1})"s;
        std::ofstream(path) << old;
        Preferences migrated(profile);
        Settings expected;
        expected.suspended = true;
        CHECK(migrated.current() == expected && read_bytes(path) == old);
        CHECK(migrated.save(expected));
        CHECK(read_bytes(path).starts_with(R"({"version":3,)"));
        return Preferences(profile).current() == expected;
    }
    CHECK(store.save(next));
    auto good = read_bytes(path);
    CHECK(good == R"({"version":3,"start":"F9","pause":"Mouse4","confirm":"Mouse5","cancel":"Esc","suspended":true,"requirePause":true,"idleSeconds":-1,"startup":false,)"
        R"("microphone":"","review":"direct","preview":true,"power":"custom","engine":"","engineSeal":"","reviewer":"","reviewerSeal":""})" "\n");
    if (scenario == "restart") {
        Preferences again(profile);
        CHECK(again.current() == next);
        for (int seconds : {0, 300, 86400}) {
            next.idle_seconds = seconds;
            CHECK(again.save(next) && Preferences(profile).current() == next);
        }
        return true;
    }
    if (scenario == "invalid") {
        for (auto bad : {""s, good.substr(0, good.size()-2), good+"!", std::string(16385,' '),
                         std::string(good).replace(11,1,"4"),
                         std::string(good).replace(good.find("F9"),2,"Mouse4"),
                         std::string(good).replace(good.find("true"),4,"1"),
                         std::string(good).replace(good.find("-1"),2,"-2"),
                         std::string(good).insert(1,R"("version":2,)"),
                         std::string(good).insert(1,R"("unknown":0,)")}) {
            std::ofstream(path, std::ios::binary) << bad;
            Preferences protected_file(profile);
            CHECK(!protected_file.writable() && protected_file.current() == Settings{});
            CHECK(!protected_file.save(next) && !store.save(next) && read_bytes(path) == bad);
        }
        return true;
    }
    auto count = [key] {
        DWORD values{};
        return RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                &values, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS
               ? values : MAXDWORD;
    };
    CHECK(count() == 0);
    if (scenario == "write_failure") {
        next.idle_seconds = 86401;
        CHECK(!store.save(next));
        next.idle_seconds = 300;
        next.shortcuts[0] = "invalid";
        CHECK(!store.save(next));
        next.shortcuts[0] = "F8";
        next.startup = true;
        HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
        CHECK(lock != INVALID_HANDLE_VALUE);
        bool saved = store.save(next);
        CloseHandle(lock);
        CHECK(!saved && count() == 0 && read_bytes(path) == good);
        CHECK(Preferences(profile).current() == store.current());
        CHECK(std::distance(fs::directory_iterator(profile.directory), fs::directory_iterator{}) == 1);
        return true;
    }
    if (scenario == "startup") {
        next.startup = true;
        CHECK(store.save(next) && store.save(next) && count() == 1);
        wchar_t command[MAX_PATH]{}, exe[MAX_PATH]{};
        DWORD bytes = sizeof(command);
        CHECK(RegGetValueW(key, nullptr, L"Enuncy", RRF_RT_REG_SZ, nullptr, command, &bytes) == ERROR_SUCCESS);
        CHECK(GetModuleFileNameW(nullptr, exe, MAX_PATH) && command == L"\""s + exe + L"\"");
        Preferences again(profile);
        CHECK(again.current() == next);
        // O programa foi removido, com os dados mantidos, e instalado de novo.
        CHECK(RegDeleteValueW(key, L"Enuncy") == ERROR_SUCCESS && count() == 0);
        again.keep_startup();
        wchar_t returned[MAX_PATH]{};
        CHECK(count() == 1 && RegGetValueW(key, nullptr, L"Enuncy", RRF_RT_REG_SZ, nullptr, returned, &(bytes = sizeof(returned))) == ERROR_SUCCESS && command == std::wstring(returned));
        next.startup = false;
        CHECK(again.save(next) && count() == 0 && read_bytes(path) == good);
        again.keep_startup();
        CHECK(count() == 0);
        CHECK(RegSetValueExW(key, L"Enuncy", 0, REG_BINARY, nullptr, 0) == ERROR_SUCCESS);
        next.startup = true;
        CHECK(!again.save(next) && count() == 1 && read_bytes(path) == good);
        // O registro de outra cópia fica como está, mesmo com a escolha ligada.
        CHECK(RegDeleteValueW(key, L"Enuncy") == ERROR_SUCCESS && again.save(next) && count() == 1);
        constexpr wchar_t other[] = L"\"C:\\Outra\\enuncy.exe\"";
        CHECK(RegSetValueExW(key, L"Enuncy", 0, REG_SZ, reinterpret_cast<const BYTE*>(other), sizeof(other)) == ERROR_SUCCESS);
        again.keep_startup();
        CHECK(RegGetValueW(key, nullptr, L"Enuncy", RRF_RT_REG_SZ, nullptr, returned, &(bytes = sizeof(returned))) == ERROR_SUCCESS && std::wstring(returned) == other);
        return true;
    }
    return false;
}

int main(int argc, char** argv) {
    auto name = L"Enuncy B4 " + std::to_wstring(GetCurrentProcessId());
    Profile profile{fs::temp_directory_path() / name, L"Software\\" + name};
    if (argc != 2 || !fs::create_directory(profile.directory)) return 1;
    HKEY key{};
    DWORD disposition{};
    const std::string_view scenario = argv[1];
    if (scenario != "startup" && scenario != "write_failure") {
        bool passed = verify(scenario, profile, nullptr);
        fs::remove_all(profile.directory);
        return !passed;
    }
    auto status = RegCreateKeyExW(HKEY_CURRENT_USER, profile.run_key.c_str(), 0, nullptr,
                        REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &key, &disposition);
    if (status != ERROR_SUCCESS || disposition != REG_CREATED_NEW_KEY) {
        std::cerr << "Isolated registry key unavailable: " << status << '\n';
        if (key) RegCloseKey(key);
        fs::remove(profile.directory);
        return 1;
    }
    bool passed = verify(argv[1], profile, key);
    RegCloseKey(key);
    fs::remove_all(profile.directory);
    return RegDeleteKeyW(HKEY_CURRENT_USER, profile.run_key.c_str()) != ERROR_SUCCESS || !passed;
}
