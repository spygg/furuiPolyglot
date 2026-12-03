@echo off
rem ===========================================================================
rem  FuruiFrench - Windows desktop build + deploy (Qt 6 / MinGW / Ninja)
rem
rem  Output:
rem    bin_windows\                       ready-to-run folder (exe + Qt runtime)
rem    bin_windows\FuruiFrench-windows-x64.zip
rem
rem  Options:
rem    --qt <dir>      Qt kit prefix, e.g. D:\software\Qt\6.11.1\mingw_64
rem    --mingw <dir>   MinGW bin directory (g++.exe lives there)
rem    --debug         Debug build instead of Release
rem    --clean         delete the build directory before configuring
rem    --no-deploy     build only, skip windeployqt
rem    --no-zip        skip the zip package
rem
rem  This file is pure ASCII on purpose: cmd.exe parses .bat files in byte
rem  chunks and a non-ASCII byte can desynchronise the parser, which then runs
rem  half lines and prints random "not recognized as an internal command".
rem  Keep every byte ASCII and keep CRLF line endings.
rem ===========================================================================
setlocal EnableExtensions EnableDelayedExpansion

rem --------------------------------------------------------------- layout ---
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "BUILD=%ROOT%\build-windows"
set "BIN=%ROOT%\bin_windows"
set "CFG=Release"
set "DO_DEPLOY=1"
set "DO_ZIP=1"
set "DO_CLEAN=0"
set "QT_PREFIX="
set "MINGW_BIN="

:parse_args
if "%~1"=="" goto args_done
if /I "%~1"=="--debug" goto opt_debug
if /I "%~1"=="--clean" goto opt_clean
if /I "%~1"=="--no-deploy" goto opt_nodeploy
if /I "%~1"=="--no-zip" goto opt_nozip
if /I "%~1"=="--qt" goto opt_qt
if /I "%~1"=="--mingw" goto opt_mingw
if /I "%~1"=="-h" goto usage
if /I "%~1"=="--help" goto usage
echo [error] unknown option: %~1
goto usage

:opt_debug
set "CFG=Debug"
shift
goto parse_args

:opt_clean
set "DO_CLEAN=1"
shift
goto parse_args

:opt_nodeploy
set "DO_DEPLOY=0"
shift
goto parse_args

:opt_nozip
set "DO_ZIP=0"
shift
goto parse_args

:opt_qt
if "%~2"=="" (echo [error] --qt needs a directory & goto :fail)
set "QT_PREFIX=%~2"
shift
shift
goto parse_args

:opt_mingw
if "%~2"=="" (echo [error] --mingw needs a directory & goto :fail)
set "MINGW_BIN=%~2"
shift
shift
goto parse_args

:args_done

rem ------------------------------------------------------------------- Qt ---
rem Precedence: --qt > QTDIR > QT_ROOT_DIR > well-known install locations.
if defined QT_PREFIX if exist "%QT_PREFIX%\bin\windeployqt.exe" goto qt_ok
set "QT_PREFIX="
if defined QTDIR set "QT_PREFIX=%QTDIR%"
if defined QT_PREFIX if exist "%QT_PREFIX%\bin\windeployqt.exe" goto qt_ok
set "QT_PREFIX="
if defined QT_ROOT_DIR set "QT_PREFIX=%QT_ROOT_DIR%"
if defined QT_PREFIX if exist "%QT_PREFIX%\bin\windeployqt.exe" goto qt_ok
set "QT_PREFIX="
for %%D in (
    "E:\programes\Qt\Qt\6.11.1\mingw_64"
    "D:\software\Qt\6.11.1\mingw_64"
    "C:\Qt\6.11.1\mingw_64"
    "D:\Qt\6.11.1\mingw_64"
    "%USERPROFILE%\Qt\6.11.1\mingw_64"
) do (
    if not defined QT_PREFIX if exist "%%~fD\bin\windeployqt.exe" set "QT_PREFIX=%%~fD"
)
if not defined QT_PREFIX (
    echo [error] Qt kit not found. Pass it explicitly:
    echo         src\scripts\build_windows.bat --qt D:\software\Qt\6.11.1\mingw_64
    goto :fail
)

:qt_ok
for %%I in ("%QT_PREFIX%\..\..") do set "QT_ROOT=%%~fI"
echo [qt]    %QT_PREFIX%

rem ---------------------------------------------------------------- MinGW ---
if defined MINGW_BIN if exist "%MINGW_BIN%\g++.exe" goto mingw_ok
set "MINGW_BIN="
if exist "%QT_ROOT%\Tools\mingw1310_64\bin\g++.exe" set "MINGW_BIN=%QT_ROOT%\Tools\mingw1310_64\bin"
if not defined MINGW_BIN for /d %%D in ("%QT_ROOT%\Tools\mingw*") do (
    if not defined MINGW_BIN if exist "%%~fD\bin\g++.exe" set "MINGW_BIN=%%~fD\bin"
)
if not defined MINGW_BIN for /f "delims=" %%P in ('where g++ 2^>nul') do (
    if not defined MINGW_BIN for %%Q in ("%%~dpP.") do set "MINGW_BIN=%%~fQ"
)
if not defined MINGW_BIN (
    echo [error] MinGW not found. Pass it with --mingw ^<dir^>.
    goto :fail
)

:mingw_ok
echo [mingw] %MINGW_BIN%

rem ------------------------------------------------------------ cmake/ninja ---
set "CMAKE=%QT_ROOT%\Tools\CMake_64\bin\cmake.exe"
if not exist "%CMAKE%" set "CMAKE=cmake"
set "NINJA_DIR=%QT_ROOT%\Tools\Ninja"
if not exist "%NINJA_DIR%\ninja.exe" set "NINJA_DIR="

