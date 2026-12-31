#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace enuncy {
namespace {
bool space(wchar_t c) { return c == L' ' || c == L'\n' || c == L'\t' || c == L'\r'; }

struct Word { std::size_t begin; std::wstring key; };
// A mesma palavra pode voltar com outra pontuação ou maiúscula.
std::vector<Word> split(std::wstring_view text) {
    std::vector<Word> words;
    for (std::size_t i = 0; i < text.size();) {
        if (space(text[i])) { ++i; continue; }
        Word word{i, {}};
        for (; i < text.size() && !space(text[i]); ++i)
            if (std::iswalnum(text[i])) word.key += static_cast<wchar_t>(std::towlower(text[i]));
        words.push_back(std::move(word));
    }
    return words;
}

std::wstring clean(std::wstring_view text) {
    while (!text.empty() && space(text.front())) text.remove_prefix(1);
    while (!text.empty() && space(text.back())) text.remove_suffix(1);
    return std::wstring(text);
}

std::wstring sentence(const std::wstring& body, bool kept) {
    return kept ? body + L" Seu texto está guardado." : body;
}

Card source_card(CaptureError error, bool kept) {
    // Nestes casos o microfone já estava aberto, e o áudio do trecho foi descartado.
    const std::wstring lost = L" O trecho que estava em gravação se perdeu.";
    Card card{L"Falha no microfone", sentence(L"Tente de novo." + lost, kept), L"Tentar de novo", Command::retry};
    const auto set = [&](const wchar_t* title, std::wstring body) { card.title = title; card.body = sentence(std::move(body), kept); };
    switch (error) {
    case CaptureError::denied: set(L"Microfone sem permissão", L"Libere o microfone na privacidade do Windows e tente de novo."); break;
    case CaptureError::missing: set(L"Microfone não encontrado", L"Conecte um microfone e tente de novo."); break;
    case CaptureError::unsupported: set(L"Formato do microfone recusado", L"Escolha outro microfone no Windows e tente de novo."); break;
    case CaptureError::lost: set(L"Microfone desconectado", L"Conecte de novo e retome." + lost); break;
    case CaptureError::stalled: set(L"Microfone sem resposta", L"Confira o dispositivo e tente de novo." + lost); break;
    case CaptureError::full: set(L"Memória de áudio cheia", L"O computador não acompanhou a gravação." + lost); break;
    case CaptureError::discontinuity: set(L"Falha de continuidade do áudio", L"O microfone falhou no meio da fala." + lost); break;
    case CaptureError::indicator: set(L"A janela falhou", L"O microfone foi fechado por segurança." + lost); break;
    case CaptureError::engine: set(L"Motor de fala ausente", L"Falta um arquivo do motor. Confira a pasta e tente de novo."); break;
    default: break;
    }
    return card;
}

Card retained_card(const Situation& now) {
    std::wstring reason;
    switch (now.failure) {
    case Failure::detector: reason = L" A detecção de fala falhou."; break;
    case Failure::missing: reason = L" O motor de fala não foi encontrado."; break;
    case Failure::memory: reason = L" O motor ficou sem memória."; break;
    case Failure::device: reason = L" A placa de vídeo está indisponível."; break;
    case Failure::resources: reason = L" Falta memória livre no computador."; break;
    default: break;
    }
    const auto seconds = std::max<Id>(1, (now.retained_ms + 500) / 1000);
    return {L"Um trecho não foi transcrito", (seconds == 1 ? L"Falta 1 segundo" : L"Faltam " + std::to_wstring(seconds) + L" segundos") +
        L" da sua fala." + reason + L" O áudio ainda está na memória.", L"Repetir trecho", Command::retry};
}
std::wstring words(std::wstring_view text) {
    const auto count = count_words(text);
    return count == 1 ? L"1 palavra" : std::to_wstring(count) + L" palavras";
}

// Por que nada foi escrito. O texto continua na janela.
std::optional<Card> refusal_card(Barrier barrier, Act act, const std::wstring& program) {
    const auto name = program.empty() ? std::wstring(L"programa") : program;
    const auto copy = [](const wchar_t* title, std::wstring body, const wchar_t* button = L"Copiar o texto") { return Card{title, std::move(body), button, Command::copy}; };
    const auto again = [](std::wstring title, const wchar_t* body) { return Card{std::move(title), body, L"Tentar de novo", Command::confirm}; };
    if (act == Act::copy && barrier == Barrier::clipboard)
        return again(L"Não foi possível copiar", L"Outro programa está usando a área de transferência. Tente de novo.");
    switch (barrier) {
    case Barrier::closed: return copy(L"A janela de destino mudou", L"O " + name + L" foi fechado. Escolha outro campo ou copie o texto, que está guardado.");
    case Barrier::changed: return copy(L"A janela de destino mudou", L"O cursor não está mais no mesmo campo. Volte a ele ou copie o texto, que está guardado.");
    case Barrier::secret: return copy(L"Campo de senha", L"O Enuncy não lê nem escreve em senhas. Seu texto está guardado aqui.");
    case Barrier::elevated: return copy(L"Programa aberto como administrador", L"O Windows não deixa o Enuncy escrever nele. Copie e cole você.");
    case Barrier::unsupported: return copy(L"Campo não reconhecido", L"O " + name + L" ainda não informou onde está o cursor. Copie e cole no campo.");
    case Barrier::unresponsive: return again(L"O " + name + L" não respondeu", L"Nada foi inserido. Espere o programa voltar e tente de novo.");
    case Barrier::behind: return again(L"O destino não veio para a frente", L"Nada foi inserido. Clique no campo e tente de novo.");
    case Barrier::held: return again(L"Uma tecla ficou presa", L"Solte Ctrl, Shift, Alt e Windows. Nada foi inserido.");
    case Barrier::breaks: return copy(L"Quebra de linha no terminal", L"Ela poderia executar um comando. Deixe tudo em uma linha ou copie o texto.");
    case Barrier::clipboard: return copy(L"Inserir apagaria o que você copiou", L"O item copiado antes não pode ser guardado e devolvido.", L"Copiar mesmo assim");
    // Cancelar foi escolha da pessoa, e o repouso não pede nada a ela.
    default: return {};
    }
}

// Por que o texto continua no destino. O ditado já voltou como rascunho.
Card undo_card(Barrier barrier, bool unsure, const std::wstring& program) {
    const auto name = program.empty() ? std::wstring(L"programa") : program;
    const auto card = [](const wchar_t* title, const std::wstring& body) { return Card{title, body, L"Copiar o texto", Command::copy}; };
    if (unsure) return card(L"Desfazer não conferido", L"O texto pode ter saído do " + name + L". Olhe lá antes de repetir.");
    const auto kept = [&](const std::wstring& why) { return card(L"Não deu para desfazer", why + L" Nada foi apagado lá."); };
    switch (barrier) {
    case Barrier::edited: return kept(L"O texto no " + name + L" mudou ou saiu do lugar.");
    case Barrier::closed: return kept(L"O " + name + L" foi fechado.");
    case Barrier::changed: case Barrier::secret: return kept(L"O cursor não está mais no mesmo campo.");
    case Barrier::unresponsive: return kept(L"O " + name + L" não respondeu.");
    case Barrier::behind: return kept(L"O " + name + L" não veio para a frente.");
    case Barrier::held: return kept(L"Uma tecla ficou presa.");
    default: return kept(L"O " + name + L" não deixou conferir o texto.");
    }
}

// O que já se sabe antes de confirmar.
const wchar_t* obstacle(const Aim& aim) {
    switch (aim.barrier) {
    case Barrier::secret: return L"Campo de senha. Vai copiar";
    case Barrier::elevated: return L"Administrador. Vai copiar";
    case Barrier::unsupported: return aim.dozing ? L"Clique fora e volte ao campo" : L"Campo não reconhecido. Vai copiar";
    case Barrier::changed: case Barrier::closed: return L"O destino mudou. Vai copiar";
    default: return L"Tem quebra de linha. Vai copiar";
    }
}

// Por que o texto entrou e a tecla não saiu. Quem envia é a pessoa.
std::wstring unsent(Barrier barrier, SendKey key, const std::wstring& confirm) {
    switch (barrier) {
    case Barrier::changed: return L"O campo mudou antes do " + std::wstring(key_name(key)) + L". Envie você";
    case Barrier::cancelled: return L"Você cancelou antes do envio";
    case Barrier::closed: return L"O programa foi fechado antes do envio";
    case Barrier::held: return L"Houve uma tecla ou um clique. Envie você";
    case Barrier::edited: return L"O texto no campo mudou. Envie você";
    case Barrier::site: return L"Não deu para confirmar o site. Envie você";
    case Barrier::list: return L"Há uma lista de sugestões aberta. Envie você";
    case Barrier::unseen: return L"A ação mudou logo antes do " + confirm + L". Envie você";
    case Barrier::unresponsive: return L"O programa não respondeu a tempo. Envie você";
    default: return L"O programa não deixou conferir o campo. Envie você";
    }
}
} // namespace

