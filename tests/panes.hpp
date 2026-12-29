#pragma once
// Os painéis vistos de fora, pela automação do Windows, como um leitor de tela os vê. O programa roda em outra thread do teste.
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include "patient.hpp"
#include "stuck.hpp"

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace panes {
using Microsoft::WRL::ComPtr;

inline HWND window() {
    HWND found = nullptr;
    EnumWindows([](HWND w, LPARAM out) -> BOOL {
        wchar_t name[32]{};
        DWORD owner = 0;
        GetWindowThreadProcessId(w, &owner);
        GetClassNameW(w, name, 32);
        if (owner != GetCurrentProcessId() || wcscmp(name, L"Enuncy.Paineis") || !IsWindowVisible(w)) return TRUE;
        *reinterpret_cast<HWND*>(out) = w;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
inline IUIAutomation* automation() {
    thread_local const HRESULT started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    thread_local ComPtr<IUIAutomation> made;
    if (!made && (SUCCEEDED(started) || started == RPC_E_CHANGED_MODE) && SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&made)))) {
        // Antes de cada ação, a automação tenta pôr o foco na janela. Fora da área em uso isso falha, e só depois de dois segundos.
        ComPtr<IUIAutomation2> settings;
        if (SUCCEEDED(made.As(&settings))) settings->put_AutoSetFocus(FALSE);
    }
    if (made) patient(made.Get());
    return made.Get();
}
struct Seen {
    std::wstring name, help;
    CONTROLTYPEID type = 0;
    bool enabled = false, reachable = false, focused = false;
    // Ligado ou escolhido. Vazio se o controle não tem estado.
    std::optional<bool> on;
    std::optional<double> value;
    ComPtr<IUIAutomationElement> element;
};
inline std::vector<Seen> all(HWND at = window()) {
    std::vector<Seen> list;
    auto* uia = automation();
    // Uma janela já à vista, mas ainda desenhando, pode ser lida como vazia, sem erro. Vale esperar que ela responda.
    if (!at) return list;
    if (DWORD_PTR reply = 0; !SendMessageTimeoutW(at, WM_NULL, 0, 0, SMTO_NORMAL, 20000, &reply)) {
        if (IsWindow(at)) tell_stuck(at);
        return list;
    }
    ComPtr<IUIAutomationElement> root;
    ComPtr<IUIAutomationCondition> any;
    ComPtr<IUIAutomationElementArray> found;
    int size = 0;
    // Tudo de uma vez. Perguntar um valor por vez leva segundos.
    ComPtr<IUIAutomationCacheRequest> wanted;
    if (!uia || !at || FAILED(uia->CreateCacheRequest(&wanted))) return list;
    for (const auto id : {UIA_NamePropertyId, UIA_HelpTextPropertyId, UIA_ControlTypePropertyId, UIA_IsEnabledPropertyId, UIA_IsKeyboardFocusablePropertyId, UIA_HasKeyboardFocusPropertyId,
             UIA_IsTogglePatternAvailablePropertyId, UIA_ToggleToggleStatePropertyId, UIA_IsSelectionItemPatternAvailablePropertyId, UIA_SelectionItemIsSelectedPropertyId,
             UIA_IsRangeValuePatternAvailablePropertyId, UIA_RangeValueValuePropertyId}) wanted->AddProperty(id);
    // Sem resposta em 20 segundos, por aqui ou pela mensagem de cima, a janela travou.
    if (const auto asked = uia->ElementFromHandle(at, &root); FAILED(asked)) {
        std::fprintf(stderr, "\na automação do Windows recusou a janela: %08lx", static_cast<unsigned long>(asked));
        if (IsWindow(at)) tell_stuck(at);
        return list;
    }
    if (!root || FAILED(uia->get_RawViewCondition(&any))) return list;
    if (const auto read = root->FindAllBuildCache(TreeScope_Descendants, any.Get(), wanted.Get(), &found); FAILED(read)) {
        std::fprintf(stderr, "\na automação do Windows não leu a janela: %08lx", static_cast<unsigned long>(read));
        if (IsWindow(at)) tell_stuck(at);
        return list;
    }
    if (!found || FAILED(found->get_Length(&size))) return list;
    for (int i = 0; i < size; ++i) {
        Seen seen;
        if (FAILED(found->GetElement(i, &seen.element))) continue;
        const auto value = [&](PROPERTYID id) { VARIANT v{}; seen.element->GetCachedPropertyValue(id, &v); return v; };
        const auto text = [&](PROPERTYID id) { auto v = value(id); std::wstring s(v.vt == VT_BSTR && v.bstrVal ? v.bstrVal : L""); VariantClear(&v); return s; };
        const auto flag = [&](PROPERTYID id) { auto v = value(id); const bool on = v.vt == VT_BOOL && v.boolVal != VARIANT_FALSE; VariantClear(&v); return on; };
        seen.name = text(UIA_NamePropertyId);
        seen.help = text(UIA_HelpTextPropertyId);
        seen.element->get_CachedControlType(&seen.type);
        seen.enabled = flag(UIA_IsEnabledPropertyId);
        seen.reachable = flag(UIA_IsKeyboardFocusablePropertyId);
        seen.focused = flag(UIA_HasKeyboardFocusPropertyId);
        if (flag(UIA_IsTogglePatternAvailablePropertyId)) seen.on = value(UIA_ToggleToggleStatePropertyId).lVal == ToggleState_On;
        else if (flag(UIA_IsSelectionItemPatternAvailablePropertyId)) seen.on = flag(UIA_SelectionItemIsSelectedPropertyId);
        if (flag(UIA_IsRangeValuePatternAvailablePropertyId)) seen.value = value(UIA_RangeValueValuePropertyId).dblVal;
        list.push_back(std::move(seen));
    }
    return list;
}
// Com type, só um controle desse tipo. Uma página, uma chave e um botão podem ter o mesmo nome.
inline std::optional<Seen> find(std::wstring_view name, HWND at = window(), CONTROLTYPEID type = 0) {
    for (auto& seen : all(at)) if (seen.name == name && (!type || seen.type == type)) return seen;
    return {};
}
// Algum texto da página contém isto.
inline bool says(std::wstring_view part) {
    for (const auto& seen : all()) if (seen.name.find(part) != seen.name.npos || seen.help.find(part) != seen.help.npos) return true;
    return false;
}
inline bool on(std::wstring_view name) { const auto seen = find(name); return seen && seen->on.value_or(false); }
inline bool enabled(std::wstring_view name) { const auto seen = find(name); return seen && seen->enabled; }
// Aciona pelo padrão do controle. Falso se ele não existe ou está desligado.
inline bool press(std::wstring_view name, HWND at = window(), CONTROLTYPEID type = 0) {
    const auto seen = find(name, at, type);
    if (!seen || !automation()) return false;
    ComPtr<IUIAutomationTogglePattern> toggle;
    ComPtr<IUIAutomationSelectionItemPattern> choice;
    ComPtr<IUIAutomationInvokePattern> button;
    if (SUCCEEDED(seen->element->GetCurrentPatternAs(UIA_TogglePatternId, IID_PPV_ARGS(&toggle))) && toggle) return SUCCEEDED(toggle->Toggle());
    if (SUCCEEDED(seen->element->GetCurrentPatternAs(UIA_SelectionItemPatternId, IID_PPV_ARGS(&choice))) && choice) return SUCCEEDED(choice->Select());
    return SUCCEEDED(seen->element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&button))) && button && SUCCEEDED(button->Invoke());
}
// O que um leitor de tela diria sem ninguém perguntar, como "Guardado".
class Listener final : public IUIAutomationNotificationEventHandler {
public:
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&count_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        *value = id == __uuidof(IUnknown) || id == __uuidof(IUIAutomationNotificationEventHandler) ? this : nullptr;
        if (*value) AddRef();
        return *value ? S_OK : E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE HandleNotificationEvent(IUIAutomationElement*, NotificationKind, NotificationProcessing, BSTR text, BSTR) override {
        std::lock_guard lock(mutex_);
        heard_.emplace_back(text ? text : L"");
        return S_OK;
    }
    // Quantas vezes isto foi dito.
    std::size_t heard(std::wstring_view text) {
        std::lock_guard lock(mutex_);
        return static_cast<std::size_t>(std::count(heard_.begin(), heard_.end(), text));
    }
private:
    long count_ = 1;
    std::mutex mutex_;
    std::vector<std::wstring> heard_;
};
// Passa a ouvir a janela aberta. Nulo se o Windows não deixou.
inline ComPtr<Listener> listen(HWND at = window()) {
    ComPtr<IUIAutomation5> uia;
    ComPtr<IUIAutomationElement> root;
    ComPtr<Listener> made;
    made.Attach(new Listener);
    if (!automation() || FAILED(automation()->QueryInterface(IID_PPV_ARGS(&uia))) || FAILED(uia->ElementFromHandle(at, &root)) || !root ||
        FAILED(uia->AddNotificationEventHandler(root.Get(), TreeScope_Element, nullptr, made.Get()))) return nullptr;
    return made;
}
} // namespace panes
