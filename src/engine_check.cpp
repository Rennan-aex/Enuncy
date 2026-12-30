#include "engine_check.hpp"

#include <bcrypt.h>
#include <shlobj.h>
#include <algorithm>
#include <cwctype>
#include <system_error>
#include <utility>

namespace enuncy {
namespace {
// SHA-256 do próprio Windows.
class Digest {
    BCRYPT_HASH_HANDLE hash_{};
    bool good_ = BCRYPT_SUCCESS(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &hash_, nullptr, 0, nullptr, 0, 0));
public:
    Digest() = default;
    Digest(const Digest&) = delete;
    Digest& operator=(const Digest&) = delete;
    ~Digest() { if (hash_) BCryptDestroyHash(hash_); }
    void add(const void* data, ULONG size) {
        good_ = good_ && BCRYPT_SUCCESS(BCryptHashData(hash_, static_cast<PUCHAR>(const_cast<void*>(data)), size, 0));
    }
    // Em hexadecimal. Vazio se algo falhou, e vazio nunca é igual a um hash esperado.
    std::string text() {
        UCHAR bytes[32]{};
        if (!good_ || !BCRYPT_SUCCESS(BCryptFinishHash(hash_, bytes, sizeof(bytes), 0))) return {};
        std::string result;
        for (const auto byte : bytes) for (const auto half : {byte >> 4, byte & 15}) result += "0123456789abcdef"[half];
        return result;
    }
};

struct File {
    HANDLE handle = INVALID_HANDLE_VALUE;
    explicit File(const std::filesystem::path& path)
        // Preso para escrita e troca enquanto é lido.
        : handle(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)) {}
    File(File&& other) noexcept : handle(std::exchange(other.handle, INVALID_HANDLE_VALUE)) {}
    File& operator=(File&&) = delete;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};

// O caminho de um arquivo aberto, sem atalho nenhum. Vazio se ele está em outro computador ou em uma unidade sem letra.
std::filesystem::path place_of(HANDLE handle) {
    std::wstring text(32768, 0);
    text.resize(GetFinalPathNameByHandleW(handle, text.data(), static_cast<DWORD>(text.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS));
    if (!text.starts_with(L"\\\\?\\")) return {};
    std::filesystem::path path(text.substr(4));
    if (!local_folder(path)) return {};
    return path;
}
bool same(std::wstring_view one, std::wstring_view other) {
    return CompareStringOrdinal(one.data(), static_cast<int>(one.size()), other.data(), static_cast<int>(other.size()), TRUE) == CSTR_EQUAL;
}

// Esta conta pode mudar o arquivo, a pasta ou as permissões deles. O que não dá para saber conta como sim.
bool changeable(const std::filesystem::path& path) {
    for (const DWORD right : {DWORD{FILE_WRITE_DATA}, DWORD{FILE_APPEND_DATA}, DWORD{FILE_WRITE_ATTRIBUTES}, DWORD{FILE_DELETE_CHILD}, DWORD{DELETE}, DWORD{WRITE_DAC}, DWORD{WRITE_OWNER}}) {
        const auto handle = CreateFileW(path.c_str(), right, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
            return true;
        }
        if (GetLastError() != ERROR_ACCESS_DENIED) return true;
    }
    const auto found = GetFileAttributesW(path.c_str());
    return found == INVALID_FILE_ATTRIBUTES || (found & FILE_ATTRIBUTE_REPARSE_POINT);
}
} // namespace

struct FolderCheck::Hold {
    std::vector<File> files;
    std::filesystem::path place;
};

bool guarded_folder(const std::filesystem::path& folder, const std::vector<EngineFile>& files) {
    PWSTR found = nullptr;
    const bool known = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, KF_FLAG_DEFAULT, nullptr, &found));
    const std::filesystem::path programs = known ? found : L"";
    CoTaskMemFree(found);
    // Do caminho escrito, e não do verdadeiro: um atalho de fora para dentro ainda poderia mudar.
    auto up = folder.lexically_normal();
    if (!up.has_filename()) up = up.parent_path();
    if (!known || !same(up.native(), std::filesystem::path(folder).make_preferred().native())) return false;
    for (; !same(up.native(), programs.native()); up = up.parent_path())
        if (up == up.parent_path() || changeable(up)) return false;
    return !changeable(programs) && std::ranges::none_of(files, [&](const EngineFile& file) {
        const auto path = folder / file.name;
        return changeable(path) || changeable(path.parent_path());
    });
}

