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
    : folder_(std::move(folder)), files_(std::move(files)), accepted_(std::move(seal)),
      state_(folder_.empty() ? FolderState::none : local_folder(folder_) ? FolderState::waiting : FolderState::foreign) {}

std::string FolderCheck::seal() const {
    std::lock_guard lock(mutex_);
    return accepted_;
}

void FolderCheck::watch(std::function<void()> ended) {
    std::lock_guard lock(mutex_);
    ended_ = std::move(ended);
}

void FolderCheck::cancel() {
    std::lock_guard lock(mutex_);
    thread_.request_stop();
}

std::optional<std::string> FolderCheck::stamp() const {
    Digest digest;
    const auto add = [&](const auto& text) { digest.add(text.data(), static_cast<ULONG>((text.size()) * sizeof(text[0]))); };
    add(folder_.native());
    for (const auto& file : files_) {
        WIN32_FILE_ATTRIBUTE_DATA found{};
        if (!GetFileAttributesExW((folder_ / file.name).c_str(), GetFileExInfoStandard, &found) || (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return {};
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

bool FolderCheck::ready() {
    std::lock_guard lock(mutex_);
    if (state_ == FolderState::none || state_ == FolderState::foreign || state_ == FolderState::checking) return false;
    auto now = stamp();
    if (!now) {
        state_ = FolderState::refused;
        return false;
    }
    if (*now == accepted_) {
        state_ = FolderState::ready;
        return true;
    }
    // Reprovada, só vale a pena ler tudo de novo se algo mudou.
    if (*now == rejected_) {
        state_ = FolderState::refused;
        return false;
    }
    percent_ = 0;
    state_ = FolderState::checking;
    try {
        // A anterior já terminou e não usa mais a trava.
        thread_ = std::jthread([this, stamp = std::move(*now)](const std::stop_token& stop) { check(stop, stamp); });
    } catch (const std::system_error&) {
        state_ = FolderState::cancelled;
    }
    return false;
}

FolderCheck::Verdict FolderCheck::compare(const std::stop_token& stop) {
    std::vector<File> held;
    std::uintmax_t total = 0, done = 0;
    for (const auto& file : files_) {
        held.emplace_back(folder_ / file.name);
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

void FolderCheck::check(const std::stop_token& stop, const std::string& stamp) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    auto verdict = Verdict::unread;
    try {
        verdict = compare(stop);
    } catch (const std::exception&) {
        // Sem memória para ler, vale como não lido.
    }
    std::function<void()> ended;
    {
        std::lock_guard lock(mutex_);
        // Um arquivo trocado antes de ser preso não tem mais o resumo do início, e a próxima consulta percebe.
        if (verdict == Verdict::same) accepted_ = stamp;
        // Um arquivo só ocupado por outro programa pode ser tentado de novo.
        rejected_ = verdict == Verdict::other ? stamp : std::string{};
        if (verdict == Verdict::same) percent_ = 100;
        state_ = verdict == Verdict::same ? FolderState::ready : verdict == Verdict::stopped ? FolderState::cancelled : FolderState::refused;
        ended = ended_;
    }
    if (ended) ended();
}
} // namespace enuncy
