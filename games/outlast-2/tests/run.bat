@echo off
rem Builds and runs the offline tests (freestanding and /O2, like the proxy DLL).
setlocal
call "%~dp0..\find_msvc.bat" || exit /b 1
call "%VCVARS%" x64 >nul || exit /b 1

rem Outputs land in the cwd: build from tests\.
pushd "%~dp0"
set SRC=..\src

lib /nologo /def:%SRC%\kernel32.def /machine:x64 /out:%SRC%\kernel32.lib || exit /b 1
lib /nologo /def:%SRC%\ws2_32.def /machine:x64 /out:%SRC%\ws2_32.lib || exit /b 1
lib /nologo /def:%SRC%\bcrypt.def /machine:x64 /out:%SRC%\bcrypt.lib || exit /b 1
lib /nologo /def:%SRC%\user32.def /machine:x64 /out:%SRC%\user32.lib || exit /b 1

call :test protocol_test || exit /b 1
call :test net_loopback_test %SRC%\coop_net.c || exit /b 1
call :test session_test %SRC%\coop_session.c || exit /b 1
call :test relay_test %SRC%\coop_relay.c %SRC%\coop_events.c %SRC%\coop_auth.c %SRC%\coop_session.c %SRC%\coop_net.c %SRC%\coop_interp.c || exit /b 1
call :test interp_test %SRC%\coop_interp.c || exit /b 1
call :test coop_game_test %SRC%\coop_game.c %SRC%\coop_relay.c %SRC%\coop_events.c %SRC%\coop_auth.c %SRC%\coop_session.c %SRC%\coop_net.c %SRC%\coop_interp.c || exit /b 1
call :test coop_events_test %SRC%\coop_game.c %SRC%\coop_relay.c %SRC%\coop_events.c %SRC%\coop_auth.c %SRC%\coop_session.c %SRC%\coop_net.c %SRC%\coop_interp.c || exit /b 1
call :test revive_test %SRC%\coop_revive.c || exit /b 1
call :test revive_net_test %SRC%\coop_revive.c %SRC%\coop_game.c %SRC%\coop_relay.c %SRC%\coop_events.c %SRC%\coop_auth.c %SRC%\coop_session.c %SRC%\coop_net.c %SRC%\coop_interp.c || exit /b 1
call :test config_test %SRC%\coop_config.c || exit /b 1
call :test world_test || exit /b 1
call :test enemy_test %SRC%\coop_*.c %SRC%\user32.lib || exit /b 1
echo [TESTS OK]
exit /b 0

:test
cl /nologo /O2 /W3 /GS- /I%SRC% %1.c %2 %3 %4 %5 %6 %7 %8 %9 /link /NODEFAULTLIB /ENTRY:test_entry /SUBSYSTEM:CONSOLE %SRC%\kernel32.lib %SRC%\ws2_32.lib %SRC%\bcrypt.lib /OUT:%1.exe || exit /b 1
.\%1.exe
exit /b %ERRORLEVEL%
