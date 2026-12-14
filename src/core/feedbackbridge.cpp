#include "feedbackbridge.h"

#include "logger.h"
#include "version.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>
#include <QUrlQuery>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

namespace {
const char *kRecipient = "justrock@outlook.com";
const char *kLogFileName = "feedback-log.txt";
#ifdef Q_OS_ANDROID
constexpr const char *kHelperClass = "com/polyglot/FeedbackHelper";

// JNI: FeedbackHelper.nativePhotosPicked(String[] paths)
void JNICALL jniPhotosPicked(JNIEnv *env, jclass, jobjectArray arr)
{
    Q_UNUSED(env)
    Q_UNUSED(arr)
    QStringList paths;
    const jsize n = env->GetArrayLength(arr);
    for (jsize i = 0; i < n; ++i) {
        jstring s = static_cast<jstring>(env->GetObjectArrayElement(arr, i));
        if (s) {
            paths << QJniObject(s).toString();
            env->DeleteLocalRef(s);
        }
    }
    FeedbackBridge::instance()->handlePhotosPicked(paths);
}
#endif
} // namespace

FeedbackBridge::FeedbackBridge(QObject *parent)
    : QObject(parent)
{
}

FeedbackBridge *FeedbackBridge::instance()
{
    static FeedbackBridge self;
    return &self;
}

void FeedbackBridge::install()
{
    if (m_installed)
        return;
    m_installed = true;
#ifdef Q_OS_ANDROID
    QJniEnvironment env;
    if (!env.isValid())
        return;
    static const JNINativeMethod pickMethods[] = {
        { const_cast<char *>("nativePhotosPicked"), const_cast<char *>("([Ljava/lang/String;)V"),
          reinterpret_cast<void *>(&jniPhotosPicked) }
    };
    if (env.registerNativeMethods(kHelperClass, pickMethods, 1))
        qInfo() << "[feedback] 已注册照片选择回调";
    else
        qWarning() << "[feedback] 注册照片选择回调失败";
    env.checkAndClearExceptions();
#endif
}

void FeedbackBridge::pickPhotos()
{
    const int remain = kMaxPhotos - m_photos.size();
    if (remain <= 0) {
        emit sendFinished(false, QStringLiteral("最多附带 %1 张照片").arg(kMaxPhotos));
        return;
    }
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(kHelperClass, "pick",
                                       "(Landroid/content/Context;I)V",
                                       context.object(), jint(remain));
    if (env.checkAndClearExceptions())
        qWarning() << "[feedback] pick JNI 调用抛出异常";
#else
    const QStringList files = QFileDialog::getOpenFileNames(
        nullptr, QStringLiteral("选择反馈照片"),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.webp *.bmp);;所有文件 (*)"));
    if (!files.isEmpty())
        handlePhotosPicked(files);
#endif
}

void FeedbackBridge::handlePhotosPicked(const QStringList &paths)
{
    int added = 0;
    for (const QString &p : paths) {
        if (m_photos.size() >= kMaxPhotos)
            break;
        if (p.isEmpty() || m_photos.contains(p))
            continue;
        m_photos << p;
        ++added;
    }
    if (added > 0)
        emit photosChanged();
}

void FeedbackBridge::removePhoto(int index)
{
    if (index < 0 || index >= m_photos.size())
        return;
    m_photos.removeAt(index);
    emit photosChanged();
}

void FeedbackBridge::clearPhotos()
{
    if (m_photos.isEmpty())
        return;
    m_photos.clear();
    emit photosChanged();
}

QString FeedbackBridge::logText() const
{
    // 内存环形缓冲最近 400 行，足够覆盖一次 bug 的现场；不需要文件开关。
    return Logger::instance()->recentText(400);
}

QString FeedbackBridge::subject() const
{
    return QStringLiteral("福瑞外语 v%1 反馈").arg(QStringLiteral(FURUI_FRENCH_VERSION));
}

