#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlwapi.h>
#include <wrl.h>
#include <WebView2.h>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string_view>
#include "core.hpp"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;
namespace fs = std::filesystem;

namespace {
constexpr UINT benchmarkMessage = WM_APP + 181;
constexpr UINT smokeMessage = WM_APP + 184;
constexpr UINT prepareMotionMessage = WM_APP + 185;
constexpr UINT traceStartMessage = WM_APP + 186;
constexpr UINT traceStopMessage = WM_APP + 187;
constexpr UINT captureMessage = WM_APP + 183;
constexpr wchar_t document[] = L"https://settings.eyebreak.invalid/index.html";
fs::path output, profile;
HWND window = nullptr;
HANDLE inputTimer = nullptr;
ComPtr<ICoreWebView2Environment> environment;
ComPtr<ICoreWebView2Controller> controller;
ComPtr<ICoreWebView2> view;
eye::Settings settings;
bool ready = false;
bool tracing = false;
ComPtr<ICoreWebView2DevToolsProtocolEventReceiver> traceData, traceComplete;
int wheelInputs = 0;
int pendingInputs = 0;
ULONGLONG inputStart = 0;
LONGLONG begin = 0;

void log(std::string_view text) { std::ofstream(output / "prototype.log", std::ios::app) << text << '\n'; }

std::wstring fromUtf8(std::string_view text) {
    if (text.empty()) return {};
    const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
    if (!chars) return {};
    std::wstring result(chars, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), result.data(), chars);
    return result;
}
std::string ascii(std::wstring_view text) {
    if (text.size() > 80 || std::any_of(text.begin(), text.end(), [](wchar_t c) { return c < 32 || c > 126; })) return {};
    std::string result;
    for (const auto c : text) result.push_back(static_cast<char>(c));
    return result;
}

