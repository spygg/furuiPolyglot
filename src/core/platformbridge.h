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
    Q_PROPERTY(int topInset READ topInset NOTIFY insetsChanged)
    Q_PROPERTY(int bottomInset READ bottomInset NOTIFY insetsChanged)
    Q_PROPERTY(bool isAndroid READ isAndroid CONSTANT)
    Q_PROPERTY(bool ducked READ ducked NOTIFY duckedChanged)

public:
    explicit PlatformBridge(QObject *parent = nullptr);
    static PlatformBridge *instance();

    int topInset() const { return m_topInset; }
    int bottomInset() const { return m_bottomInset; }
    bool isAndroid() const;
    bool ducked() const { return m_ducked; }

    // Called from main() once the engine is up; registers JNI natives.
    void install();

    Q_INVOKABLE void acquireAudioFocus();
    Q_INVOKABLE void releaseAudioFocus();
    Q_INVOKABLE void setLightSystemBars(bool light);
    // Windows 11：无边框窗口的 DWM 圆角/边框色；其它平台空实现。
    Q_INVOKABLE void applyWindowEffects(QObject *window, bool dark);

    // Internal: called from JNI callbacks (Android UI thread).
    void handleAudioEvent(int event);
    void handleInsets(int topDp, int bottomDp);

signals:
    // Another app took audio focus (or headphones were unplugged).
    // transient == true means we may resume when focus comes back.
    void interruption(bool transient);
    void resumeRequested();
    void duckedChanged();
    void insetsChanged();

private:
    int m_topInset = 0;
    int m_bottomInset = 0;
    bool m_ducked = false;
    bool m_installed = false;
};
