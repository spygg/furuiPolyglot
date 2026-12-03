@echo off
rem ============================================================================
rem  FuruiFrench - Android APK build (Qt 6 / CMake / Ninja / NDK 27 / arm64-v8a)
rem
rem  Produces, in bin_android\ :
rem    FuruiFrench-android-arm64-v8a-unsigned.apk   (straight from androiddeployqt)
rem    FuruiFrench-android-arm64-v8a.apk            (zipalign + apksigner)
rem
rem  Options:
rem    --qt <dir>    Qt for Android kit (the folder holding bin\qt-cmake.bat)
rem    --sdk <dir>   Android SDK root
rem    --ndk <dir>   Android NDK root (27.x)
rem    --no-sign     keep the APK unsigned (no keystore needed)
rem    --clean       wipe the build directory before configuring
rem
rem  NOTE: this file is intentionally pure ASCII. cmd.exe reads .bat files in
rem  byte chunks; any non-ASCII byte can desynchronise the parser and produce
rem  random "not recognized as an internal command" errors. CRLF only.
rem ============================================================================
setlocal EnableExtensions

for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "BUILD=%ROOT%\build-android"
set "BIN=%ROOT%\bin_android"
set "ABI=arm64-v8a"
set "DO_SIGN=1"
set "DO_CLEAN=0"
set "QT_ANDROID="
rem Do NOT clear ANDROID_SDK_ROOT / ANDROID_NDK_ROOT: inherited values are the
rem first candidates when no --sdk / --ndk is given (CI relies on them too).

:parse_args
if "%~1"=="" goto args_done
if /I "%~1"=="--no-sign" goto opt_nosign
if /I "%~1"=="--clean" goto opt_clean
if /I "%~1"=="--qt" goto opt_qt
if /I "%~1"=="--sdk" goto opt_sdk
if /I "%~1"=="--ndk" goto opt_ndk
if /I "%~1"=="-h" goto usage
if /I "%~1"=="--help" goto usage
echo [error] unknown option: %~1
goto usage

:opt_nosign
set "DO_SIGN=0"
shift
goto parse_args

:opt_clean
set "DO_CLEAN=1"
shift
goto parse_args

:opt_qt
if "%~2"=="" (echo [error] --qt needs a directory & goto :fail)
set "QT_ANDROID=%~2"
shift
shift
goto parse_args

:opt_sdk
if "%~2"=="" (echo [error] --sdk needs a directory & goto :fail)
set "ANDROID_SDK_ROOT=%~2"
shift
shift
goto parse_args

:opt_ndk
if "%~2"=="" (echo [error] --ndk needs a directory & goto :fail)
set "ANDROID_NDK_ROOT=%~2"
shift
shift
goto parse_args

:args_done

rem ---------------------------------------------------------------- Qt kit ---
if defined QT_ANDROID if exist "%QT_ANDROID%\bin\qt-cmake.bat" goto qt_ok
set "QT_ANDROID="
if defined QT_ANDROID_KIT set "QT_ANDROID=%QT_ANDROID_KIT%"
if defined QT_ANDROID if exist "%QT_ANDROID%\bin\qt-cmake.bat" goto qt_ok
set "QT_ANDROID="
for %%V in (6.11.1 6.11.0 6.10.1 6.10.0 6.9.3) do (
    for %%R in ("E:\programes\Qt\Qt" "D:\software\Qt" "C:\Qt" "D:\Qt" "%USERPROFILE%\Qt") do (
        if not defined QT_ANDROID if exist "%%~fR\%%V\android_arm64_v8a\bin\qt-cmake.bat" set "QT_ANDROID=%%~fR\%%V\android_arm64_v8a"
    )
)
if not defined QT_ANDROID (
    echo [error] Qt for Android not found. Pass it explicitly:
    echo         src\scripts\build_android.bat --qt D:\software\Qt\6.11.1\android_arm64_v8a
    goto :fail
)
:qt_ok
for %%I in ("%QT_ANDROID%\..") do set "QT_VER_DIR=%%~fI"
for %%I in ("%QT_VER_DIR%\..") do set "QT_ROOT=%%~fI"
echo [qt]   %QT_ANDROID%

rem ------------------------------------------------------------- host Qt kit ---
rem The host kit provides moc / qmlcachegen. It must be the SAME Qt version as
rem the Android kit, otherwise the generated QML bytecode is rejected at runtime.
if defined QT_HOST if exist "%QT_HOST%\bin\qmlcachegen.exe" goto host_ok
set "QT_HOST="
if exist "%QT_VER_DIR%\mingw_64\bin\qmlcachegen.exe" set "QT_HOST=%QT_VER_DIR%\mingw_64"
if not defined QT_HOST if exist "%QT_VER_DIR%\msvc2019_64\bin\qmlcachegen.exe" set "QT_HOST=%QT_VER_DIR%\msvc2019_64"
if not defined QT_HOST (
    echo [error] Desktop Qt kit ^(host tools^) not found under %QT_VER_DIR%
    goto :fail
)
:host_ok
echo [host] %QT_HOST%

