#pragma once
#include "session.hpp"

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace enuncy {
struct Settings {
    std::array<std::string, 4> shortcuts{"Ctrl+Mouse4", "Mouse4", "Mouse5", "Esc"};
    bool suspended = false;
    bool require_pause = false;
    int idle_seconds = 300;
    bool startup = false;
    bool operator==(const Settings&) const = default;
};

// Aparência da janela do editor. Nunca guarda texto.
enum class Theme { system, light, dark };
struct Look {
    Theme theme = Theme::system;
    // Só o indicador, sem o texto.
    bool compact = false;
    // Meio da borda de cima, em pixels da área de trabalho. Sem valor até a pessoa mover a janela.
    std::optional<std::array<int, 2>> anchor{};
    // Largura e altura do texto, em pixels a 100%. Altura zero acompanha o texto.
    int width = 660, height = 0;
    // Regras locais ligadas. Fica no mesmo arquivo porque o botão é da janela.
    bool review = false;
    // Comandos de voz ligados, pelo mesmo motivo.
    bool voice = false;
    bool operator==(const Look&) const = default;
};
// Caminho vazio mantém tudo em memória. Um arquivo que não se entende não é substituído.
class LookFile {
public:
    explicit LookFile(std::filesystem::path path = {});
    const Look& current() const { return look_; }
    bool save(const Look& next);

private:
    std::filesystem::path path_;
    Look look_;
    bool writable_ = true;
};

// O que confirmar faz em cada programa e em cada site. Guarda só o nome do executável ou do site e a ação, nunca texto, título, pasta ou endereço.
// Caminho vazio mantém tudo em memória. Um arquivo que não se entende não é substituído nem adivinhado, e aí tudo é inserir.
class Profiles {
public:
    explicit Profiles(std::filesystem::path path = {});
    // Inserir para quem não foi escolhido. site vem vazio quando não há um site identificado.
    // Um site sem escolha própria segue a do programa, menos o envio, que nunca passa de um para o outro.
    Wish action(std::wstring_view program, std::wstring_view site = {}) const;
    // Com um site, a escolha é só dele. Falso se ela não ficou no arquivo. Mesmo assim ela vale até o programa fechar.
    bool choose(std::wstring_view program, std::wstring_view site, Wish wish);
    // Falso se o arquivo não pôde ser lido ou gravado na última vez.
    bool lasting() const { return lasting_; }

private:
    // O Windows não diferencia maiúsculas em nomes de arquivo.
    struct Before { bool operator()(const std::wstring& a, const std::wstring& b) const; };
    struct List {
        std::map<std::wstring, Wish, Before> programs;
        std::map<std::wstring, Wish> sites;
    };
    static std::optional<List> decode(std::string_view bytes);
    static std::string encode(const List& list);

    std::filesystem::path path_;
    List list_;
    bool lasting_ = true;
};

// As frases dos comandos de voz. Sem arquivo, valem as do programa. Com ele, só as dele.
// Vazio se o arquivo não se entende, tem frase vazia ou tem frase repetida. flaw diz o motivo, e nada é adivinhado.
std::optional<Phrases> read_phrases(const std::filesystem::path& path, Phrases::Flaw& flaw);

struct Profile {
    std::filesystem::path directory;
    std::wstring run_key;
};
Profile user_profile();

class Preferences {
public:
    explicit Preferences(Profile profile);
    const Settings& current() const { return settings_; }
    bool writable() const { return writable_; }
    bool save(const Settings& next);

private:
    Profile profile_;
    Settings settings_;
    std::optional<std::string> original_;
    bool writable_ = false;
};
} // namespace enuncy
