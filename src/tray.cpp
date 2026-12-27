#include "tray.hpp"

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace enuncy {
namespace {
constexpr float pi = 3.14159265f, menu_width = 318, row = 36, line = 9;
constexpr Type item_type{Face::text, 14}, key_type{Face::text, 13}, title_type{Face::strong, 15}, detail_type{Face::text, 13};

struct Inks { D2D1_COLOR_F ink, live, back; };

// O fio do Enuncy em uma tela de 16. Ondulado parado, dentro de um círculo gravando, e reto com um corte quando suspenso.
void draw_state(Kit& kit, ID2D1RenderTarget* target, TrayIcon icon, const Inks& inks) {
    ComPtr<ID2D1SolidColorBrush> ink, live, back;
    target->CreateSolidColorBrush(inks.ink, &ink);
    target->CreateSolidColorBrush(inks.live, &live);
    target->CreateSolidColorBrush(inks.back, &back);
    if (!ink || !live || !back) return;
    const auto wave = [&](float from, float to, float high, float turns, bool swell, ID2D1Brush* brush, float width) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(kit.drawing()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
        for (int i = 0; i <= 40; ++i) {
            const float p = i / 40.f, size = swell ? std::sin(pi * (.8f * p + .1f)) : 1;
            const D2D1_POINT_2F at{from + (to - from) * p, 8 - std::sin(2 * pi * p * turns) * high * size};
            if (i) sink->AddLine(at);
            else sink->BeginFigure(at, D2D1_FIGURE_BEGIN_HOLLOW);
        }
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (SUCCEEDED(sink->Close())) target->DrawGeometry(path.Get(), brush, width, kit.round());
    };
    if (icon == TrayIcon::idle) wave(1.4f, 14.6f, 5.2f, 1.5f, true, ink.Get(), 1.8f);
    if (icon == TrayIcon::recording) {
        target->FillEllipse({{8, 8}, 7.5f, 7.5f}, live.Get());
        wave(3.4f, 12.6f, 2.7f, 1, false, back.Get(), 1.7f);
    }
    if (icon == TrayIcon::suspended) {
        // O corte abre espaço no fio, sem depender da cor do que está atrás.
        const auto thick = [&](D2D1_POINT_2F a, D2D1_POINT_2F b, float width) {
            ComPtr<ID2D1PathGeometry> path, wide;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(kit.drawing()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return wide;
            sink->BeginFigure(a, D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(b);
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            sink.Reset();
            if (FAILED(kit.drawing()->CreatePathGeometry(&wide)) || FAILED(wide->Open(&sink))) return ComPtr<ID2D1PathGeometry>{};
            path->Widen(width, kit.round(), nullptr, .02f, sink.Get());
            sink->Close();
            return wide;
        };
        const auto thread = thick({1.5f, 8}, {14.5f, 8}, 1.7f), gap = thick({5, 14}, {11, 2}, 5);
        ComPtr<ID2D1PathGeometry> left;
        ComPtr<ID2D1GeometrySink> sink;
        if (thread && gap && SUCCEEDED(kit.drawing()->CreatePathGeometry(&left)) && SUCCEEDED(left->Open(&sink))) {
            thread->CombineWithGeometry(gap.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, .02f, sink.Get());
            if (SUCCEEDED(sink->Close())) target->FillGeometry(left.Get(), ink.Get());
        }
        target->DrawLine({5.4f, 13.2f}, {10.6f, 2.8f}, ink.Get(), 1.7f, kit.round());
    }
}
ComPtr<ID2D1DCRenderTarget> make_target(Kit& kit, bool clear) {
    ComPtr<ID2D1DCRenderTarget> target;
    const auto wanted = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        {DXGI_FORMAT_B8G8R8A8_UNORM, clear ? D2D1_ALPHA_MODE_PREMULTIPLIED : D2D1_ALPHA_MODE_IGNORE}, 96, 96);
    if (kit.drawing()) kit.drawing()->CreateDCRenderTarget(&wanted, &target);
    return target;
}
// Uma imagem de 32 bits para desenhar, com a primeira linha em cima.
struct Canvas {
    Canvas(int w, int h) : width(w), height(h), dc(CreateCompatibleDC(nullptr)) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(info.bmiHeader), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* at = nullptr;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &at, nullptr, 0);
        bits = static_cast<BYTE*>(at);
        if (bitmap) before = SelectObject(dc, bitmap);
    }
    ~Canvas() {
        if (before) SelectObject(dc, before);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;
    int width, height;
    HDC dc{};
    HBITMAP bitmap{};
    HGDIOBJ before{};
    BYTE* bits = nullptr;
};
// Onde está a letra que escolhe o item.
std::size_t accent(const std::wstring& text, wchar_t letter) {
    return std::find_if(text.begin(), text.end(), [&](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)) == letter; }) - text.begin();
}
std::wstring counted(std::size_t count) { return std::to_wstring(count) + (count == 1 ? L" rascunho" : L" rascunhos"); }
} // namespace