std::optional<Card> explain(Lack lack) {
    switch (lack) {
    case Lack::processor: return Card{L"Processador sem AVX2", L"O motor de fala não funciona neste processador."};
    case Lack::card: return Card{L"Falta uma placa NVIDIA", L"O motor de fala só funciona em uma placa de vídeo NVIDIA, com o driver dela instalado."};
    case Lack::driver: return Card{L"Driver da NVIDIA antigo", L"Instale a versão 528.33 ou mais nova e abra o Enuncy de novo."};
    // As sobras são as de turbo_profile, com a folga.
    case Lack::ram: return Card{L"Pouca memória livre", L"O motor de fala precisa de 2,7 GB livres. Feche outros programas e tente de novo."};
    case Lack::vram: return Card{L"Pouca memória na placa de vídeo", L"O motor de fala precisa de 2,9 GB livres nela. Feche jogos e outros programas e tente de novo."};
    case Lack::unread: return Card{L"Memória da placa sem leitura", L"O Windows não informou quanto há livre. Reinicie o computador e tente de novo."};
    default: return {};
    }
}

Note outcome_note(const Conclusion& done, const Aim& aim, const std::wstring& confirm) {
    const auto text = widen(done.text);
    const auto at = aim.name.empty() ? std::wstring() : L" no " + aim.name;
    if (done.receipt.act == Act::send) {
        const std::wstring key = key_name(done.key);
        const auto& place = place_of(aim);
        // A nota só diz que a tecla saiu. Se a mensagem foi enviada, quem vê é a pessoa.
        if (done.receipt.sent == Sent::unsure)
            return {Glyph::eye, key + L" sem confirmação", (place.empty() ? L"O texto entrou. Olhe" : L"O texto entrou. Olhe o " + place) + L" antes de enviar de novo", L"", true, L"Envio sem confirmação"};
        if (done.receipt.sent == Sent::yes)
            return {Glyph::plane, L"Inserido e " + key + L" enviado", words(text) + (place.empty() ? L"" : L" no " + place) + L". Confira se a mensagem saiu", L"", false, L"Inserido e enviado", Command::reopen, true};
        if (done.receipt.outcome == Outcome::inserted)
            return {Glyph::warn, L"Inserido, mas não enviado", unsent(done.receipt.barrier, done.key, confirm), L"", true, L"Inserido, não enviado"};
    }
    switch (done.receipt.outcome) {
    case Outcome::inserted: {
        // Sem ter como conferir o trecho de novo, o botão não aparece.
        Note note{Glyph::check, L"Inserido" + at, words(text), done.undoable ? L"Desfazer" : L""};
        note.command = Command::withdraw;
        note.fine = true;
        return note;
    }
    case Outcome::copied:
        if (done.chosen) return {Glyph::copy, L"Copiado", words(text) + L". Cole com Ctrl + V", L"", false, {}, Command::reopen, true};
        return {Glyph::copy, L"Copiado, não inserido", L"Cole" + at + L" com Ctrl + V", L"Reabrir"};
    default: break;
    }
    if (aim.longest && text.size() > aim.longest)
        return {Glyph::eye, L"Pode ter virado anexo" + at, L"Textos longos entram assim. Olhe antes de repetir", L"Reabrir", true, L"Pode ser anexo. Olhe lá"};
    return {Glyph::eye, L"Não conferido" + at, done.receipt.act == Act::send ? L"O texto pode ter entrado. Nada foi enviado" : L"O texto pode ter entrado. Olhe antes de repetir", L"Reabrir", true, L"Não conferido. Olhe lá"};
}

