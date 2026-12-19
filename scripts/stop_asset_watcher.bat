@echo off
setlocal EnableDelayedExpansion

:: ============================================================
::  stop_watcher.bat -- Terminates running asset_watcher process
::  Script location: .\scripts\stop_watcher.bat
:: ============================================================

:: ---------- Configuration ----------
set "PROCESS_NAME=asset_watcher.exe"

:: ---------- Header ----------
echo.
echo  ======================================
echo    stop_watcher.bat
echo  ======================================
echo.

:: ---------- Check process status ----------
tasklist /FI "IMAGENAME eq %PROCESS_NAME%" 2>NUL | find /I /N "%PROCESS_NAME%" >NUL
if "%ERRORLEVEL%" neq "0" (
  echo  No running instance of %PROCESS_NAME% was found.
  goto :end
)

echo  Found running instance of %PROCESS_NAME%.
echo  Terminating process...
echo.

:: ---------- Kill Process ----------
taskkill /IM "%PROCESS_NAME%" /F >NUL 2>&1

if "%ERRORLEVEL%"=="0" (
  echo  --------------------------------------
  echo   Successfully stopped %PROCESS_NAME%.
  echo  --------------------------------------
) else (
  echo  --------------------------------------
  echo   ERROR: Failed to terminate %PROCESS_NAME%.
  echo  --------------------------------------
)

:end
echo.
endlocal
