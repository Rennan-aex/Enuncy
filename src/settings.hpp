#pragma once
#include "chord.hpp"
#include "session.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace enuncy {
// O que revisa cada fala. rules são as regras locais. model soma o modelo, e só existe por escolha da pessoa.
enum class Reviewing { direct, rules, model };
// Perfil de desempenho. Cada um é só um nome para quatro valores. custom diz que a pessoa mudou um deles à parte.
enum class Power { economy, balanced, custom };
// Pasta de um motor, como a pessoa escreveu, e o que a última conferência aceita deixou. Ver FolderCheck.
// Sem caminho, vale a que veio com a instalação.
struct EngineFolder {
    std::wstring path{};
    std::string seal{};
    bool operator==(const EngineFolder&) const = default;
};
struct Settings {
    std::array<std::string, 4> shortcuts{"Ctrl+Mouse4", "Mouse4", "Mouse5", "Esc"};
    bool suspended = false;
    bool require_pause = false;
    int idle_seconds = 300;
    bool startup = false;
    // Identificador do Windows. Vazio segue o microfone padrão.
    std::string microphone{};
    Reviewing review = Reviewing::direct;
    // Prévia durante a fala.
    bool preview = true;
    Power power = Power::balanced;
    EngineFolder engine{}, reviewer{};
    // O que a tecla de iniciar faz.
    Starting starting = Starting::tap;
    // A fala carrega ao abrir o programa, e o revisor fica na memória entre uma fala e outra.
    bool preload = false, keep_reviewer = true;
    // O que fica cifrado no disco. Cada um só liga por escolha da pessoa.
    bool history = false, drafts = false, recovery = false;
    // As correções da pessoa ensinam o dicionário. Também só por escolha dela.
    bool learning = false;
    // Dias que o histórico dura. Zero é até a pessoa apagar.
    int history_days = 30;
    // Os números das estatísticas, sem nenhum texto. Também só por escolha dela.
    bool statistics = false;
    // Dias que o resumo de cada semana dura. Zero é até a pessoa apagar.
    int statistics_days = 0;
    // Uma nota ao alcançar um marco ou um recorde. Só vale com as estatísticas ligadas.
    bool prizes = true;
    bool operator==(const Settings&) const = default;
};
constexpr int history_terms[]{7, 30, 90, 0};
constexpr int statistics_terms[]{365, 0};
// O perfil que tem exatamente os quatro valores em uso. custom se nenhum tem.
Power power_of(const Settings& settings);
// Põe os quatro valores do perfil. custom não muda nenhum.
void use_power(Settings& settings, Power power);

// Aparência da janela do editor. Nunca guarda texto.
enum class Theme { system, light, dark };
// Onde a janela abre. Sem achar o campo ou o cursor, vale a posição fixa.
enum class Placing { fixed, field, pointer };
struct Look {
    Theme theme = Theme::system;
    // Só o indicador, sem o texto. É o último tamanho escolhido à mão, e não o que está à vista.
    bool compact = false;
    // A janela abre no último tamanho, e pausar não o muda. Sem isto, ela começa pequena e abre ao pausar.
    bool as_left = false;
    // Meio da borda de cima, em pixels da área de trabalho. Sem valor até a pessoa mover a janela.
    std::optional<std::array<int, 2>> anchor{};
    // Largura e altura do texto, em pixels a 100%. Altura zero acompanha o texto.
    int width = 660, height = 0;
    // Regras locais ligadas. Fica no mesmo arquivo porque o botão é da janela.
    bool review = false;
    // Comandos de voz ligados, pelo mesmo motivo.
    bool voice = false;
    // Do fundo da janela, em por cento. O alto contraste do Windows não deixa ver através.
    int opacity = 93;
    Placing placing = Placing::fixed;
    // Desliga as animações daqui, mesmo com as do Windows ligadas.
    bool still = false;
    // Avisos de sucesso. Os de problema aparecem sempre.
    bool notes = true;
    // A chave geral dos sons, e a de cada grupo, na ordem de CueGroup.
    bool sounds = true;
    std::array<bool, 4> groups{true, true, true, true};
    bool operator==(const Look&) const = default;
};
bool valid(const Look& look);
// O conteúdo de cada arquivo, sem tocar no disco. Vazio se não se entende.
std::string write_settings(const Settings& settings);
std::optional<Settings> parse_settings(std::string_view bytes);
std::string write_look(const Look& look);
std::optional<Look> parse_look(std::string_view bytes);
// Caminho vazio mantém tudo em memória. Um arquivo que não se entende não é substituído.
class LookFile {
public:
    explicit LookFile(std::filesystem::path path = {});
    const Look& current() const { return look_; }
    bool writable() const { return writable_; }
    bool save(const Look& next);
    // Lê o arquivo de novo, depois que a pessoa mexeu nele. Falso se ele ainda não foi entendido.
    bool reload();
    // O arquivo pode dar lugar a outro agora. Falso se alguém o mudou para algo que não se entende.
    bool replaceable() const;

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
    // Volta a inserir. Falso se não ficou no arquivo.
    bool remove(std::wstring_view program, std::wstring_view site);
    // Falso se o arquivo não pôde ser lido ou gravado na última vez.
    bool lasting() const { return lasting_; }
    // Falso se o que está no arquivo não se entende.
    bool readable() const { return readable_; }
    // Lê o arquivo de novo, depois que a pessoa mexeu nele. O que ainda não foi gravado continua valendo.
    bool reload();
    // Tenta gravar outra vez o que o disco recusou.
    bool save();
    // Um lugar com ação escolhida.
    struct Place { std::wstring name; bool site = false; Wish wish; bool operator==(const Place&) const = default; };
    // Primeiro os programas, depois os sites, em ordem de nome.
    std::vector<Place> places() const;
    // O conteúdo do arquivo com estes lugares, e os lugares de um conteúdo. Vazio se passa do limite, ou se não se entende.
    static std::optional<std::string> write(const std::vector<Place>& places);
    static std::optional<std::vector<Place>> parse(std::string_view bytes);

private:
    // O Windows não diferencia maiúsculas em nomes de arquivo.
    struct Before { bool operator()(const std::wstring& a, const std::wstring& b) const; };
    struct List {
        std::map<std::wstring, Wish, Before> programs;
        std::map<std::wstring, Wish> sites;
    };
    static std::optional<List> decode(std::string_view bytes);
    static std::string encode(const List& list);
    static std::vector<Place> places(const List& list);
    // Muda a lista e o arquivo, que é lido de novo antes. O que a pessoa escreveu nele com o programa aberto continua lá.
    struct Change { std::wstring name; bool site; std::optional<Wish> wish; };
    static void put(List& list, const Change& change);
    bool apply(const Change* change);