namespace {
// O texto direto continua pronto. O aviso não pede nada à pessoa.
const wchar_t* unrevised(Failure why) {
    switch (why) {
    case Failure::none: return L"Edite à vontade ou volte a falar";
    case Failure::resources: case Failure::memory: return L"Sem memória para revisar. Vale o texto direto";
    case Failure::missing: return L"Revisor não encontrado. Vale o texto direto";
    case Failure::length: return L"Trecho longo demais para revisar. Vale o texto direto";
    default: return L"A revisão falhou. Vale o texto direto";
    }
}
} // namespace

Range to_document(const Scene& scene, Range shown) {
    const auto place = [&](std::size_t p) {
        std::size_t before = 0;
        for (const auto& inset : scene.insets) {
            if (p < inset.range.end) return p > inset.range.begin ? inset.at : p - before;
            before += inset.range.end - inset.range.begin;
        }
        return p - before;
    };
    return {place(shown.begin), place(shown.end)};
}
Range to_scene(const std::vector<Inset>& insets, Range kept) {
    auto shown = kept;
    for (const auto& inset : insets) {
        const auto size = inset.range.end - inset.range.begin;
        // O cursor fica depois da prévia, onde vai continuar quando o texto chegar.
        if (inset.at <= kept.begin) shown.begin += size;
        if (kept.empty() ? inset.at <= kept.end : inset.at < kept.end) shown.end += size;
    }
    return shown;
}
std::wstring excerpt(const Scene& scene, Range shown) {
    std::wstring text;
    auto from = shown.begin;
    for (const auto& inset : scene.insets) {
        if (inset.range.end <= from) continue;
        if (inset.range.begin >= shown.end) break;
        if (inset.range.begin > from) text.append(scene.text, from, inset.range.begin - from);
        from = inset.range.end;
    }
    if (from < shown.end) text.append(scene.text, from, shown.end - from);
    return text;
}

