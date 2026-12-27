#include "engine_check.hpp"

#include <bcrypt.h>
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
} // namespace

bool local_folder(const std::filesystem::path& folder) {
    const auto& path = folder.native();
    if (path.size() < 3 || path[0] > 127 || !std::iswalpha(path[0]) || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return false;
    const wchar_t root[]{path[0], L':', L'\\', 0};
    // Uma letra também pode ser uma pasta de outro computador.
    return GetDriveTypeW(root) != DRIVE_REMOTE;
}

FolderCheck::FolderCheck(std::filesystem::path folder, std::vector<EngineFile> files, std::string seal)
    : files_(std::move(files)), folder_(std::move(folder)), accepted_(std::move(seal)),
      state_(folder_.empty() ? FolderState::none : local_folder(folder_) ? FolderState::waiting : FolderState::foreign) {}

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
    folder_ = std::move(folder.make_preferred());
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
    return consult() ? std::optional(folder_) : std::nullopt;
}

std::optional<std::filesystem::path> FolderCheck::lasting() const {
    std::lock_guard lock(mutex_);
    return !good_.empty() && stamp(good_) == good_stamp_ ? std::optional(good_) : std::nullopt;
}

bool FolderCheck::consult() {
    if (state_ == FolderState::none || state_ == FolderState::foreign || running_) return false;
    auto now = stamp(folder_);
    if (!now) {
        refuse();
        return false;
    }
    if (*now == accepted_) {
        state_ = FolderState::ready;
        flaw_ = FolderFlaw::none;
        changed_ = false;
        good_ = folder_;
        good_stamp_ = *now;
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
    changed_ = !accepted_.empty();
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

FolderCheck::Verdict FolderCheck::compare(const std::stop_token& stop, const std::filesystem::path& folder) {
    std::vector<File> held;
    std::uintmax_t total = 0, done = 0;
    for (const auto& file : files_) {
        held.emplace_back(folder / file.name);
        if (held.back().handle == INVALID_HANDLE_VALUE) return Verdict::unread;
        total += file.bytes;
    }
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
    try {
        verdict = compare(stop, folder);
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
                when_.emplace();
                GetLocalTime(&*when_);
                changed_ = false;
                percent_ = 100;
            }
            // Um arquivo só ocupado por outro programa pode ser tentado de novo.
            rejected_ = verdict == Verdict::other ? stamp : std::string{};
            if (verdict == Verdict::other && good_ == folder) good_.clear();
            flaw_ = verdict == Verdict::other ? FolderFlaw::other : verdict == Verdict::unread ? FolderFlaw::lacking : FolderFlaw::none;
            state_ = verdict == Verdict::same ? FolderState::ready : verdict == Verdict::stopped ? FolderState::cancelled : FolderState::refused;
        }
    }
    if (ended) ended();
}
} // namespace enuncy
