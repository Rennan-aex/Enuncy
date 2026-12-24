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

    if (!now.active) {
        glimpses_.clear();
        if (now.conflict) {
            scene.mood = Mood::error;
            scene.hint = L"Os atalhos foram desligados";
            scene.card = Card{L"Tecla em uso por outro programa",
                              L"Um dos atalhos do ditado está ocupado. Feche o outro programa e retome os atalhos na bandeja.", L"", Command::none};
            scene.dictation = dictation_;
            scene.fleeting = 8000;
        } else if (active_ && input.confirmations() != confirmations_) {
            // Uma vez só. A janela mostra o texto confirmado por um instante e sai.
            scene.mood = Mood::done;
            scene.text = widen(input.take_confirmed());
            scene.seconds = seconds_;
            scene.dictation = dictation_;
            scene.hint = L"Texto confirmado. Ainda sem inserção";
            scene.fleeting = 2200;
        } else {
            scene.rest = true;
        }
        active_ = false;
        scene.closed = input.closed();
        if (scene.closed) scene.farewell = input.closed_confirmed() ? L"Confirmado" : L"Ditado cancelado";
        list(input, scene);
        return scene;
    }
    if (!active_) {
        ++dictation_;
        confirmations_ = input.confirmations();
        glimpses_.clear();
        active_ = true;
    }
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
    scene.tools[0] = input.rules().has_value();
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
        if (!now.opening && !now.stopping && length + 30 >= most) scene.left = static_cast<unsigned>(most - std::min<Id>(length, most));
        // De -48 dB até a escala cheia, como o indicador anterior.
        if (view.peak) scene.level = std::clamp(1.f + 20.f * std::log10(view.peak / 32768.f) / 48.f, 0.f, 1.f);
    }
    scene.seconds = static_cast<unsigned>(spoken / 1000);

    const bool kept_text = !std::all_of(document.begin(), document.end(), space);
    if (dictating) {
        scene.mood = now.opening ? Mood::opening : now.stopping ? Mood::transcribing : Mood::recording;
        scene.hint = now.opening ? L"Espere \"Gravando\" para falar" : now.stopping ? L"Seu texto já aparece aqui" :
            now.retained || now.silent || now.failure != Failure::none ? L"Confira o trecho anterior ao pausar" : L"Mouse 4 pausa. Mouse 5 confirma";
        if (scene.mood != Mood::recording) scene.level = 0;
    } else if (now.retained || now.capture != CaptureError::none || now.failure != Failure::none || now.silent) {
        scene.mood = Mood::error;
        scene.hint = L"Seu texto está guardado";
        if (now.retained) scene.card = retained_card(now);
        else if (now.capture != CaptureError::none) scene.card = source_card(now.capture, kept_text);
        else if (now.failure != Failure::none)
            scene.card = Card{L"Falha no auxiliar de fala", sentence(L"Retome para tentar de novo.", kept_text), L"Retomar", Command::retry};
        else scene.card = Card{L"Nenhuma fala detectada", L"O áudio deste trecho ainda está na memória. Se você falou, transcreva sem o detector.",
                               L"Transcrever assim mesmo", Command::recover};
        if (!kept_text) scene.hint = L"Retome ou cancele com Esc";
    } else if (draft.task && draft.task->engine == Engine::speech) {
        scene.mood = Mood::transcribing;
        scene.hint = now.limited ? L"Limite de dez minutos" : L"Seu texto já aparece aqui";
    } else if (draft.task) {
        scene.mood = Mood::reviewing;
        scene.hint = L"O texto direto já está pronto";
    } else if (kept_text) {
        scene.mood = Mood::paused;
        scene.hint = now.limited ? L"Limite de dez minutos. Confira e retome" : unrevised(now.waived);
    } else {
        scene.hint = L"Mouse 4 para falar";
    }
    seconds_ = scene.seconds;
    return scene;
}
} // namespace enuncy
