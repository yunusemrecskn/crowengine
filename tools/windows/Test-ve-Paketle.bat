@echo off
setlocal
rem Yerel MSVC Release kontrolu. GitHub, gh ve Actions kullanmaz.
rem Derleme ve paketleme ayni vcpkg arsivini, ayri CMake dizinlerini kullanir.
set "CROWENGINE_CONFIG=Release"
set "CROWENGINE_IPO=0"
set "CROWENGINE_LOCAL_CHECKS=1"
set "CTEST_PARALLEL_LEVEL=2"
set "CROWENGINE_MUTE=1"
set "CROWENGINE_EDITOR_NO_PERSIST=1"
set "CROWENGINE_USER_ROOT=%~dp0..\..\build\windows-local-profile"

echo [1/2] Release derlemesi ve CTest
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0CrowEngine.ps1" -Mode test -Config Release -NoPause
if errorlevel 1 goto failed

echo [2/2] Dagitim paketi
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0CrowEngine.ps1" -Mode package -Config Release -NoPause
if errorlevel 1 goto failed
echo Yerel testler ve paketleme tamamlandi. Ciktilar dist klasorunde.
if /i not "%~1"=="-NoPause" pause
exit /b 0

:failed
echo Test veya paketleme basarisiz. Yukaridaki ilk hata iletisini inceleyin.
if /i not "%~1"=="-NoPause" pause
exit /b 1