rem Keep the inherited PATH: powershell.exe (used for the zip step) lives in
rem System32\WindowsPowerShell, which is not on a Qt-only PATH.
set "PATH=%MINGW_BIN%;%QT_PREFIX%\bin;%QT_ROOT%\Tools\CMake_64\bin;%PATH%"
if defined NINJA_DIR set "PATH=%PATH%;%NINJA_DIR%"

where ninja.exe >nul 2>&1 || (echo [error] ninja.exe not found & goto :fail)

"%CMAKE%" --version | findstr /C:"version" >nul || (echo [error] cmake not runnable & goto :fail)

rem ---------------------------------------------------------------- clean ---
if "%DO_CLEAN%"=="1" if exist "%BUILD%" (
    echo [clean] removing %BUILD%
    rmdir /s /q "%BUILD%"
    if exist "%BUILD%" (echo [error] could not remove build dir, close any running FuruiFrench.exe & goto :fail)
)

rem ------------------------------------------------------------- configure ---
echo.
echo [cmake] configure (%CFG%)
if not exist "%BUILD%" mkdir "%BUILD%"
"%CMAKE%" -S "%ROOT%" -B "%BUILD%" -G Ninja ^
    -DCMAKE_BUILD_TYPE=%CFG% ^
    -DCMAKE_PREFIX_PATH="%QT_PREFIX%" ^
    -DCMAKE_C_COMPILER="%MINGW_BIN%\gcc.exe" ^
    -DCMAKE_CXX_COMPILER="%MINGW_BIN%\g++.exe" || goto :fail

rem ------------------------------------------------------------------ build ---
echo.
echo [cmake] build
"%CMAKE%" --build "%BUILD%" --parallel || goto :fail

rem ----------------------------------------------------------------- locate ---
set "EXE=%BUILD%\src\FuruiFrench.exe"
if not exist "%EXE%" set "EXE=%BUILD%\FuruiFrench.exe"
if not exist "%EXE%" (
    echo [error] FuruiFrench.exe not found under %BUILD%
    goto :fail
)
echo [exe]   %EXE%

if "%DO_DEPLOY%"=="0" goto done_no_deploy

rem ----------------------------------------------------------------- deploy ---
echo.
echo [deploy] windeployqt -^> %BIN%
if not exist "%BIN%" mkdir "%BIN%"
copy /y "%EXE%" "%BIN%\FuruiFrench.exe" >nul || goto :fail

set "DEPLOY_CFG=--release"
if /I "%CFG%"=="Debug" set "DEPLOY_CFG=--debug"
rem --qmldir is mandatory: without it QtQuick / QtQuick.Controls are not copied
rem and the app shows a blank window on start.
"%QT_PREFIX%\bin\windeployqt.exe" %DEPLOY_CFG% --no-translations ^
    --qmldir "%ROOT%\src\ui\qml" "%BIN%\FuruiFrench.exe" || goto :fail

rem windeployqt sometimes misses optional plugin folders; copy them when absent
rem so speech (texttospeech) and media playback keep working.
if exist "%QT_PREFIX%\plugins\texttospeech" if not exist "%BIN%\texttospeech" (
    xcopy /e /i /y /q "%QT_PREFIX%\plugins\texttospeech" "%BIN%\texttospeech" >nul
)
if exist "%QT_PREFIX%\plugins\multimedia" if not exist "%BIN%\multimedia" (
    xcopy /e /i /y /q "%QT_PREFIX%\plugins\multimedia" "%BIN%\multimedia" >nul
)
if not exist "%BIN%\platforms\qwindows.dll" (
    echo [warn] qwindows.dll missing - the deployed folder will not start
)

rem -------------------------------------------------------------------- zip ---
if "%DO_ZIP%"=="1" (
    set "ZIP=%BIN%\FuruiFrench-windows-x64.zip"
    set "ZIPTMP=%TEMP%\FuruiFrench-windows-x64.zip"
    echo.
    echo [zip]   packaging
    rem Remove the previous package BEFORE archiving: otherwise the old zip sits
    rem inside %BIN% and gets packed into the new one (the package doubles every
    rem run). The new zip is built in %TEMP% so it cannot include itself.
    if exist "!ZIP!" del /f /q "!ZIP!"
    if exist "!ZIPTMP!" del /f /q "!ZIPTMP!"
    powershell -NoProfile -ExecutionPolicy Bypass -Command ^
        "Compress-Archive -Path '%BIN%\*' -DestinationPath '!ZIPTMP!' -CompressionLevel Optimal -Force" || goto :fail
    if not exist "!ZIPTMP!" (echo [error] zip was not created & goto :fail)
    move /y "!ZIPTMP!" "!ZIP!" >nul || goto :fail
)

rem ------------------------------------------------------------------ done ---
echo.
echo ==================================================================
echo  Build OK (%CFG%)
echo  folder : %BIN%\FuruiFrench.exe
if "%DO_ZIP%"=="1" echo  package: %BIN%\FuruiFrench-windows-x64.zip
echo ==================================================================
goto :eof

:done_no_deploy
echo.
echo [done] build only (--no-deploy): %EXE%
goto :eof

:usage
echo.
echo FuruiFrench Windows build
echo   src\scripts\build_windows.bat [--qt DIR] [--mingw DIR] [--debug]
echo                                  [--clean] [--no-deploy] [--no-zip]
echo.
echo Output: bin_windows\ (exe + Qt runtime) and FuruiFrench-windows-x64.zip
exit /b 2

:fail
echo.
echo Windows build FAILED.
exit /b 1
