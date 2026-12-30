#include "motion.hpp"

#include <cmath>
#include <d2d1effects.h>

namespace enuncy {
double curve(double x, double x1, double y1, double x2, double y2) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    const auto along = [](double t, double a, double b) { return 3 * (1 - t) * (1 - t) * t * a + 3 * (1 - t) * t * t * b + t * t * t; };
    double low = 0, high = 1;
    for (int i = 0; i < 30; ++i) {
        const double middle = (low + high) / 2;
        (along(middle, x1, x2) < x ? low : high) = middle;
    }
    return along(low, y1, y2);
}
double spring(double x) { return curve(x, .2, 1, .3, 1); }
double ease_out(double x) { return curve(x, 0, 0, .58, 1); }
double eased(Ease ease, double x) { return ease == Ease::spring ? spring(x) : ease == Ease::smooth ? ease_out(x) : std::clamp(x, 0., 1.); }

namespace {
bool equal(const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }
Box between(const Box& a, const Box& b, float k) {
    if (!a || !b) return b;
    const auto mix = [k](float from, float to) { return from + (to - from) * k; };
    return {mix(a.x, b.x), mix(a.y, b.y), mix(a.w, b.w), mix(a.h, b.h)};
}
} // namespace
bool operator==(const Pose& a, const Pose& b) {
    return a.width == b.width && a.height == b.height && a.size == b.size && equal(a.wave, b.wave) && equal(a.main, b.main) && equal(a.confirm, b.confirm) && equal(a.expand, b.expand);
}
Pose between(const Pose& from, const Pose& to, float part) {
    if (part >= 1) return to;
    const auto mix = [part](float a, float b) { return a + (b - a) * part; };
    return {mix(from.width, to.width), mix(from.height, to.height), between(from.wave, to.wave, part), between(from.main, to.main, part),
        between(from.confirm, to.confirm, part), between(from.expand, to.expand, part), mix(from.size, to.size)};
}
Pose lowered(Pose pose, float y) {
    for (auto* box : {&pose.wave, &pose.main, &pose.confirm, &pose.expand}) box->y += y;
    return pose;
}

void Phrase::say(const std::wstring& next, bool tone, double now, double lasts, bool moving) {
    if (next == text) { strong = tone; return; }
    old = moving ? std::exchange(text, next) : std::wstring();
    text = next;
    was = std::exchange(strong, tone);
    since = moving ? now : -1e9;
    length = lasts;
}

ComPtr<ID2D1CommandList> recorded(ID2D1DeviceContext* context, const std::function<void()>& paint) {
    ComPtr<ID2D1CommandList> list;
    if (FAILED(context->CreateCommandList(&list))) return {};
    ComPtr<ID2D1Image> canvas;
    context->GetTarget(&canvas);
    context->SetTarget(list.Get());
    paint();
    context->SetTarget(canvas.Get());
    return SUCCEEDED(list->Close()) ? list : ComPtr<ID2D1CommandList>{};
}
void mist(ID2D1DeviceContext* context, ID2D1Image* image, float seen, float blur, float rise) {
    if (!image || seen <= 0) return;
    D2D1_MATRIX_3X2_F before{};
    context->GetTransform(&before);
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->PushLayer(D2D1_LAYER_PARAMETERS1{D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::Matrix3x2F::Identity(), std::min(seen, 1.f), nullptr, D2D1_LAYER_OPTIONS1_NONE}, nullptr);
    const D2D1_POINT_2F at{0, rise};
    ComPtr<ID2D1Effect> effect;
    if (blur > .3f && SUCCEEDED(context->CreateEffect(CLSID_D2D1GaussianBlur, &effect))) {
        effect->SetInput(0, image);
        effect->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, blur);
        context->DrawImage(effect.Get(), at);
    } else context->DrawImage(image, at);
    context->PopLayer();
    context->SetTransform(before);
}
void veiled(ID2D1RenderTarget* target, float seen, float blur, float rise, const std::function<void()>& paint) {
    if (seen <= 0) return;
    ComPtr<ID2D1DeviceContext> context;
    if (seen >= 1 || FAILED(target->QueryInterface(IID_PPV_ARGS(&context)))) return paint();
    mist(context.Get(), recorded(context.Get(), paint).Get(), seen, blur, rise);
}

void spoken(ID2D1RenderTarget* target, const Phrase& phrase, double now, float scale, const std::function<void(const std::wstring&, bool, float)>& draw) {
    if (phrase.resting(now)) return draw(phrase.text, phrase.strong, 1);
    const double age = now - phrase.since;
    const auto gone = static_cast<float>(std::clamp(age / .13, 0., 1.)), part = static_cast<float>(ease_out((age - .05) / phrase.length));
    if (!phrase.old.empty()) veiled(target, gone >= 1 ? 0 : std::min(1 - gone, .999f), gone * 4 * scale, 0, [&] { draw(phrase.old, phrase.was, 1); });
    veiled(target, std::min(part, .999f), (1 - part) * 7 * scale, (1 - part) * 6 * scale, [&] { draw(phrase.text, phrase.strong, part); });
}
} // namespace enuncy
