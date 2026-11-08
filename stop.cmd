@echo off
type nul > "%~dp0paused.flag"
if exist "%~dp0bin\PinyinModePortable.exe" "%~dp0bin\PinyinModePortable.exe" --stop