bool local_folder(const std::filesystem::path& folder) {
    const auto& path = folder.native();
    if (path.size() < 3 || path[0] > 127 || !std::iswalpha(path[0]) || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return false;
    const wchar_t root[]{path[0], L':', L'\\', 0};
    // Uma letra também pode ser uma pasta de outro computador.
    return GetDriveTypeW(root) != DRIVE_REMOTE;
}

FolderCheck::FolderCheck(std::filesystem::path folder, std::vector<EngineFile> files, std::string seal, EnginePlace place)
    : files_(std::move(files)), place_(std::move(place)), folder_(folder.empty() ? place_.installed : std::move(folder)), accepted_(std::move(seal)),
      state_(folder_.empty() ? FolderState::none : local_folder(folder_) ? FolderState::waiting : FolderState::foreign) {}

FolderCheck::~FolderCheck() = default;

bool FolderCheck::shielded() const {
    if (!shield_) shield_ = place_.guarded(folder_, files_);
    return *shield_;
}

bool FolderCheck::repeats() const {
    std::lock_guard lock(mutex_);
    return !shielded();
}

std::string FolderCheck::seal() const {
    std::lock_guard lock(mutex_);
    return accepted_;
}

void FolderCheck::watch(std::function<void()> ended) {
    std::lock_guard lock(mutex_);
    ended_ = std::move(ended);
}

std::filesystem::path FolderCheck::folder() const {
    std::lock_guard lock(mutex_);
    return folder_;
}

std::optional<SYSTEMTIME> FolderCheck::when() const {
    std::lock_guard lock(mutex_);
    return when_;
}

void FolderCheck::cancel() {
    std::lock_guard lock(mutex_);
    thread_.request_stop();
    // A anterior ainda está parando, e a pasta nova desistiu antes de começar.
    if (running_ && state_ == FolderState::waiting) state_ = FolderState::cancelled;
}

void FolderCheck::choose(std::filesystem::path folder, std::string seal) {
    std::lock_guard lock(mutex_);
    thread_.request_stop();
    ++turn_;
    folder_ = folder.empty() ? place_.installed : std::move(folder.make_preferred());
    shield_.reset();
    accepted_ = std::move(seal);
    rejected_.clear();
    when_.reset();
    percent_ = 0;
    flaw_ = FolderFlaw::none;
    changed_ = false;
    state_ = folder_.empty() ? FolderState::none : local_folder(folder_) ? FolderState::waiting : FolderState::foreign;
}

void FolderCheck::again() {
    std::lock_guard lock(mutex_);
    if (running_ || state_ == FolderState::none || state_ == FolderState::foreign) return;
    if (stamp(folder_)) {
        accepted_.clear();
        rejected_.clear();
        when_.reset();
    }
    consult();
}

std::optional<std::string> FolderCheck::stamp(const std::filesystem::path& folder) const {
    Digest digest;
    const auto add = [&](const auto& text) { digest.add(text.data(), static_cast<ULONG>((text.size()) * sizeof(text[0]))); };
    add(folder.native());
    for (const auto& file : files_) {
        WIN32_FILE_ATTRIBUTE_DATA found{};
        if (!GetFileAttributesExW((folder / file.name).c_str(), GetFileExInfoStandard, &found) || (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return {};
        if ((std::uintmax_t{found.nFileSizeHigh} << 32 | found.nFileSizeLow) != file.bytes) return {};
        // Com o hash esperado, um conjunto novo do Enuncy também pede outra conferência.
        add(std::wstring_view(file.name));
        add(file.sha256);
        digest.add(&found.ftLastWriteTime, sizeof(found.ftLastWriteTime));
    }
    auto text = digest.text();
    if (text.empty()) return {};
    return text;
}

void FolderCheck::refuse() {
    const auto found = GetFileAttributesW(folder_.c_str());
    flaw_ = found == INVALID_FILE_ATTRIBUTES || !(found & FILE_ATTRIBUTE_DIRECTORY) ? FolderFlaw::absent : FolderFlaw::lacking;
    state_ = FolderState::refused;
}

bool FolderCheck::ready() {
    std::lock_guard lock(mutex_);
    return consult();
}

std::optional<std::filesystem::path> FolderCheck::accepted() {
    std::lock_guard lock(mutex_);
    if (!consult()) return {};
    return held_ ? held_->place : folder_;
}

std::optional<std::filesystem::path> FolderCheck::lasting() const {
    std::lock_guard lock(mutex_);
    if (good_.empty()) return {};
    const auto now = stamp(good_);
    if (!now || (!held_ && *now != good_stamp_)) return {};
    return held_ ? held_->place : good_;
}

bool FolderCheck::consult() {
    if (state_ == FolderState::none || state_ == FolderState::foreign || running_) return false;
    auto now = stamp(folder_);
    if (!now) {
        refuse();
        return false;
    }
    // Presos, os arquivos são os que foram lidos, mesmo que alguém mude a data deles.
    const bool held = held_ && good_ == folder_ && !accepted_.empty();
    if (held || (*now == accepted_ && shielded())) {
        state_ = FolderState::ready;
        flaw_ = FolderFlaw::none;
        changed_ = false;
        if (!held) {
            held_.reset();
            good_ = folder_;
            good_stamp_ = *now;
        }
        return true;
    }
    // Reprovada, só vale a pena ler tudo de novo se algo mudou.
    if (*now == rejected_) {
        state_ = FolderState::refused;
        flaw_ = FolderFlaw::other;
        return false;
    }
    percent_ = 0;
    flaw_ = FolderFlaw::none;
    changed_ = !accepted_.empty() && *now != accepted_;
    state_ = FolderState::checking;
    running_ = true;
    try {
        // A anterior já terminou e não usa mais a trava.
        thread_ = std::jthread([this, folder = folder_, stamp = std::move(*now), turn = turn_](const std::stop_token& stop) { check(stop, folder, stamp, turn); });
    } catch (const std::system_error&) {
        running_ = false;
        state_ = FolderState::cancelled;
    }
    return false;
}

FolderCheck::Verdict FolderCheck::compare(const std::stop_token& stop, const std::filesystem::path& folder, Hold& hold) {
    auto& held = hold.files;
    std::uintmax_t total = 0, done = 0;
    for (const auto& file : files_) {
        held.emplace_back(folder / file.name);
        if (held.back().handle == INVALID_HANDLE_VALUE) return Verdict::unread;
        total += file.bytes;
    }
    // Com um arquivo aberto dentro dela, o Windows não deixa renomear nem apagar nenhuma pasta do caminho. Então o lugar vale enquanto durar.
    const auto root = CreateFileW(folder.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (root == INVALID_HANDLE_VALUE) return Verdict::unread;
    hold.place = place_of(root);
    CloseHandle(root);
    // Um atalho para outro lugar, em um arquivo ou em uma subpasta, não é o conjunto.
    for (std::size_t i = 0; i < files_.size(); ++i)
        if (hold.place.empty() || !same(place_of(held[i].handle).native(), (hold.place / files_[i].name).native())) return Verdict::other;
    std::vector<unsigned char> buffer(1 << 20);
    for (std::size_t i = 0; i < files_.size(); ++i) {
        Digest digest;
        for (DWORD size = 0;;) {
            if (stop.stop_requested()) return Verdict::stopped;
            if (!ReadFile(held[i].handle, buffer.data(), static_cast<DWORD>(buffer.size()), &size, nullptr)) return Verdict::unread;
            if (!size) break;
            digest.add(buffer.data(), size);
            done += size;
            percent_ = static_cast<unsigned>(std::min<std::uintmax_t>(99, done * 100 / std::max<std::uintmax_t>(1, total)));
        }
        const auto found = digest.text();
        if (found.empty() || found != files_[i].sha256) return Verdict::other;
    }
    return Verdict::same;
}

void FolderCheck::check(const std::stop_token& stop, const std::filesystem::path& folder, const std::string& stamp, unsigned turn) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    auto verdict = Verdict::unread;
    auto hold = std::make_unique<Hold>();
    try {
        verdict = compare(stop, folder, *hold);
    } catch (const std::exception&) {
        // Sem memória para ler, vale como não lido.
    }
    std::function<void()> ended;
    {
        std::lock_guard lock(mutex_);
        running_ = false;
        ended = ended_;
        // O resultado de uma pasta que não é mais a escolhida não vale para a outra.
        if (turn == turn_) {
            // Um arquivo trocado antes de ser preso não tem mais o resumo do início, e a próxima consulta percebe.
            if (verdict == Verdict::same) {
                accepted_ = stamp;
                good_ = folder;
                good_stamp_ = stamp;
                // Em uma pasta protegida ninguém troca nada, e quem instala precisa poder atualizar.
                held_ = shielded() ? nullptr : std::move(hold);
                when_.emplace();
                GetLocalTime(&*when_);
                changed_ = false;
                percent_ = 100;
            }
            // Um arquivo só ocupado por outro programa pode ser tentado de novo.
            rejected_ = verdict == Verdict::other ? stamp : std::string{};
            if (verdict == Verdict::other && good_ == folder) good_.clear(), held_.reset();
            flaw_ = verdict == Verdict::other ? FolderFlaw::other : verdict == Verdict::unread ? FolderFlaw::lacking : FolderFlaw::none;
            state_ = verdict == Verdict::same ? FolderState::ready : verdict == Verdict::stopped ? FolderState::cancelled : FolderState::refused;
        }
    }
    if (ended) ended();
}
} // namespace enuncy