    std::filesystem::path path_;
    List list_;
    // O que o disco recusou, na ordem.
    std::vector<Change> owed_;
    bool lasting_ = true, readable_ = true;
};

// As frases dos comandos de voz. Sem arquivo, valem as do programa. Com ele, só as dele.
// Vazio se o arquivo não se entende, tem frase vazia ou tem frase repetida. flaw diz o motivo, e nada é adivinhado.
std::optional<Phrases> read_phrases(const std::filesystem::path& path, Phrases::Flaw& flaw);
std::optional<Phrases> parse_phrases(std::string_view bytes, Phrases::Flaw& flaw);
// Vazio se passa do limite do arquivo.
std::optional<std::string> write_phrases(const Phrases& phrases);
// As mesmas frases, com as mudanças que a pessoa faz nos painéis. Só elas gravam o arquivo, e um que não se entende fica como está.
class PhraseFile {
public:
    explicit PhraseFile(std::filesystem::path path = {});
    // Vazio se o arquivo não se entende.
    const std::optional<Phrases>& current() const { return list_; }
    Phrases::Flaw flaw() const { return flaw_; }
    // Falso se a última mudança não ficou no arquivo. Ela vale até o programa fechar.
    bool lasting() const { return lasting_; }
    bool reload();
    // edit recebe as frases como estão no arquivo agora, e devolve falso para não mudar nada. Falso se nada mudou.
    bool change(const std::function<bool(Phrases&)>& edit);
    // Tenta gravar outra vez o que o disco recusou.
    bool save() { return change([](Phrases&) { return true; }); }

private:
    std::filesystem::path path_;
    std::optional<Phrases> list_;
    // Como o arquivo estava na última leitura.
    std::optional<std::vector<Phrases::Written>> there_;
    Phrases::Flaw flaw_ = Phrases::Flaw::none;
    bool lasting_ = true;
};

struct Profile {
    std::filesystem::path directory;
    std::wstring run_key;
};
Profile user_profile();

// Tudo que o Enuncy guarda no computador, em uma lista só. Um arquivo novo entra aqui antes de existir.
enum class Store { settings, previous, look, profiles, phrases, dictionary, transfer, history, drafts, recovery, lessons, statistics, terms };
struct LocalFile {
    Store id;
    const wchar_t* name;
    // Para a pessoa, em uma frase.
    const wchar_t* purpose;
};
std::span<const LocalFile> local_files();
// Vazio sem uma pasta. Aí tudo fica só em memória.
std::filesystem::path local_file(const Profile& profile, Store id);
// De qual arquivo é este nome, a partir da pasta do Enuncy, contando a cópia temporária que uma queda pode deixar. Vazio se não é dele.
std::optional<Store> recognize(std::wstring_view name);

#ifdef SETTINGS_TEST
// Chamado entre os passos de uma gravação, para o teste interromper o processo ali.
extern void (*passing)(const char* step);
#endif

// Lê as versões 1 a 3 e grava a 3. A primeira gravação guarda antes a versão anterior em settings.v2.json.
// Um arquivo que não se entende não é substituído, e valem os padrões.
class Preferences {
public:
    explicit Preferences(Profile profile);
    const Settings& current() const { return settings_; }
    bool writable() const { return writable_; }
    // O arquivo ainda não existe. É a primeira abertura nesta conta.
    bool fresh() const { return writable_ && !original_; }
    bool save(const Settings& next);
    // Lê o arquivo de novo, depois que a pessoa mexeu nele. Falso se ele ainda não foi entendido.
    bool reload();
    // O arquivo pode dar lugar a outro agora. Falso se alguém mexeu nele depois da última leitura. Um de versão anterior ganha antes a cópia dele.
    bool replaceable();
    // Remover o Enuncy e manter os dados tira o registro do Windows e deixa a escolha no arquivo. Isto devolve o registro, sem tocar no de outra cópia.
    void keep_startup() const;

private:
    Profile profile_;
    Settings settings_;
    std::optional<std::string> original_;
    // O arquivo lido é de uma versão anterior.
    bool older_ = false;
    bool writable_ = false;
};
} // namespace enuncy
