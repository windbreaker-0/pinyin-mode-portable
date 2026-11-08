@echo off
call "%~dp0stop.cmd"
timeout /t 3 /nobreak >nul
start "" "%~dp0bin\PinyinModePortable.exe"
