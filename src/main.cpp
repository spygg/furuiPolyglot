#include "version.h"

#include "appsettings.h"
#include "contentclient.h"
#include "imageprovider.h"
#include "logger.h"
#include "theme.h"
#include "traycontroller.h"
#include "translator.h"

#include <QApplication>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>

int main(int argc, char *argv[])
{
    // Development helpers: --screenshot <file> [--tab home|tv|radio|video|learn]
    QString screenshotPath;
    QString initialTab;
    QString initialArticle;
    QString initialWord;
    QString initialPopup;
    QString initialPlay;
    bool autoTranslate = false;
    int screenshotDelayMs = 1500;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--screenshot") && i + 1 < argc)
            screenshotPath = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--tab") && i + 1 < argc)
            initialTab = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--article") && i + 1 < argc)
            initialArticle = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--word") && i + 1 < argc)
            initialWord = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--popup") && i + 1 < argc)
            initialPopup = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--play") && i + 1 < argc)
            initialPlay = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--autotranslate"))
            autoTranslate = true;
        else if (arg == QStringLiteral("--wait") && i + 1 < argc)
            screenshotDelayMs = QString::fromLocal8Bit(argv[++i]).toInt();
    }

    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral(FURUI_FRENCH_ORG));
    QCoreApplication::setApplicationName(QStringLiteral(FURUI_FRENCH_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(FURUI_FRENCH_VERSION));

    Logger::install();
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    AppSettings settings;
    Theme theme;
    theme.setMode(settings.themeMode());
    theme.setUiScale(settings.fontScale());

    ContentClient content;
    content.load();

    Translator translator(&settings);
    TrayController *tray = TrayController::instance();

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("net"), new NetImageProvider);
    QQmlContext *context = engine.rootContext();
    context->setContextProperty(QStringLiteral("Settings"), &settings);
    context->setContextProperty(QStringLiteral("Theme"), &theme);
    context->setContextProperty(QStringLiteral("Content"), &content);
    context->setContextProperty(QStringLiteral("AppTranslate"), &translator);
    context->setContextProperty(QStringLiteral("Tray"), tray);
    context->setContextProperty(QStringLiteral("Log"), Logger::instance());
    context->setContextProperty(QStringLiteral("AppVersion"), QStringLiteral(FURUI_FRENCH_VERSION));

    QObject::connect(&settings, &AppSettings::themeModeChanged, &theme, [&theme, &settings] {
        theme.setMode(settings.themeMode());
    });
    QObject::connect(&settings, &AppSettings::fontScaleChanged, &theme, [&theme, &settings] {
        theme.setUiScale(settings.fontScale());
    });

    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;

    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);

    if (!initialTab.isEmpty())
        root->setProperty("currentTab", initialTab);
    if (!initialArticle.isEmpty()) {
        const auto openArticleById = [root, &content, initialArticle, autoTranslate]() {
            const QVariantMap article = content.articleById(initialArticle);
            if (article.isEmpty())
                return;
            QMetaObject::invokeMethod(root, "openArticle",
                                      Q_ARG(QVariant, QVariant::fromValue(article)));
            if (autoTranslate)
                QTimer::singleShot(500, root, [root] {
                    QMetaObject::invokeMethod(root, "translateCurrentArticle");
                });
        };
        // RSS articles appear asynchronously after startup; retry on load.
        openArticleById();
        QMetaObject::Connection conn = QObject::connect(
            &content, &ContentClient::loaded, root,
            [&conn, openArticleById]() {
                QObject::disconnect(conn);
                openArticleById();
            });
    }
    if (!initialPopup.isEmpty()) {
        QMetaObject::invokeMethod(root, "openPopup", Q_ARG(QVariant, QVariant::fromValue(initialPopup)));
    }
    if (!initialPlay.isEmpty()) {
        const QString kind = initialPlay.startsWith(QStringLiteral("radio-")) ? QStringLiteral("radio") : QStringLiteral("tv");
        const QVariantMap channel = content.channelById(initialPlay, kind);
        if (!channel.isEmpty())
            QMetaObject::invokeMethod(root, "playChannel",
                                      Q_ARG(QVariant, QVariant::fromValue(channel)),
                                      Q_ARG(QVariant, QVariant::fromValue(kind)));
    }
    if (autoTranslate) {
        QMetaObject::invokeMethod(root, "translateCurrentArticle");
    }
    if (!initialWord.isEmpty()) {
        QMetaObject::invokeMethod(root, "openWord",
                                  Q_ARG(QVariant, QVariant::fromValue(initialWord)),
                                  Q_ARG(QVariant, QVariant::fromValue(400)),
                                  Q_ARG(QVariant, QVariant::fromValue(200)));
    }

    if (!screenshotPath.isEmpty()) {
        const int delay = autoTranslate ? qMax(screenshotDelayMs, 5000) : screenshotDelayMs;
        QTimer::singleShot(delay, [window, screenshotPath] {
            if (!window)
                return;
            const QImage image = window->grabWindow();
            image.save(screenshotPath);
            qApp->quit();
        });
    }

    QObject::connect(tray, &TrayController::showRequested, tray, [tray] {
        tray->showWindow();
    });
    QObject::connect(tray, &TrayController::playPauseRequested, root, [root] {
        QMetaObject::invokeMethod(root, "togglePlayback");
    });
    QObject::connect(tray, &TrayController::quitRequested, &app, &QApplication::quit);

    if (window)
        tray->attach(window);

    QObject::connect(&app, &QApplication::aboutToQuit, &settings, &AppSettings::sync);

    return app.exec();
}
