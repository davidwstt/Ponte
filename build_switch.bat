@echo off
rem Compila o app do Switch (ponte.nro) com o devkitPro de C:\devkitPro
cd /d "%~dp0"
set MSYSTEM=MSYS
set CHERE_INVOKING=1
C:\devkitPro\msys2\usr\bin\bash.exe -lc "export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64 && make -j6"