bool save(const eye::Settings& next) {
    const auto temp = output / "settings.tmp";
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    file << eye::encodeSettings(next);
    file.close();
    return file && MoveFileExW(temp.c_str(), (output / "settings.ini").c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void load() {
    std::ifstream file(output / "settings.ini", std::ios::binary);
    if (file) {
        std::string text(65537, '\0');
        file.read(text.data(), static_cast<std::streamsize>(text.size()));
        text.resize(static_cast<std::size_t>(file.gcount()));
        if (eye::decodeSettings(text, settings)) return;
    }
    settings.autoStart = settings.alarm = settings.notifications = settings.tray = false;
    settings.theme = 1;
    settings.schedule = eye::Schedule::preset(true);
    for (auto& periods : settings.schedule.periods) {
        periods[1] = {1080, 1200};
        periods[2] = {1260, 1320};
    }
    settings.schedule.counts.fill(3);
    settings.validate();
}

bool update(std::string_view message) {
    const auto split = message.find('=');
    if (split == std::string_view::npos) return false;
    const auto key = message.substr(0, split);
    const auto value = message.substr(split + 1);
    eye::Settings next = settings;
    bool updated = false;
    if (key == "preset" && (value == "0" || value == "1")) {
        next.schedule = eye::Schedule::preset(value == "1");
        next.schedule.enabled = settings.schedule.enabled;
        updated = true;
    }
    for (std::size_t day = 0; !updated && day < 7; ++day) {
        const auto field = std::string("schedule") + eye::scheduleDayNames[day];
        if (key == field && (value == "0" || value == "1")) {
            next.schedule.days[day] = value == "1";
            updated = true;
        } else if (key.size() == field.size() + 1 && key.substr(0, field.size()) == field &&
                   key.back() >= '1' && key.back() <= '3') {
            const auto index = key.back() - '1';
            const auto comma = value.find(',');
            int start = 0, end = 0;
            eye::Period period;
            if (index > next.schedule.counts[day] || comma == std::string_view::npos ||
                !eye::parseClock(std::string(value.substr(0, comma)), false, start) ||
                !eye::parseClock(std::string(value.substr(comma + 1)), true, end) ||
                !eye::makePeriod(start, end, period)) return false;
            next.schedule.periods[day][index] = period;
            next.schedule.counts[day] = std::max(next.schedule.counts[day], index + 1);
            updated = true;
        }
    }
    if (!updated) {
        int n = 0;
        const auto parse = std::from_chars(value.data(), value.data() + value.size(), n);
        if (parse.ec != std::errc{} || parse.ptr != value.data() + value.size()) return false;
        if (key == "workMinutes" && n >= 1 && n <= 180) next.workMinutes = n;
        else if (key == "breakSeconds" && n >= 5 && n <= 300) next.breakSeconds = n;
        else if (key == "volume" && n >= 0 && n <= 100) next.volume = n;
        else if (key == "theme" && n >= 0 && n <= 2) next.theme = n;
        else if (n == 0 || n == 1) {
            if (key == "schedule") next.schedule.enabled = n != 0;
            else if (key == "alarm") next.alarm = n != 0;
            else if (key == "repeat") next.repeat = n != 0;
            else if (key == "notifications") next.notifications = n != 0;
            else if (key == "idleDetection") next.idleDetection = n != 0;
            else if (key == "fullscreenDetection") next.fullscreenDetection = n != 0;
            else return false;
        } else return false;
    }
    next.validate();
    if (!save(next)) return false;
    settings = next;
    return true;
}

void processInfo() {
    ComPtr<ICoreWebView2Environment8> processEnvironment;
    ComPtr<ICoreWebView2ProcessInfoCollection> processes;
    if (FAILED(environment.As(&processEnvironment)) || FAILED(processEnvironment->GetProcessInfos(&processes))) return;
    UINT32 count = 0;
    processes->get_Count(&count);
    std::ofstream file(output / "processes.csv");
    file << "pid,kind\n";
    for (UINT32 i = 0; i < count; ++i) {
        ComPtr<ICoreWebView2ProcessInfo> process;
        if (FAILED(processes->GetValueAtIndex(i, &process))) continue;
        INT32 pid = 0;
        COREWEBVIEW2_PROCESS_KIND kind{};
        if (SUCCEEDED(process->get_ProcessId(&pid)) && SUCCEEDED(process->get_Kind(&kind)))
            file << pid << ',' << static_cast<int>(kind) << '\n';
    }
}

void reportGpu() {
    processInfo();
    view->ExecuteScript(L"(()=>{const c=document.createElement('canvas');const gl=c.getContext('webgl2',{failIfMajorPerformanceCaveat:true});if(!gl)return null;const d=gl.getExtension('WEBGL_debug_renderer_info');const r=d?[gl.getParameter(d.UNMASKED_VENDOR_WEBGL),gl.getParameter(d.UNMASKED_RENDERER_WEBGL)]:null;gl.getExtension('WEBGL_lose_context')?.loseContext();return r;})()",
      Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
        [](HRESULT result, LPCWSTR data) -> HRESULT {
            if (SUCCEEDED(result) && data) std::wofstream(output / "gpu-system-info.json") << data;
            return S_OK;
        }).Get());
}

void resize() {
    if (!controller) return;
    RECT bounds{};
    GetClientRect(window, &bounds);
    controller->put_Bounds(bounds);
}

ComPtr<IStream> embeddedPage() {
    const auto instance = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(instance, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!resource) return {};
    const auto data = LoadResource(instance, resource);
    if (!data) return {};
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(static_cast<const BYTE*>(LockResource(data)), SizeofResource(instance, resource)));
    return stream;
}

void failure(std::string_view message) {
    log(message);
    PostMessageW(window, WM_CLOSE, 0, 0);
}

HRESULT writeTraceData(ICoreWebView2DevToolsProtocolEventReceivedEventArgs* args, const char* name, bool append) {
    PWSTR json = nullptr;
    auto result = args->get_ParameterObjectAsJson(&json);
    if (SUCCEEDED(result) && json) {
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, json, -1, nullptr, 0, nullptr, nullptr);
        if (bytes > 0) {
            std::string text(bytes, '\0');
            WideCharToMultiByte(CP_UTF8, 0, json, -1, text.data(), bytes, nullptr, nullptr);
            std::ofstream file(output / name, append ? std::ios::app : std::ios::trunc);
            text.pop_back();
            file << text << '\n';
        }
    }
    CoTaskMemFree(json);
    return result;
}

