#pragma once

// 福瑞外语 - 在线检测更新（机制照搬福瑞哔哩的 version.json 方案）
//
// 流程：
//   1) 先问 GitHub API /releases/latest 拿最新 tag（不走 CDN，不会读到旧缓存）；
//      API 不可达（限流/被墙）时才退回 main 分支；
//   2) 按该 ref 并行拉多镜像的 version.json，取其中最大的版本号——
//      jsDelivr 各节点对 main 的缓存进度不一致，只认「第一个返回的」会被旧缓存带偏；
//   3) 与本地版本做点分比较（不能做字符串不等判断：镜像里清单比本机旧时会误报新版本）；
//   4) 有更新时下载当前平台产物：先 Range 探测各线路挑最快的，失败顺着队列回退；
//   5) 下载完成后进第二段：算 SHA-256 与 GitHub 官方 release 资产的 digest 比对，
//      通过才置 ready 并自动拉起安装（Android 系统安装器 / 桌面打开所在目录）；
//      校验失败一律删包重新下载，绝不把可能被中间人替换的包交给系统安装器；
//   6) 车机常禁应用内安装：copyToDownloads() 把包复制到公共「下载」目录（Android
//      MediaStore，Android 10+ 无需存储权限），供系统文件管理器手动安装。
//
// 清单的唯一定义在仓库 src/version.json，下载地址支持 {version} 占位符。
//
// 与福瑞哔哩的传输层差异：所有请求走本工程的 HttpClient（DNS 解析后直连 IPv4
// 地址）。本机网络存在「DNS 返回 IPv6 且被静默丢包」的黑洞，QNetworkAccessManager
// 会按地址顺序干等 TCP 超时，导致检查更新必挂；HttpClient 的 IPv4 直连对
// GitHub API / raw / jsDelivr / gh 反代全部可用。下载因此改为 Range 分块：
// 每块 1 MiB 一条 HttpClient 请求，总量从 Content-Range / Content-Length 解析。
#include "httpclient.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <memory>

class QSaveFile;

class UpdateChecker : public QObject
{
    Q_OBJECT
    // 本地版本（唯一来源是 core/version.h 的 FURUI_FRENCH_VERSION）
    Q_PROPERTY(QString localVersion READ localVersion CONSTANT)
    // 当前平台的展示名，用于状态文案与文件名
    Q_PROPERTY(QString platformName READ platformName CONSTANT)
    // 远端最新版本（检查成功后有效）
    Q_PROPERTY(QString remoteVersion READ remoteVersion NOTIFY stateChanged)
    // 最新版本的更新说明
    Q_PROPERTY(QString changelog READ changelog NOTIFY stateChanged)
    // 历史版本 [{version, desc}, ...]
    Q_PROPERTY(QVariantList history READ history NOTIFY stateChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY stateChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY stateChanged)
    // 第二段（校验）进行中：下载已落盘、正在算 SHA-256
    Q_PROPERTY(bool verifying READ verifying NOTIFY stateChanged)
    // 两段式进度的阶段名（界面据此决定显示哪一段、按钮写什么）：
    //   idle / checking / probing / downloading / verifying / ready / failed
    Q_PROPERTY(QString stage READ stage NOTIFY stateChanged)
    // 远端版本是否真的比本地新（界面据此决定「下载更新」是否可用）
    Q_PROPERTY(bool hasUpdate READ hasUpdate NOTIFY stateChanged)
    // 下载进度 0..100；总大小未知时为 -1
    Q_PROPERTY(int progress READ progress NOTIFY stateChanged)
    // 校验进度 0..100；未开始或总量未知时为 -1
    Q_PROPERTY(int verifyProgress READ verifyProgress NOTIFY stateChanged)
    // 已下载字节 / 总字节（界面显示「31.7 MB / 31.7 MB」）
    Q_PROPERTY(qint64 downloadedBytes READ downloadedBytes NOTIFY stateChanged)
    Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY stateChanged)
    // 更新包的展示文件名（复制到下载目录时用它命名）
    Q_PROPERTY(QString packageName READ packageName CONSTANT)
    // 下载完成后安装包落盘路径
    Q_PROPERTY(QString downloadedPath READ downloadedPath NOTIFY stateChanged)
    // 复制到公共下载目录后的实际文件名（空＝没复制过/失败）
    Q_PROPERTY(QString copiedName READ copiedName NOTIFY stateChanged)
    // 检查结论的补充说明：无更新是「已是最新版本」，失败是失败原因，检查中为空。
    // 「一条清单都没拉到」和「确实是最新」必须能区分，否则断网也写「已是最新版本」
    Q_PROPERTY(QString lastResult READ lastResult NOTIFY stateChanged)

