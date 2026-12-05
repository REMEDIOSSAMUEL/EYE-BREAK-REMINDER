#pragma once
#include <commctrl.h>
#include <limits>
#include <vector>

namespace eye::web {
inline bool unsignedInteger(std::wstring_view value, int& out) {
    out = 0;
    if (value.empty() || value.size() > 9) return false;
    for (const auto c : value) {
        if (c < L'0' || c > L'9') return false;
        out = out * 10 + c - L'0';
    }
    return true;
}
inline std::wstring caption(HWND control) {
    wchar_t text[1024]{};
    GetWindowTextW(control, text, 1024);
    return text;
}
inline std::wstring buttonText(std::wstring_view text) {
    std::wstring result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'&' && i + 1 < text.size()) {
            if (text[i + 1] == L'&') { result += L'&'; ++i; continue; }
            if (iswalnum(text[i + 1])) continue;
        }
        result += text[i];
    }
    return result;
}
inline std::wstring cssColor(COLORREF value) {
    wchar_t color[8]{};
    swprintf_s(color, L"#%02x%02x%02x", unsigned(GetRValue(value)), unsigned(GetGValue(value)), unsigned(GetBValue(value)));
    return color;
}
using Action = std::function<void(std::wstring_view)>;
struct Document {
    std::wstring items;
    std::vector<Action> actions;
    void add(const std::wstring& item) {
        if (!items.empty()) items += L",";
        items += item;
    }
    int bind(Action action) {
        actions.push_back(std::move(action));
        return static_cast<int>(actions.size());
    }
    void text(std::wstring_view value, std::wstring_view type = L"text", bool same = false) {
        if (!value.empty()) add(L"{\"type\":" + quote(type) + L",\"text\":" + quote(value) +
                                (same ? L",\"same\":true}" : L"}"));
    }
    void iconPreview(std::wstring_view source, std::wstring_view label, bool same) {
        if (source.empty()) return;
        add(L"{\"type\":\"iconPreview\",\"src\":" + quote(source) + L",\"label\":" + quote(label) +
            L",\"same\":" + (same ? L"true}" : L"false}"));
    }
    void button(std::wstring_view caption, Action action) {
        const int id = bind(std::move(action));
        add(L"{\"type\":\"button\",\"id\":" + std::to_wstring(id) + L",\"text\":" + quote(buttonText(caption)) + L"}");
    }
    void control(HWND hwnd, int nativeId, std::wstring_view accessibleName, bool same, bool indent, bool editable,
                 const std::function<void(int, int)>& dispatch) {
        if (!hwnd) return;
        const bool enabled = editable && IsWindowEnabled(hwnd);
        const auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        wchar_t buffer[48]{};
        GetClassNameW(hwnd, buffer, 48);
        const std::wstring_view cls(buffer);
        auto name = caption(hwnd);
        std::wstring type, value, options;
        int minimum = 0, maximum = 32, count = 0;
        if (cls == L"Button" || cls == L"BUTTON") {
            name = buttonText(name);
            const auto kind = style & BS_TYPEMASK;
            type = kind == BS_CHECKBOX || kind == BS_AUTOCHECKBOX || kind == BS_RADIOBUTTON ||
                   kind == BS_AUTORADIOBUTTON ? L"check" : L"button";
            if (type == L"check") value = SendMessageW(hwnd, BM_GETCHECK, 0, 0) == BST_CHECKED ? L"1" : L"0";
        } else if (cls == L"ComboBox") {
            type = L"select";
            value = std::to_wstring(SendMessageW(hwnd, CB_GETCURSEL, 0, 0));
            count = static_cast<int>(SendMessageW(hwnd, CB_GETCOUNT, 0, 0));
            for (int i = 0; i < count; ++i) {
                auto n = SendMessageW(hwnd, CB_GETLBTEXTLEN, i, 0);
                if (n < 0 || n > 8192) break;
                std::wstring option(static_cast<std::size_t>(n) + 1, L'\0');
                SendMessageW(hwnd, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(option.data()));
                option.resize(static_cast<std::size_t>(n));
                if (i) options += L",";
                options += quote(option);
            }
        } else if (cls == L"Edit" || cls == L"EDIT") {
            type = style & ES_NUMBER ? L"number" : L"edit";
            value = name;
            maximum = std::min(32, static_cast<int>(SendMessageW(hwnd, EM_GETLIMITTEXT, 0, 0)));
            if (type == L"number") {
                minimum = 1;
                maximum = 10000;
            }
        } else if (cls == TRACKBAR_CLASSW) {
            type = L"slider";
            minimum = static_cast<int>(SendMessageW(hwnd, TBM_GETRANGEMIN, 0, 0));
            maximum = static_cast<int>(SendMessageW(hwnd, TBM_GETRANGEMAX, 0, 0));
            value = std::to_wstring(SendMessageW(hwnd, TBM_GETPOS, 0, 0));
        } else {
            text(name, L"text", same);
            return;
        }
        const int id = bind([=](std::wstring_view input) {
            if (!enabled || !IsWindow(hwnd) || GetDlgCtrlID(hwnd) != nativeId || !IsWindowEnabled(hwnd)) return;
            int n = 0;
            if (type == L"button" && input.empty()) dispatch(nativeId, BN_CLICKED);
            else if (type == L"check" && (input == L"0" || input == L"1")) {
                SendMessageW(hwnd, BM_SETCHECK, input == L"1" ? BST_CHECKED : BST_UNCHECKED, 0);
                dispatch(nativeId, BN_CLICKED);
            } else if (type == L"select" && unsignedInteger(input, n) && n < count) {
                SendMessageW(hwnd, CB_SETCURSEL, n, 0);
                dispatch(nativeId, CBN_SELCHANGE);
            } else if (type == L"slider" && unsignedInteger(input, n) && n >= minimum && n <= maximum) {
                SendMessageW(hwnd, TBM_SETPOS, TRUE, n);
                SendMessageW(GetParent(hwnd), WM_HSCROLL, TB_ENDTRACK, reinterpret_cast<LPARAM>(hwnd));
            } else if ((type == L"edit" && input.size() <= static_cast<std::size_t>(maximum) &&
                        input.find_first_not_of(L"0123456789 :. -") == std::wstring_view::npos) ||
                       (type == L"number" && unsignedInteger(input, n) && n >= minimum && n <= maximum)) {
                SetWindowTextW(hwnd, std::wstring(input).c_str());
                dispatch(nativeId, EN_KILLFOCUS);
            }
        });
        add(L"{\"type\":" + quote(type) + L",\"text\":" + quote(name) + L",\"label\":" +
            quote(type == L"check" || type == L"button" ? name : accessibleName) +
            L",\"id\":" + std::to_wstring(id) + L",\"value\":" + quote(value) +
            L",\"options\":[" + options + L"],\"min\":" + std::to_wstring(minimum) +
            L",\"max\":" + std::to_wstring(maximum) +
            (same ? L",\"same\":true" : L"") + (indent ? L",\"indent\":true" : L"") +
            (enabled ? L"}" : L",\"disabled\":true}"));
    }
};
class Model {
    int revision_ = 0;
    std::wstring content_;
    std::vector<Action> actions_;
public:
    int publish(Surface& surface, std::wstring_view key, bool dark, bool contrast, double scale, Document doc, COLORREF accent = RGB(29, 73, 216), bool prepare = false) {
        std::wstring content = L",\"key\":" + quote(key) + (dark ? L",\"dark\":true" : L",\"dark\":false") +
            (contrast ? L",\"contrast\":true" : L",\"contrast\":false") +
            L",\"accent\":" + quote(cssColor(accent)) + L",\"textScale\":" + std::to_wstring(scale) + L",\"items\":[" + doc.items + L"]}";
        actions_ = std::move(doc.actions);
        if (!prepare && content == content_) return revision_;
        revision_ = revision_ == 999999999 ? 1 : revision_ + 1;
        content_ = std::move(content);
        surface.publish(L"{\"revision\":" + std::to_wstring(revision_) +
                        (prepare ? L",\"prepare\":true" : L"") + content_);
        return revision_;
    }
    void receive(std::wstring_view request) {
        const auto first = request.find(L':');
        if (first == std::wstring_view::npos) return;
        const auto second = request.find(L':', first + 1);
        if (second == std::wstring_view::npos) return;
        int revision = 0, id = 0;
        if (!unsignedInteger(request.substr(0, first), revision) || revision != revision_ ||
            !unsignedInteger(request.substr(first + 1, second - first - 1), id) ||
            id <= 0 || static_cast<std::size_t>(id) > actions_.size()) return;
        const auto action = actions_[id - 1];
        action(request.substr(second + 1));
    }
    void clear() { content_.clear(); actions_.clear(); }
};
}
