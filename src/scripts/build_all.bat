@echo off
rem ============================================================================
rem  FuruiFrench - build every artifact this machine can produce.
rem
rem  Windows host:  bin_windows\ (desktop) + bin_android\ (APK)
rem
rem  Options:
rem    --clean      clean both build directories first
rem    --no-sign    skip APK signing
rem    --windows    desktop only
rem    --android    Android only
rem
rem  Pure ASCII + CRLF on purpose (see build_windows.bat header).
rem ============================================================================
setlocal EnableExtensions

set "ARGS="
set "DO_WIN=1"
set "DO_AND=1"

:parse
if "%~1"=="" goto run
if /I "%~1"=="--clean" goto opt_clean
if /I "%~1"=="--no-sign" goto opt_nosign
if /I "%~1"=="--windows" goto opt_windows
if /I "%~1"=="--android" goto opt_android
echo [error] unknown option: %~1
echo   usage: build_all.bat [--clean] [--no-sign] [--windows] [--android]
exit /b 2

:opt_clean
set "ARGS=%ARGS% --clean"
shift
goto parse

:opt_nosign
set "ARGS=%ARGS% --no-sign"
shift
goto parse

:opt_windows
set "DO_AND=0"
shift
goto parse

:opt_android
set "DO_WIN=0"
shift
goto parse

:run
echo ==================================================================
echo  FuruiFrench full build
echo ==================================================================

if "%DO_WIN%"=="1" (
    echo.
    echo ---- Windows desktop --------------------------------------------
    call "%~dp0build_windows.bat" %ARGS%
    if errorlevel 1 goto fail
)

if "%DO_AND%"=="1" (
    echo.
    echo ---- Android ----------------------------------------------------
    call "%~dp0build_android.bat" %ARGS%
    if errorlevel 1 goto fail
)

echo.
echo ==================================================================
echo  All builds finished
if "%DO_WIN%"=="1" echo   desktop: bin_windows\
if "%DO_AND%"=="1" echo   android: bin_android\
echo ==================================================================
goto :eof

:fail
echo.
echo Full build FAILED.
exit /b 1
