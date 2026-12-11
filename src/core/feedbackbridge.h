#pragma once

#include <QObject>
#include <QStringList>

// 意见反馈桥：正文 + 可选照片 + 可选最近日志，通过系统邮件客户端发出。
//
// 通道：
//   · Android —— JNI 调 FeedbackHelper：ACTION_GET_CONTENT 选多图复制到私有
//     目录，ACTION_SEND_MULTIPLE 把照片与日志经 FileProvider 授权后作为附件，
//     EXTRA_EMAIL 预填收件人。这样用户在本机装了任意邮件 App 都能发。
//   · 桌面 —— QFileDialog 选图，mailto: 打开默认邮件客户端。mailto 没有标准
//     附件协议，附带 Outlook 支持的 attach= 参数（其它客户端会忽略），同时
//     日志正文始终拼进 body，保证任何客户端都至少带得上排障信息。
//
// 日志取自 Logger 的内存环形缓冲，不需要用户先打开「写入日志文件」开关。
class FeedbackBridge : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QStringList photos READ photos NOTIFY photosChanged)
    Q_PROPERTY(int maxPhotos READ maxPhotos CONSTANT)

public:
    explicit FeedbackBridge(QObject *parent = nullptr);
    static FeedbackBridge *instance();

    enum { kMaxPhotos = 5 };
    int maxPhotos() const { return kMaxPhotos; }

    const QStringList &photos() const { return m_photos; }

    // Called from main() once the QML engine is up; registers JNI natives.
    void install();

    Q_INVOKABLE void pickPhotos();
    Q_INVOKABLE void removePhoto(int index);
    Q_INVOKABLE void clearPhotos();

    // includeLog=true 时把最近日志附在邮件里（正文 + Android 端附件文件）。
    Q_INVOKABLE void send(const QString &body, bool includeLog);

    // Internal: called from JNI callbacks (Android UI thread).
    void handlePhotosPicked(const QStringList &paths);

signals:
    void photosChanged();
    // ok=false 时 message 是可直接展示给用户的中文原因。
    void sendFinished(bool ok, const QString &message);

private:
    QString logText() const;
    QString buildBody(const QString &userBody, bool includeLog) const;
    QString subject() const;
    void sendDesktop(const QString &body, bool includeLog);
    void sendAndroid(const QString &body, bool includeLog);

    QStringList m_photos;
    bool m_installed = false;
};
