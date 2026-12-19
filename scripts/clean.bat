@echo off
setlocal EnableDelayedExpansion

:: ============================================================
::  clean.bat -- Recursively delete specific files and folders
::  Runs natively in cmd.exe -- no Git Bash or WSL needed
:: ============================================================

:: ---------- Configuration ----------
set "FOLDERS=.cache build"
set "FILES=compile_commands.json *.log *.tmp"

:: ---------- Argument defaults ----------
set "START_DIR=%CD%"
set "DRY_RUN=0"
set "FORCE=0"

:: ---------- Parse arguments ----------
:parse_args
if "%~1"=="" goto :validate
if /I "%~1"=="--dry-run" ( set "DRY_RUN=1" & shift & goto :parse_args )
if /I "%~1"=="-d"        ( set "DRY_RUN=1" & shift & goto :parse_args )
if /I "%~1"=="--force"   ( set "FORCE=1"   & shift & goto :parse_args )
if /I "%~1"=="-f"        ( set "FORCE=1"   & shift & goto :parse_args )
if /I "%~1"=="--help"    ( goto :usage )
if /I "%~1"=="-h"        ( goto :usage )
set "START_DIR=%~1"
shift
goto :parse_args

:usage
echo.
echo  Usage: clean.bat [OPTIONS] [DIRECTORY]
echo.
echo  Options:
echo    -d, --dry-run    Preview what would be deleted (no changes made)
echo    -f, --force      Skip confirmation prompt
echo    -h, --help       Show this help
echo.
exit /b 0

:: ---------- Validate directory ----------
:validate
if not exist "%START_DIR%\" (
  echo  ERROR: Directory "%START_DIR%" not found.
  exit /b 1
)

:: ---------- Header ----------
echo.
echo  ======================================
echo   clean.bat
echo  ======================================
echo   Root : %START_DIR%
if "%DRY_RUN%"=="1" (
  echo   Mode : DRY RUN - nothing will be deleted
) else (
  echo   Mode : LIVE DELETE
)
echo.
echo  Scanning...
echo.

:: ---------- Count and list items ----------
set FOLDER_COUNT=0
set FILE_COUNT=0

for %%F in (%FOLDERS%) do (
  for /D /R "%START_DIR%" %%I in (%%F) do (
    if exist "%%I\" (
      set /A FOLDER_COUNT+=1
      echo   [DIR]  %%I
    )
  )
)

for %%P in (%FILES%) do (
  for /R "%START_DIR%" %%I in (%%P) do (
    if exist "%%I" (
      set /A FILE_COUNT+=1
      echo   [FILE] %%I
    )
  )
)

set /A TOTAL=FOLDER_COUNT+FILE_COUNT

echo.
echo   Found %FOLDER_COUNT% folder(s) and %FILE_COUNT% file(s) - %TOTAL% total
echo.

if "%TOTAL%"=="0" goto :nothing

:: ---------- Confirmation ----------
if "%DRY_RUN%"=="1" goto :summary
if "%FORCE%"=="1"   goto :do_delete

echo  WARNING: This will permanently delete %TOTAL% item(s).
set /P "CONFIRM=  Continue? [y/N] "
echo.
if /I "%CONFIRM%"=="y" goto :do_delete
echo  Aborted. Nothing was deleted.
goto :end

:: ---------- Deletion ----------
:do_delete
set DELETED=0
set ERRORS=0

for %%F in (%FOLDERS%) do (
  for /D /R "%START_DIR%" %%I in (%%F) do (
    if exist "%%I\" (
      rd /S /Q "%%I" 2>nul
      if exist "%%I\" (
        echo   [ERR]  Failed  [DIR]  %%I
        set /A ERRORS+=1
      ) else (
        set /A DELETED+=1
      )
    )
  )
)

for %%P in (%FILES%) do (
  for /R "%START_DIR%" %%I in (%%P) do (
    if exist "%%I" (
      del /F /Q "%%I" 2>nul
      if exist "%%I" (
        echo   [ERR]  Failed  [FILE] %%I
        set /A ERRORS+=1
      ) else (
        set /A DELETED+=1
      )
    )
  )
)

goto :summary

:nothing
echo  Nothing to delete. All clean!
goto :end

:: ---------- Summary ----------
:summary
echo.
echo  --------------------------------------
if "%DRY_RUN%"=="1" (
  echo   Dry run complete - nothing was deleted.
  echo   Would have removed: %TOTAL% item(s)
) else (
  echo   Done!  Deleted: %DELETED%  Errors: %ERRORS%
)
echo  --------------------------------------

:end
echo.
endlocal
