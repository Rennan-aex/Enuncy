#pragma once
// O dicionário em dictionary.json, um arquivo que a pessoa pode ler e escrever.
#include "words.hpp"

#include <filesystem>
#include <map>
#include <optional>

namespace enuncy {
// Um arquivo que não se entende nunca é alterado. O arquivo é lido de novo antes de cada mudança, para o que a pessoa escreveu nele não se perder.
class WordFile {
public:
    explicit WordFile(std::filesystem::path path = {});
    // Nulo se o arquivo não foi entendido.
    const std::shared_ptr<const Words>& current() const { return words_; }
    const std::shared_ptr<const Speller>& speller() const { return speller_; }
    // Falso se a última mudança só vale até o programa fechar.
    bool lasting() const { return lasting_; }
    bool reload();
    // Falso se o arquivo não se entende ou se edit não mudou nada.
    bool change(const std::function<bool(Words&)>& edit);
    // Grava de novo o que o disco recusou.
    bool save();
    // Trocas feitas, que vão para o arquivo com a próxima mudança ou em settle. Não são motivo de aviso.
    void used(const std::vector<std::wstring>& spellings);
    bool owing() const { return !owed_.empty(); }
    void settle();

private:
    void adopt(Words words);
    // Soma as trocas feitas. Falso se não havia nenhuma de um termo que ainda existe.
    bool pay(Words& words) const;
    bool write(const Words& words);
    std::filesystem::path path_;
    std::shared_ptr<const Words> words_;
    std::shared_ptr<const Speller> speller_;
    // O que estava no disco na última leitura ou gravação.
    std::optional<std::string> there_;
    bool lasting_ = true;
    std::map<std::wstring, std::uint64_t> owed_;
};
// Vazio se o texto não é um dicionário inteiro e válido.
std::optional<Words> decode_words(std::string_view bytes);
std::optional<std::string> encode_words(const Words& words);
} // namespace enuncy
