@echo off
rem   build.bat        build virtual-bill.exe
rem   build.bat test   chay tu kiem tra (cong 9199, khong dung cong 9100)
setlocal
cd /d "%~dp0"
where gcc >nul 2>&1 || (echo [!] Khong tim thay gcc. Cai: winget install BrechtSanders.WinLibs.POSIX.UCRT & exit /b 1)
if not exist build mkdir build
set CF=-O2 -s -march=x86-64 -mtune=generic -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -Wall -Wextra -Wno-missing-braces -Wno-missing-field-initializers -Isrc
set LIBS=src/third_party/qrcodegen/qrcodegen.c -lws2_32 -lgdi32 -lnormaliz -static
if /i "%~1"=="test" (
  gcc %CF% -o build/print-test.exe src/tests/print_test.c %LIBS% || exit /b 1
  build\print-test.exe
  exit /b
)
gcc %CF% -municode -mwindows -o virtual-bill.exe src/core/main.c %LIBS% || exit /b 1
echo OK: virtual-bill.exe
