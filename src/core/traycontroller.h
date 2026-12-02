#pragma once

#include <QAction>
#include <QObject>
#include <QPointer>
#include <QSystemTrayIcon>

class QMenu;
class QQuickWindow;

// Desktop tray integration: hiding the window keeps QML MediaPlayer alive,
// which is how TV/radio continue playing in the background.
class TrayController : public QObject
{
    Q_OBJECT

public:
    static TrayController *instance();

    Q_PROPERTY(bool available READ available CONSTANT)
    bool available() const;

    Q_INVOKABLE void attach(QQuickWindow *window);
    Q_INVOKABLE void hideWindow();
    Q_INVOKABLE void showWindow();
    // Android: send the Activity to the background without finishing it,
    // so live TV/radio keep playing after the user presses Back.
    Q_INVOKABLE void moveToBackground();
    Q_INVOKABLE void notify(const QString &title, const QString &message);
    Q_INVOKABLE void setNowPlaying(const QString &title, const QString &subtitle);

signals:
    void showRequested();
    void playPauseRequested();
    void quitRequested();

private:
    explicit TrayController(QObject *parent = nullptr);
    QIcon makeIcon() const;

    QPointer<QQuickWindow> m_window;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_menu = nullptr;
    QAction *m_nowPlaying = nullptr;
    bool m_attached = false;
};
