@echo off
rem =============================================================
rem  bat\build.bat - собрать игру для Windows (нужен gcc)
rem  Результат: build\windows\snake.exe
rem =============================================================
chcp 65001 >nul
setlocal enabledelayedexpansion
rem переходим в корень проекта (папка выше bat)
cd /d "%~dp0.."

where gcc >nul 2>nul || goto :no_gcc
if not exist build\windows mkdir build\windows

rem список исходников Lua (все .c в third_party\lua)
set LUA=
for %%f in (third_party\lua\*.c) do set LUA=!LUA! %%f

echo [1/3] утилита bin2c и встраивание snake.lua в программу
gcc -o build\bin2c.exe tools\bin2c.c || goto :error
build\bin2c.exe game_lua game\snake.lua build\game_lua.h || goto :error

echo [2/3] компиляция игры: ядро + платформа Windows + Lua
gcc -O2 -std=c99 -Isrc -Ithird_party\lua -Ibuild -static -o build\windows\snake.exe src\main.c src\engine.c src\plat_win.c %LUA% || goto :error

echo [3/3] готово: build\windows\snake.exe
exit /b 0

:no_gcc
echo Не найден gcc. Проверьте командой: gcc --version
exit /b 1

:error
echo ОШИБКА СБОРКИ - см. сообщения компилятора выше.
exit /b 1
