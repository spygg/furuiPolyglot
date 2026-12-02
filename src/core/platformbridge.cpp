#include "platformbridge.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMetaObject>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <QQuickWindow>
#endif

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include <jni.h>
#include <QtCore/qcoreapplication_platform.h>
#endif

namespace {
// 与 AudioFocusHelper.java 的事件码保持一致
enum AudioEvent {
    EventLoss = 1,
    EventLossTransient = 2,
    EventDuck = 3,
    EventUnduck = 4,
    EventGain = 5,
    EventNoisy = 6
};
} // namespace

PlatformBridge::PlatformBridge(QObject *parent)
    : QObject(parent)
{
}

PlatformBridge *PlatformBridge::instance()
{
    static PlatformBridge self;
    return &self;
}

bool PlatformBridge::isAndroid() const
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}

#ifdef Q_OS_ANDROID
namespace {

void jniAudioEvent(JNIEnv *, jclass, jint event)
{
    // 回调来自 Android 主线程；handleAudioEvent 内部会再排到 Qt 主线程。
    PlatformBridge::instance()->handleAudioEvent(int(event));
}

void jniInsets(JNIEnv *, jclass, jint topDp, jint bottomDp)
{
    PlatformBridge::instance()->handleInsets(int(topDp), int(bottomDp));
}

constexpr const char *kAudioClass = "cn/furui/french/AudioFocusHelper";
constexpr const char *kSystemUiClass = "cn/furui/french/SystemUi";

} // namespace
#endif

void PlatformBridge::install()
{
    if (m_installed)
        return;
    m_installed = true;

#ifdef Q_OS_ANDROID
    QJniEnvironment env;
    if (!env.isValid()) {
        qWarning() << "[platform] 无法获取 JNIEnv，音频焦点与安全区将不可用";
        return;
    }

    // 不要用 findClass() + DeleteLocalRef()：Qt 6 的类查找结果会进全局缓存，
    // 拿到的是 **global reference**，按 local reference 删除会立刻 abort
    // （"Attempt to delete global reference as local JNI reference"），
    // 表现就是真机上一启动就闪退。registerNativeMethods() 自己管引用生命周期。
    static const JNINativeMethod audioMethods[] = {
        { const_cast<char *>("nativeAudioEvent"), const_cast<char *>("(I)V"),
          reinterpret_cast<void *>(&jniAudioEvent) }
    };
    if (env.registerNativeMethods(kAudioClass, audioMethods, 1))
        qInfo() << "[platform] 已注册音频焦点回调";
    else
        qWarning() << "[platform] 注册音频回调失败";
    env.checkAndClearExceptions();

    static const JNINativeMethod uiMethods[] = {
        { const_cast<char *>("nativeInsets"), const_cast<char *>("(II)V"),
          reinterpret_cast<void *>(&jniInsets) }
    };
    if (env.registerNativeMethods(kSystemUiClass, uiMethods, 1))
        qInfo() << "[platform] 已注册安全区回调";
    else
        qWarning() << "[platform] 注册安全区回调失败";
    env.checkAndClearExceptions();

    // onCreate 里的首次上报早于这里的注册，会被 UnsatisfiedLinkError 吞掉，
    // 所以注册完主动让 Java 再推一次当前 insets。
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (context.isValid())
        QJniObject::callStaticMethod<void>(kSystemUiClass, "refresh",
                                           "(Landroid/content/Context;)V", context.object());
#endif
}

void PlatformBridge::handleAudioEvent(int event)
{
    QMetaObject::invokeMethod(this, [this, event] {
        switch (event) {
        case EventLoss:
        case EventNoisy:
            m_ducked = false;
            emit duckedChanged();
            emit interruption(false);
            break;
        case EventLossTransient:
            emit interruption(true);
            break;
        case EventDuck:
            if (!m_ducked) {
                m_ducked = true;
                emit duckedChanged();
            }
            break;
        case EventUnduck:
            if (m_ducked) {
                m_ducked = false;
                emit duckedChanged();
            }
            break;
        case EventGain:
            if (m_ducked) {
                m_ducked = false;
                emit duckedChanged();
            }
            emit resumeRequested();
            break;
        default:
            break;
        }
    }, Qt::QueuedConnection);
}

void PlatformBridge::handleInsets(int topDp, int bottomDp)
{
    QMetaObject::invokeMethod(this, [this, topDp, bottomDp] {
        bool changed = false;
        if (m_topInset != topDp) {
            m_topInset = topDp;
            changed = true;
        }
        if (m_bottomInset != bottomDp) {
            m_bottomInset = bottomDp;
            changed = true;
        }
        if (changed) {
            qInfo().noquote() << QStringLiteral("[platform] 安全区 top=%1dp bottom=%2dp")
                                     .arg(m_topInset).arg(m_bottomInset);
            emit insetsChanged();
        }
    }, Qt::QueuedConnection);
}

void PlatformBridge::acquireAudioFocus()
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniObject::callStaticMethod<void>(kAudioClass, "acquire",
                                       "(Landroid/content/Context;)V", context.object());
#endif
}

void PlatformBridge::releaseAudioFocus()
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniObject::callStaticMethod<void>(kAudioClass, "release",
                                       "(Landroid/content/Context;)V", context.object());
#endif
}

void PlatformBridge::applyWindowEffects(QObject *window, bool dark)
{
#ifdef Q_OS_WIN
    auto *quickWindow = qobject_cast<QQuickWindow *>(window);
    if (!quickWindow)
        return;
    HWND hwnd = reinterpret_cast<HWND>(quickWindow->winId());
    if (!hwnd)
        return;

    const BOOL darkMode = dark ? TRUE : FALSE;
    // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE, 33 = WINDOW_CORNER_PREFERENCE,
    // 34 = BORDER_COLOR（Win11 SDK 常量；这里直接写数值兼容旧 SDK）。
    DwmSetWindowAttribute(hwnd, 20, &darkMode, sizeof(darkMode));
    const int corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
    // 边框色与 QML 层 Theme.frameLine 的 1px 描边保持一致（Win11 系统边框 +
    // 应用内描边叠加，浅色主题下窗口轮廓才清晰）。
    const COLORREF border = dark ? RGB(0x4A, 0x51, 0x5C) : RGB(0xB7, 0xBD, 0xC7);
    DwmSetWindowAttribute(hwnd, 34, &border, sizeof(border));
#else
    Q_UNUSED(window)
    Q_UNUSED(dark)
#endif
}

void PlatformBridge::setLightSystemBars(bool light)
{
#ifdef Q_OS_ANDROID
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid())
        return;
    QJniObject::callStaticMethod<void>(kSystemUiClass, "setLightSystemBars",
                                       "(Landroid/content/Context;Z)V",
                                       activity.object(), jboolean(light));
#else
    Q_UNUSED(light)
#endif
}