rem ------------------------------------------------------------ Android SDK ---
if defined ANDROID_SDK_ROOT if exist "%ANDROID_SDK_ROOT%\platform-tools\adb.exe" goto sdk_ok
set "ANDROID_SDK_ROOT="
if defined ANDROID_HOME set "ANDROID_SDK_ROOT=%ANDROID_HOME%"
if defined ANDROID_SDK_ROOT if exist "%ANDROID_SDK_ROOT%\platform-tools\adb.exe" goto sdk_ok
set "ANDROID_SDK_ROOT="
for %%D in (
    "D:\software\Android\SDK"
    "C:\Android\SDK"
    "D:\Android\SDK"
    "%LOCALAPPDATA%\Android\Sdk"
) do (
    if not defined ANDROID_SDK_ROOT if exist "%%~fD\platform-tools\adb.exe" set "ANDROID_SDK_ROOT=%%~fD"
)
if not defined ANDROID_SDK_ROOT (
    echo [error] Android SDK not found. Pass it with --sdk ^<dir^>.
    goto :fail
)
:sdk_ok
echo [sdk]  %ANDROID_SDK_ROOT%

rem ------------------------------------------------------------------- NDK ---
if defined ANDROID_NDK_ROOT if exist "%ANDROID_NDK_ROOT%\build\cmake\android.toolchain.cmake" goto ndk_ok
set "ANDROID_NDK_ROOT="
for %%V in (27.2.12479018 27.1.12297006 27.0.12077973) do (
    if not defined ANDROID_NDK_ROOT if exist "%ANDROID_SDK_ROOT%\ndk\%%V\build\cmake\android.toolchain.cmake" set "ANDROID_NDK_ROOT=%ANDROID_SDK_ROOT%\ndk\%%V"
)
if not defined ANDROID_NDK_ROOT for /d %%D in ("%ANDROID_SDK_ROOT%\ndk\27*") do (
    if not defined ANDROID_NDK_ROOT if exist "%%~fD\build\cmake\android.toolchain.cmake" set "ANDROID_NDK_ROOT=%%~fD"
)
if not defined ANDROID_NDK_ROOT (
    echo [error] Android NDK 27.x not found under %ANDROID_SDK_ROOT%\ndk
    goto :fail
)
:ndk_ok
echo [ndk]  %ANDROID_NDK_ROOT%

rem ------------------------------------------------------------------- JDK ---
if defined JAVA_HOME if exist "%JAVA_HOME%\bin\java.exe" goto jdk_ok
set "JAVA_HOME="
for /d %%J in ("D:\software\Android\jdk-17*" "C:\Program Files\Java\jdk-17*" "C:\Program Files\Eclipse Adoptium\jdk-17*" "%ANDROID_SDK_ROOT%\..\jdk-17*") do (
    if not defined JAVA_HOME set "JAVA_HOME=%%~fJ"
)
if not defined JAVA_HOME (
    echo [error] JDK 17+ not found. Set JAVA_HOME or install a JDK 17.
    goto :fail
)
:jdk_ok
echo [jdk]  %JAVA_HOME%

rem ----------------------------------------------------------- OpenSSL libs ---
rem Qt for Android ships without OpenSSL; without libssl_3/libcrypto_3 inside
rem the APK every https request fails at runtime (empty home page, no RSS).
if not defined ANDROID_OPENSSL_DIR if exist "%ANDROID_SDK_ROOT%\android_openssl\ssl_3\%ABI%\libssl_3.so" (
    set "ANDROID_OPENSSL_DIR=%ANDROID_SDK_ROOT%\android_openssl"
)
if defined ANDROID_OPENSSL_DIR echo [ssl]  %ANDROID_OPENSSL_DIR%
if not defined ANDROID_OPENSSL_DIR echo [warn] android_openssl not found - the APK will have no TLS backend

set "PATH=%QT_HOST%\bin;%QT_ROOT%\Tools\CMake_64\bin;%QT_ROOT%\Tools\Ninja;%JAVA_HOME%\bin;%ANDROID_SDK_ROOT%\platform-tools;%PATH%"

rem ------------------------------------------------------------------ clean ---
if "%DO_CLEAN%"=="1" if exist "%BUILD%" (
    echo [clean] removing %BUILD%
    rmdir /s /q "%BUILD%"
)

