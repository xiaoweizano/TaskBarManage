@echo off
rem Taskbar Manager regression tests runner
rem Runs tests\test_*.exe in order; backs up and restores TaskbarManager.ini around the run.
setlocal
cd /d "%~dp0"
if not exist TaskbarManager.exe (
  echo TaskbarManager.exe not found - run build.bat first
  exit /b 1
)
if exist TaskbarManager.ini copy /y TaskbarManager.ini TaskbarManager.ini.testbak >nul
set FAIL=0
call :run tests\test_smoke.exe
call :run tests\test_icons.exe
call :run tests\test_apps.exe
call :run tests\test_sweep.exe
call :run tests\test_wins.exe
call :run tests\test_wintitle.exe
call :runargs tests\test_wintitle.exe wild
call :run tests\test_wildcard.exe
call :runargs tests\test_wildcard.exe norm
call :runargs tests\test_wins.exe hook
rem 翻译一致性自检（node 脚本；无 node 时跳过）
where node >nul 2>nul
if errorlevel 1 (
  echo === tools\check_l10n.js SKIPPED ^(node not found^) ===
) else (
  echo === tools\check_l10n.js ===
  node tools\check_l10n.js
  if errorlevel 1 (echo [tools\check_l10n.js] FAILED & set FAIL=1) else (echo [tools\check_l10n.js] PASS)
)
if exist TaskbarManager.ini.testbak (
  copy /y TaskbarManager.ini.testbak TaskbarManager.ini >nul
  del TaskbarManager.ini.testbak
)
if "%FAIL%"=="0" (echo ALL TESTS PASSED) else (echo SOME TESTS FAILED)
exit /b %FAIL%

:run
echo === %1 ===
"%~dp0%1"
if errorlevel 1 (echo [%1] FAILED & set FAIL=1) else (echo [%1] PASS)
exit /b 0

:runargs
echo === %1 %2 ===
"%~dp0%1" %2
if errorlevel 1 (echo [%1 %2] FAILED & set FAIL=1) else (echo [%1 %2] PASS)
exit /b 0
