#include "logger.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>

#ifdef Q_OS_ANDROID
#include <android/log.h>
#endif

namespace {
// 内存里保留的最近行数：设置页展开时只显示一部分，其余供复制/分享。
constexpr int kMaxRingLines = 800;
// 文件上限 8 MB（手机私有目录，过大会挤占空间）；超限只保留最近 1 MB。
constexpr qint64 kMaxFileBytes = 8LL * 1024 * 1024;
constexpr qint64 kKeepFileBytes = 1LL * 1024 * 1024;

const char *levelOf(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:    return "D";
    case QtInfoMsg:     return "I";
    case QtWarningMsg:  return "W";
    case QtCriticalMsg: return "E";
    case QtFatalMsg:    return "F";
    }
    return "I";
}
} // namespace

Logger::Logger(QObject *parent)
    : QObject(parent)
{
}

void Logger::install()
{
    qInstallMessageHandler(&Logger::handler);
}

Logger *Logger::instance()
{
    static Logger self;
    return &self;
}

void Logger::handler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // 警告及以上永远落盘：即使设置里关掉「写入日志文件」，异常现场也不能丢。
    const bool forceFile = type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg;
    Logger::instance()->append(QString::fromLatin1(levelOf(type)), message, forceFile);

#ifdef Q_OS_ANDROID
    const int prio = type == QtFatalMsg ? ANDROID_LOG_FATAL
                   : type == QtCriticalMsg ? ANDROID_LOG_ERROR
                   : type == QtWarningMsg ? ANDROID_LOG_WARN
                   : type == QtInfoMsg ? ANDROID_LOG_INFO
                                       : ANDROID_LOG_DEBUG;
    __android_log_print(prio, "FuruiFrench", "%s", qPrintable(message));
#else
    fprintf(stderr, "%s\n", qPrintable(message));
#endif

    if (type == QtFatalMsg)
        abort();
    Q_UNUSED(context)
}

void Logger::append(const QString &level, const QString &message, bool forceFile)
{
    QString body = message;
    if (body.size() > 6000)
        body = body.left(6000) + QStringLiteral("…");

    const QString stamp = QDateTime::currentDateTime()
                              .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    const QString line = QStringLiteral("%1 [%2] %3").arg(stamp, level, body);

    QMutexLocker locker(&m_mutex);
    m_lines.append(line);
    while (m_lines.size() > kMaxRingLines)
        m_lines.removeFirst();

    if (!m_fileEnabled && !forceFile)
        return;

    if (m_dir.isEmpty())
        m_dir = directory();
    if (!m_file.isOpen()) {
        m_file.setFileName(m_dir + QStringLiteral("/furui.log"));
        (void)m_file.open(QIODevice::Append | QIODevice::Text);
    }
    if (!m_file.isOpen())
        return;

    QTextStream stream(&m_file);
    stream << line << '\n';
    stream.flush();

    if (m_file.size() > kMaxFileBytes)
        rollOver();

    locker.unlock();
    emit logAppended();
}

void Logger::rollOver()
{
    // 只保留尾部 kKeepFileBytes，并从下一行行首开始，避免半行日志。
    m_file.close();
    QFile in(m_file.fileName());
    if (in.open(QIODevice::ReadOnly)) {
        if (in.size() > kKeepFileBytes) {
            in.seek(in.size() - kKeepFileBytes);
            QByteArray tail = in.readAll();
            const int nl = tail.indexOf('\n');
            if (nl >= 0 && nl + 1 < tail.size())
                tail = tail.mid(nl + 1);
            in.close();
            QFile out(m_file.fileName());
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                out.write(tail);
                out.flush();
            }
        } else {
            in.close();
        }
    }
    (void)m_file.open(QIODevice::Append | QIODevice::Text);
}

QString Logger::recentText(int limit) const
{
    QMutexLocker locker(&m_mutex);
    if (m_lines.isEmpty() || limit <= 0)
        return QString();
    const int n = qMin(limit, int(m_lines.size()));
    return m_lines.mid(m_lines.size() - n).join(QLatin1Char('\n'));
}

QString Logger::directory() const
{
#ifdef Q_OS_ANDROID
    // 安卓上优先写「应用专属外部目录」：/sdcard/Android/data/<包名>/files。
    // 内部目录 /data/data/<包名>/files 只有应用自己可读，release 包又不是
    // debuggable，adb pull / run-as 都拿不到，真机排障等于没有日志。
    // 外部专属目录同样受沙箱保护，但通过 USB 可以直接拉取，也能在文件管理器里
    // 找到并发给开发者。
    QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dir.isEmpty() || !QDir().mkpath(dir)) {
        dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        QDir().mkpath(dir);
    }
    return dir;
#else
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return dir;
#endif
}

QString Logger::filePath() const
{
    return directory() + QStringLiteral("/furui.log");
}

bool Logger::fileEnabled() const
{
    QMutexLocker locker(&m_mutex);
    return m_fileEnabled;
}

void Logger::setFileEnabled(bool on)
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_fileEnabled == on)
            return;
        m_fileEnabled = on;
        if (!on && m_file.isOpen())
            m_file.close();
    }
    // 用一条 info 记录开关切换本身；关闭时它会被 forceFile=false 过滤掉，
    // 所以写成 warning 级别太重，这里只在开启时提示（见下方 qInfo）。
    if (on)
        qInfo().noquote() << QStringLiteral("[log] 日志写入已开启：%1").arg(filePath());
    else
        qInfo().noquote() << QStringLiteral("[log] 调试日志已关闭（警告/错误仍会记录）");
}

void Logger::clear()
{
    {
        QMutexLocker locker(&m_mutex);
        m_lines.clear();
        if (m_file.isOpen()) {
            m_file.close();
            (void)QFile::remove(m_file.fileName());
        }
    }
    emit logAppended();
}
