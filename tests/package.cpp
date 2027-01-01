// O pacote do programa: lista exata, bibliotecas pedidas, versão, procedência e inventário de licenças.
// scripts/package.cmake monta a pasta e chama "folder". Os motores de verdade só são lidos por "engines", a pedido.
#include "engine_files.hpp"
#include "llama_engine.hpp"
#include "whisper_engine.hpp"

#include <windows.h>
#include <softpub.h>
#include <wintrust.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace enuncy;
namespace fs = std::filesystem;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace {
using Names = std::set<std::string>;
using Problems = std::vector<std::string>;

// A pasta do produto. scripts/package.cmake copia estes mesmos nomes.
const Names programs{"enuncy.exe", "enuncy_whisper.exe", "enuncy_llama.exe"};
const Names runtimes{"msvcp140.dll", "msvcp140_atomic_wait.dll", "vcruntime140.dll", "vcruntime140_1.dll", "vcomp140.dll"};
const Names papers{"LICENSE.txt", "AVISOS.txt"};
// O que vem com o Windows 11. Um nome novo reprova até alguém conferir de onde ele vem.
const Names windows{"advapi32.dll", "bcrypt.dll", "crypt32.dll", "d2d1.dll", "d3d11.dll", "dcomp.dll", "dwmapi.dll", "dwrite.dll", "dxgi.dll",
    "gdi32.dll", "imm32.dll", "kernel32.dll", "normaliz.dll", "ole32.dll", "oleaut32.dll", "pdh.dll", "psapi.dll", "shcore.dll", "shell32.dll", "userenv.dll",
    "uiautomationcore.dll", "user32.dll", "version.dll", "winmm.dll", "wtsapi32.dll"};
// Vem com o driver da placa NVIDIA, que é um requisito do computador.
const Names driver{"nvcuda.dll"};

std::string lower(std::string text) {
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return text;
}

Names package() {
    Names all = programs;
    all.insert(runtimes.begin(), runtimes.end());
    all.insert(papers.begin(), papers.end());
    return all;
}

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

std::string plain(std::string text) {
    std::erase(text, '\r');
    return text;
}

// Um executável aberto só para leitura. Nada dele é executado.
class Image {
    HANDLE file_ = INVALID_HANDLE_VALUE, map_ = nullptr;
    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    const IMAGE_NT_HEADERS64* head_ = nullptr;

    template<class T>
    const T* at(std::size_t offset) const {
        return offset <= size_ && size_ - offset >= sizeof(T) ? reinterpret_cast<const T*>(data_ + offset) : nullptr;
    }
    std::size_t offset(DWORD address) const {
        auto section = IMAGE_FIRST_SECTION(head_);
        for (WORD i = 0; i < head_->FileHeader.NumberOfSections; ++i, ++section)
            if (address >= section->VirtualAddress && address - section->VirtualAddress < section->SizeOfRawData)
                return address - section->VirtualAddress + section->PointerToRawData;
        return size_;
    }
    std::string name(DWORD address) const {
        std::string text;
        for (auto i = offset(address); i < size_ && data_[i]; ++i) text += static_cast<char>(data_[i]);
        return lower(text);
    }

public:
    explicit Image(const fs::path& path) {
        file_ = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        LARGE_INTEGER size{};
        if (file_ == INVALID_HANDLE_VALUE || !GetFileSizeEx(file_, &size)) return;
        map_ = CreateFileMappingW(file_, nullptr, PAGE_READONLY, 0, 0, nullptr);
        data_ = map_ ? static_cast<const std::uint8_t*>(MapViewOfFile(map_, FILE_MAP_READ, 0, 0, 0)) : nullptr;
        if (!data_) return;
        size_ = static_cast<std::size_t>(size.QuadPart);
        const auto dos = at<IMAGE_DOS_HEADER>(0);
        const auto head = dos && dos->e_magic == IMAGE_DOS_SIGNATURE ? at<IMAGE_NT_HEADERS64>(static_cast<std::size_t>(dos->e_lfanew)) : nullptr;
        if (head && head->Signature == IMAGE_NT_SIGNATURE && head->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64) head_ = head;
    }
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    ~Image() {
        if (data_) UnmapViewOfFile(data_);
        if (map_) CloseHandle(map_);
        if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
    }

    bool valid() const { return head_ != nullptr; }

