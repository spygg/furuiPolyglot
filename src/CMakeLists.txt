find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core Gui Network Qml Quick QuickControls2 Multimedia Svg Widgets Concurrent
)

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
)

qt_add_executable(FuruiFrench WIN32
    ${FURUI_SOURCES}
    ${FURUI_HEADERS}
    core/core.qrc
    ui/qml.qrc
)

target_include_directories(FuruiFrench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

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

option(FURUI_CONSOLE "Keep a console window on Windows (useful for diagnostics)" OFF)
set_target_properties(FuruiFrench PROPERTIES
    WIN32_EXECUTABLE ${FURUI_CONSOLE}
    MACOSX_BUNDLE TRUE
)

# ---------------------------------------------------------------- Android ----
if(ANDROID)
    set_target_properties(FuruiFrench PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform/android-qt6"
        QT_ANDROID_PACKAGE_NAME "cn.furui.french"
        QT_ANDROID_VERSION_NAME "1.0.0"
        QT_ANDROID_VERSION_CODE 1
        QT_ANDROID_MIN_SDK_VERSION 24
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_APP_NAME "福瑞法语"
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
