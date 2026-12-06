#pragma once

#include <QObject>

// Bridges the few Android system behaviours QML cannot reach on its own:
//
//   · edge-to-edge safe area (status bar / punch-hole height, gesture bar)
//   · audio focus + "headphones unplugged" (ACTION_AUDIO_BECOMING_NOISY)
//   · system bar icon brightness following the app theme
//
// On desktop every method is a no-op and both insets stay 0, so QML can bind
// unconditionally.
class PlatformBridge : public QObject
{
    Q_OBJECT
    // 边到边安全区（dp）：left/right 用于横屏挖孔，top 是纯状态栏高度，
    // bottom 是三键导航条/手势条高度。桌面平台四边恒为 0。
    Q_PROPERTY(int leftInset READ leftInset NOTIFY insetsChanged)
    Q_PROPERTY(int topInset READ topInset NOTIFY insetsChanged)
    Q_PROPERTY(int rightInset READ rightInset NOTIFY insetsChanged)
    Q_PROPERTY(int bottomInset READ bottomInset NOTIFY insetsChanged)
    Q_PROPERTY(bool isAndroid READ isAndroid CONSTANT)
    Q_PROPERTY(bool ducked READ ducked NOTIFY duckedChanged)
    // 蓝牙音频输出设备是否接入（A2DP/BLE 耳机/蓝牙音箱）。QML 监听变化后重建音频流。
    Q_PROPERTY(bool btAudioOn READ btAudioOn NOTIFY btAudioChanged)
    // Qt 渲染面（android.R.id.content 里的 Qt 表面）在**屏幕**坐标系里的 y 偏移（dp）。
    // 0 = 窗口铺到了屏幕顶端（边到边）；等于状态栏高度 = 窗口被系统 fit 到了
    // 状态栏下面（挖孔非全面屏机型）。QML 用它算「还需要自己让多少」。
    Q_PROPERTY(int surfaceTop READ surfaceTop NOTIFY insetsChanged)

public:
    explicit PlatformBridge(QObject *parent = nullptr);
    static PlatformBridge *instance();

    int leftInset() const { return m_leftInset; }
    int topInset() const { return m_topInset; }
    int rightInset() const { return m_rightInset; }
    int bottomInset() const { return m_bottomInset; }
    bool isAndroid() const;
    bool ducked() const { return m_ducked; }
    bool btAudioOn() const { return m_btAudioOn; }
    int surfaceTop() const { return int(qRound(m_surfaceOffsetTop)); }

    // Called from main() once the engine is up; registers JNI natives.
    void install();

    Q_INVOKABLE void acquireAudioFocus();
    Q_INVOKABLE void releaseAudioFocus();
    // 播放期间的前台服务 + MediaSession（锁屏/通知栏控制，避免 ColorOS
    // 在熄屏后冻结进程或静音后台音频）。暂停时服务保留，停止时关闭。
    Q_INVOKABLE void startBackgroundPlayback(const QString &title, const QString &subtitle);
    Q_INVOKABLE void updateBackgroundPlayback(bool playing, qint64 positionMs);
    Q_INVOKABLE void stopBackgroundPlayback();
    // 升级包下载前后台保活：前台服务（dataSync 类型）+ PARTIAL_WAKE_LOCK。
    // 切后台/锁屏时系统不再冻结进程与网络，分块下载能连续跑完；结束/失败/取消
    // 必须调 endUpdateKeepAlive()，否则通知会一直挂着。桌面端空实现。
    void beginUpdateKeepAlive(const QString &text, int percent);
    void updateUpdateKeepAlive(const QString &text, int percent);
    void endUpdateKeepAlive();
    // light=true 表示浅色主题（状态栏用深色图标）；argb 是挖孔区域底色，
    // 由调用方传 QML 报头色（Theme.surface），保证无缝且随主题切换。
    Q_INVOKABLE void setLightSystemBars(bool light, unsigned int argb = 0xFFFFFFFF);
    // 前台常亮：窗口可见期间保持屏幕常亮（FLAG_KEEP_SCREEN_ON）。
    // QML 在 activeChanged 时调用，切后台自动失效，无需 WakeLock/权限。
    Q_INVOKABLE void setKeepScreenOn(bool on);
    // 视频全屏：隐藏系统栏并让 Qt 表面铺到屏幕原点（横屏挖孔机不留下巴/左边的白边）。
    // 退出时恢复普通 edge-to-edge 布局与系统栏。
    Q_INVOKABLE void setVideoFullscreen(bool on);
    // 打开系统文件选择器导入 txt/md；选完发 bookFilePicked(本地路径)。
    // 桌面端直接走 QML FileDialog，不经过这里。
    Q_INVOKABLE void pickBookFile();
    // Windows 11：无边框窗口的 DWM 圆角/边框色；其它平台空实现。
    Q_INVOKABLE void applyWindowEffects(QObject *window, bool dark);

    // QML 在组件完成 / 尺寸变化时调用，重测表面偏移并重算安全区。
    Q_INVOKABLE void refreshInsets();

    // Internal: called from JNI callbacks (Android UI thread).
    void handleAudioEvent(int event);
    void handleInsets(int leftDp, int topDp, int rightDp, int bottomDp);
    void handleBookPicked(const QString &path);
    // 锁屏/通知栏的播放控制（1=播放 2=暂停 3=停止）回传 QML。
    void handleMediaCommand(int command);

signals:
    // Another app took audio focus (or headphones were unplugged).
    // transient == true means we may resume when focus comes back.
    void interruption(bool transient);
    void resumeRequested();
    void duckedChanged();
    void btAudioChanged();
    void insetsChanged();
    // 系统文件选择器选完文件（已复制到应用私有目录）
    void bookFilePicked(const QString &path);
    // 锁屏/通知栏/蓝牙的媒体指令：1=播放 2=暂停 3=停止
    void mediaCommand(int command);

private:
    // 参考福瑞音乐 PlatformAdapter：用 android.R.id.content 的 getLocationOnScreen
    // 实测 Qt 表面在屏幕上的真实原点。部分 ROM 把整个表面下移一个状态栏高度，
    // 但 Qt 窗口高度不变、x/y 恒 0。这个偏移**不**并进 bottom / left inset
    // （它不是系统导航条占用，并进去会让底栏多留一截），而是作为 surfaceTop
    // 单独上报：QML 用它判断渲染面是否已经落在系统栏里面，再决定还要不要让位。
    void querySurfaceOffset(double &offsetTopDp, double &offsetLeftDp);
    // 应用去抖后的四边安全区（gen 防旧值回写）。
    void applyInsets(quint64 gen);

    int m_pendingLeft = 0;
    int m_pendingTop = 0;
    int m_pendingRight = 0;
    int m_pendingBottom = 0;
    int m_leftInset = 0;
    int m_topInset = 0;
    int m_rightInset = 0;
    int m_bottomInset = 0;
    double m_surfaceOffsetTop = 0;
    double m_surfaceOffsetLeft = 0;
    int m_emittedSurfaceTop = -1;
    // 旋转 / 窗口 attach 过渡期会连发 40→0 两组值；用序号保证只应用最后一组。
    quint64 m_insetGen = 0;
    bool m_ducked = false;
    bool m_btAudioOn = false;
    bool m_installed = false;
};
