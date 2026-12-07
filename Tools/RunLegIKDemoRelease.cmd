@echo off
setlocal EnableExtensions

rem 08-158 LegIK demo launcher (Release)
set "SCRIPT_DIR=%~dp0"
for %%I in ("%SCRIPT_DIR%..") do set "REPO_ROOT=%%~fI"
set "APP_EXE=%REPO_ROOT%\build\release\App\App.exe"
set "OUT_LOG=%REPO_ROOT%\build\release\legik_demo.out.log"
set "ERR_LOG=%REPO_ROOT%\build\release\legik_demo.err.log"

echo [LegIKDemo] Repo root: "%REPO_ROOT%"
echo [LegIKDemo] Executable: "%APP_EXE%"

if not exist "%APP_EXE%" (
  echo [LegIKDemo][ERROR] Release executable not found: "%APP_EXE%"
  echo [LegIKDemo][ERROR] Build Release first - windows-release preset.
  exit /b 1
)

tasklist /FI "IMAGENAME eq App.exe" /NH | find /I "App.exe" >nul
if not errorlevel 1 (
  echo [LegIKDemo][ERROR] An App.exe instance is already running. Close it first to avoid duplicates.
  exit /b 2
)

set "KOMA_LEG_IK_DEMO=1"
echo [LegIKDemo] Starting Release with KOMA_LEG_IK_DEMO=1 (cwd=repo root)...
start "" /D "%REPO_ROOT%" "%APP_EXE%"
if errorlevel 1 (
  echo [LegIKDemo][ERROR] Failed to start Release executable.
  exit /b 3
)

echo [LegIKDemo] Release App launched. It should remain open independently of this terminal.
exit /b 0
