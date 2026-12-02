static void publishModalWeb(UpdateModalState& state) {
    if (!state.window || !state.web.ready()) return;
    for (const auto& item : state.items) ShowWindow(item.handle, SW_HIDE);
    if (GetWindowLongPtrW(state.window, GWL_STYLE) & WS_VSCROLL) ShowScrollBar(state.window, SB_VERT, FALSE);
    RECT bounds{};
    GetClientRect(state.window, &bounds);
    state.web.show(bounds, !state.breakHidden);
    web::Document doc;
    doc.text(state.headingText, L"heading");
    doc.text(windowText(state.body), L"pre");
    const auto event = [&state](int id, int code) {
        if (state.window) SendMessageW(state.window, WM_COMMAND, MAKEWPARAM(id, code), 0);
    };
    const auto field = [&doc, &event](HWND handle, std::wstring_view label = {}) {
        if (handle) doc.control(handle, GetDlgCtrlID(handle), label, false, false, true, event);
    };
    if (state.options) doc.text(windowText(state.options), L"heading");
    for (const auto option : {state.preserve, state.clean}) {
        if (option) {
            const auto suffix = SendMessageW(option, BM_GETCHECK, 0, 0) == BST_CHECKED ? L" (selected)" : L"";
            doc.button(windowText(option) + suffix, [option](std::wstring_view value) {
                if (value.empty() && IsWindow(option) && IsWindowEnabled(option)) SendMessageW(option, BM_CLICK, 0, 0);
            });
        }
    }
    if (!state.releaseNotes.empty() && state.notesText) {
        doc.text(L"Release notes", L"heading");
        doc.text(state.releaseNotes, L"pre");
    }
    if (state.progressBar) {
        const auto progress = SendMessageW(state.progressBar, PBM_GETPOS, 0, 0);
        doc.add(L"{\"type\":\"progress\",\"value\":" + std::to_wstring(progress) + L",\"max\":1000}");
    }
    field(state.deleteHistory);
    field(state.notesButton);
    field(state.primary);
    field(state.secondary);
    state.model.publish(state.web, L"update", state.owner->colors.dark, state.owner->colors.contrast,
                        state.fontScale, std::move(doc), state.owner->activeAccent());
}

static void openModalWeb(UpdateModalState& state) {
    const HWND parent = state.window;
    state.web.open(parent, state.owner->directory + L"\\webview2-profile",
       [&state, parent](std::wstring_view message) {
           if (state.window != parent) return;
           if (message == L"ready") PostMessageW(parent, WEB_REFRESH, 0, 0);
           else if (state.requests.size() < 8) {
               state.requests.emplace_back(message);
               PostMessageW(parent, WEB_ACTION, 0, 0);
           }
       },
       [parent] { PostMessageW(parent, WEB_FAILED, 0, 0); });
}
