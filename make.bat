@echo off
rem =====================================================================
rem  make.bat - запуск make в Windows, даже если make не установлен.
rem
rem    в cmd:         make  /  make run  /  make test  /  make platforms
rem    в PowerShell:  .\make  /  .\make run  /  .\make test  ...
rem
rem  Где ищется make:
rem    1) make.exe или mingw32-make.exe в PATH;
rem    2) mingw32-make.exe в одной папке с gcc (так ставится MinGW);
rem    3) toolchains\w64devkit (скачанный раньше этим же файлом).
rem  Если make нигде нет - скачивает с GitHub w64devkit (gcc + make
rem  для Windows) в папку toolchains. В систему ничего не ставится.
rem
rem  Можно и без этого файла, указав путь к своему make, например:
rem    C:\mingw64\bin\mingw32-make.exe run
rem =====================================================================
chcp 65001 >nul
setlocal
cd /d "%~dp0"

set "MAKE_EXE="
for /f "delims=" %%i in ('where make.exe 2^>nul') do if not defined MAKE_EXE set "MAKE_EXE=%%i"
if not defined MAKE_EXE for /f "delims=" %%i in ('where mingw32-make.exe 2^>nul') do if not defined MAKE_EXE set "MAKE_EXE=%%i"
if not defined MAKE_EXE for /f "delims=" %%i in ('where gcc.exe 2^>nul') do if not defined MAKE_EXE if exist "%%~dpimingw32-make.exe" set "MAKE_EXE=%%~dpimingw32-make.exe"
if not defined MAKE_EXE if not exist "toolchains\w64devkit\bin\make.exe" call :download_w64devkit || exit /b 1
if not defined MAKE_EXE set "MAKE_EXE=%CD%\toolchains\w64devkit\bin\make.exe"

rem Если своего gcc нет - берём gcc из w64devkit
where gcc.exe >nul 2>nul || if exist "toolchains\w64devkit\bin\gcc.exe" set "PATH=%CD%\toolchains\w64devkit\bin;%PATH%"
where gcc.exe >nul 2>nul || call :download_w64devkit || exit /b 1
where gcc.exe >nul 2>nul || set "PATH=%CD%\toolchains\w64devkit\bin;%PATH%"

echo make: %MAKE_EXE%
"%MAKE_EXE%" %*
exit /b %errorlevel%

:download_w64devkit
if exist "toolchains\w64devkit\bin\make.exe" exit /b 0
echo Не найден make. Скачиваю w64devkit (gcc + make для Windows) с GitHub...
if not exist toolchains mkdir toolchains
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; [Net.ServicePointManager]::SecurityProtocol='Tls12'; $ProgressPreference='SilentlyContinue'; $r = Invoke-RestMethod https://api.github.com/repos/skeeto/w64devkit/releases/latest; $a = @($r.assets | Where-Object { $_.name -match 'x64.*\.exe$' })[0]; Write-Host $a.name; Invoke-WebRequest $a.browser_download_url -OutFile toolchains\w64devkit-setup.exe" || exit /b 1
rem это самораспаковывающийся архив 7-Zip: -o папка, -y без вопросов
toolchains\w64devkit-setup.exe -otoolchains -y >nul || exit /b 1
del toolchains\w64devkit-setup.exe
if not exist "toolchains\w64devkit\bin\make.exe" (echo Не удалось распаковать w64devkit & exit /b 1)
exit /b 0