public:
    static UpdateChecker *instance();
    explicit UpdateChecker(QObject *parent = nullptr);

    QString localVersion() const;
    QString platformName() const;
    QString remoteVersion() const { return m_remoteVersion; }
    QString changelog() const { return m_changelog; }
    QVariantList history() const { return m_history; }
    bool checking() const { return m_checking; }
    bool downloading() const { return m_downloading; }
    bool verifying() const { return m_verifying; }
    QString stage() const { return m_stage; }
    bool hasUpdate() const;
    int progress() const { return m_progress; }
    int verifyProgress() const { return m_verifyProgress; }
    qint64 downloadedBytes() const { return m_downloadedBytes; }
    qint64 totalBytes() const { return m_totalBytes; }
    QString packageName() const;
    QString downloadedPath() const { return m_downloadedPath; }
    QString copiedName() const { return m_copiedName; }
    QString lastResult() const { return m_lastResult; }

    // 排障用：把清单地址指到别处（本地假清单、自建镜像），空串表示恢复默认。
    // 只能改「从哪儿读清单」，下载地址仍由清单里的 downloads 决定，便于端到端演练。
    void setManifestOverride(const QString &url);

    // 拉清单并与本地版本比较，结果经 checkFinished 通知
    Q_INVOKABLE void checkForUpdates();
    // 下载当前平台更新包；下载中再调用＝重新下载（作废旧请求从头再来）
    Q_INVOKABLE void downloadUpdate();
    // 取消下载并复位状态
    Q_INVOKABLE void cancelDownload();
    // 下载完成后触发：Android 拉起安装器；桌面打开所在目录
    Q_INVOKABLE void installUpdate();
    // 打开更新包所在目录（桌面文件管理器 / Android 复制路径到剪贴板）
    Q_INVOKABLE void openDownloadFolder();
    // 把已下载的包复制到公共「下载」目录：Android 走 MediaStore（车机禁应用内安装时
    // 供系统文件管理器手动装），桌面复制到系统下载目录。返回展示名，空串表示失败。
    Q_INVOKABLE QString copyToDownloads();

signals:
    void stateChanged();
    // message 为空表示成功；无更新时是「已是最新版本」，失败时是错误描述
    void checkFinished(bool hasUpdate, const QString &message);
    void downloadFinished(const QString &path);
    void downloadFailed(const QString &error);
    // 给界面做轻提示（安装结果、复制路径等），不打断操作
    void notice(const QString &text);

