#include "traycontroller.h"

#include <QAction>
#include <QApplication>
#include <QFont>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QQuickWindow>

#ifdef Q_OS_ANDROID
#include <QGuiApplication>
#include <QJniObject>
#endif

TrayController::TrayController(QObject *parent)
    : QObject(parent)
{
}

TrayController *TrayController::instance()
{
    static TrayController self;
    return &self;
}

bool TrayController::available() const
{
    return QSystemTrayIcon::isSystemTrayAvailable();
}

QIcon TrayController::makeIcon() const
{
    // 直接复用应用图标，托盘/任务栏/窗口保持一致；资源缺失时才退回手绘。
    const QIcon appIcon(QStringLiteral(":/icons/app-256.png"));
    if (!appIcon.isNull())
        return appIcon;

    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(QStringLiteral("#D9291C")));
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(4, 4, 56, 56, 14, 14);
    painter.setPen(QPen(Qt::white, 1));
    painter.setFont(QFont(QStringLiteral("Segoe UI"), 34, QFont::Bold));
    painter.drawText(pixmap.rect(), Qt::AlignCenter, QStringLiteral("F"));
    return QIcon(pixmap);
}

void TrayController::attach(QQuickWindow *window)
{
    if (m_attached || !available())
        return;
    m_attached = true;
    m_window = window;

    m_tray = new QSystemTrayIcon(makeIcon(), this);
    m_menu = new QMenu();

    QAction *show = m_menu->addAction(QStringLiteral("显示主界面"));
    connect(show, &QAction::triggered, this, &TrayController::showRequested);

    m_nowPlaying = m_menu->addAction(QStringLiteral("未在播放"));
    m_nowPlaying->setEnabled(false);

    QAction *playPause = m_menu->addAction(QStringLiteral("播放 / 暂停"));
    connect(playPause, &QAction::triggered, this, &TrayController::playPauseRequested);

    m_menu->addSeparator();
    QAction *quit = m_menu->addAction(QStringLiteral("退出"));
    connect(quit, &QAction::triggered, this, &TrayController::quitRequested);

    m_tray->setContextMenu(m_menu);
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            emit showRequested();
    });

    m_tray->show();
}

void TrayController::hideWindow()
{
    if (m_window)
        m_window->hide();
    else if (qApp->activeWindow())
        qApp->activeWindow()->hide();
}

void TrayController::showWindow()
{
    if (m_window) {
        m_window->show();
        m_window->raise();
        m_window->requestActivate();
    }
}

void TrayController::moveToBackground()
{
#ifdef Q_OS_ANDROID
    // QtActivity extends android.app.Activity, so moveTaskToBack is callable
    // directly; this keeps the process (and MediaPlayer) alive in background.
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (activity.isValid())
        activity.callMethod<jboolean>("moveTaskToBack", "(Z)Z", true);
#endif
}

void TrayController::notify(const QString &title, const QString &message)
{
    if (m_tray)
        m_tray->showMessage(title, message, QSystemTrayIcon::Information, 3500);
}

void TrayController::setNowPlaying(const QString &title, const QString &subtitle)
{
    const QString text = subtitle.isEmpty() ? title : title + QStringLiteral(" — ") + subtitle;
    if (m_nowPlaying)
        m_nowPlaying->setText(text.isEmpty() ? QStringLiteral("未在播放") : text);
    if (m_tray)
        m_tray->setToolTip(QStringLiteral("福瑞外语\n") + text);
}