const wchar_t* mode_name(Reviewing mode) {
    return mode == Reviewing::direct ? L"Direto" : mode == Reviewing::rules ? L"Regras locais" : L"Regras e modelo";
}
const wchar_t* key_name(SendKey key) {
    constexpr const wchar_t* names[]{L"Enter", L"Ctrl + Enter", L"Alt + Enter", L"Ctrl + Alt + Enter", L"Shift + Enter", L"Ctrl + Shift + Enter", L"Alt + Shift + Enter", L"Ctrl + Alt + Shift + Enter"};
    static_assert(std::size(names) == send_key_count);
    return names[static_cast<unsigned>(key) % send_key_count];
}
const std::wstring& place_of(const Aim& aim) { return !aim.site.name.empty() ? aim.site.name : aim.name.empty() ? aim.program : aim.name; }
const wchar_t* unsendable(const Aim& aim) {
    if (aim.terminal) return L"Este programa não deixa conferir o texto";
    // Em um navegador, o programa não diz para quem a mensagem iria.
    if (aim.site.vague || (aim.site.name.empty() && browses(aim.program))) return L"O site não foi identificado";
    return nullptr;
}
bool repeated(const Draft& draft) { return draft.delivered && (draft.delivered->outcome == Outcome::inserted || draft.delivered->outcome == Outcome::uncertain); }
Act planned(const Aim& aim, std::wstring_view text, bool again) {
    if (aim.wanted.act == Act::copy) return Act::copy;
    // Sem a consulta terminada, nada se sabe. A entrega confere de qualquer jeito.
    switch (aim.checked ? aim.barrier : Barrier::none) {
    case Barrier::closed: case Barrier::changed: case Barrier::secret: case Barrier::elevated: case Barrier::unsupported: return Act::copy;
    // Um programa ocupado pode voltar a tempo. A entrega confere de novo.
    default: return aim.terminal && clean(text).find(L'\n') != std::wstring::npos ? Act::copy :
        aim.wanted.act == Act::send && aim.checked && !again && !unsendable(aim) ? Act::send : Act::insert;
    }
}
std::size_t longest_paste(std::wstring_view program) {
    const auto is = [&](std::wstring_view name) { return program.size() == name.size() && !_wcsnicmp(program.data(), name.data(), name.size()); };
    return is(L"Codex") || is(L"ChatGPT") ? 4200 : is(L"Claude") ? 1800 : 0;
}

