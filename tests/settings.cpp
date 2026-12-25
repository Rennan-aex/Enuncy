#include "settings.hpp"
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

    // Tema, posição e tamanho da janela do editor, em arquivo separado.
    if (scenario == "look") {
        const auto file = profile.directory / "editor.json";
        CHECK(LookFile(file).current() == Look{} && !fs::exists(file));
        Look look;
        look.theme = Theme::dark;
        look.compact = true;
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
        // Um arquivo que não se entende fica como está, e a janela usa o padrão.
        for (const auto& bad : {""s, good.substr(0, good.size() / 2), good + "!", std::string(good).replace(11, 1, "2"),
                                std::string(good).replace(good.find("dark"), 4, "azul"), std::string(good).insert(1, R"("unknown":0,)"), std::string(good).insert(1, R"("review":1,)")}) {
            std::ofstream(file, std::ios::binary) << bad;
            LookFile guarded(file);
            CHECK(guarded.current() == Look{} && !guarded.save(look) && read_bytes(file) == bad);
        }
        LookFile memory;
        CHECK(memory.save(look) && memory.current() == look);
        return true;
    }
    // Ação de cada programa, em arquivo próprio.
    if (scenario == "profiles") {
        const auto file = profile.directory / "profiles.json";
        Profiles fresh(file);
        CHECK(fresh.lasting() && fresh.action(L"notepad") == Act::insert && fresh.action(L"") == Act::insert && !fs::exists(file));
        CHECK(fresh.choose(L"notepad", Act::copy) && fresh.action(L"notepad") == Act::copy && fresh.action(L"NOTEPAD") == Act::copy && fresh.action(L"notepad2") == Act::insert);
        CHECK(read_bytes(file) == R"({"version":1,"programs":{"notepad":"copy"}})" "\n" && !fs::exists(path));
        // Só o nome do programa e a ação. A escolha de inserir também fica.
        CHECK(fresh.choose(L"Notepad", Act::insert) && fresh.choose(L"Gravação 1", Act::copy) && Profiles(file).action(L"gravação 1") == Act::copy);
        const auto good = read_bytes(file);
        CHECK(good == "{\"version\":1,\"programs\":{\"Grava\xC3\xA7\xC3\xA3o 1\":\"copy\",\"notepad\":\"insert\"}}\n" && Profiles(file).lasting());
        // Enviar e desfazer nunca são escolha, e uma pasta, um título ou um endereço não são nome de programa.
        for (const auto act : {Act::send, Act::undo}) CHECK(!fresh.choose(L"notepad", act) && fresh.action(L"notepad") == Act::insert);
        for (const auto& name : {L""s, LR"(C:\Pasta\notepad)"s, L"a/b"s, L"a:b"s, L"aspas\""s, L"linha\n"s, L"\xD800"s, std::wstring(256, L'a')}) CHECK(!fresh.choose(name, Act::copy) && fresh.action(name) == Act::insert);
        CHECK(read_bytes(file) == good);
        // Outra ordem, espaços e uma lista vazia ainda são o mesmo arquivo.
        std::ofstream(file, std::ios::binary) << R"( { "programs" : { "code" : "copy" } , "version" : 1 } )";
        CHECK(Profiles(file).lasting() && Profiles(file).action(L"code") == Act::copy);
        std::ofstream(file, std::ios::binary) << R"({"version":1,"programs":{}})";
        CHECK(Profiles(file).lasting() && Profiles(file).action(L"code") == Act::insert);
        // O que a pessoa mudou no arquivo com o programa aberto continua lá, e o resto da sessão também.
        std::ofstream(file, std::ios::binary) << R"({"version":1,"programs":{"chrome":"copy"}})";
        CHECK(fresh.choose(L"code", Act::copy) && fresh.action(L"chrome") == Act::copy && fresh.action(L"Gravação 1") == Act::copy);
        CHECK(read_bytes(file) == R"({"version":1,"programs":{"chrome":"copy","code":"copy"}})" "\n");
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
            CHECK(!guarded.choose(L"code", Act::copy) && !guarded.lasting() && guarded.action(L"code") == Act::copy && read_bytes(file) == bad);
            // Estragado com o programa aberto, também não é substituído.
            CHECK(!fresh.choose(L"code", Act::insert) && !fresh.lasting() && fresh.action(L"chrome") == Act::copy && read_bytes(file) == bad);
            // Consertado, volta a valer.
            std::ofstream(file, std::ios::binary) << one;
            CHECK(guarded.choose(L"code", Act::insert) && guarded.lasting() && guarded.action(L"notepad") == Act::copy);
        }
        // Um arquivo preso por outro programa não é perdido.
        std::ofstream(file, std::ios::binary) << one;
        const auto held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        Profiles waiting(file);
        CHECK(held != INVALID_HANDLE_VALUE && !waiting.lasting() && !waiting.choose(L"code", Act::copy));
        CloseHandle(held);
        CHECK(read_bytes(file) == one && std::distance(fs::directory_iterator(profile.directory), {}) == 1);
        // Cheio, ele não cresce até deixar de ser lido.
        std::string many = R"({"version":1,"programs":{)";
        for (int i = 0; many.size() < 64 * 1024 - 60; ++i) many += "\"programa " + std::to_string(i) + "\":\"copy\",";
        many.back() = '}';
        many += '}';
        std::ofstream(file, std::ios::binary) << many;
        Profiles full(file);
        CHECK(full.lasting() && !full.choose(std::wstring(80, L'z'), Act::copy) && read_bytes(file) == many && Profiles(file).lasting());
        Profiles memory;
        CHECK(memory.choose(L"notepad", Act::copy) && memory.lasting() && memory.action(L"notepad") == Act::copy);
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
        CHECK(read_bytes(path).starts_with(R"({"version":2,)"));
        return Preferences(profile).current() == expected;
    }
    CHECK(store.save(next));
    auto good = read_bytes(path);
    CHECK(good == R"({"version":2,"start":"F9","pause":"Mouse4","confirm":"Mouse5","cancel":"Esc","suspended":true,"requirePause":true,"idleSeconds":-1,"startup":false})" "\n");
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
        for (auto bad : {""s, good.substr(0, good.size()-2), good+"!", std::string(4097,' '),
                         std::string(good).replace(11,1,"3"),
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
        next.startup = false;
        CHECK(again.save(next) && count() == 0 && read_bytes(path) == good);
        CHECK(RegSetValueExW(key, L"Enuncy", 0, REG_BINARY, nullptr, 0) == ERROR_SUCCESS);
        next.startup = true;
        CHECK(!again.save(next) && count() == 1 && read_bytes(path) == good);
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
