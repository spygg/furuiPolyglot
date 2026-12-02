#include "logger.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QDateTime>

#ifdef Q_OS_ANDROID
#include <android/log.h>
#endif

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
    const char *level = "DBG";
    switch (type) {
    case QtWarningMsg: level = "WRN"; break;
    case QtCriticalMsg: level = "ERR"; break;
    case QtFatalMsg: level = "FTL"; break;
    case QtInfoMsg: level = "INF"; break;
    default: break;
    }
    const QString line = QStringLiteral("[%1] [%2] %3")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss.zzz")),
                                  QString::fromLatin1(level), message);

    Logger *self = Logger::instance();
    {
        QMutexLocker locker(&self->m_mutex);
        self->m_lines.append(line);
        if (self->m_lines.size() > 500)
            self->m_lines.removeFirst();

        // 常驻文件句柄 + 缓冲写入：之前每条日志都 open/append/close，
        // 首页几十张图片会带来上百次开关文件。调试日志不落盘，只留在内存。
        if (self->m_dir.isEmpty())
            self->m_dir = self->directory();
        if (!self->m_file.isOpen()) {
            self->m_file.setFileName(self->m_dir + QStringLiteral("/furui.log"));
            (void)self->m_file.open(QIODevice::Append | QIODevice::Text);
        }
        if (self->m_file.isOpen() && type != QtDebugMsg) {
            QTextStream stream(&self->m_file);
            stream << line << '\n';
            stream.flush();

            constexpr qint64 kMaxLogBytes = 1024 * 1024;
            if (self->m_file.size() > kMaxLogBytes) {
                const QString path = self->m_file.fileName();
                self->m_file.close();
                const QString rotated = path + QStringLiteral(".1");
                QFile::remove(rotated);
                QFile::rename(path, rotated);
                (void)self->m_file.open(QIODevice::Append | QIODevice::Text);
            }
        }
    }
    emit self->logAppended();

    fprintf(stderr, "%s\n", qPrintable(line));
#ifdef Q_OS_ANDROID
    // 应用内日志对排障不可达（release 包 run-as 不可用），镜像一份到 logcat
    const int prio = type == QtFatalMsg ? ANDROID_LOG_FATAL
                   : type == QtCriticalMsg ? ANDROID_LOG_ERROR
                   : type == QtWarningMsg ? ANDROID_LOG_WARN
                   : type == QtInfoMsg ? ANDROID_LOG_INFO
                                       : ANDROID_LOG_DEBUG;
    __android_log_print(prio, "FuruiFrench", "%s", qPrintable(message));
#endif
    if (type == QtFatalMsg)
        abort();
    Q_UNUSED(context)
}

QString Logger::recentText(int limit) const
{
    QMutexLocker locker(&m_mutex);
    limit = qBound(1, limit, m_lines.size());
    return m_lines.mid(m_lines.size() - limit).join(QStringLiteral("\n"));
}

QString Logger::directory() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return dir;
}

void Logger::clear()
{
    {
        QMutexLocker locker(&m_mutex);
        m_lines.clear();
    }
    emit logAppended();
}
