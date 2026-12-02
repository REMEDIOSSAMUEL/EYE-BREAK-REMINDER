void publishCalendarWeb() {
    if (!calendar.window || !calendar.web.ready() || !calendar.ready) return;
    for (const auto& item : calendar.items) ShowWindow(item.handle, SW_HIDE);
    if (GetWindowLongPtrW(calendar.window, GWL_STYLE) & WS_VSCROLL)
        ShowScrollBar(calendar.window, SB_VERT, FALSE);
    RECT bounds{};
    GetClientRect(calendar.window, &bounds);
    calendar.web.show(bounds, true);
    web::Document doc;
    doc.text(windowText(calendar.monthLabel), L"heading");
    const auto event = [this](int id, int code) {
        if (calendar.window) SendMessageW(calendar.window, WM_COMMAND, MAKEWPARAM(id,code), 0);
    };
    doc.control(calendar.previous, CAL_PREVIOUS, L"Previous month", false, false, true, event);
    doc.control(calendar.todayButton, CAL_TODAY, L"Today", true, false, true, event);
    doc.control(calendar.next, CAL_NEXT, L"Next month", true, false, true, event);
    doc.text(L"Days with recorded activity show the number of breaks. Select a day to inspect its activity.", L"hint");
    std::wstring grid = L"[";
    for (const auto weekday : calendar.weekday) {
        if (grid.size() > 1) grid += L",";
        grid += L"{\"text\":" + web::quote(windowText(weekday)) + L"}";
    }
    for (std::size_t i = 0; i < calendar.days.size(); ++i) {
        const auto day = calendar.days[i];
        const auto number = insights::dateFromDay(day).day;
        const HWND cell = calendar.cell[i];
        const bool enabled = IsWindowEnabled(cell) != FALSE;
        const auto id = doc.bind([this, day, cell](std::wstring_view value) {
            if (value.empty() && calendar.window && IsWindow(cell) && IsWindowEnabled(cell))
                selectCalendarDay(day, false);
        });
        const auto count = calendar.completed[i] + calendar.skipped[i];
        const auto label = std::to_wstring(number) + (count ? L" · " + std::to_wstring(count) : L"");
        grid += L",{\"type\":\"button\",\"id\":" + std::to_wstring(id) +
            L",\"text\":" + web::quote(label) + L",\"label\":" + web::quote(windowText(cell)) +
            (day == calendar.selected ? L",\"className\":\"selected\"" : L"") +
            (enabled ? L"}" : L",\"disabled\":true}");
    }
    doc.add(L"{\"type\":\"grid\",\"items\":" + grid + L"]}");
    doc.text(windowText(calendar.dateTitle), L"heading");
    doc.text(windowText(calendar.details), L"hint");
    if (!calendar.rows.empty()) {
        std::wstring rows = L"[";
        for (const auto index : calendar.rows) {
            const auto& event = calendar.events[index];
            if (rows.size() > 1) rows += L",";
            rows += L"[" + web::quote(calendarTimeText(event.local)) + L"," +
                web::quote(event.record.completed ? L"Completed" : L"Skipped or interrupted") + L"," +
                web::quote(dashboardDuration(event.record.seconds)) + L"]";
        }
        doc.add(L"{\"type\":\"table\",\"columns\":[\"Local time\",\"Outcome\",\"Duration\"],\"rows\":" + rows + L"]}");
    }
    doc.control(calendar.close, CAL_CLOSE, L"Close", false, false, true, event);
    calendar.model.publish(calendar.web, L"calendar", colors.dark, colors.contrast, textScale, std::move(doc), activeAccent());
}

void openCalendarWeb() {
    const HWND parent = calendar.window;
    calendar.web.open(parent, directory + L"\\webview2-profile",
       [this, parent](std::wstring_view message) {
           if (calendar.window != parent) return;
           if (message == L"ready") PostMessageW(parent, WEB_REFRESH, 0, 0);
           else if (calendar.requests.size() < 8) {
               calendar.requests.emplace_back(message);
               PostMessageW(parent, WEB_ACTION, 0, 0);
           }
       },
       [parent] { PostMessageW(parent, WEB_FAILED, 0, 0); });
}
