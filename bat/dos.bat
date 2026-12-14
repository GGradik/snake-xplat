@echo off
rem =============================================================
rem  bat\dos.bat - собрать версию для MS-DOS прямо в Windows
rem  Результат: build\dos\SNAKE.EXE (32-битная программа для DOS)
rem
rem  Нужны: gcc (для утилиты bin2c) и DJGPP - компилятор для DOS,
rem  сборка для Windows. DJGPP ищется в папке C:\djgpp
rem  (можно задать: set DJGPP_DIR=...)
rem  Запуск результата: в DOSBox командой  dosbox build\dos\SNAKE.EXE
rem =============================================================
chcp 65001 >nul
setlocal enabledelayedexpansion
cd /d "%~dp0.."

if not defined DJGPP_DIR set "DJGPP_DIR=C:\djgpp"
set "DJCC=%DJGPP_DIR%\bin\i586-pc-msdosdjgpp-gcc.exe"
set "EXE2COFF=%DJGPP_DIR%\i586-pc-msdosdjgpp\bin\exe2coff.exe"
where gcc >nul 2>nul || goto :no_gcc
if not exist "%DJCC%" goto :no_djgpp
if not exist build\dos\tmp mkdir build\dos\tmp

set LUA=
for %%f in (third_party\lua\*.c) do set LUA=!LUA! %%f

echo [1/4] утилита bin2c и встраивание snake.lua
gcc -o build\bin2c.exe tools\bin2c.c || goto :error
build\bin2c.exe game_lua game\snake.lua build\game_lua.h || goto :error

echo [2/4] компиляция для DOS: ядро + платформа DOS (plat_dos) + Lua
"%DJCC%" -O2 -std=gnu99 -Isrc -Ithird_party\lua -Ibuild -o build\dos\tmp\game.exe src\main.c src\engine.c src\plat_dos.c %LUA% -lm || goto :error

echo [3/4] exe2coff: отрезаем стандартный загрузчик DJGPP
"%EXE2COFF%" build\dos\tmp\game.exe || goto :error

echo [4/4] приклеиваем загрузчик со встроенным DPMI-сервером CWSDPMI
copy /b /y third_party\cwsdpmi\CWSDSTUB.EXE + build\dos\tmp\game build\dos\SNAKE.EXE >nul || goto :error

echo готово: build\dos\SNAKE.EXE  (запуск: dosbox build\dos\SNAKE.EXE)
exit /b 0

:no_gcc
echo Не найден gcc (он нужен для утилиты bin2c). Проверьте: gcc --version
exit /b 1

:no_djgpp
echo Не найден DJGPP: нет файла %DJCC%
echo Скачайте djgpp-mingw-gcc1220-standalone.zip с
echo https://github.com/andrewwutw/build-djgpp/releases и распакуйте в C:\
echo так, чтобы получилась папка C:\djgpp
exit /b 1

:error
echo ОШИБКА СБОРКИ - см. сообщения компилятора выше.
exit /b 1
