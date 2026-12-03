#pragma once
#include <WebView2.h>
#include <wrl.h>
#include <shlwapi.h>
#ifdef EYEBREAK_COMPOSITION_PROBE
#include <dcomp.h>
#endif
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace eye::web {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
inline constexpr wchar_t document[] = L"https://settings.eyebreak.invalid/index.html";
inline constexpr int pageResource = 300;

inline std::wstring quote(std::wstring_view value) {
    std::wstring json = L"\"";
    for (const wchar_t c : value) {
        switch (c) {
        case L'\\': json += L"\\\\"; break;
        case L'"': json += L"\\\""; break;
        case L'\r': json += L"\\r"; break;
        case L'\n': json += L"\\n"; break;
        case L'\t': json += L"\\t"; break;
        default: if (c >= 32) json += c; break;
        }
    }
    return json + L"\"";
}

inline std::wstring resourceText(int id) {
    const HINSTANCE module = GetModuleHandleW(nullptr);
    const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!resource) return {};
    const HGLOBAL data = LoadResource(module, resource);
    const auto raw = data ? static_cast<const char*>(LockResource(data)) : nullptr;
    return raw ? win::wide(std::string(raw, SizeofResource(module, resource))) : std::wstring{};
}
class Surface {
    struct State {
        HWND parent{};
        ComPtr<ICoreWebView2Controller> controller;
        ComPtr<ICoreWebView2Environment> environment;
        ComPtr<ICoreWebView2> view;
#ifdef EYEBREAK_COMPOSITION_PROBE
        ComPtr<IDCompositionDevice> compositionDevice;
        ComPtr<IDCompositionTarget> compositionTarget;
        ComPtr<IDCompositionVisual> compositionRoot;
#endif
        std::function<void(std::wstring_view)> receive;
        std::function<void()> failed;
        std::function<void(bool)> focusOut;
        bool loaded = false;
        RECT appliedBounds{};
        bool boundsKnown = false;
        bool visibilityKnown = false;
        bool visible = false;
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
        int pendingTestInputs = 0;
#endif
        ~State() { if (controller) controller->Close(); }
        void fail() { if (failed) failed(); }
    };
    std::shared_ptr<State> state_;
    static bool permitted(PCWSTR uri) {
        return uri && std::wstring_view(uri) == document;
    }
    static ComPtr<IStream> page() {
        const HINSTANCE module = GetModuleHandleW(nullptr);
        const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(pageResource), RT_RCDATA);
        ComPtr<IStream> stream;
        if (resource) if (const HGLOBAL data = LoadResource(module, resource))
            stream.Attach(SHCreateMemStream(static_cast<const BYTE*>(LockResource(data)), SizeofResource(module, resource)));
        return stream;
    }
    static void configure(const std::shared_ptr<State>& state) {
        const std::weak_ptr<State> weak = state;
        auto& view = state->view;
        ComPtr<ICoreWebView2Settings> settings;
        ComPtr<ICoreWebView2_4> downloads;
        if (FAILED(state->controller->get_CoreWebView2(&view)) ||
            FAILED(view->get_Settings(&settings)) || FAILED(view.As(&downloads))) { state->fail(); return; }
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_IsStatusBarEnabled(FALSE);
        const auto navigation = Callback<ICoreWebView2NavigationStartingEventHandler>(
          [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            PWSTR uri = nullptr;
            args->get_Uri(&uri);
            const bool allow = permitted(uri);
            CoTaskMemFree(uri);
            return args->put_Cancel(!allow);
          });
        const auto request = Callback<ICoreWebView2WebResourceRequestedEventHandler>(
          [weak](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
            const auto self = weak.lock();
            if (!self) return E_ABORT;
            ComPtr<ICoreWebView2WebResourceRequest> request;
            PWSTR uri = nullptr, method = nullptr;
            if (SUCCEEDED(args->get_Request(&request))) {
                request->get_Uri(&uri);
                request->get_Method(&method);
            }
            const bool local = permitted(uri) && method && std::wstring_view(method) == L"GET";
            CoTaskMemFree(uri);
            CoTaskMemFree(method);
            const auto stream = local ? page() : ComPtr<IStream>{};
            ComPtr<ICoreWebView2WebResourceResponse> response;
            const auto result = stream
              ? self->environment->CreateWebResourceResponse(stream.Get(), 200, L"OK",
                    L"Content-Type: text/html; charset=utf-8\r\nX-Content-Type-Options: nosniff", &response)
              : self->environment->CreateWebResourceResponse(nullptr, 403, L"Forbidden", L"", &response);
            return SUCCEEDED(result) ? args->put_Response(response.Get()) : result;
          });
        const auto message = Callback<ICoreWebView2WebMessageReceivedEventHandler>(
          [weak](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
            const auto self = weak.lock();
            if (!self) return S_OK;
            PWSTR origin = nullptr, raw = nullptr;
            args->get_Source(&origin);
            const bool allowed = permitted(origin);
            CoTaskMemFree(origin);
            if (!allowed || FAILED(args->TryGetWebMessageAsString(&raw)) || !raw) return S_OK;
            const std::wstring_view value = raw;
            if (value == L"ready") self->loaded = true;
            if (self->loaded && value.size() <= 256) {
                try { self->receive(value); } catch (...) { self->fail(); }
            }
            CoTaskMemFree(raw);
            return S_OK;
          });
        EventRegistrationToken token{};
        const auto newWindow = Callback<ICoreWebView2NewWindowRequestedEventHandler>(
          [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT { return args->put_Handled(TRUE); });
        const auto deny = Callback<ICoreWebView2PermissionRequestedEventHandler>(
          [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
            return args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
          });
        const auto download = Callback<ICoreWebView2DownloadStartingEventHandler>(
          [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT { return args->put_Cancel(TRUE); });
        if (state->focusOut) {
            const auto moveFocus = Callback<ICoreWebView2MoveFocusRequestedEventHandler>(
              [weak](ICoreWebView2Controller*, ICoreWebView2MoveFocusRequestedEventArgs* args) -> HRESULT {
                const auto self = weak.lock();
                if (!self) return S_OK;
                COREWEBVIEW2_MOVE_FOCUS_REASON reason{};
                if (SUCCEEDED(args->get_Reason(&reason))) {
                    self->focusOut(reason == COREWEBVIEW2_MOVE_FOCUS_REASON_PREVIOUS);
                    args->put_Handled(TRUE);
                }
                return S_OK;
              });
            if (FAILED(state->controller->add_MoveFocusRequested(moveFocus.Get(), &token))) { state->fail(); return; }
        }
        const auto failure = Callback<ICoreWebView2ProcessFailedEventHandler>(
          [weak](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs*) -> HRESULT {
            if (const auto self = weak.lock()) self->fail();
            return S_OK;
          });
        if (FAILED(view->add_NavigationStarting(navigation.Get(), &token)) ||
            FAILED(view->add_FrameNavigationStarting(navigation.Get(), &token)) ||
            FAILED(view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL)) ||
            FAILED(view->add_WebResourceRequested(request.Get(), &token)) ||
            FAILED(view->add_WebMessageReceived(message.Get(), &token)) ||
            FAILED(view->add_NewWindowRequested(newWindow.Get(), &token)) ||
            FAILED(view->add_PermissionRequested(deny.Get(), &token)) ||
            FAILED(downloads->add_DownloadStarting(download.Get(), &token)) ||
            FAILED(view->add_ProcessFailed(failure.Get(), &token)) ||
            FAILED(view->Navigate(document))) state->fail();
    }
public:
    bool ready() const { return state_ && state_->loaded; }
    bool opening() const { return bool(state_); }
    void close() { state_.reset(); }
    void show(RECT bounds, bool visible) {
        if (!state_ || !state_->controller) return;
        auto& state = *state_;
        if (visible && (!state.boundsKnown || !EqualRect(&state.appliedBounds, &bounds)) &&
            SUCCEEDED(state.controller->put_Bounds(bounds))) {
            state.appliedBounds = bounds;
            state.boundsKnown = true;
        }
        if ((!state.visibilityKnown || state.visible != visible) &&
            SUCCEEDED(state.controller->put_IsVisible(visible))) {
            state.visible = visible;
            state.visibilityKnown = true;
        }
    }
    bool focus(bool backwards) {
        return ready() && SUCCEEDED(state_->controller->MoveFocus(backwards ?
            COREWEBVIEW2_MOVE_FOCUS_REASON_PREVIOUS : COREWEBVIEW2_MOVE_FOCUS_REASON_NEXT));
    }
    void geometryChanged() {
        if (state_ && state_->controller) state_->controller->NotifyParentWindowPositionChanged();
    }
    void publish(const std::wstring& model) {
        if (ready()) state_->view->PostWebMessageAsJson(model.c_str());
    }
    bool afterPreview(std::function<void()> rendered) {
        if (!ready()) return false;
        ComPtr<IStream> image;
        image.Attach(SHCreateMemStream(nullptr, 0));
        if (!image) return false;
        const std::weak_ptr<State> weak = state_;
        const auto complete = Callback<ICoreWebView2CapturePreviewCompletedHandler>(
            [image, weak, rendered = std::move(rendered)](HRESULT status) -> HRESULT {
                if (SUCCEEDED(status) && !weak.expired()) rendered();
                return S_OK;
            });
        return SUCCEEDED(state_->view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG,
                                                      image.Get(), complete.Get()));
    }
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
#ifdef EYEBREAK_DISPLAY_BATCH
    void testCompositorTrace(bool start, const std::wstring& directory) {
        if (!ready()) return;
        auto& view = state_->view;
        if (start) {
            localProcessReport(directory);
            ComPtr<ICoreWebView2DevToolsProtocolEventReceiver> receiver;
            if (FAILED(view->GetDevToolsProtocolEventReceiver(L"Tracing.dataCollected", receiver.GetAddressOf()))) return;
            struct Trace {
                EventRegistrationToken batch{};
                EventRegistrationToken complete{};
                std::string data;
            };
            const auto trace = std::make_shared<Trace>();
            const std::weak_ptr<State> weak = state_;
            const auto collect = Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler>(
                [trace](ICoreWebView2*, ICoreWebView2DevToolsProtocolEventReceivedEventArgs* args) -> HRESULT {
                    PWSTR json{};
                    if (SUCCEEDED(args->get_ParameterObjectAsJson(&json)) && json) {
                        if (trace->data.size() < 64ull * 1024 * 1024) {
                            trace->data += win::utf8(json);
                            trace->data += '\n';
                        }
                        CoTaskMemFree(json);
                    }
                    return S_OK;
                });
            if (FAILED(receiver->add_DevToolsProtocolEventReceived(collect.Get(), &trace->batch))) return;
            ComPtr<ICoreWebView2DevToolsProtocolEventReceiver> complete;
            if (FAILED(view->GetDevToolsProtocolEventReceiver(L"Tracing.tracingComplete", complete.GetAddressOf()))) return;
            const auto finish = Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler>(
                [trace, weak, directory](ICoreWebView2*, ICoreWebView2DevToolsProtocolEventReceivedEventArgs*) -> HRESULT {
                    win::writeAtomic(directory + L"\\chromium-scroll.jsonl", trace->data);
                    if (const auto state = weak.lock()) {
                        ComPtr<ICoreWebView2DevToolsProtocolEventReceiver> event;
                        if (SUCCEEDED(state->view->GetDevToolsProtocolEventReceiver(L"Tracing.dataCollected", event.GetAddressOf())))
                            event->remove_DevToolsProtocolEventReceived(trace->batch);
                        event.Reset();
                        if (SUCCEEDED(state->view->GetDevToolsProtocolEventReceiver(L"Tracing.tracingComplete", event.GetAddressOf())))
                            event->remove_DevToolsProtocolEventReceived(trace->complete);
                    }
                    return S_OK;
                });
            if (FAILED(complete->add_DevToolsProtocolEventReceived(finish.Get(), &trace->complete))) {
                receiver->remove_DevToolsProtocolEventReceived(trace->batch);
                return;
            }
            view->CallDevToolsProtocolMethod(L"Tracing.start",
                LR"({"transferMode":"ReportEvents","traceConfig":{"includedCategories":["input.scrolling"],"excludedCategories":["*"]}})",
                Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
                    [trace, receiver, complete, directory](HRESULT status, LPCWSTR json) -> HRESULT {
                        win::writeAtomic(directory + L"\\chromium-start.json",
                            SUCCEEDED(status) && json ? win::utf8(json) : "{\"failed\":true}");
                        if (FAILED(status)) {
                            receiver->remove_DevToolsProtocolEventReceived(trace->batch);
                            complete->remove_DevToolsProtocolEventReceived(trace->complete);
                        }
                        return S_OK;
                    }).Get());
        } else {
            view->CallDevToolsProtocolMethod(L"Tracing.end", L"{}", nullptr);
        }
    }
