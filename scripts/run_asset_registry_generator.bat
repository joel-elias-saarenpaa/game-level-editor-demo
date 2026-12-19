@echo off
setlocal EnableDelayedExpansion

:: ---------- Set Working Directory to Project Root ----------
pushd "%~dp0.."
set "PROJECT_ROOT=%CD%"

:: ---------- Configuration (No trailing backslashes on dirs) ----------
set "REGISTRY_EXE=%PROJECT_ROOT%\tools\asset_registry_generator_app.exe"

set "ASSETS_DIR=%PROJECT_ROOT%\assets"
set "HEADER_DIR=%PROJECT_ROOT%\src\assets\asset_registry\include\asset_registry"
set "SOURCE_DIR=%PROJECT_ROOT%\src\assets\asset_registry\src"

:: ---------- Header ----------
echo.
echo  ======================================
echo  run_asset_registry_generator.bat
echo  ======================================
echo  Project Root : %PROJECT_ROOT%
echo.

:: ---------- Validate Executables & Directories ----------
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
echo  Generator     : %REGISTRY_EXE%
echo  Header Out    : %HEADER_DIR%
echo  Source Out    : %SOURCE_DIR%
echo.
echo  Generating asset registry...
echo  --------------------------------------
echo.

:: ---------- Run Executable ----------
"%REGISTRY_EXE%" ^
  --input-dir "%ASSETS_DIR%" ^
  --header-dir "%HEADER_DIR%" ^
  --source-dir "%SOURCE_DIR%"

popd
goto :end

:error
echo.
echo  Failed to generate asset registry due to missing files/directories.
echo.
popd
endlocal
exit /b 1

:end
echo.
endlocal
