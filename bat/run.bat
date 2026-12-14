@echo off
rem =============================================================
rem  bat\run.bat - запустить игру (если не собрана - сначала собрать)
rem  Игра открывается в отдельном окне консоли 80x25.
rem =============================================================
chcp 65001 >nul
cd /d "%~dp0.."

if not exist build\windows\snake.exe call "%~dp0build.bat"
if not exist build\windows\snake.exe exit /b 1
start "Snake" build\windows\snake.exe
