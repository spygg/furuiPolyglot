#pragma once

#include <QFile>
#include <QMutex>
#include <QObject>
#include <QStringList>

// Minimal log ring buffer exposed to QML (useful for on-device diagnostics).
class Logger : public QObject
{
    Q_OBJECT

public:
    static void install();
    static Logger *instance();

    Q_INVOKABLE QString recentText(int limit = 120) const;
    Q_INVOKABLE QString directory() const;
    Q_INVOKABLE void clear();

signals:
    void logAppended();

private:
    explicit Logger(QObject *parent = nullptr);
    static void handler(QtMsgType type, const QMessageLogContext &context, const QString &message);

    mutable QMutex m_mutex;
    mutable QStringList m_lines;
    mutable QFile m_file;
    mutable QString m_dir;
};