private:
    // 一轮检查里并行拉清单的共享状态
    struct FetchState;
    // 下载前并行探测各线路的共享状态
    struct ProbeState;

    void probeLatestRelease();
    void fetchFrom(const QList<QUrl> &urls, const QString &apiVersion);
    void finishCheck(const std::shared_ptr<FetchState> &state);
    bool applyManifest(const QJsonObject &obj);

    QString downloadUrlFor(const QString &version) const;
    QStringList downloadCandidates(const QString &version) const;
    void probeAndDownload(const QStringList &candidates, quint64 gen);
    void startDownload(const QString &urlString, quint64 gen);
    // resume=true：换线路/重试时沿用当前 QSaveFile 与 m_downloadOffset，
    // 用 Range 从断点续传（各线路返回的是同一份资产，拼起来再由 SHA-256 兜底）
    void resumeDownloadOnCandidate(const QString &urlString, quint64 gen);
    void downloadChunk(quint64 gen);
    void onChunkReply(const HttpClient::Reply &reply, quint64 gen);
    void finishDownloadOk(quint64 gen);
    void downloadNextCandidate();
    QString targetPath() const;

    // —— 后台保活 / 断点重试 ——
    // 前后台变化：切后台不取消；回前台把停住的分块补上
    void onApplicationStateChanged(Qt::ApplicationState state);
    // 分块请求失败后原地重试（同一条线路、同一个 offset），重试耗尽才换线路
    void scheduleChunkRetry(quint64 gen, const QString &why);
    // 后台被系统挂起导致停滞：保持 m_attemptOut 与 offset，等回前台再续
    void pauseChunk(const QString &why);
    // 前台服务 + WakeLock（仅 Android，桌面空实现）
    void startKeepAlive();
    void updateKeepAliveProgress();
    void stopKeepAlive();

    // 第二段：校验落盘文件（SHA-256 对照官方 digest，或退化为结构与大小校验）
    void beginVerify(const QString &path, quint64 gen);
    // 注意按值收 path：调用方可能直接传 m_pendingPath，而函数体第一件事就是清它
    void finishVerify(QString path, bool ok, const QString &why);
    // 校验通过后的收尾：置 ready、通知界面、按平台自动安装/打开目录
    void afterVerified();

    void setStage(const QString &stage);
    // 记录官方 release 资产元信息（大小 + digest），供第二段比对
    void rememberAssetMeta(const QJsonObject &release);

    QString m_manifestOverride;

    QString m_remoteVersion;
    QString m_changelog;
    QVariantList m_history;
    QString m_downloadUrlFromManifest;   // 清单给的本平台直链（优先级高于按产物名拼）
    QStringList m_queue;                 // 探测后按耗时排序的线路，失败时依次回退
    int m_queueIndex = 0;
    // 「重新下载」时递增：让旧探测/旧下载的迟到回调全部作废，避免抢答或写同一个文件
    quint64 m_gen = 0;
    // 当前下载尝试的落盘句柄与进度（Range 分块共用；gen 作废时直接丢弃，
    // 半成品由 targetPath 的清理逻辑在下一次下载时扫掉）
    std::shared_ptr<QSaveFile> m_attemptOut;
    QString m_attemptPath;
    qint64 m_downloadOffset = 0;
    // 当前分块请求是否在途：回前台续传 / 重试定时器都要先看它，避免并发两块
    // 同时写同一个 QSaveFile（顺序错乱会直接毁包）
    bool m_chunkInFlight = false;
    // 同一线路原地重试计数（成功一块就清零），耗尽才换线路
    int m_chunkRetries = 0;
    // 后台停滞：已暂停、等回前台继传。进度与半成品都保留
    bool m_paused = false;
    bool m_appActive = true;
    // 前台服务/WakeLock 是否已持有（避免重复 start/stop）
    bool m_keepAlive = false;
    bool m_checking = false;
    bool m_downloading = false;
    bool m_verifying = false;
    QString m_stage = QStringLiteral("idle");
    int m_progress = 0;
    int m_verifyProgress = -1;
    qint64 m_downloadedBytes = 0;
    qint64 m_totalBytes = 0;
    // 官方 release 资产元信息：digest 形如 "sha256:..."，缺失时退化为大小+魔数校验
    QString m_expectedSha256;
    qint64 m_expectedSize = 0;
    QString m_assetName;          // 官方资产名（就是更新包的展示名）
    QString m_copiedName;         // 复制到公共下载目录后的实际名
    // 校验途中的落盘路径：HashRunnable 只回传哈希值，回投时靠它定位文件
    QString m_pendingPath;
    QString m_downloadedPath;
    QString m_lastResult;
};
