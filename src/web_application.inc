// The browser is a view of the existing C++ controls and history projection.
web::Surface mainWeb;
web::Model mainWebModel;
std::vector<std::wstring> mainWebRequests;
bool mainWebFailed = false;
bool mainWebRefreshPending = false;
int pendingWebPage = 0;
int pendingWebSection = -1;
int pendingWebRevision = 0;

void cancelWebNavigation() {
    if (pendingWebPage) KillTimer(main, WEB_PREPARE_TIMER);
    pendingWebPage = 0;
}

void finishWebNavigation(int revision) {
    if (!pendingWebPage || revision != pendingWebRevision) return;
    const int next = pendingWebPage;
    cancelWebNavigation();
    commitPage(next, pendingWebSection);
}

void queueWebRefresh() {
    if (main && mainWeb.opening() && !mainWebRefreshPending)
        mainWebRefreshPending = PostMessageW(main, WEB_REFRESH, 0, 0) != FALSE;
}

void showWebSurface(HWND native) {
    const bool visible = native && mainWeb.ready() && !hidden && !IsIconic(main);
    if (settingsPane) ShowWindow(settingsPane, page == 2 && !visible ? SW_SHOWNA : SW_HIDE);
    if (dashboardWindow) ShowWindow(dashboardWindow, page == 1 && !visible ? SW_SHOWNA : SW_HIDE);
    RECT bounds{};
    if (visible) {
        GetWindowRect(native, &bounds);
        MapWindowPoints(nullptr, main, reinterpret_cast<POINT*>(&bounds), 2);
    }
    if (!pendingWebPage) mainWeb.show(bounds, visible);
}

int publishWebContent(int target, int section, bool prepare) {
    if (target == 0 || !mainWeb.ready()) { mainWebModel.clear(); return 0; }

    web::Document doc;
    if (target == 2) {
        std::wstring label;
        for (const auto& c : controls) {
            if (c.page != 2 || c.section != section) continue;
            if (c.id == ABOUT_ICON || c.kind == Kind::Value) continue;
            const auto text = windowText(c.handle);
            if (c.kind == Kind::Heading || c.kind == Kind::Caption) label = text;
            if (c.id <= 0 || c.kind == Kind::Heading || c.kind == Kind::Caption || c.kind == Kind::Hint ||
                c.kind == Kind::Plain || c.id == UPDATE_INSTALLED ||
                c.id == WORK_ACCENT_SWATCH || c.id == BREAK_ACCENT_SWATCH) {
                if (!text.empty()) doc.text(text, c.kind == Kind::Heading ? L"heading" :
                                           c.kind == Kind::Hint ? L"hint" : c.kind == Kind::Inline ? L"inline" : L"text", c.sameRow);
                continue;
            }
            const auto event = [this](int id, int code) { command(id, code); };
            bool editable = true;
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
            editable = c.id != STARTUP && c.id != TRAY && c.id != UPDATE_CHECK &&
                       c.id != UPDATE_AUTO_CHECK && c.id != UPDATE_AUTO_DOWNLOAD;
#endif
            std::wstring accessibleLabel = label;
            if (c.id >= PERIOD_BASE && c.id < PERIOD_END && (c.id - PERIOD_BASE) % 10 < 9) {
                const int index = c.id - PERIOD_BASE, day = index / 10, part = index % 10;
                accessibleLabel = std::wstring(DAY_NAMES[day]) + L", period " +
                    std::to_wstring(part / 3 + 1) + (part % 3 == 0 ? L", start time" : L", end time");
            }
            doc.control(c.handle, c.id, accessibleLabel, c.sameRow, c.indent, editable, event);
            if(c.id == ABOUT_LICENSES) doc.text(web::resourceText(301), L"pre");
        }
        return mainWebModel.publish(mainWeb, L"settings-" + std::to_wstring(section),
                                    colors.dark, colors.contrast, textScale, std::move(doc), activeAccent(), prepare);
    }
    const auto event = [this](int id, int code) { dashboardCommand(id, code); };
    const auto text = [this](int id) { return windowText(dashboardControl(id)); };
    const auto field = [this, &doc, &event](int id, std::wstring_view label = {}) {
        doc.control(dashboardControl(id), id, label, false, false, true, event);
    };
    field(StatisticsPeriod, L"Period");
    if (dashboardPeriod == insights::Period::Custom) {
        field(StatisticsFrom, L"Start date (YYYY-MM-DD)");
        field(StatisticsTo, L"End date (YYYY-MM-DD)");
        field(StatisticsApply);
    }
    doc.text(text(StatisticsRange));
    std::wstring metrics = L"[";
    for (int id : {StatisticsCompletedLabel, StatisticsSkippedLabel, StatisticsRateLabel, StatisticsTimeLabel}) {
        if (metrics.size() > 1) metrics += L",";
        metrics += L"{\"label\":" + web::quote(text(id)) + L",\"value\":" + web::quote(text(id + 1)) + L"}";
    }
    doc.add(L"{\"type\":\"metrics\",\"items\":" + metrics + L"]}");
    field(StatisticsCalendar);
    field(StatisticsExport);
    doc.text(text(StatisticsChartTitle), L"heading");
    if (dashboardHasActivity()) {
        doc.text(text(StatisticsLegend), L"hint");
        std::size_t peak = 1;
        for (const auto& bucket : dashboardSummary.buckets)
            peak = std::max(peak, static_cast<std::size_t>(bucket.counts.completed + bucket.counts.skipped));
        std::wstring bars = L"[";
        for (std::size_t i = 0; i < dashboardSummary.buckets.size(); ++i) {
            const auto& bucket = dashboardSummary.buckets[i];
            const int action = doc.bind([this, i](std::wstring_view value) {
                if (!value.empty() || i >= dashboardSummary.buckets.size()) return;
                SendMessageW(dashboardControl(StatisticsBucket), CB_SETCURSEL, i, 0);
                dashboardCommand(StatisticsBucket, CBN_SELCHANGE);
            });
            if (i) bars += L",";
            const auto name = dashboardBucketName(bucket);
            bars += L"{\"id\":" + std::to_wstring(action) +
                L",\"label\":" + web::quote(name) + L",\"text\":" + web::quote(name + L" · " +
                std::to_wstring(bucket.counts.completed) + L" completed, " + std::to_wstring(bucket.counts.skipped) + L" skipped") +
                L",\"max\":" + std::to_wstring(peak) + L",\"completed\":" + std::to_wstring(bucket.counts.completed) +
                L",\"skipped\":" + std::to_wstring(bucket.counts.skipped) + L"}";
        }
        doc.add(L"{\"type\":\"chart\",\"items\":" + bars + L"]}");
        field(StatisticsBucket, L"Inspect chart interval");
        doc.text(text(StatisticsBucketValue));
        field(StatisticsDay);
    }
    doc.text(text(StatisticsStatus), L"hint");
    return mainWebModel.publish(mainWeb, L"statistics", colors.dark, colors.contrast, textScale, std::move(doc), activeAccent(), prepare);
}

