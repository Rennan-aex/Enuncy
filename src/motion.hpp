#pragma once
// Contas do movimento de docs/ux/movimento.html: curvas, valores que vão de onde estão até o destino e trocas de texto.
#include "surface.hpp"

#include <algorithm>
#include <functional>
#include <utility>

namespace enuncy {
// Curvas do CSS, com x resolvido por bisseção.
double curve(double x, double x1, double y1, double x2, double y2);
double spring(double x);
double ease_out(double x);
enum class Ease { spring, smooth, straight };
double eased(Ease ease, double x);

// Um valor que vai de onde está até o destino, sempre na direção dele. Os tempos são em segundos.
class Glide {
public:
    Glide(float value = 0) : from_(value), to_(value) {}
    void set(float value) { from_ = to_ = value; length_ = 0; }
    void go(float value, double now, double length, Ease ease = Ease::spring, double wait = 0) {
        from_ = at(now);
        to_ = value;
        begin_ = now + wait;
        length_ = length;
        ease_ = ease;
    }
    float at(double now) const {
        if (length_ <= 0 || now >= begin_ + length_) return to_;
        return now <= begin_ ? from_ : from_ + (to_ - from_) * static_cast<float>(eased(ease_, (now - begin_) / length_));
    }
    float goal() const { return to_; }
    bool resting(double now) const { return length_ <= 0 || now >= begin_ + length_; }

private:
    float from_ = 0, to_ = 0;
    double begin_ = 0, length_ = 0;
    Ease ease_ = Ease::spring;
};

// As peças que existem na janela pequena e na grande, em posições da janela a 100%.
struct Pose {
    float width = 0, height = 0;
    Box wave, main, confirm, expand;
    // 0 é a pequena e 1, a grande.
    float size = 0;
};
bool operator==(const Pose& a, const Pose& b);
// Uma peça que só existe em um dos lados já fica no destino.
Pose between(const Pose& from, const Pose& to, float part);
Pose lowered(Pose pose, float y);

// Uma frase que troca. A de antes some, e a nova chega logo depois, com cor, desfoque, posição e opacidade.
struct Phrase {
    std::wstring text, old;
    // Um tom que a pessoa vê junto com a frase, como o de aviso.
    bool strong = false, was = false;
    double since = -1e9, length = .24;
    void say(const std::wstring& next, bool tone, double now, double lasts, bool moving);
    bool resting(double now) const { return now >= since + .05 + length; }
};

// Guarda um desenho para depois. Não pode haver recorte nem camada abertos. Vazio se não deu.
ComPtr<ID2D1CommandList> recorded(ID2D1DeviceContext* context, const std::function<void()>& paint);
void mist(ID2D1DeviceContext* context, ID2D1Image* image, float seen, float blur, float rise);
// Desenha com opacidade, desfoque e deslocamento, em pixels reais. Com seen em 1, desenha direto.
void veiled(ID2D1RenderTarget* target, float seen, float blur, float rise, const std::function<void()>& paint);
// draw recebe a frase, se ela é a de antes, e quanto da nova já chegou.
void spoken(ID2D1RenderTarget* target, const Phrase& phrase, double now, float scale, const std::function<void(const std::wstring&, bool strong, float part)>& draw);
} // namespace enuncy
