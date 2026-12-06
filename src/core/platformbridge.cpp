#include "platformbridge.h"

#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QMetaObject>
#include <QScreen>
#include <QTimer>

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
    EventNoisy = 6,
    EventBtAudioOn = 7,
    EventBtAudioOff = 8
};

const char *audioEventName(int event)
{
    switch (event) {
    case EventLoss:         return "loss";
    case EventLossTransient: return "loss-transient";
    case EventDuck:         return "duck";
    case EventUnduck:       return "unduck";
    case EventGain:         return "gain";
    case EventNoisy:        return "noisy(headphones-unplugged)";
    case EventBtAudioOn:    return "bluetooth-audio-on";
    case EventBtAudioOff:   return "bluetooth-audio-off";
    default:                return "unknown";
    }
}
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

void jniInsets(JNIEnv *, jclass, jint leftDp, jint topDp, jint rightDp, jint bottomDp)
{
    PlatformBridge::instance()->handleInsets(int(leftDp), int(topDp),
                                             int(rightDp), int(bottomDp));
}

void jniBookPicked(JNIEnv *env, jclass, jstring path)
{
    if (!path)
        return;
    const char *utf = env->GetStringUTFChars(path, nullptr);
    const QString local = QString::fromUtf8(utf ? utf : "");
    if (utf)
        env->ReleaseStringUTFChars(path, utf);
    PlatformBridge::instance()->handleBookPicked(local);
}

void jniMediaCommand(JNIEnv *, jclass, jint command)
{
    PlatformBridge::instance()->handleMediaCommand(int(command));
}

constexpr const char *kAudioClass = "com/polyglot/AudioFocusHelper";
constexpr const char *kSystemUiClass = "com/polyglot/SystemUi";
constexpr const char *kBookPickerClass = "com/polyglot/BookPicker";
constexpr const char *kPlaybackClass = "com/polyglot/PlaybackService";
constexpr const char *kUpdateClass = "com/polyglot/UpdateService";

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
        { const_cast<char *>("nativeInsets"), const_cast<char *>("(IIII)V"),
          reinterpret_cast<void *>(&jniInsets) }
    };
    if (env.registerNativeMethods(kSystemUiClass, uiMethods, 1))
        qInfo() << "[platform] 已注册安全区回调";
    else
        qWarning() << "[platform] 注册安全区回调失败";
    env.checkAndClearExceptions();

    static const JNINativeMethod pickMethods[] = {
        { const_cast<char *>("nativeBookPicked"), const_cast<char *>("(Ljava/lang/String;)V"),
          reinterpret_cast<void *>(&jniBookPicked) }
    };
    if (env.registerNativeMethods(kBookPickerClass, pickMethods, 1))
        qInfo() << "[platform] 已注册文件选择回调";
    else
        qWarning() << "[platform] 注册文件选择回调失败";
    env.checkAndClearExceptions();

    static const JNINativeMethod playbackMethods[] = {
        { const_cast<char *>("nativePlaybackCommand"), const_cast<char *>("(I)V"),
          reinterpret_cast<void *>(&jniMediaCommand) }
    };
    if (env.registerNativeMethods(kPlaybackClass, playbackMethods, 1))
        qInfo() << "[platform] 已注册播放服务回调";
    else
        qWarning() << "[platform] 注册播放服务回调失败";
    env.checkAndClearExceptions();

    // onCreate 里的首次上报早于这里的注册，会被 UnsatisfiedLinkError 吞掉，
    // 所以注册完主动让 Java 再推一次当前 insets。
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (context.isValid())
        QJniObject::callStaticMethod<void>(kSystemUiClass, "refresh",
                                           "(Landroid/content/Context;)V", context.object());

    // 蓝牙可能早于应用启动就已连接；AudioFocusHelper.init() 在 Activity.onCreate
    // 里跑过，这里把结果同步进 QML 属性，避免漏掉「先连蓝牙再开 App」的场景。
    const bool btOn = QJniObject::callStaticMethod<jboolean>(
                kAudioClass, "isBluetoothAudioOn", "()Z");
    if (btOn != m_btAudioOn) {
        m_btAudioOn = btOn;
        qInfo() << "[audio] 启动时蓝牙音频输出 =" << btOn;
        emit btAudioChanged();
    }
#endif
}