void startChromiumTrace() {
    if (traceData || !ready || begin) return;
    if (FAILED(view->GetDevToolsProtocolEventReceiver(L"Tracing.dataCollected", &traceData)) ||
        FAILED(view->GetDevToolsProtocolEventReceiver(L"Tracing.tracingComplete", &traceComplete))) {
        log("Chromium trace receivers unavailable");
        return;
    }
    EventRegistrationToken data{}, complete{};
    traceData->add_DevToolsProtocolEventReceived(
      Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2DevToolsProtocolEventReceivedEventArgs* args) -> HRESULT {
            return writeTraceData(args, "chromium-trace.jsonl", true);
        }).Get(), &data);
    traceComplete->add_DevToolsProtocolEventReceived(
      Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2DevToolsProtocolEventReceivedEventArgs* args) -> HRESULT {
            tracing = false;
            return writeTraceData(args, "chromium-trace-complete.json", false);
        }).Get(), &complete);
    std::ofstream(output / "chromium-trace.jsonl", std::ios::trunc);
    view->CallDevToolsProtocolMethod(L"Tracing.start",
      LR"({"transferMode":"ReportEvents","traceConfig":{"recordMode":"recordUntilFull","includedCategories":["input.scrolling"]}})",
      Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
        [](HRESULT result, LPCWSTR) -> HRESULT {
            tracing = SUCCEEDED(result);
            log(tracing ? "Chromium tracing started" : "Chromium tracing unavailable: " + std::to_string(result));
            return S_OK;
        }).Get());
}

