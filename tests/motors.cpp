// A proteção da pasta dos motores: o que é conferido a cada abertura, o que fica preso e de onde uma biblioteca pode vir.
// Só arquivos pequenos e inventados. "time <fala> <revisor>" mede com os de verdade, fora do CTest, e só os lê.
#include "local.hpp"

#include <shlobj.h>
#include <windows.h>
#include <winioctl.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using namespace enuncy;
namespace fs = std::filesystem;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s (erro %lu)\n", __LINE__, #expr, GetLastError()); return __LINE__; } } while (false)

int check_swap(const fs::path& root);

namespace {
const std::vector<EngineFile> files{{L"cuda\\a.dll", 16, "9c5729595fb287cc2a2256280448bbe706c0a866f0372515c7483de2af4e6532"},
    {L"m.bin", 32, "c62e4615bd39e222572f3a1bf7c2132ea1e65b17ec805047bd6b2842c593493f"}};

void write(const fs::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }
std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
void fill(const fs::path& root) {
    fs::create_directories(root / L"cuda");
    for (const auto& file : files) write(root / file.name, std::string(static_cast<std::size_t>(file.bytes), 'x'));
}
FolderState settled(FolderCheck& one, int limit_ms = 5000) {
    one.ready();
    for (int i = 0; i < limit_ms && one.state() == FolderState::checking; ++i) Sleep(1);
    return one.state();
}
// Como mklink /J, que não pede administrador.
bool junction(const fs::path& link, const fs::path& to) {
    auto command = L"cmd /c mklink /J \"" + link.wstring() + L"\" \"" + to.wstring() + L"\" >nul";
    STARTUPINFOW info{sizeof info};
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &child)) return false;
    WaitForSingleObject(child.hProcess, INFINITE);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return fs::exists(link);
}
bool always(const fs::path&, const std::vector<EngineFile>&) { return true; }

