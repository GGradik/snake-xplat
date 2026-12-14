@echo off
rem =============================================================
rem  bat\linux.bat - собрать Linux-версию игры прямо в Windows
rem  Результат: build\linux\snake (программа для Linux x86-64)
rem
rem  Нужен компилятор Zig (zig cc - это clang вместе с готовыми
rem  библиотеками для разных систем). Он умеет «кросс-компиляцию»:
rem  собирать на Windows программу для Linux.
rem  Zig ищется в PATH или в папке C:\zig (можно задать: set ZIG_DIR=...)
rem  Запустить результат можно только в Linux или WSL:
rem      ./build/linux/snake
rem =============================================================
chcp 65001 >nul
setlocal enabledelayedexpansion
cd /d "%~dp0.."

if not defined ZIG_DIR set "ZIG_DIR=C:\zig"
where zig >nul 2>nul || set "PATH=%ZIG_DIR%;%PATH%"
where zig >nul 2>nul || goto :no_zig
if not exist build\linux mkdir build\linux

set LUA=
for %%f in (third_party\lua\*.c) do set LUA=!LUA! %%f

echo [1/3] утилита bin2c (для Windows) и встраивание snake.lua
zig cc -o build\bin2c.exe tools\bin2c.c || goto :error
build\bin2c.exe game_lua game\snake.lua build\game_lua.h || goto :error

echo [2/3] компиляция для Linux: ядро + терминал Linux (plat_tty) + Lua
rem -target x86_64-linux-musl: процессор x86-64, система Linux,
rem библиотека musl - вшивается в программу (работает на любом Linux)
zig cc -target x86_64-linux-musl -O2 -std=c99 -DLUA_USE_POSIX -Isrc -Ithird_party\lua -Ibuild -o build\linux\snake src\main.c src\engine.c src\plat_tty.c %LUA% -lm || goto :error

echo [3/3] готово: build\linux\snake  (запуск в Linux/WSL: ./build/linux/snake)
exit /b 0

:no_zig
echo Не найден zig. Скачайте zig для Windows x86_64 с https://ziglang.org/download/
echo и распакуйте так, чтобы был файл C:\zig\zig.exe
exit /b 1

:error
echo ОШИБКА СБОРКИ - см. сообщения компилятора выше.
exit /b 1
