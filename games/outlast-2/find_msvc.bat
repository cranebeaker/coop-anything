@echo off
rem Sets VCVARS to this machine's vcvarsall.bat. Call with: call "<path>\find_msvc.bat" || exit /b 1
rem No parenthesised blocks below: %ProgramFiles(x86)% expands at parse time and its
rem ")" would close an if-block early ("\Microsoft was unexpected at this time").
if defined VCVARS goto :have
set "_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%_VSWHERE%" goto :no_vswhere
for /f "usebackq delims=" %%i in (`"%_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvarsall.bat"
:no_vswhere
if defined VCVARS goto :have
if not exist "%VCINSTALLDIR%Auxiliary\Build\vcvarsall.bat" goto :none
set "VCVARS=%VCINSTALLDIR%Auxiliary\Build\vcvarsall.bat"
:have
if exist "%VCVARS%" exit /b 0
echo [ERROR] vcvarsall.bat not found at: %VCVARS%
exit /b 1
:none
echo [ERROR] No MSVC toolchain found. Install "Build Tools for Visual Studio" with the
echo         "Desktop development with C++" workload, or set VCVARS to your vcvarsall.bat.
exit /b 1
