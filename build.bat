@echo off
rem Taskbar Manager M1 build: MinGW-w64 static, single portable exe
setlocal
set GXX=F:\mingw64\bin\g++.exe
set WINDRES=F:\mingw64\bin\windres.exe

rem Icon resources: assets\*.ico -> app_res.o (windres), linked into the exe
%WINDRES% -i src\app.rc -o src\app_res.o --input-format=rc --output-format=coff
if errorlevel 1 (
  echo RESOURCE BUILD FAILED
  exit /b 1
)

%GXX% -std=c++17 -O2 -s -municode -mwindows -static -o TaskbarManager.exe ^
  src\main.cpp src\app.cpp src\config.cpp src\hide.cpp src\icons.cpp src\wins.cpp src\tray.cpp ^
  src\draw.cpp src\ui_main.cpp src\ui_pages.cpp src\ui_kit.cpp src\ui_settings.cpp src\ui_modals.cpp src\widget.cpp src\traymgr.cpp src\update.cpp src\l10n.cpp src\app_res.o ^
  -lgdiplus -ldwmapi -lshell32 -lshlwapi -lole32 -luuid -ladvapi32 -lpsapi -lgdi32 -luser32 -lcomctl32 -lcomdlg32 -lwininet
if errorlevel 1 (
  echo BUILD FAILED
  exit /b 1
)
del src\app_res.o >nul 2>nul
echo BUILD OK: TaskbarManager.exe