void PlatformBridge::handleAudioEvent(int event)
{
    qInfo().noquote() << QStringLiteral("[audio] 系统事件：%1")
                             .arg(QString::fromLatin1(audioEventName(event)));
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
        case EventBtAudioOn:
            m_btAudioOn = true;
            emit btAudioChanged();
            break;
        case EventBtAudioOff:
            m_btAudioOn = false;
            emit btAudioChanged();
            break;
        default:
            break;
        }
    }, Qt::QueuedConnection);
}

void PlatformBridge::querySurfaceOffset(double &offsetTopDp, double &offsetLeftDp)
{
    offsetTopDp = 0;
    offsetLeftDp = 0;
#ifdef Q_OS_ANDROID
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid())
        return;
    QJniEnvironment env;
    if (!env.isValid())
        return;
    JNIEnv *jni = env.jniEnv();
    jclass actClass = jni->FindClass("android/app/Activity");
    jclass winClass = actClass ? jni->FindClass("android/view/Window") : nullptr;
    jclass viewClass = winClass ? jni->FindClass("android/view/View") : nullptr;
    jmethodID getWindowM = actClass
            ? jni->GetMethodID(actClass, "getWindow", "()Landroid/view/Window;") : nullptr;
    jmethodID getDecorM = winClass
            ? jni->GetMethodID(winClass, "getDecorView", "()Landroid/view/View;") : nullptr;
    jmethodID findViewByIdM = viewClass
            ? jni->GetMethodID(viewClass, "findViewById", "(I)Landroid/view/View;") : nullptr;
    jmethodID locM = viewClass
            ? jni->GetMethodID(viewClass, "getLocationOnScreen", "([I)V") : nullptr;
    if (!getWindowM || !getDecorM || !findViewByIdM || !locM) {
        jni->ExceptionClear();
        return;
    }
    jobject windowObj = jni->CallObjectMethod(activity.object<jobject>(), getWindowM);
    jobject decorObj = windowObj ? jni->CallObjectMethod(windowObj, getDecorM) : nullptr;
    // DecorView 恒在全屏原点（frame 报全屏），被 ROM 下移的是内容层
    // （android.R.id.content，Qt 表面挂在其里）——必须量它，不能用 DecorView。
    jobject contentObj = decorObj
            ? jni->CallObjectMethod(decorObj, findViewByIdM, 0x01020002) : nullptr;
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
        if (windowObj) jni->DeleteLocalRef(windowObj);
        if (decorObj) jni->DeleteLocalRef(decorObj);
        if (contentObj) jni->DeleteLocalRef(contentObj);
        return;
    }
    jintArray loc = jni->NewIntArray(2);
    if (loc) {
        const jint init[2] = { 0, 0 };
        jni->SetIntArrayRegion(loc, 0, 2, init);
        jni->CallVoidMethod(contentObj ? contentObj : decorObj, locM, loc);
        if (!jni->ExceptionCheck()) {
            jint out[2] = { 0, 0 };
            jni->GetIntArrayRegion(loc, 0, 2, out);
            const double dpr = QGuiApplication::primaryScreen()
                    ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
            const double ratio = dpr > 0 ? dpr : 1.0;
            offsetTopDp = out[1] / ratio;
            offsetLeftDp = out[0] / ratio;
        } else {
            jni->ExceptionClear();
        }
        jni->DeleteLocalRef(loc);
    }
    if (windowObj) jni->DeleteLocalRef(windowObj);
    if (decorObj) jni->DeleteLocalRef(decorObj);
    if (contentObj) jni->DeleteLocalRef(contentObj);
#endif
}

void PlatformBridge::refreshInsets()
{
#ifdef Q_OS_ANDROID
    // QML 在窗口就绪 / 尺寸变化时调用：重测表面偏移后重算安全区。
    querySurfaceOffset(m_surfaceOffsetTop, m_surfaceOffsetLeft);
    QMetaObject::invokeMethod(this, [this] {
        const quint64 gen = ++m_insetGen;
        QTimer::singleShot(80, this, [this, gen] {
            if (gen != m_insetGen)
                return;
            applyInsets(gen);
        });
    }, Qt::QueuedConnection);
#endif
}

