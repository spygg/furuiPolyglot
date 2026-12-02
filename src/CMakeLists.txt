find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core Gui Network Qml Quick QuickControls2 Multimedia Svg Widgets Concurrent
)

# 语音合成（单词/句子朗读）走系统 TTS：Windows SAPI、Android 系统 TTS。
# 桌面 CI 的镜像套件可能没装 qtspeech，缺了就自动关闭该功能，不阻断构建。
find_package(Qt6 6.5 QUIET COMPONENTS TextToSpeech)
if(TARGET Qt6::TextToSpeech)
    set(FURUI_HAVE_TTS ON)
    message(STATUS "TextToSpeech: enabled")
else()
    set(FURUI_HAVE_TTS OFF)
    message(WARNING "TextToSpeech 不可用，朗读按钮将静音（安装 Qt qtspeech 组件后可启用）")
endif()

set(FURUI_SOURCES
    main.cpp
    core/theme.cpp
    core/appsettings.cpp
    core/httpclient.cpp
    core/imageprovider.cpp
    core/variantlistmodel.cpp
    core/translator.cpp
    core/contentclient.cpp
    core/traycontroller.cpp
    core/logger.cpp
    core/updatechecker.cpp
    core/platformbridge.cpp
    core/speech.cpp
)

set(FURUI_HEADERS
    core/theme.h
    core/appsettings.h
    core/httpclient.h
    core/imageprovider.h
    core/variantlistmodel.h
    core/translator.h
    core/contentclient.h
    core/traycontroller.h
    core/logger.h
    core/updatechecker.h
    core/version.h
    core/platformbridge.h
    core/speech.h
)

qt_add_executable(FuruiFrench WIN32
    ${FURUI_SOURCES}
    ${FURUI_HEADERS}
    core/core.qrc
    ui/qml.qrc
)

target_include_directories(FuruiFrench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

if(FURUI_HAVE_TTS)
    target_compile_definitions(FuruiFrench PRIVATE FURUI_HAVE_TTS=1)
endif()

target_link_libraries(FuruiFrench PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Multimedia
    Qt6::Svg
    Qt6::Widgets
    Qt6::Concurrent
)

if(FURUI_HAVE_TTS)
    target_link_libraries(FuruiFrench PRIVATE Qt6::TextToSpeech)
endif()

option(FURUI_CONSOLE "Keep a console window on Windows (useful for diagnostics)" OFF)
set_target_properties(FuruiFrench PROPERTIES
    WIN32_EXECUTABLE ${FURUI_CONSOLE}
    MACOSX_BUNDLE TRUE
)

# ---------------------------------------------------------------- Android ----
if(ANDROID)
    # 版本号全部来自根 project() 的 VERSION（其值由 src/core/version.h 解析而来）：
    # 发版只改 version.h 一处，APK 的 versionName / versionCode 自动跟随，避免
    # 「tag 改了、versionCode 没改」导致用户下载后无法覆盖安装。
    string(REPLACE "." ";" _furui_ver "${PROJECT_VERSION}")
    list(GET _furui_ver 0 _furui_ver_major)
    list(GET _furui_ver 1 _furui_ver_minor)
    list(GET _furui_ver 2 _furui_ver_patch)
    math(EXPR FURUI_ANDROID_VERSION_CODE
         "${_furui_ver_major} * 10000 + ${_furui_ver_minor} * 100 + ${_furui_ver_patch}")
    message(STATUS "Android version: ${PROJECT_VERSION} (code ${FURUI_ANDROID_VERSION_CODE})")

    set_target_properties(FuruiFrench PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform/android-qt6"
        QT_ANDROID_PACKAGE_NAME "cn.furui.french"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE ${FURUI_ANDROID_VERSION_CODE}
        QT_ANDROID_MIN_SDK_VERSION 24
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_APP_NAME "福瑞外语"
    )

    # Qt 的 libplugins_tls_qopensslbackend 只是壳，真正的 libssl_3.so / libcrypto_3.so
    # 必须打进 APK（文件名必须带 _3 后缀，Qt 用 ANDROID_OPENSSL_SUFFIX 找它们），
    # 否则 QSslSocket / https 请求在 Android 上全部失败。
    # 本机默认在 SDK 目录下放 android_openssl；CI 克隆到 runner temp，用
    # ANDROID_OPENSSL_DIR 指过去（KDAB/android_openssl 仓库 ssl_3/<abi>/）。
    set(_openssl_dir "$ENV{ANDROID_OPENSSL_DIR}/ssl_3/${ANDROID_ABI}")
    if(NOT EXISTS "${_openssl_dir}/libssl_3.so")
        set(_openssl_dir "${ANDROID_SDK_ROOT}/android_openssl/ssl_3/${ANDROID_ABI}")
    endif()
    if(EXISTS "${_openssl_dir}/libssl_3.so")
        set_property(TARGET FuruiFrench APPEND PROPERTY QT_ANDROID_EXTRA_LIBS
            "${_openssl_dir}/libssl_3.so"
            "${_openssl_dir}/libcrypto_3.so"
        )
        message(STATUS "Android OpenSSL: ${_openssl_dir}")
    else()
        message(WARNING "未找到 ${_openssl_dir}/libssl_3.so，APK 将没有 TLS 后端，https 全部失败。")
    endif()
endif()

# Windows runtime deployment is done with windeployqt (see .github/workflows),
# so the build itself never depends on a particular Qt installation layout.
