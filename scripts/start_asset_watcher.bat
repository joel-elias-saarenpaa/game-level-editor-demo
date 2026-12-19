@echo off
setlocal EnableDelayedExpansion

:: ============================================================
::  start_watcher.bat -- Launches the asset watcher service
::  Script location: .\scripts\start_watcher.bat
:: ============================================================

:: ---------- Set Working Directory to Project Root ----------
pushd "%~dp0.."
set "PROJECT_ROOT=%CD%"

:: ---------- Configuration (No trailing backslashes on dirs) ----------
set "WATCHER_EXE=%PROJECT_ROOT%\tools\asset_watcher.exe"
set "COMPILER_EXE=%PROJECT_ROOT%\tools\asset_compiler.exe"
set "REGISTRY_EXE=%PROJECT_ROOT%\tools\asset_registry_generator_app.exe"

set "ASSETS_DIR=%PROJECT_ROOT%\assets"
set "HEADER_DIR=%PROJECT_ROOT%\src\assets\asset_registry\include\asset_registry"
set "SOURCE_DIR=%PROJECT_ROOT%\src\assets\asset_registry\src"
set "SHADER_OUT_DIR=%PROJECT_ROOT%\assets\generated\shaders"

:: ---------- Header ----------
echo.
echo  ======================================
echo    start_watcher.bat
echo  ======================================
echo  Project Root : %PROJECT_ROOT%
echo.

:: ---------- Validate Executables & Directories ----------
if not exist "%WATCHER_EXE%" (
  echo  ERROR: Watcher executable not found: "%WATCHER_EXE%"
  goto :error
)

if not exist "%COMPILER_EXE%" (
  echo  ERROR: Compiler executable not found: "%COMPILER_EXE%"
  goto :error
)

if not exist "%REGISTRY_EXE%" (
  echo  ERROR: Registry generator executable not found: "%REGISTRY_EXE%"
  goto :error
)

if not exist "%ASSETS_DIR%" (
  echo  ERROR: Assets directory not found: "%ASSETS_DIR%"
  goto :error
)

:: ---------- Info Display ----------
echo  Assets Dir    : %ASSETS_DIR%
echo  Compiler      : %COMPILER_EXE%
echo  Generator     : %REGISTRY_EXE%
echo  Header Out    : %HEADER_DIR%
echo  Source Out    : %SOURCE_DIR%
echo  Shader Out    : %SHADER_OUT_DIR%
echo.
echo  Starting asset watcher...
echo  --------------------------------------
echo.

:: ---------- Run Executable ----------
"%WATCHER_EXE%" ^
  -a "%ASSETS_DIR%" ^
  -c "%COMPILER_EXE%" ^
  -r "%REGISTRY_EXE%" ^
  --header-dir "%HEADER_DIR%" ^
  --source-dir "%SOURCE_DIR%" ^
  --shader-out-dir "%SHADER_OUT_DIR%"

popd
goto :end

:error
echo.
echo  Failed to start watcher due to missing files/directories.
echo.
popd
endlocal
exit /b 1

:end
echo.
endlocal
