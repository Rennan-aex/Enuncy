#pragma once
// Levar as escolhas da pessoa para outro computador em um arquivo só, e trazer de volta.
// Um arquivo nunca liga envio, revisor, comandos de voz, início com o Windows nem nada que grave o que foi dito.
#include "settings.hpp"
#include "vault.hpp"
#include "word_file.hpp"

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace enuncy {
constexpr std::size_t transfer_limit = 5 * 1024 * 1024;
// Na ordem em que a pessoa escolhe o que vai.
enum class Cargo { preferences, commands, places, dictionary };
constexpr std::size_t cargo_count = 4;

// O que há neste computador, ou o que veio em um arquivo. Vazio se não foi entendido, ou se não veio.
struct Belongings {
    std::optional<Settings> settings{};
    std::optional<Look> look{};
    std::optional<Phrases> phrases{};
    std::optional<std::vector<Profiles::Place>> places{};
    std::shared_ptr<const Words> words{};
    // As preferências são dois arquivos, e só valem juntas.
    bool has(Cargo what) const;
};

// O arquivo com o que foi escolhido. Pastas dos motores, microfone, posição da janela e prazos não vão.
// Vazio se passou do limite ou se tem algo que a importação recusaria.
std::optional<std::string> pack(const Belongings& here, const std::array<bool, cargo_count>& chosen);
// broken é cortado, repetido, estranho ou de outro programa.
enum class Refused { none, unread, large, newer, broken };
// Aceita o arquivo inteiro ou nada dele.
std::optional<Belongings> unpack(std::string_view bytes, Refused& why);
std::optional<Belongings> unpack_file(const std::filesystem::path& path, Refused& why);

// Algo do arquivo que não entra porque o lugar já tem dono.
struct Clash {
    // taken: a variante text é de owner. whole: o termo text é variante de owner. scope: o termo text vale em outro lugar aqui, em owner.
    // crowded: owner não aceita mais variantes. command: text é uma frase de comando. action: a frase text é da ação owner.
    // term: a frase text é um termo. place: text já tem outra escolha.
    enum class Kind { taken, whole, scope, crowded, command, action, term, place } kind;
    std::wstring text, owner{};
    bool operator==(const Clash&) const = default;
};
// O que acontece com cada item.
struct Change {
    // full passaria do limite de termos, e large, do tamanho do arquivo.
    enum class State { absent, locked, full, large, same, changes } state = State::absent;
    // Quantos entram, quantos saem e quantos termos daqui ganham variantes. Em full, in é o total.
    std::size_t in = 0, out = 0, more = 0;
    // Dos que entram, quantos são sites, e se todos ficam com Inserir.
    std::size_t sites = 0;
    bool inserts = true;
    // Algum destino do arquivo enviava.
    bool sends = false;
    // O que muda nas preferências.
    bool theme = false, look = false, sounds = false, keys = false, power = false, pause = false;
    std::vector<Clash> clashes{};
    bool operator==(const Change&) const = default;
};
// O que o arquivo tinha ligado e continua desligado aqui.
enum class Resting { voice, send, review, history, drafts, recovery, learning, statistics, startup };
struct Plan {
    bool replace = false;
    std::array<Change, cargo_count> changes{};
    std::vector<Resting> resting{};
    // O conteúdo novo de cada arquivo que muda.
    std::vector<std::pair<Store, std::string>> files{};
    const Change& of(Cargo what) const { return changes[static_cast<std::size_t>(what)]; }
    bool operator==(const Plan&) const = default;
};
// Só faz a conta. Nada muda no disco nem na memória.
Plan plan_import(const Belongings& theirs, const Belongings& here, bool replace);
// O que acontece com um item, em uma ou mais frases. O que está entre ** aparece em negrito.
std::wstring describe(const Plan& plan, Cargo what);
// O que entrou, e o que continua desligado, para depois de importar.
std::wstring conclude(const Plan& plan);

// Grava todos os arquivos ou nenhum. stuck é o caso raro em que a volta também falhou, e a próxima abertura termina.
enum class Carried { done, undone, stuck };
Carried carry_out(const std::filesystem::path& directory, const std::vector<std::pair<Store, std::string>>& files);
// Desfaz uma importação que uma queda interrompeu. Chamar antes de ler qualquer arquivo. Falso se ainda ficou algo por desfazer.
bool recover_import(const std::filesystem::path& directory);

// O histórico para ler fora do Enuncy, do mais novo para o mais antigo.
std::string history_text(const History& list);
// Troca o arquivo que a pessoa escolheu. Falso se o disco recusou, ou se ele é um dos arquivos do Enuncy.
bool save_file(const std::filesystem::path& path, std::string_view bytes, const std::filesystem::path& directory);
} // namespace enuncy
