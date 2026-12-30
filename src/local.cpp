#include "local.hpp"
#include "llama_engine.hpp"
#include "whisper_engine.hpp"

enuncy::SpeechSetup enuncy::local_setup(const std::filesystem::path& folder, const wchar_t* executable) {
    constexpr auto model = L"turbo";
    SpeechSetup setup{turbo_profile, {executable, {engine_option, folder.wstring(), model}}};
    setup.model = L"Turbo";
    setup.present = [files = whisper_setup(folder, model)] { return present(files); };
    return setup;
}

void enuncy::add_reviewer(SpeechSetup& setup, const std::filesystem::path& folder, const wchar_t* executable) {
    setup.profile.review = qwen_review;
    setup.review.helper = {executable, {engine_option, folder.wstring()}};
    setup.review.present = [files = llama_setup(folder)] { return present(files); };
}

std::shared_ptr<enuncy::FolderCheck> enuncy::engine_check(const std::filesystem::path& folder, const std::string& seal, EnginePlace place) {
    auto files = whisper_setup(folder, L"turbo").files;
    auto list = std::move(files.libraries);
    list.push_back(std::move(files.model));
    list.push_back(std::move(files.detector));
    return std::make_shared<FolderCheck>(std::filesystem::path(folder).make_preferred(), std::move(list), seal, std::move(place));
}

std::shared_ptr<enuncy::FolderCheck> enuncy::reviewer_check(const std::filesystem::path& folder, const std::string& seal, EnginePlace place) {
    auto files = llama_setup(folder);
    auto list = std::move(files.libraries);
    list.push_back(std::move(files.model));
    return std::make_shared<FolderCheck>(std::filesystem::path(folder).make_preferred(), std::move(list), seal, std::move(place));
}

enuncy::SpeechSetup enuncy::local_setup(const std::shared_ptr<FolderCheck>& checked, const wchar_t* executable) {
    auto setup = local_setup(checked->folder(), executable);
    setup.present = [checked] { return checked->ready(); };
    // A pasta pode mudar com o programa aberto. Um ditado que já começou termina com a que foi aceita ao abrir o microfone.
    setup.folder = [checked] { return checked->lasting(); };
    return setup;
}

void enuncy::add_reviewer(SpeechSetup& setup, const std::shared_ptr<FolderCheck>& checked, const wchar_t* executable) {
    add_reviewer(setup, checked->folder(), executable);
    setup.review.present = [checked] { return checked->ready(); };
    setup.review.folder = [checked] { return checked->accepted(); };
}