bool dark_taskbar() {
    if (windows_contrast()) {
        const auto back = GetSysColor(COLOR_WINDOW);
        return GetRValue(back) + GetGValue(back) + GetBValue(back) < 384;
    }
    DWORD light = 0, size = sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme",
        RRF_RT_REG_DWORD, nullptr, &light, &size) != ERROR_SUCCESS || !light;
}

HICON make_tray_icon(Kit& kit, TrayIcon icon, int size, bool dark) {
    Canvas canvas(size, size);
    const auto target = make_target(kit, true);
    const RECT all{0, 0, size, size};
    if (!canvas.bits || !target || FAILED(target->BindDC(canvas.dc, &all))) return nullptr;
    target->BeginDraw();
    target->Clear(D2D1_COLOR_F{});
    target->SetTransform(D2D1::Matrix3x2F::Scale(size / 16.f, size / 16.f));
    draw_state(kit, target.Get(), icon, dark ? Inks{tint(RGB(255, 255, 255)), tint(RGB(0xff, 0x6a, 0x52)), tint(RGB(0x15, 0x17, 0x1b))} :
        Inks{tint(RGB(0x15, 0x17, 0x1b)), tint(RGB(0xe0, 0x36, 0x1f)), tint(RGB(255, 255, 255))});
    if (FAILED(target->EndDraw())) return nullptr;
    GdiFlush();
    // Um ícone guarda as cores sem a transparência aplicada.
    for (int i = 0; i < size * size; ++i) {
        auto* p = canvas.bits + i * 4;
        if (p[3]) for (int c = 0; c < 3; ++c) p[c] = static_cast<BYTE>(std::min(255, (p[c] * 255 + p[3] / 2) / p[3]));
    }
    const std::vector<BYTE> empty(static_cast<std::size_t>((size + 15) / 16) * 2 * size);
    ICONINFO info{TRUE, 0, 0, CreateBitmap(size, size, 1, 1, empty.data()), canvas.bitmap};
    if (!info.hbmMask) return nullptr;
    SelectObject(canvas.dc, std::exchange(canvas.before, nullptr));
    const auto made = CreateIconIndirect(&info);
    DeleteObject(info.hbmMask);
    return made;
}

