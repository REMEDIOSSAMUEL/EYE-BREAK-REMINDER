// The browser is a view of the existing C++ controls and history projection.
web::Surface mainWeb;
web::Model mainWebModel;
std::vector<std::wstring> mainWebRequests;
bool mainWebFailed = false;
bool mainWebRefreshPending = false;
HWND pagePresentation{};
int pagePresentationRevision = 0;
bool mainWebPresented = false;
bool pagePresentationNeedsPreview = false;
int queuedPage = -1;
int queuedSection = -1;
HWND sidebarVisual{};
bool sidebarPaintPending = false;
std::array<UINT, 4> sidebarStates{};

void queueSidebarPaint() {
    if (!sidebarPaintPending)
        sidebarPaintPending = PostMessageW(main, WEB_SIDEBAR, 0, 0) != FALSE;
}

void composeSidebar(HDC target, const RECT& bounds) {
    paintSidebar(target, bounds);
    for (int i = 0; i < static_cast<int>(nav.size()); ++i) {
        const HWND button = nav[i];
        RECT position{};
        GetWindowRect(button, &position);
        MapWindowPoints(nullptr, main, reinterpret_cast<POINT*>(&position), 2);
        const int saved = SaveDC(target);
        if (!saved) continue;
        SetViewportOrgEx(target, position.left, position.top, nullptr);
        NMCUSTOMDRAW draw{};
        draw.hdc = target;
        draw.uItemState = sidebarStates[i];
        GetClientRect(button, &draw.rc);
        drawTab(&draw, button, NAV_TIMER + i, i == navigationSelection(),
                (draw.uItemState & CDIS_HOT) != 0, (draw.uItemState & CDIS_SELECTED) != 0);
        RestoreDC(target, saved);
    }
}

void presentSidebar(bool preparing = false) {
    if (colors.systemContrast) {
        if (sidebarVisual) ShowWindow(sidebarVisual, SW_HIDE);
        return;
    }
    if (pagePresentation && !preparing) return;
    RECT client{};
    GetClientRect(main, &client);
    RECT rail{0, 0, railWidth(client.right), client.bottom};
    if (IsRectEmpty(&rail)) return;
    const HDC target = GetDC(main);
    const HDC buffer = target ? CreateCompatibleDC(target) : nullptr;
    const HBITMAP bitmap = buffer ? CreateCompatibleBitmap(target, rail.right, rail.bottom) : nullptr;
    if (bitmap) {
        const auto previous = SelectObject(buffer, bitmap);
        composeSidebar(buffer, rail);
        if (!sidebarVisual)
            sidebarVisual = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
                                            L"STATIC", nullptr, WS_CHILD, 0, 0, 0, 0,
                                            main, nullptr, instance, nullptr);
        POINT origin{};
        SIZE size{rail.right, rail.bottom};
        if (sidebarVisual && UpdateLayeredWindow(sidebarVisual, target, nullptr, &size, buffer,
                                                 &origin, 0, nullptr, ULW_OPAQUE))
            SetWindowPos(sidebarVisual, pagePresentation ? pagePresentation : HWND_TOP, 0, 0, 0, 0,
                         SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SelectObject(buffer, previous);
        DeleteObject(bitmap);
    }
    if (buffer) DeleteDC(buffer);
    if (target) ReleaseDC(main, target);
}

static LRESULT CALLBACK pagePresentationProc(HWND window, UINT message, WPARAM w, LPARAM l,
                                            UINT_PTR id, DWORD_PTR) {
    if (message == WM_NCHITTEST) {
        POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(window, &point);
        RECT client{};
        GetClientRect(window, &client);
        return point.x < app->railWidth(client.right) ? HTTRANSPARENT : HTCLIENT;
    }
    if (message == WM_GETOBJECT) return 0;
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, pagePresentationProc, id);
    return DefSubclassProc(window, message, w, l);
}

