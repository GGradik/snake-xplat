@echo off
rem ======================================================================
rem  build.bat - сборка Windows-версии «Змейки» без make и без WSL.
rem
rem    build.bat          собрать игру   -> build\windows\snake.exe
rem    build.bat run      собрать и запустить игру
rem    build.bat test     собрать и запустить автотесты
rem    build.bat clean    удалить папку build
rem
rem  Компилятор выбирается сам:
rem    1) cl (Visual Studio), если он уже доступен в терминале;
rem    2) gcc (MinGW-w64), если он есть в PATH;
rem    3) Visual Studio, найденная через vswhere: скрипт сам подключает
rem       её компилятор (vcvars64.bat), даже из обычного терминала.
rem  Выбрать вручную:  set COMPILER=msvc   или   set COMPILER=gcc
rem ======================================================================
chcp 65001 >nul
setlocal enabledelayedexpansion
cd /d "%~dp0"

if /i "%~1"=="clean" goto :clean

rem ---------- выбор компилятора ----------
if /i "%COMPILER%"=="msvc" goto :find_msvc
if /i "%COMPILER%"=="gcc" goto :use_gcc
where cl >nul 2>nul
if not errorlevel 1 goto :use_msvc
where gcc >nul 2>nul
if not errorlevel 1 goto :use_gcc

:find_msvc
where cl >nul 2>nul
if not errorlevel 1 goto :use_msvc
set "VSINST=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
if not exist "%VSINST%\vswhere.exe" goto :no_compiler
set "VSDIR="
rem vswhere.exe запускаем из его папки: путь с пробелами и скобками
rem «Program Files (x86)» ломает команду внутри for /f
pushd "%VSINST%"
for /f "usebackq delims=" %%i in (`vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
popd
if not defined VSDIR goto :no_compiler
if not exist "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" goto :no_compiler
echo Подключаю компилятор Visual Studio: %VSDIR%
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>nul
if errorlevel 1 goto :no_compiler
goto :use_msvc

:use_msvc
set TOOL=msvc
echo Компилятор: cl (Microsoft Visual C++)
goto :build

:use_gcc
set TOOL=gcc
echo Компилятор: gcc
goto :build

:no_compiler
echo Не найден компилятор C: ни cl (Visual Studio), ни gcc (MinGW).
echo Откройте «Developer Command Prompt for VS» и запустите build.bat оттуда,
echo или добавьте папку с gcc.exe в PATH.
exit /b 1

rem ---------- сборка ----------
:build
if not exist build\windows mkdir build\windows
if not exist build\test-windows mkdir build\test-windows
if not exist build\obj mkdir build\obj

rem Списки исходников: Lua (все .c в third_party\lua) и тесты
set LUA=
for %%f in (third_party\lua\*.c) do set LUA=!LUA! %%f
set TESTS=
for %%f in (tests\*.c) do set TESTS=!TESTS! %%f

echo [1/3] bin2c: встраиваем Lua-скрипты в программу
call :compile build\bin2c.exe "tools\bin2c.c" || goto :error
build\bin2c.exe game_lua game\snake.lua build\game_lua.h || goto :error
build\bin2c.exe invariants_lua tests\invariants.lua build\invariants_lua.h || goto :error
build\bin2c.exe bot_lua tests\bot.lua build\bot_lua.h || goto :error

if /i "%~1"=="test" goto :test

echo [2/3] компиляция игры
call :compile build\windows\snake.exe "src\main.c src\engine.c src\plat_win.c %LUA%" || goto :error
echo [3/3] готово: build\windows\snake.exe
if /i "%~1"=="run" start "Snake" build\windows\snake.exe
exit /b 0

:test
echo [2/3] компиляция тестов
call :compile build\test-windows\run_tests.exe "%TESTS% src\engine.c %LUA%" || goto :error
echo [3/3] запуск тестов
build\test-windows\run_tests.exe
exit /b %errorlevel%

rem ---------- :compile ВЫХОД "ИСХОДНИКИ" ----------
rem  /utf-8 у cl: исходники в UTF-8 (русские строки в тестах);
rem  -static у gcc: exe без внешних DLL.
:compile
if "%TOOL%"=="msvc" (
    cl /nologo /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Ithird_party\lua /Ibuild /Itests /Fo:build\obj\ /Fe:%1 %~2
) else (
    gcc -O2 -std=c99 -Wall -Wextra -Isrc -Ithird_party\lua -Ibuild -Itests -static -o %1 %~2
)
exit /b %errorlevel%

:clean
if exist build rmdir /s /q build
echo Папка build удалена.
exit /b 0

:error
echo.
echo ОШИБКА СБОРКИ - см. сообщения компилятора выше.
exit /b 1