void PlatformBridge::applyInsets(quint64 gen)
{
    if (gen != m_insetGen)
        return;
    // bottom inset 只反映系统导航条/手势条占用（Java WindowInsets 原样上报）。
    //
    // 不能再用 Android 内容层偏移（m_surfaceOffsetTop/Left，即窗口被系统
    // fit 到状态栏/挖孔之下时 android.R.id.content 的 getLocationOnScreen）
    // 去抬高 bottom / left：那个偏移不是系统导航条占用，并进去会让底部导航
    // 多留一截。它单独作为 surfaceTop 暴露给 QML，由 QML 判断「Qt 表面是不是
    // 已经落在系统栏里面了」，据此决定还要不要自己让位。
    int bottom = m_pendingBottom;
    int left = m_pendingLeft;

    bool changed = false;
    if (m_leftInset != left)         { m_leftInset = left;         changed = true; }
    if (m_topInset != m_pendingTop)  { m_topInset = m_pendingTop;  changed = true; }
    if (m_rightInset != m_pendingRight) { m_rightInset = m_pendingRight; changed = true; }
    if (m_bottomInset != bottom)     { m_bottomInset = bottom;     changed = true; }
    // 表面偏移本身变化（启动竞态 / 旋转 / 输入法）也要通知 QML，否则 padTop
    // 还是按上一轮的偏移算的，边界机型上会多让或少让一截。
    if (m_emittedSurfaceTop != surfaceTop()) {
        m_emittedSurfaceTop = surfaceTop();
        changed = true;
    }
    if (changed) {
        qInfo().noquote() << QStringLiteral("[platform] 安全区 left=%1 top=%2 right=%3 bottom=%4 dp (表面偏移 %5/%6)")
                                 .arg(m_leftInset).arg(m_topInset)
                                 .arg(m_rightInset).arg(m_bottomInset)
                                 .arg(m_surfaceOffsetTop, 0, 'f', 1)
                                 .arg(m_surfaceOffsetLeft, 0, 'f', 1);
        emit insetsChanged();
    }
}

void PlatformBridge::handleInsets(int leftDp, int topDp, int rightDp, int bottomDp)
{
    QMetaObject::invokeMethod(this, [this, leftDp, topDp, rightDp, bottomDp] {
        // 异常值兜底（参考福瑞音乐）：真实系统栏不会吃掉大半屏，旋转过渡期
        // WindowInsets 偶发虚高，整组丢弃比留一条大白边更安全。
        if (leftDp + rightDp > 200 || topDp + bottomDp > 200) {
            qWarning().noquote() << QStringLiteral("[platform] 安全区异常，丢弃 %1/%2/%3/%4")
                                        .arg(leftDp).arg(topDp).arg(rightDp).arg(bottomDp);
            return;
        }
        // 去抖：Qt 窗口 attach / 旋转过渡期，同一帧内会连发两组安全区
        // （top=40→0、left=40→0）。延迟一小段只应用最后一组，避免 QML
        // 先把内容下移再弹回的视觉抖动；序号保证旧值不会覆盖新值。
        m_pendingLeft = leftDp;
        m_pendingTop = topDp;
        m_pendingRight = rightDp;
        m_pendingBottom = bottomDp;
        // 同时重测表面偏移（旋转后 ROM 的下移量可能变化）。
        querySurfaceOffset(m_surfaceOffsetTop, m_surfaceOffsetLeft);
        const quint64 gen = ++m_insetGen;
        QTimer::singleShot(80, this, [this, gen] { applyInsets(gen); });
    }, Qt::QueuedConnection);
}

void PlatformBridge::acquireAudioFocus()
{
#ifdef Q_OS_ANDROID
    qInfo() << "[audio] 申请音频焦点";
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
    qInfo() << "[audio] 释放音频焦点";
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniObject::callStaticMethod<void>(kAudioClass, "release",
                                       "(Landroid/content/Context;)V", context.object());
#endif
}

void PlatformBridge::startBackgroundPlayback(const QString &title, const QString &subtitle)
{
#ifdef Q_OS_ANDROID
    qInfo().noquote() << QStringLiteral("[media] 启动播放前台服务：%1 / %2").arg(title, subtitle);
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    const QJniObject jTitle = QJniObject::fromString(title);
    const QJniObject jSubtitle = QJniObject::fromString(subtitle);
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kPlaybackClass, "start",
                                       "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V",
                                       context.object(), jTitle.object(), jSubtitle.object());
    if (env.checkAndClearExceptions())
        qWarning() << "[media] 启动播放前台服务失败";
