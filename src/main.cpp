#include "version.h"

#include "appsettings.h"
#include "contentclient.h"
#include "feedbackbridge.h"
#include "imageprovider.h"
#include "logger.h"
#include "platformbridge.h"
#include "speech.h"
#include "theme.h"
#include "traycontroller.h"
#include "translator.h"
#include "updatechecker.h"

#include <QApplication>
#include <QDateTime>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMetaObject>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>

#ifdef Q_OS_ANDROID
#include <QElapsedTimer>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

#include <functional>
#include <memory>

int main(int argc, char *argv[])
{
#ifdef Q_OS_ANDROID
    // 实测 Android 14 + Qt 6.11：threaded 渲染循环在首帧 polishAndSync 中
    // 挂死——GUI 线程 QWaitCondition::wait 等渲染线程同步，渲染线程却睡在
    // 自身事件分发器的 epoll 里永不被唤醒。basic 循环在 GUI 线程渲染，
    // 彻底绕开这次跨线程握手。
    qputenv("QSG_RENDER_LOOP", "basic");
#endif
    // Development helpers: --screenshot <file> [--tab home|tv|radio|video|learn]
    QString screenshotPath;
    QString initialTab;
    QString initialArticle;
    QString initialWord;
    QString initialPopup;
    QString initialPlay;
    QString initialReading;
    QString sayText;
    int initialWatchTab = -1;
    bool autoTranslate = false;
    bool checkUpdate = false;
    QString updateManifest;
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
        else if (arg == QStringLiteral("--reading") && i + 1 < argc)
            initialReading = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--say") && i + 1 < argc)
            sayText = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--watch") && i + 1 < argc)
            initialWatchTab = QString::fromLocal8Bit(argv[++i]).toInt();
        else if (arg == QStringLiteral("--autotranslate"))
            autoTranslate = true;
        else if (arg == QStringLiteral("--check-update"))
            checkUpdate = true;
        else if (arg == QStringLiteral("--update-manifest") && i + 1 < argc)
            updateManifest = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--wait") && i + 1 < argc)
            screenshotDelayMs = QString::fromLocal8Bit(argv[++i]).toInt();
    }

    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral(FURUI_FRENCH_ORG));
    QCoreApplication::setApplicationName(QStringLiteral(FURUI_FRENCH_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(FURUI_FRENCH_VERSION));
    // 无边框窗口需要显式设置图标；Windows 任务栏/Alt-Tab 也会用它。
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app-256.png")));

    Logger::install();
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    AppSettings settings;
    // 「写入日志文件」开关（设置 → 调试）。打开后 qDebug/qInfo 也落盘；
    // 关闭时 Logger 仍会保留警告/错误，方便用户事后把 furui.log 发回来。
    Logger *logger = Logger::instance();
    logger->setFileEnabled(settings.logToFile());
    QObject::connect(&settings, &AppSettings::logToFileChanged, logger,
                     [logger, &settings] { logger->setFileEnabled(settings.logToFile()); });
    qInfo().noquote() << QStringLiteral("[app] 启动 福瑞外语 v%1 · Qt %2 · 日志文件 %3（详细日志=%4）")
                             .arg(QStringLiteral(FURUI_FRENCH_VERSION),
                                  QString::fromLatin1(qVersion()),
                                  logger->filePath(),
                                  settings.logToFile() ? QStringLiteral("开") : QStringLiteral("关"));
    Theme theme;
    theme.setMode(settings.themeMode());
    theme.setUiScale(settings.fontScale());

    ContentClient content;
    // 先落定学习语言再加载：否则非法语用户启动时会先拉一轮法语 CGTN/RSS，
    // 接着 setLanguage 又整轮重来，白白多一次网络与解析。
    content.setLanguage(settings.learningLanguage());
    // 设置页里的自定义 RSS 源要在首次 load() 之前注入，否则阅读页第一轮只有内置源。
    content.setUserFeeds(settings.rssFeeds());
    content.load();

    Translator translator(&settings);
    TrayController *tray = TrayController::instance();
    PlatformBridge *platform = PlatformBridge::instance();
    platform->install();
    FeedbackBridge *feedback = FeedbackBridge::instance();
    feedback->install();
    Speech speech;

    // 学习语言：发音人和内容源都要跟着换（词库由 Translator 自己监听设置变化）。
    speech.setLanguage(settings.learningLanguage());
    // 首次朗读前预热一次合成引擎，省掉 200~400ms 冷启动。
    QTimer::singleShot(1500, &speech, &Speech::warmUp);
    QObject::connect(&settings, &AppSettings::learningLanguageChanged, &speech,
                     [&speech, &settings] { speech.setLanguage(settings.learningLanguage()); });
    QObject::connect(&settings, &AppSettings::learningLanguageChanged, &content,
                     [&content, &settings] { content.setLanguage(settings.learningLanguage()); });
    // 设置里增删 RSS 源后立刻重拉阅读页新闻，不用重启。
    QObject::connect(&settings, &AppSettings::rssFeedsChanged, &content,
                     [&content, &settings] { content.setUserFeeds(settings.rssFeeds()); });

    // 在线升级：只读 GitHub 上的版本清单，不上报任何信息。延迟几秒再查，
    // 别跟首页数据抢同一波网络；查不到不弹窗，结论留在设置页。
    UpdateChecker *updater = UpdateChecker::instance();
    if (!updateManifest.isEmpty())
        updater->setManifestOverride(updateManifest);
    QObject::connect(updater, &UpdateChecker::checkFinished, &settings,
                     [&settings](bool, const QString &) {
                         settings.setLastCheckAt(
                             QDateTime::currentDateTime().toString(Qt::ISODate));
                     });
    if (checkUpdate || settings.autoCheckUpdate())
        QTimer::singleShot(3500, updater, &UpdateChecker::checkForUpdates);
    qInfo().noquote() << QStringLiteral("[update] 本地 %1，自动检查=%2，上次检查=%3")
                             .arg(updater->localVersion(),
                                  settings.autoCheckUpdate() ? QStringLiteral("开")
                                                             : QStringLiteral("关"),
                                  settings.lastCheckAt().isEmpty()
                                      ? QStringLiteral("无")
                                      : settings.lastCheckAt());

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("net"), new NetImageProvider);
    theme.setEngine(&engine);
    QQmlContext *context = engine.rootContext();
    context->setContextProperty(QStringLiteral("Settings"), &settings);
    context->setContextProperty(QStringLiteral("Theme"), &theme);
    context->setContextProperty(QStringLiteral("Content"), &content);
    context->setContextProperty(QStringLiteral("AppTranslate"), &translator);
    context->setContextProperty(QStringLiteral("Tray"), tray);
    context->setContextProperty(QStringLiteral("Log"), Logger::instance());
    context->setContextProperty(QStringLiteral("Updater"), updater);
    context->setContextProperty(QStringLiteral("Platform"), platform);
    context->setContextProperty(QStringLiteral("Feedback"), feedback);
    context->setContextProperty(QStringLiteral("Speech"), &speech);
    context->setContextProperty(QStringLiteral("AppVersion"), QStringLiteral(FURUI_FRENCH_VERSION));

    QObject::connect(&settings, &AppSettings::themeModeChanged, &theme, [&theme, &settings] {
        theme.setMode(settings.themeMode());
    });
    QObject::connect(&settings, &AppSettings::fontScaleChanged, &theme, [&theme, &settings] {
        theme.setUiScale(settings.fontScale());
    });
    // 状态栏/导航栏图标明暗 + 挖孔区域底色跟随主题（Android；桌面是空实现）。
    // 底色传报头色 Theme.surface：挖孔那条区域与报头上下相邻，必须同色无缝。
    QObject::connect(&theme, &Theme::paletteChanged, platform,
                     [platform, &theme] {
                         platform->setLightSystemBars(!theme.isDark(),
                                                      theme.surface().rgba());
                     });

    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;

    // Java 侧 Activity 此时已就绪，按当前主题设置系统栏外观与底色
    platform->setLightSystemBars(!theme.isDark(), theme.surface().rgba());

    QObject *root = engine.rootObjects().first();
    auto *window = qobject_cast<QQuickWindow *>(root);
    if (window) {
        // Windows 11：给无边框窗口补上系统圆角/边框色（其它平台是空实现）。
        platform->applyWindowEffects(window, theme.isDark());
        QObject::connect(&theme, &Theme::paletteChanged, window,
                         [platform, window, &theme] {
                             platform->applyWindowEffects(window, theme.isDark());
                         });
#ifdef Q_OS_ANDROID
        // 渲染看门狗：Qt 6.11 在 basic 渲染循环 + background_running 下，切后台时
        // Android 会销毁 EGL surface；部分机型回到前台不再回调 surfaceCreated，
        // Qt 每帧报 "Failed to start frame"，界面永远停在 splash、mCurrentFocus=null。
        // 这里每秒主动请求一次重绘并统计真实帧；前台连续 8 秒无帧即整进程重启。
        // 主动 update() 保证静态页面也会产生帧，不会误判。
        auto lastFrame = std::make_shared<QElapsedTimer>();
        lastFrame->start();
        auto sawFrame = std::make_shared<bool>(false);
        QObject::connect(window, &QQuickWindow::frameSwapped, window,
                         [lastFrame, sawFrame] { lastFrame->restart(); *sawFrame = true; });
        auto *renderWatchdog = new QTimer(window);
        renderWatchdog->setInterval(1000);
        QObject::connect(renderWatchdog, &QTimer::timeout, window, [window, lastFrame, sawFrame] {
            if (QGuiApplication::applicationState() != Qt::ApplicationActive || !window->isVisible())
                return;
            window->update();
            if (!*sawFrame || lastFrame->elapsed() < 8000)
                return;
            qWarning() << "[render] 前台连续 8 秒无帧，EGL 渲染面疑似丢失，重启应用自愈";
            const QJniObject context = QNativeInterface::QAndroidApplication::context();
            if (context.isValid())
                QJniObject::callStaticMethod<void>(
                        "com/polyglot/FuruiActivity", "restartApp",
                        "(Landroid/content/Context;)V", context.object());
        });
        renderWatchdog->start();
#endif
    }

    if (!initialTab.isEmpty())
        root->setProperty("currentTab", initialTab);
    if (initialWatchTab >= 0)
        root->setProperty("watchTab", initialWatchTab);
    if (!initialReading.isEmpty()) {
        // 阅读内容随 core.qrc 一起加载，但 RSS 之后还会补条目；这里做几次重试，
        // 保证 --screenshot 时阅读器能稳定打开指定文章。
        auto attempt = std::make_shared<int>(0);
        auto openReadingById = std::make_shared<std::function<void()>>();
        *openReadingById = [root, &content, initialReading, attempt, openReadingById]() {
            const QVariantMap reading = content.readingById(initialReading);
            if (!reading.isEmpty()) {
                QMetaObject::invokeMethod(root, "openReading",
                                          Q_ARG(QVariant, QVariant::fromValue(reading)));
                return;
            }
            // UN 在线条目要抓 RSS + 详情页（串行），实测需 4~8 秒才出现；
            // 8 次 × 300ms 太短，截图模式会错过在线阅读条目。
            if (++(*attempt) < 40)
                QTimer::singleShot(300, qApp, [openReadingById] { (*openReadingById)(); });
        };
        (*openReadingById)();
    }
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
        // 不能只靠 id 前缀判断类型（RFI 的 id 是 rfi-monde，不属于 radio-*）。
        // 依次在广播 / 电视 / 视频里查找，找到哪个就按哪种播放。
        QString kind = QStringLiteral("radio");
        QVariantMap channel = content.channelById(initialPlay, kind);
        if (channel.isEmpty()) {
            kind = QStringLiteral("tv");
            channel = content.channelById(initialPlay, kind);
        }
        if (channel.isEmpty()) {
            kind = QStringLiteral("video");
            channel = content.channelById(initialPlay, kind);
        }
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

    if (!sayText.isEmpty()) {
        // 开发验证：--say <文本> [--wait <ms>]。等 UI 稳定后用真实语音链路
        // （本机 TTS / Edge 在线）朗读，读完等待到期后退出，供自动化测试。
        QTimer::singleShot(2000, &speech, [&speech, sayText] { speech.speak(sayText); });
        QTimer::singleShot(qMax(screenshotDelayMs, 6000), qApp, &QCoreApplication::quit);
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

    const int exitCode = app.exec();
    // 趁 QML 引擎还活着清掉 Theme 里的 JS 函数，避免退出析构顺序问题。
    theme.setEngine(nullptr);
    return exitCode;
}