void publishWebContent() {
    if (!pendingWebPage) publishWebContent(page, settingsSection, false);
}

void prepareWebNavigation(int next, int section) {
    if (next == 1) {
        ensureDashboard();
        dashboardRefresh(true);
    }
    pendingWebPage = next;
    pendingWebSection = section;
    mainWeb.stage();
    pendingWebRevision = publishWebContent(next, section < 0 ? settingsSection : section, true);
    updateNavigationSelection();
    if (!SetTimer(main, WEB_PREPARE_TIMER, 500, nullptr)) finishWebNavigation(pendingWebRevision);
}

void publishWebSurface() {
    publishWebContent();
    showWebSurface(page == 2 ? settingsPane : page == 1 ? dashboardWindow : nullptr);
}

void openMainWeb() {
    if (mainWeb.opening() || mainWebFailed || page == 0) return;
    mainWeb.open(main, directory + L"\\webview2-profile",
       [this](std::wstring_view message) {
           if (message == L"ready") queueWebRefresh();
           else if (message.substr(0, 9) == L"prepared:") {
               int revision = 0;
               if (web::unsignedInteger(message.substr(9), revision))
                   PostMessageW(main, WEB_PREPARED, revision, 0);
           } else if (mainWebRequests.size() < 8) {
               mainWebRequests.emplace_back(message);
               PostMessageW(main, WEB_ACTION, 0, 0);
           }
       },
       [this] { PostMessageW(main, WEB_FAILED, 0, 0); },
       [this](bool reverse) { PostMessageW(main, WEB_FOCUS, reverse ? 1 : 0, 0); });
}

bool enterWebContent(const MSG& message) {
    if (!mainWeb.ready() || page == 0 || message.message != WM_KEYDOWN || message.wParam != VK_TAB ||
        GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0) return false;
    const HWND focus = GetFocus();
    if (GetKeyState(VK_SHIFT) < 0)
        return page == 1 && focus == find(HISTORY_TOGGLE) && mainWeb.focus(true);
    const HWND last = page == 1 || settingsSection == SECTION_COUNT - 1 ? nav.back() :
        (IsWindowVisible(sectionPicker) ? sectionPicker : sectionNav[SECTION_COUNT-2]);
    return focus == last && mainWeb.focus(false);
}

void focusFromWeb(bool reverse) {
    HWND target = reverse && page == 2 && settingsSection != SECTION_COUNT - 1
        ? (IsWindowVisible(sectionPicker) ? sectionPicker : sectionNav[SECTION_COUNT-2]) :
        reverse ? nav.back() : page == 1 ? find(HISTORY_TOGGLE) : nav[0];
    if (target && IsWindowVisible(target)) SetFocus(target);
}

void runWebActions() {
    auto requests = std::move(mainWebRequests);
    mainWebRequests.clear();
    if (page != 0)
        for (const auto& request : requests) mainWebModel.receive(request);
    publishWebSurface();
}