void beginPagePresentation() {
    pagePresentationRevision = 0;
    pagePresentationNeedsPreview = !mainWebPresented;
    if (hidden || !IsWindowVisible(main) || IsIconic(main)) return;
    RECT client{};
    GetClientRect(main, &client);
    if (IsRectEmpty(&client)) return;

    // Keep the complete client frame visible while Win32 and Chromium prepare the new one.
    HDC target = GetDC(main);
    HDC buffer = target ? CreateCompatibleDC(target) : nullptr;
    HBITMAP bitmap = buffer ? CreateCompatibleBitmap(target, client.right, client.bottom) : nullptr;
    if (bitmap) {
        const auto previous = SelectObject(buffer, bitmap);
        if (PrintWindow(main, buffer, PW_CLIENTONLY | PW_RENDERFULLCONTENT)) {
            if (!colors.systemContrast)
                composeSidebar(buffer, {0, 0, railWidth(client.right), client.bottom});
            HWND cover = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE, L"STATIC", nullptr,
                                        WS_CHILD, 0, 0, 0, 0, main, nullptr, instance, nullptr);
            POINT origin{};
            SIZE size{client.right, client.bottom};
            if (cover && SetWindowSubclass(cover, pagePresentationProc, 1, 0) &&
                UpdateLayeredWindow(cover, target, nullptr, &size, buffer, &origin, 0, nullptr, ULW_OPAQUE) &&
                SetWindowPos(cover, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
                pagePresentation = cover;
            } else if (cover) {
                DestroyWindow(cover);
            }
        }
        SelectObject(buffer, previous);
        DeleteObject(bitmap);
    }
    if (buffer) DeleteDC(buffer);
    if (target) ReleaseDC(main, target);
    // First use may still be starting the Evergreen runtime and restoring its profile.
    const UINT timeout = mainWeb.ready() ? 1600 : 8000;
    if (pagePresentation) {
        if (SetTimer(main, WEB_PREPARE_TIMER, timeout, nullptr))
            DwmFlush();
        else DestroyWindow(std::exchange(pagePresentation, nullptr));
    }
}

void dismissPagePresentation() {
    if (!pagePresentation) return;
    KillTimer(main, WEB_PREPARE_TIMER);
    DestroyWindow(std::exchange(pagePresentation, nullptr));
    pagePresentationRevision = 0;
}

void suspendPagePresentation() {
    if (!pagePresentation) return;
    dismissPagePresentation();
    if (queuedPage >= 0) commitPage(std::exchange(queuedPage, -1), queuedSection);
    else updateNavigationSelection();
}

void endPagePresentation() {
    if (!pagePresentation) return;
    if (queuedPage >= 0) {
        const int next = std::exchange(queuedPage, -1);
        const int section = queuedSection;
        if (next != page || section != settingsSection) {
            pagePresentationRevision = 0;
            commitPage(next, section);
            return;
        }
    }
    updateNavigationSelection();
    constexpr UINT repaint = RDW_INVALIDATE | RDW_UPDATENOW;
    RedrawWindow(main, nullptr, nullptr, repaint | RDW_NOCHILDREN);
    const auto flush = [](HWND child) {
        if (child && IsWindowVisible(child)) RedrawWindow(child, nullptr, nullptr, repaint | RDW_ALLCHILDREN);
    };
    for (const HWND button : nav) flush(button);
    for (const HWND category : sectionNav) flush(category);
    for (const auto& c : controls) if (c.page != 2) flush(c.handle);
    for (const HWND child : {pageHeading, overviewBar, sectionPicker, settingsPane, dashboardWindow}) flush(child);
    // Submit the native changes before withdrawing the frame that covers them.
    // Update the live sidebar below the outgoing image before the compositor sees either new area.
    presentSidebar(true);
    DwmFlush();
    dismissPagePresentation();
    queueWebRefresh();
}