void setupWebView() {
    ComPtr<ICoreWebView2Settings> options;
    if (FAILED(controller->get_CoreWebView2(&view)) || FAILED(view->get_Settings(&options))) {
        failure("No WebView2 settings");
        return;
    }
    options->put_AreDevToolsEnabled(FALSE);
    options->put_AreDefaultContextMenusEnabled(FALSE);
    options->put_IsStatusBarEnabled(FALSE);
    EventRegistrationToken navigation{}, frames{}, resource{}, windows{}, permissions{}, downloads{}, messages{};
    const auto allowDocument = Callback<ICoreWebView2NavigationStartingEventHandler>(
      [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
        PWSTR uri = nullptr;
        const auto result = args->get_Uri(&uri);
        const bool allowed = SUCCEEDED(result) && uri && std::wstring_view(document) == uri;
        CoTaskMemFree(uri);
        return args->put_Cancel(!allowed);
      });
    const auto network = Callback<ICoreWebView2WebResourceRequestedEventHandler>(
      [](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        PWSTR uri = nullptr;
        PWSTR method = nullptr;
        if (SUCCEEDED(args->get_Request(&request))) {
            request->get_Uri(&uri);
            request->get_Method(&method);
        }
        const bool local = uri && method && std::wstring_view(document) == uri && std::wstring_view(L"GET") == method;
        CoTaskMemFree(uri);
        CoTaskMemFree(method);
        const auto page = local ? embeddedPage() : ComPtr<IStream>{};
        ComPtr<ICoreWebView2WebResourceResponse> response;
        const HRESULT result = page
            ? environment->CreateWebResourceResponse(page.Get(), 200, L"OK", L"Content-Type: text/html; charset=utf-8", &response)
            : environment->CreateWebResourceResponse(nullptr, 403, L"Forbidden", L"", &response);
        return SUCCEEDED(result) ? args->put_Response(response.Get()) : result;
      });
    const auto blockWindow = Callback<ICoreWebView2NewWindowRequestedEventHandler>(
      [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT { return args->put_Handled(TRUE); });
    const auto deny = Callback<ICoreWebView2PermissionRequestedEventHandler>(
      [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
        return args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
      });
    const auto cancel = Callback<ICoreWebView2DownloadStartingEventHandler>(
      [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT { return args->put_Cancel(TRUE); });
    const auto receive = Callback<ICoreWebView2WebMessageReceivedEventHandler>(
      [](ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
        PWSTR uri = nullptr;
        const auto result = args->get_Source(&uri);
        const bool allowed = SUCCEEDED(result) && uri && std::wstring_view(document) == uri;
        CoTaskMemFree(uri);
        if (!allowed) return S_OK;
        PWSTR raw = nullptr;
        if (FAILED(args->TryGetWebMessageAsString(&raw)) || !raw) return S_OK;
        const auto message = ascii(raw);
        CoTaskMemFree(raw);
        if (message == "load") {
            ready = true;
            reportGpu();
            log("Ready");
        } else if (!ready || !update(message)) return sender->PostWebMessageAsString(L"rejected");
        return sender->PostWebMessageAsString(fromUtf8(eye::encodeSettings(settings)).c_str());
      });
    ComPtr<ICoreWebView2_4> viewWithDownloads;
    if (FAILED(view->add_NavigationStarting(allowDocument.Get(), &navigation)) ||
        FAILED(view->add_FrameNavigationStarting(allowDocument.Get(), &frames)) ||
        FAILED(view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL)) ||
        FAILED(view->add_WebResourceRequested(network.Get(), &resource)) ||
        FAILED(view->add_NewWindowRequested(blockWindow.Get(), &windows)) ||
        FAILED(view->add_PermissionRequested(deny.Get(), &permissions)) ||
        FAILED(view.As(&viewWithDownloads)) ||
        FAILED(viewWithDownloads->add_DownloadStarting(cancel.Get(), &downloads)) ||
        FAILED(view->add_WebMessageReceived(receive.Get(), &messages))) {
        failure("Could not configure WebView2 restrictions");
        return;
    }
    resize();
    if (FAILED(view->Navigate(document))) failure("Could not open embedded page");
}

void finishBenchmark(HRESULT result) {
    LARGE_INTEGER end{}, frequency{};
    QueryPerformanceCounter(&end);
    QueryPerformanceFrequency(&frequency);
    std::ofstream(output / "benchmark.csv") << "begin,end,frequency,directions,status\n"
        << begin << ',' << end.QuadPart << ',' << frequency.QuadPart << ',' << wheelInputs << ',' << result << '\n';
    CancelWaitableTimer(inputTimer);
    wheelInputs = 0;
    pendingInputs = 0;
    begin = 0;
}

void nextWheelInput() {
    if (!begin || pendingInputs >= 2) return;
    const auto elapsed = GetTickCount64() - inputStart;
    if (elapsed >= 19000) {
        finishBenchmark(S_OK);
        view->ExecuteScript(L"(()=>{const v=document.querySelector('#viewport');return [v.scrollTop,v.scrollHeight,v.clientHeight,window.motionCheck]})()",
          Callback<ICoreWebView2ExecuteScriptCompletedHandler>([](HRESULT, LPCWSTR data)->HRESULT {
            if(data) std::wofstream(output / "wheel-motion.json") << data;
            return S_OK;
          }).Get());
        return;
    }
    const auto delta = (elapsed / 640) % 2 ? -6 : 6;
    const auto params = L"{\"type\":\"mouseWheel\",\"x\":370,\"y\":355,\"deltaX\":0,\"deltaY\":" + std::to_wstring(delta) + L"}";
    ++pendingInputs;
    const auto result = view->CallDevToolsProtocolMethod(L"Input.dispatchMouseEvent", params.c_str(),
      Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
        [](HRESULT result, LPCWSTR) -> HRESULT {
            if (!begin) return S_OK;
            --pendingInputs;
            if (FAILED(result)) finishBenchmark(result);
            else ++wheelInputs;
            return S_OK;
        }).Get());
    if (FAILED(result)) finishBenchmark(result);
}