std::size_t count_words(std::wstring_view text) {
    std::size_t count = 0;
    bool inside = false;
    for (const auto c : text) {
        const bool word = !space(c);
        count += word && !inside;
        inside = word;
    }
    return count;
}

Note heard_note(const std::vector<Say>& said) {
    if (said.size() == 1) return {Glyph::voice, say_name(said.front()), L"Comando de voz reconhecido", L""};
    // Os nomes na ordem da fala, cada um uma vez.
    std::vector<Say> once;
    for (const auto say : said) if (std::ranges::find(once, say) == once.end()) once.push_back(say);
    std::wstring names;
    for (std::size_t i = 0; i < once.size() && i < 3; ++i) {
        std::wstring name = say_name(once[i]);
        if (i) name[0] = static_cast<wchar_t>(std::towlower(name[0]));
        names += (!i ? L"" : i + 1 == once.size() ? L" e " : L", ") + name;
    }
    if (once.size() > 3) names += L" e mais " + std::to_wstring(once.size() - 3);
    return {Glyph::voice, names, std::to_wstring(said.size()) + L" comandos de voz reconhecidos", L""};
}

Scene opening_scene() {
    Scene scene;
    scene.mood = Mood::opening;
    scene.hint = L"Espere \"Gravando\" para falar";
    return scene;
}

std::wstring stitch(const std::wstring& shown, const std::wstring& next) {
    const auto fresh = clean(next);
    if (fresh.empty()) return shown;
    if (shown.empty()) return fresh;
    const auto old = split(shown), now = split(fresh);
    // Nove segundos de fala rápida cabem com folga nas últimas palavras.
    const auto first = old.size() > 60 ? old.size() - 60 : 0;
    std::size_t best = 0, from = 0, to = 0;
    for (std::size_t i = first; i < old.size(); ++i)
        for (std::size_t j = 0; j < now.size(); ++j) {
            std::size_t run = 0;
            while (i + run < old.size() && j + run < now.size() && !now[j + run].key.empty() && old[i + run].key == now[j + run].key) ++run;
            // Entre sequências iguais, vale a mais perto do fim da fala.
            if (run && run >= best) { best = run; from = i; to = j; }
        }
    // Uma palavra curta em comum pode ser coincidência.
    if (best >= 2 || (best == 1 && (old.size() <= 2 || now.size() <= 2)))
        return shown.substr(0, old[from].begin) + fresh.substr(now[to].begin);
    return clean(shown) + L" … " + fresh;
}

void Composer::list(Shortcuts& input, Scene& scene) const {
    const auto drafts = input.drafts();
    for (const auto& draft : drafts) {
        scene.alive.push_back(draft.serial);
        if (!scene.rest && scene.mood != Mood::done) {
            if (draft.current) scene.draft = scene.drafts.size();
            const auto& text = draft.document->text();
            DraftEntry entry{{}, {}, draft.id};
            const auto first = std::find_if_not(text.begin(), text.end(), space) - text.begin();
            auto size = std::min<std::size_t>(60, text.size() - first);
            if (first + size < text.size() && size && IS_HIGH_SURROGATE(text[first + size - 1])) --size;
            entry.title = clean(std::wstring_view(text).substr(first, size));
            std::replace_if(entry.title.begin(), entry.title.end(), space, L' ');
            if (entry.title.empty()) entry.title = draft.waiting || draft.failed ? L"Fala ainda sem texto" : L"Rascunho vazio";
            // O que pede atenção vem antes do destino.
            entry.place = draft.failed ? L"Um trecho não foi transcrito" : draft.waiting ? L"Transcrevendo" :
                place ? place(draft.serial).name : L"";
            scene.drafts.push_back(std::move(entry));
        }
    }
    if (const auto serial = input.closed_serial()) scene.alive.push_back(serial);
}

