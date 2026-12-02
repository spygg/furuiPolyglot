#include "platformbridge.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMetaObject>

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
    JNIEnv *jni = env.jniEnv();
    if (!jni) {
        qWarning() << "[platform] 无法获取 JNIEnv，音频焦点与安全区将不可用";
        return;
    }

    jclass audioClass = env.findClass(kAudioClass);
    if (audioClass) {
        static const JNINativeMethod methods[] = {
            { const_cast<char *>("nativeAudioEvent"), const_cast<char *>("(I)V"),
              reinterpret_cast<void *>(&jniAudioEvent) }
        };
        if (jni->RegisterNatives(audioClass, methods, 1) != JNI_OK)
            qWarning() << "[platform] 注册音频回调失败";
        jni->DeleteLocalRef(audioClass);
    } else {
        qWarning() << "[platform] 找不到 AudioFocusHelper";
        env.checkAndClearExceptions();
    }

    jclass uiClass = env.findClass(kSystemUiClass);
    if (uiClass) {
        static const JNINativeMethod methods[] = {
            { const_cast<char *>("nativeInsets"), const_cast<char *>("(II)V"),
              reinterpret_cast<void *>(&jniInsets) }
        };
        if (jni->RegisterNatives(uiClass, methods, 1) != JNI_OK)
            qWarning() << "[platform] 注册安全区回调失败";
        jni->DeleteLocalRef(uiClass);
    } else {
        qWarning() << "[platform] 找不到 SystemUi";
        env.checkAndClearExceptions();
    }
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
