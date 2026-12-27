@echo off
rem builds build\pc\SF3001_PC_APPLICATION.EXE with Visual Studio's compiler
setlocal
cd /d "%~dp0"
set OUT=..\build\pc
if not exist %OUT% mkdir %OUT%
if not defined VCINSTALLDIR for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
copy /y ..\port\front\Vera.ttf %OUT% >nul
for %%s in (move slide open back) do copy /y ..\build\front\%%s.wav %OUT% >nul
fxc /nologo /T vs_4_0 /E vs /Fh %OUT%\vs.h /Vn backVs src\back.hlsl >nul || exit /b 1
fxc /nologo /T ps_4_0 /E ps /O3 /Fh %OUT%\ps.h /Vn backPs src\back.hlsl >nul || exit /b 1
rc /nologo /I %OUT% /I src /fo %OUT%\app.res src\app.rc || exit /b 1
cl /nologo /MP /std:c++20 /O2 /GL /MT /EHsc /W3 /utf-8 /DNDEBUG /I %OUT% /Fo%OUT%\ /Fe%OUT%\SF3001_PC_APPLICATION.EXE src\main.cpp src\files.cpp src\level.cpp src\thumbs.cpp src\convert.cpp src\comic.cpp src\shrink.cpp src\web.cpp src\tube.cpp src\update.cpp src\games.cpp %OUT%\app.res /link /LTCG /SUBSYSTEM:WINDOWS /MANIFEST:NO d3d11.lib dxgi.lib d2d1.lib dwrite.lib windowscodecs.lib xaudio2.lib winhttp.lib iphlpapi.lib rasapi32.lib bcrypt.lib ole32.lib oleaut32.lib shell32.lib shlwapi.lib shcore.lib user32.lib gdi32.lib windowsapp.lib uuid.lib || exit /b 1
del %OUT%\*.obj %OUT%\SF3001_PC_APPLICATION.exp %OUT%\SF3001_PC_APPLICATION.lib 2>nul
exit /b 0
