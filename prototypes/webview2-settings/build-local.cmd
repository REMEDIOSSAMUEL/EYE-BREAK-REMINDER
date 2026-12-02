@echo off
setlocal
for %%i in ("%~dp0..\..\..") do set "EBR_DEVELOPMENT=%%~fi"
set "EBR_SOURCE=%~dp0..\.."
set "EBR_OUT=%EBR_DEVELOPMENT%\webview2-prototype"
set /p EBR_SDK_VERSION=<"%EBR_DEVELOPMENT%\webview2-sdk\version.txt"
set "EBR_WEBVIEW_SDK=%EBR_DEVELOPMENT%\webview2-sdk\%EBR_SDK_VERSION%\build\native"
if not exist "%EBR_WEBVIEW_SDK%\include\WebView2.h" exit /b 1
where cl >nul 2>&1
if errorlevel 1 call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist "%EBR_OUT%" mkdir "%EBR_OUT%"
pushd "%~dp0"
rc /nologo /fo "%EBR_OUT%\settings.res" settings.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /permissive- /EHsc /O2 /MT /W4 /DUNICODE /D_UNICODE /I"%EBR_SOURCE%\src" /I"%EBR_WEBVIEW_SDK%\include" /Fo"%EBR_OUT%\main.obj" /Fe"%EBR_OUT%\EyeBreakReminder-WebView2-Prototype.exe" main.cpp "%EBR_OUT%\settings.res" /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:"%EBR_SOURCE%\src\app.manifest" "%EBR_WEBVIEW_SDK%\x64\WebView2LoaderStatic.lib" user32.lib ole32.lib shlwapi.lib version.lib advapi32.lib
exit /b %errorlevel%