    // As pedidas ao abrir e as pedidas só no uso.
    Names imports() const {
        Names all;
        const auto& entries = head_->OptionalHeader.DataDirectory;
        if (const auto from = entries[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress)
            for (auto i = offset(from);; i += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
                const auto entry = at<IMAGE_IMPORT_DESCRIPTOR>(i);
                if (!entry || !entry->Name) break;
                all.insert(name(entry->Name));
            }
        if (const auto from = entries[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT].VirtualAddress)
            for (auto i = offset(from);; i += sizeof(IMAGE_DELAYLOAD_DESCRIPTOR)) {
                const auto entry = at<IMAGE_DELAYLOAD_DESCRIPTOR>(i);
                if (!entry || !entry->DllNameRVA) break;
                all.insert(name(entry->DllNameRVA));
            }
        return all;
    }

    // Informação de depuração leva o caminho do computador que compilou.
    bool symbols() const {
        const auto& entry = head_->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
        const auto from = offset(entry.VirtualAddress);
        for (std::size_t i = 0; entry.VirtualAddress && i < entry.Size / sizeof(IMAGE_DEBUG_DIRECTORY); ++i)
            if (const auto debug = at<IMAGE_DEBUG_DIRECTORY>(from + i * sizeof(IMAGE_DEBUG_DIRECTORY)); debug && debug->Type == IMAGE_DEBUG_TYPE_CODEVIEW) return true;
        return false;
    }
};

// Nomes a mais e a menos. Uma subpasta também é um nome a mais.
Problems names(const fs::path& folder) {
    Problems found;
    auto left = package();
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const auto name = utf8(it->path().filename());
        if (!left.erase(name) || !it->is_regular_file() || it->is_symlink()) found.push_back("a mais: " + name);
    }
    if (error) found.push_back("pasta ilegível");
    for (const auto& name : left) found.push_back("falta: " + name);
    return found;
}

// O que ninguém entrega. beside são os arquivos que estarão à mão.
Problems missing(const std::string& who, const Names& asked, const Names& beside, bool card) {
    Problems found;
    for (const auto& name : asked)
        if (!name.starts_with("api-ms-win-") && !windows.contains(name) && !beside.contains(name) && !(card && driver.contains(name)))
            found.push_back(who + " pede " + name);
    return found;
}

struct Engine {
    std::string kind, file;
    Names asked;
};

// tests/engine_imports.txt guarda o que os motores pedem, porque eles não estão no repositório.
std::vector<Engine> engines() {
    std::vector<Engine> all;
    std::istringstream lines(plain(read(fs::path(ENUNCY_ROOT) / "tests/engine_imports.txt")));
    for (std::string line; std::getline(lines, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        Engine engine;
        words >> engine.kind >> engine.file;
        for (std::string word; words >> word;) engine.asked.insert(word);
        all.push_back(std::move(engine));
    }
    return all;
}

// O arquivo do motor, sem a pasta cuda.
std::string bare(const EngineFile& file) { return utf8(fs::path(file.name).filename()); }

const std::map<std::string, std::vector<EngineFile>>& sets() {
    static const std::map<std::string, std::vector<EngineFile>> all{
        {"fala", whisper_setup(L"C:\\x", L"turbo").files.libraries}, {"revisor", llama_setup(L"C:\\x").libraries}};
    return all;
}

// As bibliotecas dos motores, com só estas na pasta do programa.
Problems engine_problems(const Names& folder) {
    Problems found;
    for (const auto& engine : engines()) {
        auto beside = folder;
        for (const auto& file : sets().at(engine.kind)) beside.insert(lower(bare(file)));
        for (auto& problem : missing(engine.kind + "/" + engine.file, engine.asked, beside, true)) found.push_back(std::move(problem));
    }
    return found;
}

std::string text_of(const std::vector<char>& block, const wchar_t* key) {
    wchar_t* value{};
    UINT size{};
    const auto path = std::wstring(L"\\StringFileInfo\\041604B0\\") + key;
    return VerQueryValueW(block.data(), path.c_str(), reinterpret_cast<void**>(&value), &size) && size ? utf8(value) : std::string{};
}

// Vazio se as propriedades são as do produto.
std::string version_problem(const fs::path& path) {
    const auto name = utf8(path.stem());
    const auto size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
    std::vector<char> block(size);
    VS_FIXEDFILEINFO* fixed{};
    UINT length{};
    if (!size || !GetFileVersionInfoW(path.c_str(), 0, size, block.data()) ||
        !VerQueryValueW(block.data(), L"\\", reinterpret_cast<void**>(&fixed), &length)) return name + " sem versão";
    int part[3]{};
    if (sscanf_s(ENUNCY_VERSION, "%d.%d.%d", part, part + 1, part + 2) != 3 || fixed->dwFileVersionMS != static_cast<DWORD>(MAKELONG(part[1], part[0])) ||
        fixed->dwFileVersionLS != static_cast<DWORD>(MAKELONG(0, part[2])) || fixed->dwProductVersionMS != fixed->dwFileVersionMS ||
        text_of(block, L"FileVersion") != ENUNCY_VERSION || text_of(block, L"ProductVersion") != ENUNCY_VERSION) return name + " com outra versão";
    if (text_of(block, L"ProductName") != "Enuncy" || text_of(block, L"CompanyName") != "Rennan" || !text_of(block, L"FileDescription").starts_with("Enuncy") ||
        text_of(block, L"OriginalFilename") != name + ".exe" || text_of(block, L"LegalCopyright") != "Copyright (c) 2026 Rennan. Licença MIT.") return name + " com outros dados";
    return {};
}

// Quantos tamanhos tem o ícone que o Windows mostra. Zero sem ícone.
int icon_sizes(const fs::path& path) {
    const auto module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) return 0;
    const auto found = FindResourceW(module, MAKEINTRESOURCEW(1), RT_GROUP_ICON);
    const auto loaded = found ? LoadResource(module, found) : nullptr;
    const auto* head = loaded ? static_cast<const WORD*>(LockResource(loaded)) : nullptr;
    const int count = head && SizeofResource(module, found) >= 6 ? head[2] : 0;
    FreeLibrary(module);
    return count;
}

// Assinatura inteira e da Microsoft: o arquivo saiu do Visual Studio sem mudança. Não consulta a rede.
bool from_microsoft(const fs::path& path) {
    WINTRUST_FILE_INFO file{sizeof file, path.c_str()};
    WINTRUST_DATA data{sizeof data};
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const auto none = static_cast<HWND>(INVALID_HANDLE_VALUE);
    bool good = WinVerifyTrust(none, &action, &data) == ERROR_SUCCESS;
    if (good) {
        const auto provider = WTHelperProvDataFromStateData(data.hWVTStateData);
        const auto signer = provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : nullptr;
        const auto certificate = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
        wchar_t owner[256]{};
        char organization[] = szOID_ORGANIZATION_NAME;
        good = certificate && CertGetNameStringW(certificate->pCert, CERT_NAME_ATTR_TYPE, 0, organization, owner, 256) > 1 &&
            std::wstring_view(owner) == L"Microsoft Corporation";
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(none, &action, &data);
    return good;
}

// Um caminho deste computador no arquivo, em letras de um ou de dois bytes.
bool tells_path(const std::string& data) {
    const auto text = lower(data);
    std::string narrow;
    for (const auto c : text) if (c) narrow += c;
    for (const std::string folder : {ENUNCY_ROOT, ENUNCY_BUILD, "C:/Users/"}) {
        auto forward = lower(folder), back = forward;
        std::replace(back.begin(), back.end(), '/', '\\');
        for (const auto& path : {forward, back})
            if (text.find(path) != text.npos || narrow.find(path) != narrow.npos) return true;
    }
    return false;
}

Problems whole(const fs::path& folder) {
    auto found = names(folder);
    Names here;
    for (const auto& name : package())
        if (fs::exists(folder / name)) here.insert(lower(name));
    const auto add = [&](Problems more) { found.insert(found.end(), more.begin(), more.end()); };
    for (const auto& name : here) {
        const bool program = programs.contains(name);
        if (!program && !runtimes.contains(name)) continue;
        const auto path = folder / name;
        const Image image(path);
        if (!image.valid()) {
            found.push_back(name + " não é um executável x64");
            continue;
        }
        add(missing(name, image.imports(), here, false));
        if (program) {
            if (const auto problem = version_problem(path); !problem.empty()) found.push_back(name + ": " + problem);
            if (image.symbols()) found.push_back(name + " com símbolos");
            if (tells_path(read(path))) found.push_back(name + " com um caminho deste computador");
        } else if (!from_microsoft(path)) found.push_back(name + " sem a assinatura da Microsoft");
    }
    add(engine_problems(here));
    for (const auto& name : papers)
        if (plain(read(folder / name)) != plain(read(fs::path(ENUNCY_ROOT) / (name == "LICENSE.txt" ? "LICENSE" : name)))) found.push_back(name + " diferente do repositório");
    return found;
}

int report(const Problems& found) {
    for (const auto& problem : found) std::fprintf(stderr, "%s\n", problem.c_str());
    return found.empty() ? 0 : 1;
}

fs::path beside() {
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    return fs::path(self).parent_path();
}

int check_names() {
    const auto folder = fs::temp_directory_path() / (L"Enuncy pacote ação " + std::to_wstring(GetCurrentProcessId()));
    struct Clean {
        const fs::path& folder;
        ~Clean() { std::error_code ignored; fs::remove_all(folder, ignored); }
    } clean{folder};
    fs::create_directories(folder);
    const auto put = [&](const std::string& name) { std::ofstream(folder / name) << "x"; };
    CHECK(names(folder).size() == package().size() && package().size() == 10);
    for (const auto& name : package()) put(name);
    CHECK(names(folder).empty());
    for (const auto& name : package()) {
        fs::remove(folder / name);
        CHECK(names(folder) == Problems{"falta: " + name});
        put(name);
    }
    for (const std::string name : {"enuncy_speech.exe", "enuncy_review.exe", "package_tests.exe", "enuncy.pdb", "msvcp140d.dll", "SHA256.txt", "settings.json"}) {
        put(name);
        CHECK(names(folder) == Problems{"a mais: " + name});
        fs::remove(folder / name);
    }
    fs::create_directory(folder / "motores");
    CHECK(names(folder) == Problems{"a mais: motores"});
    CHECK(!names(folder / "nada").empty());
    return 0;
}

int check_libraries() {
    // Os executáveis desta compilação. Em Debug as bibliotecas são outras, e só as de Release vão no pacote.
#ifdef NDEBUG
    for (const auto& name : programs) {
        const Image image(beside() / name);
        CHECK(image.valid() && image.imports().contains("kernel32.dll") && image.imports().contains("vcruntime140.dll"));
        CHECK(report(missing(name, image.imports(), runtimes, false)) == 0);
        CHECK(missing(name, image.imports(), {}, false).size() >= 2);
    }
#endif
    // A tabela cobre cada biblioteca dos dois motores, na ordem e uma vez só.
    const auto table = engines();
    std::size_t row = 0;
    for (const auto kind : {"fala", "revisor"})
        for (const auto& file : sets().at(kind)) {
            CHECK(row < table.size() && table[row].kind == kind && table[row].file == bare(file));
            ++row;
        }
    CHECK(row == table.size() && row == 17);
    // Cada uma só pede as que vêm antes dela na lista. O carregador não procura na pasta do motor.
    for (std::size_t i = 0; i < table.size(); ++i)
        for (auto later = i + 1; later < table.size() && table[later].kind == table[i].kind; ++later) CHECK(!table[i].asked.contains(lower(table[later].file)));
    CHECK(report(engine_problems(runtimes)) == 0);
    // Sem cada uma das que os motores pedem, o teste acusa. O motor de fala não abre sem VCOMP140.dll.
    for (const std::string name : {"msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll", "vcomp140.dll"}) {
        auto less = runtimes;
        less.erase(name);
        const auto found = engine_problems(less);
        CHECK(std::any_of(found.begin(), found.end(), [&](const auto& problem) { return problem.starts_with("fala/") && problem.ends_with(" pede " + name); }));
    }
    CHECK(missing("x", {"nova.dll", "api-ms-win-crt-heap-l1-1-0.dll", "nvcuda.dll"}, {}, false) == (Problems{"x pede nova.dll", "x pede nvcuda.dll"}));
    return 0;
}

// Com os motores de verdade. Fora do CTest.
int check_engines(const fs::path& speech, const fs::path& reviewer) {
    for (const auto& engine : engines()) {
        const Image image((engine.kind == "fala" ? speech : reviewer) / "cuda" / engine.file);
        CHECK(image.valid());
        auto asked = image.imports();
        std::erase_if(asked, [](const auto& name) { return name.starts_with("api-ms-win-"); });
        if (asked != engine.asked) std::fprintf(stderr, "%s/%s\n", engine.kind.c_str(), engine.file.c_str());
        CHECK(asked == engine.asked);
    }
    std::printf("%zu bibliotecas dos motores conferidas.\n", engines().size());
    return 0;
}

int check_versions() {
    CHECK(std::string(ENUNCY_VERSION) == "1.0.0");
    for (const auto& name : programs) {
        const auto problem = version_problem(beside() / name);
        if (!problem.empty()) std::fprintf(stderr, "%s\n", problem.c_str());
        CHECK(problem.empty() && icon_sizes(beside() / name) == 9);
    }
    CHECK(!icon_sizes(beside() / "enuncy_speech.exe"));
    CHECK(!version_problem(beside() / "enuncy_speech.exe").empty());
    return 0;
}

// Uma linha por arquivo, com origem, versão, SHA-256, licença e decisão.
int check_inventory() {
    std::vector<std::vector<std::string>> rows;
    std::istringstream lines(plain(read(fs::path(ENUNCY_ROOT) / "docs/benchmarks/licencas.md")));
    for (std::string line; std::getline(lines, line);) {
        if (!line.starts_with("| `")) continue;
        std::vector<std::string> cells;
        std::istringstream row(line.substr(1));
        for (std::string cell; std::getline(row, cell, '|');) {
            const auto from = cell.find_first_not_of(' ');
            cells.push_back(from == cell.npos ? "" : cell.substr(from, cell.find_last_not_of(' ') - from + 1));
        }
        rows.push_back(std::move(cells));
    }
    const auto find = [&](const std::string& name) {
        const auto same = [&](const auto& row) { return row[0] == "`" + name + "`"; };
        const auto it = std::find_if(rows.begin(), rows.end(), same);
        const bool good = std::count_if(rows.begin(), rows.end(), same) == 1 && it->size() == 6 &&
            std::none_of(it->begin(), it->end(), [](const auto& cell) { return cell.empty(); });
        if (!good) std::fprintf(stderr, "inventário: %s\n", name.c_str());
        return good ? *it : std::vector<std::string>{};
    };
    std::size_t known = 0;
    for (const auto& name : package()) {
        const auto row = find(name);
        CHECK(!row.empty() && row[5].starts_with("Vai no pacote"));
        CHECK(!runtimes.contains(name) || (row[1].find("https://") != row[1].npos && row[3].size() == 66));
        ++known;
    }
    const auto engine = [&](const std::string& folder, const EngineFile& file) {
        auto name = folder + "/" + utf8(file.name);
        std::replace(name.begin(), name.end(), '\\', '/');
        const auto row = find(name);
        ++known;
        return !row.empty() && row[1].find("https://") != row[1].npos && row[3] == "`" + file.sha256 + "`" && row[5].starts_with("Fora do que é publicado");
    };
    const auto speech = whisper_setup(L"C:\\x", L"turbo").files;
    const auto reviewer = llama_setup(L"C:\\x");
    for (const auto& file : speech.libraries) CHECK(engine("fala", file));
    for (const auto& file : reviewer.libraries) CHECK(engine("revisor", file));
    CHECK(engine("fala", speech.model) && engine("fala", speech.detector) && engine("revisor", reviewer.model));
    CHECK(known == rows.size() && known == 30);

    // Os avisos levam o texto inteiro das licenças do que foi compilado junto, e o nome de cada biblioteca da Microsoft.
    const fs::path root = ENUNCY_ROOT;
    const auto notices = plain(read(root / "AVISOS.txt"));
    for (const auto project : {"whisper.cpp", "llama.cpp"}) {
        const auto license = plain(read(root / "third_party" / project / "LICENSE"));
        CHECK(license.size() > 1000 && notices.find(license) != notices.npos);
    }
    for (const auto& name : runtimes) CHECK(notices.find(name) != notices.npos);
    CHECK(plain(read(root / "LICENSE")).starts_with("MIT License\n\nCopyright (c) 2026 Rennan\n"));
    return 0;
}

// O motor fica em outra pasta e pede uma biblioteca que só está ao lado do programa.
int check_loader() {
    const auto folder = beside();
    CHECK(fs::exists(folder / "runtime_double.dll") && !fs::exists(folder / "package_loader/runtime_double.dll"));
    Modules modules;
    CHECK(modules.open(folder / "package_loader", {{L"needs_runtime.dll", 0}}) == EngineStatus::ready);
    int (*answer)() = nullptr;
    CHECK(modules.find(answer, "asked_answer") && answer() == 140);
    return 0;
}
} // namespace

int wmain(int count, wchar_t** values) {
    const std::wstring scenario = count > 1 ? values[1] : L"";
    if (scenario == L"folder" && count == 3) return report(whole(values[2]));
    if (scenario == L"engines" && count == 4) return check_engines(values[2], values[3]);
    if (scenario == L"names") return check_names();
    if (scenario == L"libraries") return check_libraries();
    if (scenario == L"versions") return check_versions();
    if (scenario == L"inventory") return check_inventory();
    if (scenario == L"loader") return check_loader();
    return 2;
}