#endif
}

void PlatformBridge::updateBackgroundPlayback(bool playing, qint64 positionMs)
{
#ifdef Q_OS_ANDROID
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kPlaybackClass, "update", "(ZJ)V",
                                       jboolean(playing), jlong(positionMs));
    if (env.checkAndClearExceptions())
        qWarning() << "[media] 更新播放服务状态失败";
#endif
}

void PlatformBridge::stopBackgroundPlayback()
{
#ifdef Q_OS_ANDROID
    qInfo() << "[media] 停止播放前台服务";
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kPlaybackClass, "stop",
                                       "(Landroid/content/Context;)V", context.object());
    if (env.checkAndClearExceptions())
        qWarning() << "[media] 停止播放前台服务失败";
#endif
}

void PlatformBridge::beginUpdateKeepAlive(const QString &text, int percent)
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    const QJniObject jText = QJniObject::fromString(text);
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kUpdateClass, "start",
                                       "(Landroid/content/Context;Ljava/lang/String;I)V",
                                       context.object(), jText.object(), jint(percent));
    if (env.checkAndClearExceptions())
        qWarning() << "[update] 启动下载前台服务失败";
#else
    Q_UNUSED(text)
    Q_UNUSED(percent)
#endif
}

void PlatformBridge::updateUpdateKeepAlive(const QString &text, int percent)
{
#ifdef Q_OS_ANDROID
    const QJniObject jText = QJniObject::fromString(text);
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kUpdateClass, "setStatus",
                                       "(Ljava/lang/String;I)V", jText.object(), jint(percent));
    if (env.checkAndClearExceptions())
        qWarning() << "[update] 更新下载通知失败";
#else
    Q_UNUSED(text)
    Q_UNUSED(percent)
#endif
}

void PlatformBridge::endUpdateKeepAlive()
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kUpdateClass, "stop",
                                       "(Landroid/content/Context;)V", context.object());
    if (env.checkAndClearExceptions())
        qWarning() << "[update] 停止下载前台服务失败";
#endif
}

void PlatformBridge::handleMediaCommand(int command)
{
    qInfo() << "[media] 收到系统媒体指令：" << command;
    QMetaObject::invokeMethod(this, [this, command] {
        emit mediaCommand(command);
    }, Qt::QueuedConnection);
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

void PlatformBridge::setLightSystemBars(bool light, unsigned int argb)
{
#ifdef Q_OS_ANDROID
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid())
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kSystemUiClass, "setLightSystemBars",
                                       "(Landroid/content/Context;ZI)V",
                                       activity.object(), jboolean(light),
                                       jint(argb));
    if (env.checkAndClearExceptions())
        qWarning() << "[platform] setLightSystemBars JNI 调用抛出异常";
#else
    Q_UNUSED(light)
    Q_UNUSED(argb)
#endif
}

void PlatformBridge::setKeepScreenOn(bool on)
{
#ifdef Q_OS_ANDROID
    qInfo() << "[app] setKeepScreenOn=" << on;
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kSystemUiClass, "setKeepScreenOn",
                                       "(Landroid/content/Context;Z)V",
                                       context.object(), jboolean(on));
    if (env.checkAndClearExceptions())
        qWarning() << "[platform] setKeepScreenOn JNI 调用抛出异常";
#else
    Q_UNUSED(on)
#endif
}

void PlatformBridge::setVideoFullscreen(bool on)
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kSystemUiClass, "setVideoFullscreen",
                                       "(Landroid/content/Context;Z)V",
                                       context.object(), jboolean(on));
    if (env.checkAndClearExceptions())
        qWarning() << "[platform] setVideoFullscreen JNI 调用抛出异常";
#else
    Q_UNUSED(on)
#endif
}

void PlatformBridge::pickBookFile()
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kBookPickerClass, "pick",
                                       "(Landroid/content/Context;)V",
                                       context.object());
    if (env.checkAndClearExceptions())
        qWarning() << "[platform] pickBookFile JNI 调用抛出异常";
#endif
}

void PlatformBridge::handleBookPicked(const QString &path)
{
    // 回调来自 Android 主线程，排回 Qt 线程再发信号
    QMetaObject::invokeMethod(this, [this, path] {
        emit bookFilePicked(path);
    }, Qt::QueuedConnection);
}
