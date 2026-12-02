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
    self->m_lines.append(line);
    if (self->m_lines.size() > 500)
        self->m_lines.removeFirst();
    emit self->logAppended();

    const QString path = self->directory() + QStringLiteral("/furui.log");
    QFile file(path);
    if (file.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream stream(&file);
        stream << line << Qt::endl;
    }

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
    m_lines.clear();
    emit logAppended();
}
