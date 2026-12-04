#pragma once

#include <QFile>
#include <QMutex>
#include <QObject>
#include <QStringList>

// Minimal log ring buffer exposed to QML (useful for on-device diagnostics).
//
// 与参考实现（reference/furuimusic Logger）对齐：
//   · 内存环形缓冲始终保留最近若干行，设置页可随时查看；
//   · 「写入日志文件」开关打开时，qDebug/qInfo/qWarning/qCritical/qFatal
//     全部落到 <应用数据目录>/furui.log，单文件上限 8 MB，超限只保留尾部；
//   · 即使开关关闭，警告 / 错误 / 致命错误仍会写入同一文件——用户关掉的
//     只是「啰嗦的调试日志」，真正排障需要的异常现场不会丢。
class Logger : public QObject
{
    Q_OBJECT

public:
    static void install();
    static Logger *instance();

    Q_INVOKABLE QString recentText(int limit = 120) const;
    Q_INVOKABLE QString directory() const;
    Q_INVOKABLE QString filePath() const;
    Q_INVOKABLE bool fileEnabled() const;
    Q_INVOKABLE void setFileEnabled(bool on);
    Q_INVOKABLE void clear();

signals:
    void logAppended();

private:
    explicit Logger(QObject *parent = nullptr);
    static void handler(QtMsgType type, const QMessageLogContext &context, const QString &message);

    void append(const QString &level, const QString &message, bool forceFile);
    void rollOver();

    mutable QMutex m_mutex;
    mutable QStringList m_lines;
    mutable QFile m_file;
    mutable QString m_dir;
    bool m_fileEnabled = true;
};
