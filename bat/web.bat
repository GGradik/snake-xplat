@echo off
rem =============================================================
rem  bat\web.bat - собрать версию для браузера (WebAssembly)
rem  Результат: build\web\index.html (+ index.js, index.wasm)
rem
rem  Нужны: gcc (для утилиты bin2c) и Emscripten (emcc) - компилятор
rem  C в WebAssembly. Emscripten ищется в PATH или в папке C:\emsdk
rem  (можно задать: set EMSDK_DIR=...)
rem  Запуск результата: emrun build\web\index.html
rem  (emrun из Emscripten сам запускает веб-сервер и открывает браузер)
rem =============================================================
chcp 65001 >nul
setlocal enabledelayedexpansion
cd /d "%~dp0.."

if not defined EMSDK_DIR set "EMSDK_DIR=C:\emsdk"
where gcc >nul 2>nul || goto :no_gcc
where emcc >nul 2>nul || if exist "%EMSDK_DIR%\emsdk_env.bat" call "%EMSDK_DIR%\emsdk_env.bat" >nul 2>nul
where emcc >nul 2>nul || goto :no_emcc
if not exist build\web mkdir build\web
if exist build\web\index.wasm del build\web\index.wasm

set LUA=
for %%f in (third_party\lua\*.c) do set LUA=!LUA! %%f

echo [1/3] утилита bin2c и встраивание snake.lua
gcc -o build\bin2c.exe tools\bin2c.c || goto :error
build\bin2c.exe game_lua game\snake.lua build\game_lua.h || goto :error

echo [2/3] компиляция в WebAssembly: ядро + платформа Web (plat_web) + Lua
rem --shell-file: своя HTML-страница с canvas и кнопками для телефона
rem emcc - это bat-файл, поэтому вызывается через call
call emcc -O2 -std=c99 -Isrc -Ithird_party\lua -Ibuild --shell-file web\shell.html -sALLOW_MEMORY_GROWTH=1 -sMINIFY_HTML=0 -o build\web\index.html src\main.c src\engine.c src\plat_web.c %LUA%
if errorlevel 1 goto :error
if not exist build\web\index.wasm goto :error

echo [3/3] готово: build\web\index.html  (запуск: emrun build\web\index.html)
exit /b 0

:no_gcc
echo Не найден gcc (он нужен для утилиты bin2c). Проверьте: gcc --version
exit /b 1

:no_emcc
echo Не найден Emscripten (emcc). Установка (нужен git):
echo   git clone https://github.com/emscripten-core/emsdk.git C:\emsdk
echo   C:\emsdk\emsdk install latest
echo   C:\emsdk\emsdk activate latest
exit /b 1

:error
echo ОШИБКА СБОРКИ - см. сообщения компилятора выше.
exit /b 1