TrayContent compose_tray(const TrayFacts& facts) {
    TrayContent made;
    const bool broken = facts.engine && !facts.checking;
    if (facts.recording) {
        made.icon = TrayIcon::recording;
        made.title = made.tip = L"Gravando";
        made.detail = facts.clock + (facts.place.empty() ? L"" : L", em " + facts.place);
    } else if (facts.engine) {
        if (facts.suspended) made.icon = TrayIcon::suspended;
        made.title = made.tip = facts.engine->title;
        made.detail = facts.engine->body;
        made.alarm = broken;
    } else if (facts.suspended) {
        made.icon = TrayIcon::suspended;
        made.title = made.tip = L"Atalhos suspensos";
        made.detail = L"Mouse e teclado estão livres";
    } else if (facts.conflicted) {
        made.title = made.tip = L"Um atalho está em uso";
        made.detail = L"Outro programa já usa a mesma tecla";
        made.alarm = true;
    } else if (facts.stuck) {
        made.title = L"Trecho sem texto";
        made.detail = L"O áudio ainda está na memória";
        made.tip = L"Um trecho ficou sem texto";
        made.alarm = true;
    } else {
        made.title = facts.active ? L"Ditado aberto" : L"Pronto";
        made.tip = facts.active ? L"Parado, com um ditado aberto" : facts.drafts ? L"Parado, com " + counted(facts.drafts) : L"Parado";
        made.detail = facts.drafts ? counted(facts.drafts) + L" na memória" : facts.review == Reviewing::direct ? L"Texto direto" : mode_name(facts.review);
    }
    // Sem os painéis abertos, é aqui que a pessoa fica sabendo.
    if (facts.unread) made.detail = L"settings.json não foi entendido";
    else if (facts.failed) made.detail = L"Não deu para guardar as preferências";
    made.tip = L"Enuncy. " + made.tip;

    std::vector<TrayItem> items;
    const auto add = [&](bool wanted, TrayItem item) { if (wanted) items.push_back(std::move(item)); };
    const auto split = [&] { if (!items.empty() && items.back().id != tray::separator) items.push_back({}); };
    const bool lit = facts.enabled && !facts.recording;
    add(lit && !facts.active && !facts.engine, {tray::begin, L"Iniciar ditado", L'i', Glyph::mic, facts.key});
    add(lit && !facts.active, {tray::blank, L"Abrir editor vazio", L'v', Glyph::plus});
    // Com um ditado aberto, os rascunhos já estão na janela.
    add(lit && !facts.active && facts.drafts, {tray::drafts, L"Abrir rascunhos (" + std::to_wstring(facts.drafts) + L")", L'u', Glyph::layers});
    add(facts.recoverable, {tray::recover, L"Transcrever sem detector de fala", L'd', Glyph::voice});
    add(facts.stuck, {tray::discard, L"Descartar trecho sem texto", L'm', Glyph::cross});
    add(lit && facts.closed, {tray::reopen, L"Reabrir último ditado", L'b', Glyph::undo});
    add(facts.closed && !facts.recording, {tray::erase, L"Apagar último ditado da memória", L'o', Glyph::trash});
    add(lit && facts.undoable, {tray::withdraw, L"Desfazer última inserção", L'z', Glyph::undo});
    split();
    add(true, facts.suspended ? TrayItem{tray::toggle, L"Retomar atalhos", L'r', Glyph::play} : TrayItem{tray::toggle, L"Suspender atalhos", L's', Glyph::pause});
    add(facts.loaded && !facts.recording, {tray::unload, L"Liberar modelos", L'l', Glyph::chip});
    add(!facts.loaded && facts.loadable && !facts.recording && !facts.engine, {tray::load, L"Carregar modelos", L'c', Glyph::chip});
    split();
    const auto shade = [&](Theme theme, const wchar_t* text, wchar_t letter) {
        return TrayItem{tray::themes + static_cast<UINT>(theme), text, letter, Glyph::none, {}, facts.theme == theme};
    };
    // Fica aqui até a página Aparência existir.
    items.push_back({tray::theme, L"Tema", L't', Glyph::eye, {}, false,
        {shade(Theme::system, L"Seguir o Windows", L'w'), shade(Theme::light, L"Claro", L'c'), shade(Theme::dark, L"Escuro", L'e')}});
    add(true, {tray::panels, L"Painéis", L'p', Glyph::sliders});
    add(true, {tray::quit, L"Sair", L'a', Glyph::power});
    made.items = std::move(items);
    return made;
}

