@echo off
setlocal
call "%~dp0..\find_msvc.bat" || exit /b 1
echo [0/2] Using toolchain: %VCVARS%
call "%VCVARS%" x64 || exit /b 1

set SRC_DIR=%~dp0
rem Set OUT_DIR first to build somewhere else.
if not defined OUT_DIR set OUT_DIR=%SRC_DIR%..\..\..\local\installs\instance1\Binaries\Win64

rem cl emits .obj into the cwd: build from src\ so artifacts do not land in the caller's directory.
pushd "%SRC_DIR%"

echo [1/2] Generating import libs (kernel32, ws2_32, bcrypt, user32)...
lib /nologo /def:"%SRC_DIR%kernel32.def" /machine:x64 /out:"%SRC_DIR%kernel32.lib" || exit /b 1
lib /nologo /def:"%SRC_DIR%ws2_32.def" /machine:x64 /out:"%SRC_DIR%ws2_32.lib" || exit /b 1
lib /nologo /def:"%SRC_DIR%bcrypt.def" /machine:x64 /out:"%SRC_DIR%bcrypt.lib" || exit /b 1
lib /nologo /def:"%SRC_DIR%user32.def" /machine:x64 /out:"%SRC_DIR%user32.lib" || exit /b 1

echo [2/2] Compiling dinput8.dll proxy...
cl /nologo /O2 /LD /GS- /W3 ^
   "%SRC_DIR%dinput8proxy.c" ^
   "%SRC_DIR%coop_net.c" ^
   "%SRC_DIR%coop_session.c" ^
   "%SRC_DIR%coop_relay.c" ^
   "%SRC_DIR%coop_interp.c" ^
   "%SRC_DIR%coop_events.c" ^
   "%SRC_DIR%coop_auth.c" ^
   "%SRC_DIR%coop_game.c" ^
   "%SRC_DIR%coop_config.c" ^
   "%SRC_DIR%coop_revive.c" ^
   "%SRC_DIR%coop_scene.c" ^
   "%SRC_DIR%kernel32.lib" ^
   "%SRC_DIR%ws2_32.lib" ^
   "%SRC_DIR%bcrypt.lib" ^
   "%SRC_DIR%user32.lib" ^
   /link /DEF:"%SRC_DIR%dinput8proxy.def" ^
   /NODEFAULTLIB ^
   /ENTRY:DllMain ^
   /OUT:"%OUT_DIR%\dinput8.dll"

if %ERRORLEVEL% EQU 0 (
    echo [BUILD SUCCESS] Successfully compiled and deployed dinput8.dll to %OUT_DIR%
) else (
    echo [BUILD ERROR] Failed with error %ERRORLEVEL%. If the DLL cannot be written, the test game is still running.
    exit /b %ERRORLEVEL%
)