QString FeedbackBridge::buildBody(const QString &userBody, bool includeLog) const
{
    QString body = userBody.trimmed();
    body += QStringLiteral("\n\n———— 应用信息 ————\n");
    body += QStringLiteral("版本：福瑞外语 v%1\n").arg(QStringLiteral(FURUI_FRENCH_VERSION));
#ifdef Q_OS_ANDROID
    body += QStringLiteral("平台：Android\n");
#else
#ifdef Q_OS_WIN
    body += QStringLiteral("平台：Windows\n");
#elif defined(Q_OS_MACOS)
    body += QStringLiteral("平台：macOS\n");
#else
    body += QStringLiteral("平台：Linux\n");
#endif
#endif
    body += QStringLiteral("时间：%1\n").arg(QDateTime::currentDateTime().toString(Qt::ISODate));
    if (includeLog) {
        const QString log = logText();
        if (!log.isEmpty()) {
            body += QStringLiteral("\n———— 最近日志 ————\n");
            body += log;
        }
    }
    return body;
}

void FeedbackBridge::send(const QString &body, bool includeLog)
{
    const QString full = buildBody(body, includeLog);
#ifdef Q_OS_ANDROID
    sendAndroid(full, includeLog);
#else
    sendDesktop(full, includeLog);
#endif
}

void FeedbackBridge::sendDesktop(const QString &body, bool includeLog)
{
    QUrl url(QStringLiteral("mailto:"));
    url.setScheme(QStringLiteral("mailto"));
    url.setPath(kRecipient);

    QUrlQuery q;
    q.addQueryItem(QStringLiteral("subject"), subject());
    q.addQueryItem(QStringLiteral("body"), body);
    // Outlook 桌面/网页版认 attach=，其它客户端当未知参数忽略；正文里已经有日志。
    for (const QString &p : m_photos)
        q.addQueryItem(QStringLiteral("attach"), p);
    if (includeLog) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
                            + QStringLiteral("/furui-feedback");
        QDir().mkpath(dir);
        const QString logFile = dir + QStringLiteral("/") + QLatin1String(kLogFileName);
        QFile f(logFile);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            QTextStream(&f) << logText();
            f.close();
            q.addQueryItem(QStringLiteral("attach"), logFile);
        }
    }
    url.setQuery(q);

    const bool ok = QDesktopServices::openUrl(url);
    if (ok)
        emit sendFinished(true, QStringLiteral("已打开邮件客户端，请确认后发送"));
    else
        emit sendFinished(false, QStringLiteral("没能打开邮件客户端，请检查是否设置了默认邮箱"));
}

void FeedbackBridge::sendAndroid(const QString &body, bool includeLog)
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid()) {
        emit sendFinished(false, QStringLiteral("无法获取应用环境"));
        return;
    }

    QStringList attachments = m_photos;
    if (includeLog) {
        // 写到 filesDir/feedback/，file_paths.xml 已放开 files-path 根。
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                            + QStringLiteral("/feedback");
        QDir().mkpath(dir);
        const QString logFile = dir + QStringLiteral("/") + QLatin1String(kLogFileName);
        QFile f(logFile);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            QTextStream(&f) << logText();
            f.close();
            attachments << logFile;
        }
    }

    QJniEnvironment env;
    const QJniObject jRecipient = QJniObject::fromString(QString::fromUtf8(kRecipient));
    const QJniObject jSubject = QJniObject::fromString(subject());
    const QJniObject jBody = QJniObject::fromString(body);

    const jsize n = jsize(attachments.size());
    const jobjectArray arr = env->NewObjectArray(n, env->FindClass("java/lang/String"), nullptr);
    for (jsize i = 0; i < n; ++i) {
        const QJniObject s = QJniObject::fromString(attachments.at(int(i)));
        env->SetObjectArrayElement(arr, i, s.object());
    }

    const bool ok = QJniObject::callStaticMethod<jboolean>(
        kHelperClass, "send",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;)Z",
        context.object(), jRecipient.object(), jSubject.object(), jBody.object(), arr);
    env->DeleteLocalRef(arr);
    if (env.checkAndClearExceptions())
        qWarning() << "[feedback] send JNI 调用抛出异常";

    if (ok)
        emit sendFinished(true, QStringLiteral("已打开邮件应用，请确认后发送"));
    else
        emit sendFinished(false, QStringLiteral("没有可用的邮件应用，请先安装一个"));
#else
    Q_UNUSED(body)
    Q_UNUSED(includeLog)
#endif
}
