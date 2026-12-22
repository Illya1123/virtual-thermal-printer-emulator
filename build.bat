@echo off
rem   build.bat        build virtual-bill.exe
rem   build.bat test   runs the tests (ports 9197-9199)
setlocal
cd /d "%~dp0"
where gcc >nul 2>&1 || (echo [!] gcc not found. Install: winget install BrechtSanders.WinLibs.POSIX.UCRT & exit /b 1)
if not exist build mkdir build
set CF=-O2 -s -march=x86-64 -mtune=generic -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -Wall -Wextra -Wno-missing-braces -Wno-missing-field-initializers -Isrc
set LIBS=src/third_party/qrcodegen/qrcodegen.c -lws2_32 -lgdi32 -lnormaliz -static
if /i "%~1"=="test" (
  gcc %CF% -Wno-unused-function -o build/print-test.exe src/tests/print_test.c %LIBS% || exit /b 1
  build\print-test.exe
  exit /b
)
rem an empty default-manifest.o (found via -B) replaces the MinGW one, which clashes with app.manifest
type nul > build\empty.c
gcc -c build/empty.c -o build/default-manifest.o || exit /b 1
windres -c 65001 -Isrc/res src/res/app.rc -O coff -o build/app.res || exit /b 1
gcc %CF% -Bbuild -municode -mwindows -o virtual-bill.exe src/core/main.c build/app.res %LIBS% || exit /b 1
echo OK: virtual-bill.exe
