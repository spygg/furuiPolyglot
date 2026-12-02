#include "logger.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QDateTime>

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
