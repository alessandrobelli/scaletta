#include <QFont>
#include <QFontDatabase>
#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickStyle>
#include <QUrl>
#include <QWindow>
#include <QFile>
#include <QKeySequence>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTimer>

#include "backend.h"
#include "cli.h"
#include "portalfilepicker.h"
#include "systemtheme.h"
#include "project.h"
#include "translator.h"
#include "vault.h"

int main(int argc, char *argv[]) {
    // Answered before the application exists, so it needs no display.
    if (const std::optional<int> exitCode = Cli::handleArguments(argc, argv))
        return *exitCode;

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("scaletta"));
    app.setDesktopFileName(QStringLiteral("scaletta"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("scaletta")));

    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/IBMPlexMono-Regular.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/IBMPlexMono-Italic.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/IBMPlexMono-Bold.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/IBMPlexMono-BoldItalic.ttf"));
    // Its own settings and drafts, so it runs beside Omawrite without
    // either one touching the other's.
    app.setOrganizationName(QStringLiteral("Scaletta"));

    QQuickStyle::setStyle(QStringLiteral("Material"));

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Project::setFirstReadingInBackground(true);
    Backend backend(&app);
    PortalFilePicker filePicker(&app);
    SystemTheme systemTheme(&app);
    backend.setDarkMode(systemTheme.darkMode());
    QObject::connect(&systemTheme, &SystemTheme::darkModeChanged, &backend,
                     &Backend::setDarkMode);

    // Carry the text scale into the default font, so the chrome that inherits
    // it (dialog titles, buttons) grows along with the writing area.
    const QFont interfaceFont(QStringLiteral("IBM Plex Mono"));
    const qreal basePointSize = interfaceFont.pointSizeF() > 0
        ? interfaceFont.pointSizeF()
        : app.font().pointSizeF();
    const int basePixelSize = interfaceFont.pixelSize() > 0
        ? interfaceFont.pixelSize()
        : app.font().pixelSize();
    const auto applyInterfaceFont = [&app, interfaceFont, basePointSize, basePixelSize](qreal textScale) {
        QFont scaled = interfaceFont;
        if (basePointSize > 0)
            scaled.setPointSizeF(basePointSize * textScale);
        else if (basePixelSize > 0)
            scaled.setPixelSize(qMax(1, qRound(basePixelSize * textScale)));
        else
            scaled.setPointSizeF(10.0 * textScale);
        app.setFont(scaled);
    };

    // The desktop sets the baseline; the backend folds the user's own text
    // size into it and reports the total.
    backend.setDesktopTextScale(systemTheme.textScale());
    applyInterfaceFont(backend.textScale());
    QObject::connect(&systemTheme, &SystemTheme::textScaleChanged, &backend,
                     &Backend::setDesktopTextScale);
    QObject::connect(&backend, &Backend::textScaleChanged, &app,
                     [&backend, applyInterfaceFont]() {
        applyInterfaceFont(backend.textScale());
    });

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &app,
                     [](const QList<QQmlError> &warnings) {
        for (const QQmlError &warning : warnings)
            qWarning().noquote() << warning.toString();
    });
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::retranslate);
    engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("filePicker"), &filePicker);

    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "Could not load the Scaletta interface; resource available:"
                    << QFile::exists(QStringLiteral(":/Main.qml"));
        return -1;
    }

    backend.setParentWindow(qobject_cast<QWindow *>(engine.rootObjects().constFirst()));

    // A file on the command line opens in a tab beside the ones kept from
    // last time; without one, the tab that was showing opens again. A
    // recovered draft keeps the window, and the tab follows whatever it shows.
    Vault &vault = *backend.vault();
    if (qEnvironmentVariableIsSet("SCALETTA_NEW_WINDOW")) {
        // Its own children are not new windows of this one.
        qunsetenv("SCALETTA_NEW_WINDOW");
        vault.forgetTabs();
    }
    const QStringList args = app.arguments();
    if (args.size() > 1)
        backend.openOrStartFile(QUrl::fromLocalFile(args.at(1)));
    else if (vault.enabled() && vault.currentTab() >= 0)
        backend.openOrStartFile(QUrl::fromLocalFile(vault.tabs().at(vault.currentTab())));
    vault.openTab(Vault::pathForUrl(backend.fileUrl()));
    if (backend.fileUrl().isLocalFile())
        vault.noteOpened(Vault::pathForUrl(backend.fileUrl()));

    // The first window ever, with nothing to open, starts on the guide
    // rather than on a page that says nothing about the rest. A folder
    // chosen before the guide existed is shown its answers already ticked.
    if (args.size() <= 1 && !backend.welcomed() && !backend.modified() && backend.fileUrl().isEmpty())
        engine.rootObjects().constFirst()->setProperty("page", QStringLiteral("guide"));

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit. SCALETTA_LOOK_POINTER adds what
    // keys cannot reach here, where much only shows when pointed at: steps
    // such as "move:640,50 click:640,50", taken in order after the keys.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        // SCALETTA_LOOK_PAGE opens on a page no key leads to, such as "guide".
        if (const QString page = qEnvironmentVariable("SCALETTA_LOOK_PAGE"); window && !page.isEmpty())
            window->setProperty("page", page);
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split(QLatin1Char('x'));
        if (window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(QLatin1Char(' '), Qt::SkipEmptyParts);
        int at = 800;
        for (const QString &name : keys) {
            QTimer::singleShot(at, &app, [&engine, key = QKeySequence(name)] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
            at += 300;
        }
        const QStringList steps = qEnvironmentVariable("SCALETTA_LOOK_POINTER").split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString &step : steps) {
            const QStringList point = step.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
            if (!window || point.size() != 2)
                continue;
            const QPointF position(point[0].toDouble(), point[1].toDouble());
            const bool click = step.startsWith(QLatin1String("click"));
            QTimer::singleShot(at, &app, [window, position, click] {
                const QPointF global = window->mapToGlobal(position);
                QMouseEvent move(QEvent::MouseMove, position, global, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &move);
                if (!click)
                    return;
                QMouseEvent press(QEvent::MouseButtonPress, position, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &press);
                QMouseEvent release(QEvent::MouseButtonRelease, position, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &release);
            });
            at += 300;
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
            ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(at + delay, &app, [window, shot] {
            if (window)
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
