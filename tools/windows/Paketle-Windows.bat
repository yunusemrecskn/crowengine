@echo off
rem CrowEngine - Windows paketi. Cift tiklayin: Release derlenir; dist\ altinda
rem kurulum programi (CrowEngine-<surum>-Windows-x64-Setup.exe, Inno Setup
rem gerekir) ve kurulumsuz kullanim icin zip olusur.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0CrowEngine.ps1" -Mode package %*
