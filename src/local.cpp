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