rem -------------------------------------------------------------- configure ---
echo.
echo [cmake] configure
if not exist "%BUILD%" mkdir "%BUILD%"
rem Do NOT pass -DCMAKE_TOOLCHAIN_FILE: qt-cmake.bat exports its own
rem (qt.toolchain.cmake) which wires the NDK, platform plugins and deploy steps.
call "%QT_ANDROID%\bin\qt-cmake.bat" -S "%ROOT%" -B "%BUILD%" -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_PREFIX_PATH="%QT_ANDROID%" ^
    -DQT_HOST_PATH="%QT_HOST%" ^
    -DANDROID_ABI=%ABI% ^
    -DANDROID_PLATFORM=android-24 ^
    -DANDROID_SDK_ROOT="%ANDROID_SDK_ROOT%" ^
    -DANDROID_NDK_ROOT="%ANDROID_NDK_ROOT%" || goto :fail

rem ------------------------------------------------------------------ build ---
echo.
echo [cmake] building APK
cmake --build "%BUILD%" --target FuruiFrench_make_apk || goto :fail

rem The gradle daemon keeps the build pipe's stdout open, so the console looks
rem hung after the APK already exists. Stop it to release the handle.
if exist "%BUILD%\android-build\gradlew.bat" (
    echo [gradle] stopping daemon
    pushd "%BUILD%\android-build"
    call gradlew.bat --stop >nul 2>&1
    popd
)

rem ------------------------------------------------------------------ locate ---
rem Qt 6.8 puts android-build under %BUILD%\, Qt 6.11 under %BUILD%\src\.
set "UNSIGNED="
if exist "%BUILD%\android-build\build\outputs\apk\release\android-build-release-unsigned.apk" set "UNSIGNED=%BUILD%\android-build\build\outputs\apk\release\android-build-release-unsigned.apk"
if not defined UNSIGNED if exist "%BUILD%\src\android-build\build\outputs\apk\release\android-build-release-unsigned.apk" set "UNSIGNED=%BUILD%\src\android-build\build\outputs\apk\release\android-build-release-unsigned.apk"
if not defined UNSIGNED (
    echo [error] no release APK under %BUILD% ^(looked in android-build and src\android-build^)
    goto :fail
)

if not exist "%BIN%" mkdir "%BIN%"
copy /y "%UNSIGNED%" "%BIN%\FuruiFrench-android-%ABI%-unsigned.apk" >nul || goto :fail
echo [apk]  %BIN%\FuruiFrench-android-%ABI%-unsigned.apk

if "%DO_SIGN%"=="0" goto done_unsigned

rem -------------------------------------------------------------------- sign ---
echo.
echo [sign] zipalign + apksigner
set "BT="
for %%V in (37.0.0 36.0.0 35.0.0 34.0.0 33.0.1 31.0.0 30.0.3) do (
    if not defined BT if exist "%ANDROID_SDK_ROOT%\build-tools\%%V\apksigner.bat" set "BT=%ANDROID_SDK_ROOT%\build-tools\%%V"
)
if not defined BT (
    echo [warn] build-tools with apksigner not found - keeping the APK unsigned
    goto done_unsigned
)

set "KS=%ROOT%\src\platform\android-qt6\furui-french.keystore"
if not exist "%KS%" (
    echo [warn] keystore missing: %KS%
    echo [warn] keeping the APK unsigned ^(pass a keystore or use --no-sign^)
    goto done_unsigned
)

set "ALIGNED=%BUILD%\FuruiFrench-aligned.apk"
set "OUT=%BIN%\FuruiFrench-android-%ABI%.apk"
"%BT%\zipalign.exe" -f -p 4 "%UNSIGNED%" "%ALIGNED%" || goto :fail
call "%BT%\apksigner.bat" sign --ks "%KS%" --ks-key-alias furuifrench ^
    --ks-pass pass:android --key-pass pass:android ^
    --v1-signing-enabled true --v2-signing-enabled true ^
    --out "%OUT%" "%ALIGNED%" || goto :fail
call "%BT%\apksigner.bat" verify "%OUT%" || goto :fail

echo.
echo ================================================================
echo  APK ready (signed): %OUT%
echo  install: adb install -r "%OUT%"
echo ================================================================
goto :eof

:done_unsigned
echo.
echo ================================================================
echo  APK ready (unsigned): %BIN%\FuruiFrench-android-%ABI%-unsigned.apk
echo  sign it later with zipalign + apksigner, or install after signing.
echo ================================================================
goto :eof

:usage
echo.
echo FuruiFrench Android build
echo   src\scripts\build_android.bat [--qt DIR] [--sdk DIR] [--ndk DIR]
echo                                  [--no-sign] [--clean]
echo.
echo Output: bin_android\*-unsigned.apk and *-arm64-v8a.apk (signed)
exit /b 2

:fail
echo.
echo Android build FAILED.
exit /b 1
