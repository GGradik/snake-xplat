@echo off
rem =============================================================
rem  bat\all.bat - собрать все 4 версии по очереди
rem  Если для какой-то платформы нет компилятора, она пропускается,
rem  а остальные всё равно собираются. В конце - итог.
rem =============================================================
chcp 65001 >nul
setlocal
set OK=
set FAIL=

call "%~dp0build.bat" && (set "OK=%OK% Windows") || (set "FAIL=%FAIL% Windows")
call "%~dp0linux.bat" && (set "OK=%OK% Linux") || (set "FAIL=%FAIL% Linux")
call "%~dp0dos.bat"   && (set "OK=%OK% DOS") || (set "FAIL=%FAIL% DOS")
call "%~dp0web.bat"   && (set "OK=%OK% Web") || (set "FAIL=%FAIL% Web")

echo.
echo ===== ИТОГ =====
echo Собрано:     %OK%
echo Не собрано:  %FAIL%
if defined FAIL exit /b 1
exit /b 0
