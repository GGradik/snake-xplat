@echo off
rem =============================================================
rem  bat\test.bat - собрать и запустить все автотесты (нужен gcc)
rem  Результат: build\test-windows\run_tests.exe
rem =============================================================
chcp 65001 >nul
setlocal enabledelayedexpansion
cd /d "%~dp0.."

where gcc >nul 2>nul || goto :no_gcc
if not exist build\test-windows mkdir build\test-windows

set LUA=
for %%f in (third_party\lua\*.c) do set LUA=!LUA! %%f
set TESTS=
for %%f in (tests\*.c) do set TESTS=!TESTS! %%f

echo [1/3] утилита bin2c и встраивание Lua-скриптов
gcc -o build\bin2c.exe tools\bin2c.c || goto :error
build\bin2c.exe game_lua game\snake.lua build\game_lua.h || goto :error
build\bin2c.exe invariants_lua tests\invariants.lua build\invariants_lua.h || goto :error
build\bin2c.exe bot_lua tests\bot.lua build\bot_lua.h || goto :error

echo [2/3] компиляция тестов: тесты + ядро + Lua (без платформы)
gcc -O2 -std=c99 -Isrc -Ithird_party\lua -Ibuild -Itests -static -o build\test-windows\run_tests.exe %TESTS% src\engine.c %LUA% || goto :error

echo [3/3] запуск тестов
build\test-windows\run_tests.exe
exit /b %errorlevel%

:no_gcc
echo Не найден gcc. Проверьте командой: gcc --version
exit /b 1

:error
echo ОШИБКА СБОРКИ - см. сообщения компилятора выше.
exit /b 1