#endif
    void testScroll(int operation, const std::wstring& directory) {
#ifdef EYEBREAK_DISPLAY_BATCH
        if (operation == 8 || operation == 9) {
            testCompositorTrace(operation == 8, directory);
            return;
        }
#endif
        if (!ready()) return;
        if (operation == 1 || operation == 10) {
            state_->view->ExecuteScript(
              (L"(()=>{const v=document.querySelector('main');const start="+std::wstring(operation==10?L"12":L"Math.round((v.scrollHeight-v.clientHeight)/2)")+L";v.scrollTop=start;window.ebrTestMotion={min:start,max:start,events:0};if(!v.dataset.testListener){v.dataset.testListener='1';v.addEventListener('scroll',()=>{const m=window.ebrTestMotion;m.events++;m.min=Math.min(m.min,v.scrollTop);m.max=Math.max(m.max,v.scrollTop)},{passive:true})}})()").c_str(),
              nullptr);
        } else if (operation == 4) {
            state_->view->ExecuteScript(L"(()=>{const v=document.querySelector('main');return {...window.ebrTestMotion,range:v.scrollHeight-v.clientHeight,offset:v.scrollTop,width:v.clientWidth,contentWidth:v.scrollWidth,height:v.clientHeight,headings:[...v.querySelectorAll('h2')].map(h=>h.textContent),controls:v.querySelectorAll('button,input,select').length}})()",
              Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                [directory](HRESULT result, LPCWSTR json) -> HRESULT {
                    if (SUCCEEDED(result) && json) win::writeAtomic(directory + L"\\scroll-validation.json", win::utf8(json));
                    return S_OK;
                }).Get());
        } else if (operation == 5 || operation == 6 || operation == 7) {
            if(operation==5)state_->view->ExecuteScript(L"document.querySelector('main').focus({preventScroll:true})", nullptr);
            else {
                const auto key = operation==6 ? L"PageDown" : L"Home";
                const auto code = operation==6 ? 34 : 36;
                const auto keyData = L",\"key\":" + quote(key) + L",\"windowsVirtualKeyCode\":" + std::to_wstring(code) + L"}";
                state_->view->CallDevToolsProtocolMethod(L"Input.dispatchKeyEvent", (L"{\"type\":\"rawKeyDown\"" + keyData).c_str(), nullptr);
                state_->view->CallDevToolsProtocolMethod(L"Input.dispatchKeyEvent", (L"{\"type\":\"keyUp\"" + keyData).c_str(), nullptr);
            }
        } else if ((operation == 2 || operation == 3 || (operation >= 1001 && operation <= 1050) || (operation >= 2001 && operation <= 2050)) && state_->pendingTestInputs < 2) {
            const auto state = state_;
            const std::weak_ptr<State> weak = state;
            ++state->pendingTestInputs;
            RECT panel{};
            state->controller->get_Bounds(&panel);
            const UINT dpi = GetDpiForWindow(state->parent);
            const int x = std::max(1, MulDiv(panel.right-panel.left, 48, int(dpi)));
            const int y = std::max(1, MulDiv(panel.bottom-panel.top, 32, int(dpi)));
            const auto info = L"{\"type\":\"mouseWheel\",\"x\":" + std::to_wstring(x) +
                L",\"y\":" + std::to_wstring(y) + L",\"deltaX\":0,\"deltaY\":" +
                (operation == 2 ? L"5}" : operation == 3 ? L"-5}" :
                 (operation >= 2000 ? L"-0." : L"0.") + std::to_wstring(100 + operation % 1000).substr(1) + L"}");
            if (FAILED(state->view->CallDevToolsProtocolMethod(L"Input.dispatchMouseEvent", info.c_str(),
               Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
                 [weak](HRESULT, LPCWSTR) -> HRESULT {
                     if (const auto state = weak.lock()) --state->pendingTestInputs;
                     return S_OK;
                 }).Get()))) --state->pendingTestInputs;
        }
    }
    void testClick(std::wstring_view label) {
        if (!ready()) return;
        const auto script = L"Array.from(document.querySelectorAll('button,input[type=checkbox]')).find(element=>(element.getAttribute('aria-label')||element.textContent.trim())===" + quote(label) + L")?.click();";
        state_->view->ExecuteScript(script.c_str(), nullptr);
    }
    void capture(const std::wstring& path) {
        if (!ready()) return;
        ComPtr<IStream> content;
        if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &content))) return;
        state_->view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, content.Get(),
            Callback<ICoreWebView2CapturePreviewCompletedHandler>(
              [content, path](HRESULT status) -> HRESULT {
                STATSTG stat{};
                if (FAILED(status) || FAILED(content->Stat(&stat, STATFLAG_NONAME)) ||
                    stat.cbSize.QuadPart == 0 || stat.cbSize.QuadPart > 64ull * 1024 * 1024) return S_OK;
                LARGE_INTEGER zero{};
                if (FAILED(content->Seek(zero, STREAM_SEEK_SET, nullptr))) return S_OK;
                std::string image(stat.cbSize.LowPart, '\0');
                ULONG bytes = 0;
                if (SUCCEEDED(content->Read(image.data(), stat.cbSize.LowPart, &bytes)) && bytes == image.size())
                    win::writeAtomic(path, image);
                return S_OK;
              }).Get());
    }
    void localProcessReport(const std::wstring& directory) {
        if (!ready()) return;
        ComPtr<ICoreWebView2Environment8> env;
        ComPtr<ICoreWebView2ProcessInfoCollection> infos;
        if (SUCCEEDED(state_->environment.As(&env)) && SUCCEEDED(env->GetProcessInfos(&infos))) {
            UINT32 size = 0;
            infos->get_Count(&size);
            std::string list = "pid,kind\n";
            for (UINT32 i = 0; i < size; ++i) {
                ComPtr<ICoreWebView2ProcessInfo> info;
                INT32 pid{};
                COREWEBVIEW2_PROCESS_KIND kind{};
                if (SUCCEEDED(infos->GetValueAtIndex(i, &info)) && SUCCEEDED(info->get_ProcessId(&pid)) &&
                    SUCCEEDED(info->get_Kind(&kind))) list += std::to_string(pid) + "," + std::to_string(kind) + "\n";
            }
            win::writeAtomic(directory + L"\\webview2-processes.csv", list);
        }
    }
    void localGpuReport(const std::wstring& directory) {
        if (!ready()) return;
        localProcessReport(directory);
        state_->view->ExecuteScript(L"(()=>{const g=document.createElement('canvas').getContext('webgl2',{failIfMajorPerformanceCaveat:true});if(!g)return null;const d=g.getExtension('WEBGL_debug_renderer_info');return d?g.getParameter(d.UNMASKED_RENDERER_WEBGL):null})()",
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
              [directory](HRESULT result, LPCWSTR json) -> HRESULT {
                if (SUCCEEDED(result) && json) win::writeAtomic(directory + L"\\webview2-gpu.json", win::utf8(json));
                return S_OK;
              }).Get());
    }