LRESULT CALLBACK handleWindow(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_SIZE: resize(); return 0;
    case WM_DPICHANGED: {
        const auto* recommended = reinterpret_cast<const RECT*>(lparam);
        SetWindowPos(hwnd, nullptr, recommended->left, recommended->top,
                     recommended->right - recommended->left, recommended->bottom - recommended->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case benchmarkMessage:
        if (ready && !begin) {
            LARGE_INTEGER start{};
            QueryPerformanceCounter(&start);
            begin = start.QuadPart;
            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
            inputStart = GetTickCount64();
            // The prototype driver supplies input, while Chromium owns scrolling and presentation.
            LARGE_INTEGER firstInput{};
            firstInput.QuadPart = -80000;
            if (!inputTimer || !SetWaitableTimer(inputTimer, &firstInput, 8, nullptr, nullptr, FALSE))
                finishBenchmark(E_FAIL);
        }
        return 0;
    case traceStartMessage: startChromiumTrace(); return 0;
    case traceStopMessage:
        if (tracing && view) view->CallDevToolsProtocolMethod(L"Tracing.end", L"{}", nullptr);
        return 0;
    case prepareMotionMessage:
        if (ready && !begin) view->ExecuteScript(
            L"document.querySelector('#viewport').scrollTop=260; window.motionCheck={events:0,min:260,max:260};", nullptr);
        return 0;
    case smokeMessage:
        if (ready && !begin) view->ExecuteScript(
            L"document.querySelector('.card input[type=checkbox]').click(); window.chrome.webview.postMessage('startup=1');", nullptr);
        return 0;
    case captureMessage:
        if (ready && !begin) {
            ComPtr<IStream> image;
            if (SUCCEEDED(SHCreateStreamOnFileEx((output / L"settings.png").c_str(),
                    STGM_CREATE | STGM_WRITE | STGM_SHARE_EXCLUSIVE, 0, TRUE, nullptr, &image))) {
                view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, image.Get(),
                  Callback<ICoreWebView2CapturePreviewCompletedHandler>([image](HRESULT result) -> HRESULT {
                    if (SUCCEEDED(result)) image->Commit(STGC_DEFAULT);
                    return S_OK;
                  }).Get());
            }
        }
        return 0;
    case WM_DESTROY:
        if (controller) controller->Close();
        traceData.Reset();
        traceComplete.Reset();
        view.Reset();
        controller.Reset();
        environment.Reset();
        PostQuitMessage(0);
        return 0;
    default: return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int show) {
    if (*args) return 2;
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (!length || length >= executable.size()) return 3;
    executable.resize(length);
    output = fs::path(executable).parent_path() / "prototype-data";
    profile = output / "runtime-profile";
    std::error_code error;
    fs::create_directories(profile, error);
    if (error) return 4;
    load();
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 5;
    WNDCLASSW cls{};
    cls.lpfnWndProc = handleWindow;
    cls.hInstance = instance;
    cls.lpszClassName = L"EyeBreakReminder.LocalRender.Native";
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&cls);
    const int dpi = GetDpiForSystem();
    const int width = MulDiv(766, dpi, 96);
    const int height = MulDiv(600, dpi, 96);
    const int margin = MulDiv(24, dpi, 96);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const bool haveMonitor = GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const int x = haveMonitor ? std::max(monitor.rcWork.left, monitor.rcWork.right - width - margin) : CW_USEDEFAULT;
    const int y = haveMonitor ? monitor.rcWork.top + margin : CW_USEDEFAULT;
    window = CreateWindowW(cls.lpszClassName, L"Eye Break Reminder (WebView2 Settings Prototype)", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                           x, y, width, height,
                           nullptr, nullptr, instance, nullptr);
    if (!window) {
        CoUninitialize();
        return 6;
    }
    ShowWindow(window, show);
    const HRESULT start = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr,
      Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [](HRESULT result, ICoreWebView2Environment* value) -> HRESULT {
            if (FAILED(result) || !value) { failure("No WebView2 environment: " + std::to_string(result)); return S_OK; }
            if (!IsWindow(window)) return S_OK;
            environment = value;
            const auto started = environment->CreateCoreWebView2Controller(window,
              Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [](HRESULT hr, ICoreWebView2Controller* value) -> HRESULT {
                    if (FAILED(hr) || !value) { failure("No WebView2 controller: " + std::to_string(hr)); return S_OK; }
                    if (!IsWindow(window)) return S_OK;
                    controller = value;
                    setupWebView();
                    return S_OK;
                }).Get());
            if (FAILED(started)) failure("WebView2 controller creation failed");
            return S_OK;
        }).Get());
    if (FAILED(start)) failure("WebView2 initialisation failed: " + std::to_string(start));
    inputTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    const DWORD handles = inputTimer ? 1 : 0;
    MSG message{};
    bool running = true;
    while (running) {
        const DWORD wake = MsgWaitForMultipleObjectsEx(handles, inputTimer ? &inputTimer : nullptr,
                                                       INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (inputTimer && wake == WAIT_OBJECT_0) nextWheelInput();
        if (wake != WAIT_OBJECT_0 + handles && !(inputTimer && wake == WAIT_OBJECT_0)) break;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (inputTimer) CloseHandle(inputTimer);
    CoUninitialize();
    return 0;
}