TrayMenu::TrayMenu(Kit& kit, TrayContent content, const Palette& palette, UINT dpi)
    : kit_(kit), content_(std::move(content)), palette_(palette), unit_(dpi / 96.f), back_(CreateSolidBrush(palette.solid)), target_(make_target(kit, false)) {
    menu_ = CreatePopupMenu();
    // O estado vem no alto, e não pode ser escolhido.
    if (menu_ && !(append(menu_, nullptr, nullptr) && fill(menu_, content_.items))) DestroyMenu(std::exchange(menu_, nullptr));
}
TrayMenu::~TrayMenu() {
    if (menu_) DestroyMenu(menu_);
    if (back_) DeleteObject(back_);
}
bool TrayMenu::append(HMENU menu, const TrayItem* item, HMENU below) {
    auto& entry = entries_.emplace_back();
    entry.item = item;
    entry.name = !item ? content_.title + L". " + content_.detail : item->key.empty() ? item->text : item->text + L", " + item->key;
    entry.said = {MSAA_MENU_SIG, static_cast<DWORD>(entry.name.size()), entry.name.data()};
    MENUITEMINFOW info{sizeof(info)};
    const bool split = item && item->id == tray::separator;
    info.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_ID | MIIM_STATE | MIIM_STRING | (below ? MIIM_SUBMENU : 0);
    info.fType = MFT_OWNERDRAW | (split ? MFT_SEPARATOR : 0) | (item && item->id >= tray::themes && item->id < tray::themes + 3 ? MFT_RADIOCHECK : 0);
    info.fState = (item ? 0 : MFS_DISABLED) | (item && item->checked ? MFS_CHECKED : 0);
    info.wID = item ? item->id : 0;
    info.dwItemData = reinterpret_cast<ULONG_PTR>(&entry);
    // O sublinhado diz ao Windows qual é a letra. Sem ele, valeria a primeira de cada item, e duas começam igual.
    auto marked = entry.name;
    if (item && item->letter) if (const auto at = accent(marked, item->letter); at < marked.size()) marked.insert(at, 1, L'&');
    info.dwTypeData = marked.data();
    info.hSubMenu = below;
    return InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &info) != FALSE;
}
bool TrayMenu::fill(HMENU menu, const std::vector<TrayItem>& items) {
    MENUINFO info{sizeof(info), MIM_BACKGROUND, 0, 0, back_, 0, 0};
    SetMenuInfo(menu, &info);
    for (const auto& item : items) {
        HMENU below{};
        if (!item.more.empty()) {
            below = CreatePopupMenu();
            if (!below || !fill(below, item.more)) { if (below) DestroyMenu(below); return false; }
        }
        if (!append(menu, &item, below)) { if (below) DestroyMenu(below); return false; }
    }
    return true;
}
SIZE TrayMenu::size(const Entry& entry) const {
    float height = row, width = menu_width;
    if (!entry.item) height = 69;
    else if (entry.item->id == tray::separator) height = line;
    else if (entry.item->id >= tray::themes && entry.item->id < tray::themes + 3) width = 200;
    return {std::lround(width * unit_), std::lround(height * unit_)};
}
bool TrayMenu::measure(MEASUREITEMSTRUCT& item) {
    if (item.CtlType != ODT_MENU || !item.itemData) return false;
    const auto wanted = size(*reinterpret_cast<const Entry*>(item.itemData));
    // O Windows soma a coluna da marca, que aqui não existe.
    item.itemWidth = std::max<LONG>(1, wanted.cx - GetSystemMetricsForDpi(SM_CXMENUCHECK, static_cast<UINT>(unit_ * 96)));
    item.itemHeight = wanted.cy;
    return true;
}
void TrayMenu::paint(Pen& pen, const Entry& entry, float width, float height, bool hot, bool lined) {
    const auto& p = palette_;
    pen.fill({0, 0, width, height}, tint(p.solid));
    if (!entry.item) {
        const auto color = tint(content_.alarm ? p.attention : p.ink);
        if (content_.alarm) pen.icon(Glyph::warn, 18, 13, 18, color);
        else {
            D2D1_MATRIX_3X2_F before{};
            pen.target()->GetTransform(&before);
            pen.target()->SetTransform(D2D1::Matrix3x2F::Scale(18 / 16.f, 18 / 16.f) * D2D1::Matrix3x2F::Translation(18, 13) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
            draw_state(kit_, pen.target(), content_.icon, {tint(p.ink), tint(p.live), tint(p.solid)});
            pen.target()->SetTransform(before);
        }
        pen.text(content_.title, {48, 11, width - 66, 21}, title_type, content_.icon == TrayIcon::recording ? tint(p.live) : color);
        pen.text(content_.detail, {48, 34, width - 66, 18}, detail_type, tint(p.dim));
        return pen.fill({18, 64, width - 36, 1}, tint(p.line));
    }
    const auto& item = *entry.item;
    if (item.id == tray::separator) return pen.fill({18, 4, width - 36, 1}, tint(p.line));
    if (hot) pen.fill({6, 0, width - 12, height}, tint(p.contrast ? p.selection : p.button), 8);
    const auto ink = tint(hot && p.contrast ? p.selected : p.ink), dim = hot && p.contrast ? ink : tint(p.dim);
    if (item.checked) pen.icon(Glyph::check, 18, height / 2 - 9, 18, hot && p.contrast ? ink : tint(p.blue));
    else if (item.glyph != Glyph::none) pen.icon(item.glyph, 18, height / 2 - 9, 18, dim);
    const Box box{48, 0, width - 66, height};
    pen.text(item.text, box, item_type, ink);
    if (lined && item.letter) {
        // A letra que escolhe o item, quando o Windows mostra os sublinhados.
        if (const auto at = accent(item.text, item.letter); at < item.text.size())
            pen.fill({48 + kit_.width(item.text.substr(0, at), item_type), height / 2 + 9, std::max(3.f, kit_.width(item.text.substr(at, 1), item_type)), 1}, ink);
    }
    if (!item.key.empty()) pen.text(item.key, {width - 18 - kit_.width(item.key, key_type), 0, 200, height}, key_type, dim);
    if (!item.more.empty()) {
        pen.line(width - 26, height / 2 - 4, width - 22, height / 2, dim, 1.5f);
        pen.line(width - 22, height / 2, width - 26, height / 2 + 4, dim, 1.5f);
    }
}
bool TrayMenu::draw(const DRAWITEMSTRUCT& item) {
    if (item.CtlType != ODT_MENU || !item.itemData) return false;
    const auto& entry = *reinterpret_cast<const Entry*>(item.itemData);
    if (!target_ || FAILED(target_->BindDC(item.hDC, &item.rcItem))) return false;
    target_->BeginDraw();
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target_->SetTransform(D2D1::Matrix3x2F::Scale(unit_, unit_));
    Pen pen(kit_, target_.Get());
    paint(pen, entry, (item.rcItem.right - item.rcItem.left) / unit_, (item.rcItem.bottom - item.rcItem.top) / unit_,
        (item.itemState & ODS_SELECTED) != 0, !(item.itemState & ODS_NOACCEL));
    if (FAILED(target_->EndDraw())) target_ = make_target(kit_, false);
    // Sem isto, o Windows desenha a seta dele por cima.
    if (entry.item && !entry.item->more.empty()) ExcludeClipRect(item.hDC, item.rcItem.left, item.rcItem.top, item.rcItem.right, item.rcItem.bottom);
    return true;
}
std::optional<LRESULT> TrayMenu::letter(wchar_t typed, HMENU menu) const {
    typed = static_cast<wchar_t>(std::towlower(typed));
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        MENUITEMINFOW info{sizeof(info), MIIM_DATA};
        if (!GetMenuItemInfoW(menu, i, TRUE, &info)) continue;
        const auto* entry = reinterpret_cast<const Entry*>(info.dwItemData);
        if (entry && entry->item && entry->item->letter == typed) return MAKELRESULT(i, MNC_EXECUTE);
    }
    return {};
}
bool TrayMenu::still(Image& image, UINT hot) {
    LONG wide = 0, tall = 0;
    std::vector<const Entry*> shown;
    for (const auto& entry : entries_) {
        const bool inner = entry.item && entry.item->id >= tray::themes && entry.item->id < tray::themes + 3;
        if (inner) continue;
        shown.push_back(&entry);
        wide = std::max(wide, size(entry).cx);
        tall += size(entry).cy;
    }
    Canvas canvas(wide, tall);
    if (!canvas.bits) return false;
    LONG y = 0;
    for (const auto* entry : shown) {
        DRAWITEMSTRUCT item{ODT_MENU, 0, 0, 0, static_cast<UINT>(ODS_NOACCEL | (hot && entry->item && entry->item->id == hot ? ODS_SELECTED : 0)), nullptr, canvas.dc,
            {0, y, wide, y + size(*entry).cy}, reinterpret_cast<ULONG_PTR>(entry)};
        if (!draw(item)) return false;
        SelectClipRgn(canvas.dc, nullptr);
        y = item.rcItem.bottom;
    }
    GdiFlush();
    image.width = wide;
    image.height = tall;
    image.data.assign(canvas.bits, canvas.bits + static_cast<std::size_t>(wide) * tall * 4);
    for (std::size_t i = 3; i < image.data.size(); i += 4) image.data[i] = 255;
    return true;
}
} // namespace enuncy