Scene Composer::compose(Shortcuts& input) {
    const auto now = input.situation();
    const auto& draft = input.draft();
    const auto phase = draft.phase;
    const bool dictating = phase == Phase::dictating;
    Scene scene;
    scene.generation = input.generation();
    scene.keys = {input.key(Action::pause), input.key(Action::confirm), input.key(Action::cancel)};
    const auto unhelped = [&] {
        if (now.waived == Failure::missing && reviewer) if (auto why = reviewer(); !why.empty()) return why;
        return std::wstring(unrevised(now.waived));
    };

    if (!now.active) {
        glimpses_.clear();
        if (now.conflict) {
            scene.mood = Mood::error;
            scene.hint = L"Os atalhos foram desligados";
            scene.card = Card{L"Tecla em uso por outro programa",
                              L"Um dos atalhos do ditado está ocupado. Feche o outro programa e retome os atalhos na bandeja.", L"", Command::none};
            scene.dictation = dictation_;
            scene.fleeting = 8000;
        } else if (active_ && input.confirmations() != confirmations_ && !input.conclusion()) {
            // Uma vez só. A janela mostra o texto confirmado por um instante e sai.
            scene.mood = Mood::done;
            scene.text = widen(input.take_confirmed());
            scene.seconds = seconds_;
            scene.dictation = dictation_;
            scene.hint = L"Texto confirmado";
            scene.fleeting = 2200;
        } else {
            scene.rest = true;
        }
        active_ = false;
        scene.closed = input.closed();
        if (scene.closed) scene.farewell = input.closed_confirmed() ? L"Confirmado" : L"Ditado cancelado";
        if (const auto& done = input.conclusion(); done && done->closed == scene.closed && scene.rest)
            scene.note = outcome_note(*done, place ? place(done->serial) : Aim{}, scene.keys[1]);
        list(input, scene);
        return scene;
    }
    if (!active_) {
        ++dictation_;
        confirmations_ = input.confirmations();
        glimpses_.clear();
        active_ = true;
    }
    scene.limited = now.limited;
    scene.leaving = input.confirming();
    if (input.drafting()) dictation_ = draft.serial;
    scene.dictation = dictation_;
    if (place) scene.aim = place(draft.serial);

    // Prévia do trecho em gravação, conservada até o texto dele chegar.
    const auto& preview = input.preview();
    if (dictating && preview.active() && !preview.text().empty()) {
        const std::pair at{preview.key().begin_ms, preview.sequence()};
        if (at != seen_) {
            auto& shown = glimpses_[at.first];
            shown = stitch(shown, widen(preview.text()));
            seen_ = at;
        }
    }
    struct Piece { std::size_t at; std::wstring text; };
    std::vector<Piece> pieces;
    std::map<Id, std::wstring> kept;
    for (const auto& segment : draft.segments) {
        const auto it = glimpses_.find(segment.task.begin_ms);
        if (!segment.waiting || it == glimpses_.end()) continue;
        if (const auto range = draft.document.reserved(segment.slot)) pieces.push_back({range->begin, it->second});
        kept.insert(*it);
    }
    if (dictating) if (const auto it = glimpses_.find(now.begin_ms); it != glimpses_.end()) {
        // A pessoa pode mover o cursor enquanto fala. O trecho continua onde começou.
        pieces.push_back({input.dictating_at().value_or(draft.document.selection()).begin, it->second});
        kept.insert(*it);
    }
    // A prévia de outro rascunho volta com ele, se o texto ainda não tiver chegado.
    if (input.drafting())
        for (const auto& at : input.expected()) if (const auto it = glimpses_.find(at); it != glimpses_.end()) kept.insert(*it);
    glimpses_ = std::move(kept);
    std::stable_sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.at < b.at; });

    const auto& document = draft.document.text();
    std::size_t copied = 0;
    for (const auto& piece : pieces) {
        scene.text.append(document, copied, piece.at - copied);
        copied = piece.at;
        const auto start = scene.text.size();
        if (!scene.text.empty() && !space(scene.text.back())) scene.text += L' ';
        const auto begin = scene.text.size();
        scene.text += piece.text;
        scene.provisional.push_back({begin, scene.text.size()});
        if (copied < document.size() && !space(document[copied])) scene.text += L' ';
        scene.insets.push_back({{start, scene.text.size()}, piece.at});
    }
    scene.text.append(document, copied);
    scene.selection = to_scene(scene.insets, draft.document.selection());
    for (const auto& part : draft.document.spoken()) scene.spoken.push_back(to_scene(scene.insets, part));
    scene.spoken.insert(scene.spoken.end(), scene.provisional.begin(), scene.provisional.end());
    std::ranges::sort(scene.spoken, {}, &Range::begin);
    scene.editable = input.editable();
    for (const auto& h : draft.document.highlights())
        scene.marks.push_back({to_scene(scene.insets, h.range), h.attention, h.id, h.reason, h.original, h.suggestion, h.restored});
    scene.review = input.rules().value_or(false);
    if (mode) scene.mode = mode();
    scene.tools[0] = input.rules().has_value();
    scene.voice = input.commands().value_or(false);
    scene.tools[6] = input.commands().has_value();
    if (const auto& echo = draft.echo; echo.number) {
        scene.echo = echo.number;
        scene.heard = heard_note(echo.list);
    }
    scene.tools[1] = scene.editable && draft.document.can_undo();
    scene.tools[2] = scene.editable && draft.document.can_redo();
    scene.tools[3] = !std::all_of(document.begin(), document.end(), space);
    // Ligados também durante a gravação, para a janela dizer por que não troca.
    scene.tools[4] = input.drafting() && !input.pristine();
    scene.tools[5] = input.drafting();
    list(input, scene);

    Id spoken = 0;
    for (const auto& segment : draft.segments) spoken += segment.task.end_ms - segment.task.begin_ms;
    if (const auto* capture = input.capture(); capture && dictating) {
        const auto& view = capture->view();
        const auto length = view.samples / sample_rate, most = segment_limit / sample_rate;
        spoken += view.samples * 1000 / sample_rate;
        scene.soon = !now.opening && !now.stopping && length + 60 >= most;
        if (!now.opening && !now.stopping && length + 30 >= most) scene.left = static_cast<unsigned>(most - std::min<Id>(length, most));
        // De -48 dB até a escala cheia, como o indicador anterior.
        if (view.peak) scene.level = std::clamp(1.f + 20.f * std::log10(view.peak / 32768.f) / 48.f, 0.f, 1.f);
    }
    scene.seconds = static_cast<unsigned>(spoken / 1000);

    const bool kept_text = !std::all_of(document.begin(), document.end(), space);
    const bool repeat = repeated(draft);
    scene.act = now.delivering ? now.act : planned(scene.aim, document, repeat);
    const auto before = draft.delivered ? draft.delivered->outcome : Outcome::refused;
    scene.again = kept_text && scene.act == Act::insert && repeat;
    const auto refusal = now.refused == Barrier::none ? std::nullopt : now.tried == Act::undo ? std::optional(undo_card(now.refused, now.unsure, scene.aim.name)) :
        refusal_card(now.refused, now.tried, scene.aim.name);
    if (now.delivering) {
        scene.mood = Mood::delivering;
        scene.hint = scene.act == Act::copy ? L"O texto já foi copiado" : scene.act == Act::undo ? L"Conferindo o texto no destino" : scene.keys[2] + L" cancela";
        scene.tools = {};
    } else if (dictating) {
        scene.mood = now.opening ? Mood::opening : now.stopping ? Mood::transcribing : Mood::recording;
        scene.hint = now.opening ? L"Espere \"Gravando\" para falar" : now.stopping ? L"Seu texto já aparece aqui" :
            now.retained || now.silent || now.failure != Failure::none ? L"Confira o trecho anterior ao pausar" :
            now.holding && !now.stopping ? std::wstring(L"Solte a tecla para pausar") :
            scene.act == Act::send ? scene.keys[1] + L" insere e envia" : scene.keys[0] + L" pausa. " + scene.keys[1] + (scene.act == Act::copy ? L" copia" : L" insere");
        if (scene.mood != Mood::recording) scene.level = 0;
    } else if (now.retained || now.capture != CaptureError::none || now.failure != Failure::none || now.silent) {
        scene.mood = Mood::error;
        scene.hint = L"Seu texto está guardado";
        if (now.retained) scene.card = retained_card(now);
        else if (now.capture != CaptureError::none) {
            scene.card = source_card(now.capture, kept_text);
            scene.barred = now.capture == CaptureError::engine || now.capture == CaptureError::computer;
            // Nunca troca sozinho. A troca é um botão dos painéis.
            if (now.capture == CaptureError::missing && picked && picked())
                scene.card = Card{L"O microfone escolhido sumiu", sentence(L"O Enuncy não troca sozinho. Conecte-o de novo ou use o padrão do Windows.", kept_text), L"Escolher microfone", Command::microphones};
            if (now.capture == CaptureError::computer) if (const auto why = explain(now.lack)) {
                scene.card->title = why->title;
                scene.card->body = sentence(why->body, kept_text);
            }
            if (now.capture == CaptureError::engine && engine) if (const auto why = engine()) {
                scene.card->title = why->title;
                scene.card->body = sentence(why->body, kept_text);
            }
        }
        else if (now.failure != Failure::none)
            scene.card = Card{L"Falha no auxiliar de fala", sentence(L"Retome para tentar de novo.", kept_text), L"Retomar", Command::retry};
        else scene.card = Card{L"Nenhuma fala detectada", L"O áudio deste trecho ainda está na memória. Se você falou, transcreva sem o detector.",
                               L"Transcrever assim mesmo", Command::recover};
        if (!kept_text) scene.hint = L"Retome ou cancele com " + scene.keys[2];
    } else if (refusal) {
        scene.mood = Mood::error;
        scene.hint = L"Seu texto está guardado";
        scene.card = refusal;
        scene.refused = true;
        scene.tried = now.tried;
    } else if (draft.task && draft.task->engine == Engine::speech) {
        scene.mood = Mood::transcribing;
        scene.hint = now.limited ? L"Limite de dez minutos" : L"Seu texto já aparece aqui";
    } else if (draft.task) {
        scene.mood = Mood::reviewing;
        scene.hint = L"O texto direto já está pronto";
    } else if (kept_text) {
        scene.mood = Mood::paused;
        scene.hint = now.limited ? L"Limite de dez minutos. Confira e retome" :
            now.waived != Failure::none ? unhelped() : scene.aim.wanted.act == Act::copy ? std::wstring(L"Só copia. Não insere") :
            scene.act == Act::send ? L"Insere e aperta " + std::wstring(key_name(scene.aim.wanted.key)) : unhelped();
    } else {
        scene.hint = scene.keys[0] + L" para falar";
    }
    if (now.limited && !scene.leaving && !scene.card && !now.delivering && (!dictating || now.stopping))
        scene.card = Card{L"A gravação parou", L"O limite de dez minutos acabou. O que você falou está aqui.", L"Entendi", Command::noted};
    // O que se sabe antes de confirmar vale mais do que a dica de sempre.
    if (scene.mood == Mood::recording || ((scene.mood == Mood::transcribing || scene.mood == Mood::reviewing || scene.mood == Mood::paused) && kept_text)) {
        const wchar_t* known = scene.act == Act::copy ? scene.aim.wanted.act == Act::copy ? nullptr : obstacle(scene.aim) :
            scene.again ? before == Outcome::inserted ? L"Já inserido antes" : L"Pode já estar no destino" :
            scene.aim.longest && document.size() > scene.aim.longest ? scene.act == Act::send ? L"Texto longo. Pode não enviar" : L"Longo. Pode virar anexo" :
            // A escolha é enviar, e este campo não permite.
            scene.act == Act::insert && scene.aim.checked && scene.aim.wanted.act == Act::send ? scene.aim.terminal ? L"Terminal. Não vai enviar" : L"Site não identificado. Não vai enviar" : nullptr;
        if (known) {
            scene.hint = known;
            scene.warning = true;
        }
    }
    // Trocar o destino de um rascunho com conteúdo é sempre um pedido da pessoa. Um rascunho vazio muda sozinho.
    if (scene.editable && !dictating && !input.pristine()) {
        // Para copiar, um campo perdido não faz falta.
        const bool lost = scene.aim.checked && scene.aim.wanted.act != Act::copy && (scene.aim.barrier == Barrier::changed || scene.aim.barrier == Barrier::closed || scene.aim.barrier == Barrier::unsupported);
        const bool away = strayed && strayed();
        scene.movable = lost || away;
        if (away && !scene.warning && scene.mood != Mood::error && !scene.aim.name.empty()) scene.hint = L"Destino: " + place_of(scene.aim);
    }
    seconds_ = scene.seconds;
    return scene;
}
} // namespace enuncy
