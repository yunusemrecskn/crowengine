@echo off
rem CrowEngine - Windows baslatici. Cift tiklayin: editor derlenir ve acilir.
rem Ilk calistirmada bagimliliklar indirilip derlenir (birkac dakika).
rem Ayrintilar ve secenekler: tools\windows\CrowEngine.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\windows\CrowEngine.ps1" -Mode run %*