#endif
    void open(HWND parent, const std::wstring& profile, std::function<void(std::wstring_view)> receive,
              std::function<void()> failed, std::function<void(bool)> focusOut = {}) {
        if (state_) return;
        const auto state = std::make_shared<State>();
        state_ = state;
        state->parent = parent;
        state->receive = std::move(receive);
        state->failed = std::move(failed);
        state->focusOut = std::move(focusOut);
        const std::weak_ptr<State> weak = state;
        const auto createEnvironment = Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
          [weak](HRESULT status, ICoreWebView2Environment* environment) -> HRESULT {
            const auto self = weak.lock();
            if (!self) return S_OK;
            if (FAILED(status) || !environment) { self->fail(); return S_OK; }
            self->environment = environment;
#ifdef EYEBREAK_COMPOSITION_PROBE
            ComPtr<ICoreWebView2Environment3> compositionEnvironment;
            if (FAILED(environment->QueryInterface(IID_PPV_ARGS(compositionEnvironment.GetAddressOf())))) {
                self->fail();
                return S_OK;
            }
            const auto createComposition = Callback<ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler>(
              [weak](HRESULT status, ICoreWebView2CompositionController* composition) -> HRESULT {
                const auto state = weak.lock();
                if (!state) return S_OK;
                if (FAILED(status) || !composition ||
                    FAILED(composition->QueryInterface(IID_PPV_ARGS(state->controller.GetAddressOf()))) ||
                    FAILED(DCompositionCreateDevice(nullptr, IID_PPV_ARGS(state->compositionDevice.GetAddressOf()))) ||
                    FAILED(state->compositionDevice->CreateTargetForHwnd(state->parent, TRUE, state->compositionTarget.GetAddressOf())) ||
                    FAILED(state->compositionDevice->CreateVisual(state->compositionRoot.GetAddressOf())) ||
                    FAILED(state->compositionTarget->SetRoot(state->compositionRoot.Get())) ||
                    FAILED(composition->put_RootVisualTarget(state->compositionRoot.Get())) ||
                    FAILED(state->compositionDevice->Commit())) {
                    state->fail();
                    return S_OK;
                }
                state->controller->put_IsVisible(FALSE);
                configure(state);
                return S_OK;
              });
            if (FAILED(compositionEnvironment->CreateCoreWebView2CompositionController(self->parent, createComposition.Get())))
                self->fail();
#else
            const auto createController = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
              [weak](HRESULT status, ICoreWebView2Controller* controller) -> HRESULT {
                const auto state = weak.lock();
                if (!state) return S_OK;
                if (FAILED(status) || !controller) { state->fail(); return S_OK; }
                state->controller = controller;
                controller->put_IsVisible(FALSE);
                configure(state);
                return S_OK;
              });
            if (FAILED(environment->CreateCoreWebView2Controller(self->parent, createController.Get()))) self->fail();
#endif
            return S_OK;
          });
        if (FAILED(CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr, createEnvironment.Get())))
            state->fail();
    }
};
}
