// multiview — live TV and IPTV streams side by side in a grid.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QUrl>

#include <clocale>

#include "backend.h"
#include "cli.h"
#include "hdhomerun.h"
#include "mpvitem.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    if (isCliCommand(argc, argv))
        return runCli(argc, argv);

    // libmpv renders with OpenGL, so the scene graph must use it too.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QGuiApplication app(argc, argv);
    app.setApplicationName("multiview");
    app.setApplicationVersion("0.1.0");

    // Matches the window to multiview.desktop, so the compositor (Wayland
    // app_id) and the launcher pick up the installed icon.
    app.setDesktopFileName("multiview");
    app.setWindowIcon(QIcon::fromTheme("multiview"));

    // libmpv parses numbers with the C locale and refuses to start otherwise.
    std::setlocale(LC_NUMERIC, "C");

    QQuickStyle::setStyle("Material");
    qmlRegisterType<MpvItem>("Multiview", 1, 0, "MpvVideo");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    HdHomeRun hdhomerun;
    QObject::connect(&backend, &Backend::hdhomerunAddressChanged, &hdhomerun,
                     [&] { hdhomerun.setAddress(backend.hdhomerunAddress()); });
    hdhomerun.setAddress(backend.hdhomerunAddress());
    hdhomerun.setPolling(true);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("hdhomerun", &hdhomerun);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    const int result = app.exec();
    backend.save();
    return result;
}
