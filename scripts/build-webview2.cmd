@echo off
setlocal
set "EBR_SOURCE=%~dp0.."
for %%i in ("%~dp0..\..") do set "EBR_DEV=%%~fi"
set "EBR_OUT=%EBR_DEV%\webview2-integrated"
if defined EBR_WEBVIEW2_OUTPUT set "EBR_OUT=%EBR_WEBVIEW2_OUTPUT%"
set "EBR_BUILD_FLAGS=/DEYEBREAK_WEBVIEW2"
set "EBR_NAME=EyeBreakReminder.exe"
if /i "%~1"=="isolated" (
    set "EBR_BUILD_FLAGS=/DEYEBREAK_WEBVIEW2 /DEYEBREAK_LOCAL_RENDER_BUILD"
    set "EBR_NAME=EyeBreakReminder-Interactive.exe"
)
if /i "%~1"=="display-batch" (
    set "EBR_BUILD_FLAGS=/DEYEBREAK_WEBVIEW2 /DEYEBREAK_LOCAL_RENDER_BUILD /DEYEBREAK_DISPLAY_BATCH"
    set "EBR_NAME=EyeBreakReminder-DisplayBatch.exe"
)
set "EBR_GRAPHICS_LIB="
if /i "%~1"=="composition-probe" (
    set "EBR_BUILD_FLAGS=/DEYEBREAK_WEBVIEW2 /DEYEBREAK_LOCAL_RENDER_BUILD /DEYEBREAK_DISPLAY_BATCH /DEYEBREAK_COMPOSITION_PROBE"
    set "EBR_NAME=EyeBreakReminder-DisplayBatch.exe"
    set "EBR_GRAPHICS_LIB=dcomp.lib"
)
if defined EBR_WEBVIEW2_SDK_NATIVE (
    set "EBR_SDK=%EBR_WEBVIEW2_SDK_NATIVE%"
) else (
    set "EBR_SDK=%EBR_DEV%\webview2-sdk\1.0.4370.26\build\native"
)
if not exist "%EBR_SDK%\include\WebView2.h" exit /b 1
where cl >nul 2>&1
if errorlevel 1 (
    for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
    )
)
where cl >nul 2>&1
if errorlevel 1 exit /b 1
if not exist "%EBR_OUT%" mkdir "%EBR_OUT%"
pushd "%EBR_SOURCE%"
rc /nologo /d EYEBREAK_WEBVIEW2 /fo "%EBR_OUT%\app.res" src\resources.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /permissive- /EHsc /O2 /MT /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DGDIPVER=0x0110 %EBR_BUILD_FLAGS% /I"%EBR_SDK%\include" /Fo"%EBR_OUT%\app.obj" /Fe"%EBR_OUT%\%EBR_NAME%" src\app.cpp "%EBR_OUT%\app.res" /link /Brepro /SUBSYSTEM:WINDOWS /MANIFEST:NO "%EBR_SDK%\x64\WebView2LoaderStatic.lib" user32.lib gdi32.lib comctl32.lib comdlg32.lib dwmapi.lib wtsapi32.lib winmm.lib gdiplus.lib shell32.lib ole32.lib oleaut32.lib oleacc.lib uuid.lib advapi32.lib uxtheme.lib winhttp.lib version.lib bcrypt.lib shlwapi.lib %EBR_GRAPHICS_LIB%
if errorlevel 1 exit /b 1
set "EBR_NSIS=makensis.exe"
if defined EBR_WEBVIEW2_MAKENSIS set "EBR_NSIS=%EBR_WEBVIEW2_MAKENSIS%"
if /i "%~1"=="package" (
    "%EBR_NSIS%" /V2 /NOCD /DEBR_WEBVIEW2 "/DEB_APPLICATION_EXE=%EBR_OUT%\EyeBreakReminder.exe" "/DEB_SETUP_OUTPUT=%EBR_OUT%\EyeBreakReminder-Setup-x64.exe" installer\setup.nsi
    if errorlevel 1 exit /b 1
)
exit /b 0