int check_hold(const fs::path& root) {
    const auto folder = root / L"motor", other = root / L"outro", spare = root / L"reserva.bin";
    fill(folder);
    fill(other);
    write(spare, std::string(32, 'y'));
    const auto model = folder / L"m.bin";
    // O que outro programa tentaria. Nada muda, e o Windows diz que o arquivo está em uso.
    const auto locked = [&] {
        const auto busy = [](BOOL done) { return !done && (GetLastError() == ERROR_SHARING_VIOLATION || GetLastError() == ERROR_ACCESS_DENIED); };
        const auto open = CreateFileW(model.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        const bool refused = open == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION;
        if (open != INVALID_HANDLE_VALUE) CloseHandle(open);
        return refused && busy(DeleteFileW(model.c_str())) && busy(MoveFileW(model.c_str(), (root / L"tirado.bin").c_str())) &&
            busy(MoveFileExW(spare.c_str(), model.c_str(), MOVEFILE_REPLACE_EXISTING)) && busy(CopyFileW(spare.c_str(), model.c_str(), FALSE)) &&
            busy(MoveFileW((folder / L"cuda").c_str(), (folder / L"cuda2").c_str())) && busy(MoveFileW(folder.c_str(), (root / L"motor2").c_str())) &&
            read(model) == std::string(32, 'x');
    };
    {
        FolderCheck check(folder, files);
        CHECK(check.repeats() && settled(check) == FolderState::ready && check.accepted() && locked());
        // Quem só lê continua lendo. O motor lê assim.
        CHECK(read(model).size() == 32);
        // A data não faz parte do que fica preso, e mudá-la não pede outra leitura nem derruba o motor.
        fs::last_write_time(model, fs::last_write_time(model) + std::chrono::seconds(5));
        CHECK(check.ready() && check.state() == FolderState::ready && check.lasting() && locked());
        // Conferir de novo lê com tudo preso.
        check.again();
        CHECK(settled(check) == FolderState::ready && locked());
        // Outra pasta escolhida: a anterior serve ao ditado em curso, e continua presa até a nova ser aceita.
        const auto before = check.lasting();
        check.choose(other);
        CHECK(check.lasting() == before && locked() && settled(check) == FolderState::ready && check.lasting() != before);
        CHECK(MoveFileExW(spare.c_str(), model.c_str(), MOVEFILE_REPLACE_EXISTING) && read(model) == std::string(32, 'y'));
        CHECK(!DeleteFileW((other / L"m.bin").c_str()));
        // Uma pasta recusada não fica presa, e a última aceita continua valendo.
        check.choose(folder);
        CHECK(settled(check) == FolderState::refused && !check.accepted() && check.lasting() && DeleteFileW(model.c_str()));
        CHECK(!DeleteFileW((other / L"m.bin").c_str()));
    }
    // Fechado o programa, tudo se solta.
    CHECK(DeleteFileW((other / L"m.bin").c_str()));
    return 0;
}

int check_links(const fs::path& root) {
    const auto folder = root / L"motor", aside = root / L"fora", link = root / L"atalho";
    fill(folder);
    fill(aside);
    // Uma subpasta que leva a outro lugar, mesmo com os arquivos certos.
    fs::remove_all(folder / L"cuda");
    CHECK(junction(folder / L"cuda", aside / L"cuda"));
    {
        FolderCheck check(folder, files);
        CHECK(settled(check) == FolderState::refused && check.flaw() == FolderFlaw::other && !check.accepted());
    }
    RemoveDirectoryW((folder / L"cuda").c_str());
    fill(folder);
    // Um atalho no caminho serve, mas o motor recebe o lugar verdadeiro. Mudar o atalho depois não muda o que ele abre.
    CHECK(junction(link, folder));
    FolderCheck check(link, files);
    CHECK(settled(check) == FolderState::ready);
    const auto place = check.accepted();
    CHECK(place && fs::equivalent(*place, folder) && place->filename() == L"motor" && check.folder() == link);
    CHECK(RemoveDirectoryW(link.c_str()) && junction(link, aside));
    CHECK(check.accepted() == place && check.lasting() == place && !DeleteFileW((folder / L"m.bin").c_str()));
    // Um arquivo com dois nomes no disco: nem pelo outro nome dá para escrever nele.
    CHECK(CreateHardLinkW((root / L"nome.bin").c_str(), (folder / L"m.bin").c_str(), nullptr));
    write(root / L"nome.bin", std::string(32, 'y'));
    CHECK(read(folder / L"m.bin") == std::string(32, 'x'));
    return 0;
}

int check_guard(const fs::path& root) {
    fill(root);
    CHECK(!guarded_folder(root, files) && !guarded_folder({}, files) && !guarded_folder(L"C:\\", files));
    PWSTR found = nullptr;
    CHECK(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, KF_FLAG_DEFAULT, nullptr, &found)));
    const fs::path programs = found;
    CoTaskMemFree(found);
    // Um arquivo que todo Windows tem lá. Quem é administrador pode mudar tudo, e para ele a pasta não está protegida.
    const auto real = programs / L"Internet Explorer";
    const std::vector<EngineFile> one{{L"iexplore.exe", 0}};
    if (fs::exists(real / one[0].name)) CHECK(guarded_folder(real, one) == !IsUserAnAdmin());
    CHECK(!guarded_folder(real, {{L"nada.bin", 0}}));
    CHECK(!guarded_folder(programs / L".." / programs.filename() / real.filename(), one));
    CHECK(!guarded_folder(fs::path(programs.native() + L" 2") / L"Enuncy", one));
    // Um atalho de fora para dentro ainda pode mudar.
    const auto link = root / L"atalho";
    CHECK(junction(link, real) && !guarded_folder(link, one));
    RemoveDirectoryW(link.c_str());

    // Protegida, uma conferência guardada vale por tamanho e data, e nada fica preso.
    std::string seal;
    const auto model = root / L"m.bin";
    {
        FolderCheck check(root, files, {}, {{}, always});
        CHECK(!check.repeats() && settled(check) == FolderState::ready && check.accepted() == root);
        seal = check.seal();
    }
    FolderCheck kept(root, files, seal, {{}, always});
    CHECK(kept.ready() && !kept.percent() && kept.lasting() == root);
    write(model, std::string(32, 'y'));
    fs::last_write_time(model, fs::last_write_time(model) + std::chrono::seconds(5));
    CHECK(!kept.lasting() && !kept.ready() && settled(kept) == FolderState::refused);
    return 0;
}