void finishPagePresentation(int revision) {
    if (!pagePresentation || revision != pagePresentationRevision) return;
    if (pagePresentationNeedsPreview) {
        pagePresentationNeedsPreview = false;
        // A visible DOM can acknowledge a render cycle before the newly shown controller has a frame.
        if (mainWeb.afterPreview([target = main, revision] {
                PostMessageW(target, WEB_PREPARED, revision, 0);
            })) return;
    }
    mainWebPresented = true;
    endPagePresentation();
}

void failMainWeb() {
    mainWeb.close();
    mainWebModel.clear();
    mainWebFailed = true;
    layout();
    endPagePresentation();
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
    mainWeb.show(bounds, visible);
}

int publishWebContent(int target, int section, bool prepare) {
    if (target == 0 || !mainWeb.ready()) { mainWebModel.clear(); return 0; }

    web::Document doc;
    if (target == 2) {
        std::wstring label;
        for (const auto& c : controls) {
            if (c.page != 2 || c.section != section) continue;
            if (c.id == TRAY_PREVIEW) {
                ensureTrayPreviewIcons();
                if (trayPreviewOriginalData.empty()) trayPreviewOriginalData = tray::pngDataUri(originalTrayIcon());
                if (trayPreviewNumberData.empty()) trayPreviewNumberData = tray::pngDataUri(trayPreviewNumber);
                if (trayPreviewRingData.empty()) trayPreviewRingData = tray::pngDataUri(trayPreviewRing);
                if (trayPreviewOriginalData.empty() || trayPreviewNumberData.empty() || trayPreviewRingData.empty()) {
                    doc.text(L"Tray icon previews are temporarily unavailable.", L"hint");
                } else {
                    doc.iconPreview(trayPreviewOriginalData, L"Original icon", false);
                    doc.iconPreview(trayPreviewNumberData, L"Numerical countdown", true);
                    doc.iconPreview(trayPreviewRingData, L"Circular progress indicator", true);
                }
                continue;
            }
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
            std::wstring accessibleLabel = c.id == TRAY_APPEARANCE ? L"System tray appearance" : label;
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
    if (pagePresentation && pagePresentationRevision) return;
    const int revision = publishWebContent(page, settingsSection, pagePresentation && page != 0);
    if (pagePresentation) pagePresentationRevision = revision;
}

void publishWebSurface() {
    showWebSurface(page == 2 ? settingsPane : page == 1 ? dashboardWindow : nullptr);
    publishWebContent();
}

void openMainWeb() {
    if (mainWeb.opening() || mainWebFailed) return;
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
    if (pagePresentation || !mainWeb.ready() || page == 0 || message.message != WM_KEYDOWN || message.wParam != VK_TAB ||
        GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0) return false;
    const HWND focus = GetFocus();
    if (GetKeyState(VK_SHIFT) < 0)
        return page == 1 && focus == find(HISTORY_TOGGLE) && mainWeb.focus(true);
    const HWND last = page == 1 || settingsSection == SECTION_COUNT - 1 ? nav.back() :
        (IsWindowVisible(sectionPicker) ? sectionPicker : sectionNav[SECTION_COUNT-2]);
    return focus == last && mainWeb.focus(false);
}

void focusFromWeb(bool reverse) {
    if (pagePresentation) return;
    HWND target = reverse && page == 2 && settingsSection != SECTION_COUNT - 1
        ? (IsWindowVisible(sectionPicker) ? sectionPicker : sectionNav[SECTION_COUNT-2]) :
        reverse ? nav.back() : page == 1 ? find(HISTORY_TOGGLE) : nav[0];
    if (target && IsWindowVisible(target)) SetFocus(target);
}

void runWebActions() {
    auto requests = std::move(mainWebRequests);
    mainWebRequests.clear();
    if (!pagePresentation && page != 0)
        for (const auto& request : requests) mainWebModel.receive(request);
    publishWebSurface();
}