int check_installed(const fs::path& root) {
    const auto installed = root / L"instalada", chosen = root / L"escolhida";
    fill(installed);
    fill(chosen);
    const EnginePlace place{installed};
    FolderCheck check({}, files, {}, place);
    CHECK(check.folder() == installed && settled(check) == FolderState::ready && check.seal().size() == 64);
    // A da pessoa vence, mesmo quando não serve.
    FolderCheck own(chosen, files, {}, place);
    CHECK(own.folder() == chosen && settled(own) == FolderState::ready);
    own.choose(root / L"nada");
    CHECK(settled(own) == FolderState::refused && own.flaw() == FolderFlaw::absent && own.folder() == root / L"nada");
    own.choose({});
    CHECK(own.folder() == installed && settled(own) == FolderState::ready);
    // Sem nenhuma, nada é inventado.
    FolderCheck none({}, files);
    CHECK(none.state() == FolderState::none && !none.ready());
    return 0;
}

// Uma biblioteca plantada na pasta do motor, com o nome de uma que o Windows ou o programa entrega.
int check_planted(const fs::path& root) {
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    const auto beside = fs::path(self).parent_path();
    fs::create_directories(root);
    fs::copy_file(beside / L"package_loader/needs_runtime.dll", root / L"needs_runtime.dll");
    write(root / L"runtime_double.dll", "plantada");
    Modules modules;
    CHECK(modules.open(root, {{L"needs_runtime.dll", 0}}) == EngineStatus::ready);
    int (*answer)() = nullptr;
    CHECK(modules.find(answer, "asked_answer") && answer() == 140);
    wchar_t from[32768];
    CHECK(GetModuleFileNameW(GetModuleHandleW(L"runtime_double.dll"), from, 32768) && fs::equivalent(from, beside / L"runtime_double.dll"));
    return 0;
}

// Quanto a conferência leva, como na abertura do programa. Com os arquivos fora da memória do Windows, e de novo com eles nela.
int measure(const fs::path& speech, const fs::path& reviewer) {
    for (const bool cold : {true, false}) {
        const auto start = GetTickCount64();
        const auto fala = engine_check(speech, {});
        const auto revisor = reviewer_check(reviewer, {});
        if (cold) {
            // Abrir sem a memória do Windows tira dela o que estava guardado.
            const auto drop = [](const fs::path& path) {
                const auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, nullptr);
                if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
            };
            for (const auto& folder : {speech, reviewer})
                for (const auto& entry : fs::recursive_directory_iterator(folder)) if (entry.is_regular_file()) drop(entry.path());
        }
        const auto asked = GetTickCount64();
        fala->ready();
        const auto returned = GetTickCount64();
        CHECK(settled(*fala, 300000) == FolderState::ready);
        const auto first = GetTickCount64();
        CHECK(settled(*revisor, 300000) == FolderState::ready);
        const auto second = GetTickCount64();
        std::printf("%s: fala %.1f s, revisor %.1f s, pedido devolvido em %llu ms, preparo %llu ms\n", cold ? "primeira vez" : "de novo",
            (first - asked) / 1000., (second - first) / 1000., returned - asked, asked - start);
        std::fflush(stdout);
    }
    return 0;
}
} // namespace

int wmain(int count, wchar_t** values) {
    const std::wstring scenario = count > 1 ? values[1] : L"";
    if (scenario == L"time" && count == 4) return measure(values[2], values[3]);
    const auto root = fs::temp_directory_path() / (L"Enuncy motores ação " + scenario + L" " + std::to_wstring(GetCurrentProcessId()));
    struct Clean {
        const fs::path& root;
        ~Clean() { std::error_code ignored; fs::remove_all(root, ignored); }
    } clean{root};
    std::error_code ignored;
    fs::remove_all(root, ignored);
    fs::create_directories(root);
    if (scenario == L"swap") return check_swap(root);
    if (scenario == L"hold") return check_hold(root);
    if (scenario == L"links") return check_links(root);
    if (scenario == L"guard") return check_guard(root);
    if (scenario == L"installed") return check_installed(root);
    if (scenario == L"planted") return check_planted(root);
    return 2;
}
