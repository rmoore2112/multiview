#include "cli.h"

#include "backend.h"
#include "hdhomerun.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QTimer>

#include <cstring>

namespace {

const char *const commands[] = {"lineup", "status", "presets", "help", "--help", "-h", "--version", "-v"};

void usage(QTextStream &out) {
    out << "Usage: multiview [open]               Open the grid\n"
           "       multiview lineup [--json]      List the tuner's channels\n"
           "       multiview status [--json]      Show the tuner and the saved grid\n"
           "       multiview presets [--json]     List saved presets\n"
           "Options: --address <host>  use this HDHomeRun instead of the saved one\n";
}

} // namespace

bool isCliCommand(int argc, char *argv[]) {
    if (argc < 2)
        return false;
    for (const char *command : commands)
        if (std::strcmp(argv[1], command) == 0)
            return true;
    return false;
}

int runCli(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    app.setApplicationName("multiview");
    app.setApplicationVersion("0.1.0");
    QTextStream out(stdout), err(stderr);

    QCommandLineParser parser;
    parser.addPositionalArgument("command", "lineup or status");
    QCommandLineOption json("json", "Print JSON.");
    QCommandLineOption address("address", "HDHomeRun address.", "host");
    parser.addOptions({json, address});
    parser.process(app);

    const QString command = parser.positionalArguments().value(0);
    if (command == "--version" || command == "-v" || QString(argv[1]) == "--version") {
        out << "multiview " << app.applicationVersion() << "\n";
        return 0;
    }
    if (command == "presets") {
        // Presets live in the config file; no tuner needed.
        Backend backend;
        if (parser.isSet(json)) {
            out << QJsonDocument(QJsonArray::fromVariantList(backend.presets())).toJson();
        } else if (backend.presets().isEmpty()) {
            out << "No presets saved\n";
        } else {
            for (const QVariant &value : backend.presets()) {
                const QVariantMap preset = value.toMap();
                out << preset.value("name").toString() << (preset.value("isDefault").toBool() ? " (default)" : "") << ": "
                    << preset.value("summary").toString() << "\n";
            }
        }
        return 0;
    }
    if (command != "lineup" && command != "status") {
        usage(out);
        return command == "help" || command.isEmpty() ? 0 : 1;
    }

    Backend backend;
    HdHomeRun tuner;
    QEventLoop loop;
    QObject::connect(&tuner, &HdHomeRun::refreshed, &loop, &QEventLoop::quit);
    tuner.setAddress(parser.isSet(address) ? parser.value(address) : backend.hdhomerunAddress());
    if (tuner.loading())
        loop.exec();

    if (!tuner.error().isEmpty()) {
        err << tuner.error() << "\n";
        return 1;
    }

    if (command == "lineup") {
        if (parser.isSet(json)) {
            out << QJsonDocument(QJsonArray::fromVariantList(tuner.channels())).toJson();
        } else {
            for (const QVariant &value : tuner.channels()) {
                const QVariantMap channel = value.toMap();
                QStringList notes;
                if (channel.value("drm").toBool()) notes << "DRM";
                if (channel.value("silent").toBool()) notes << "no audio";
                out << channel.value("number").toString().leftJustified(7) << channel.value("name").toString().leftJustified(12)
                    << channel.value("videoCodec").toString().leftJustified(7)
                    << (notes.isEmpty() ? QString() : "(" + notes.join(", ") + ")") << "  "
                    << channel.value("url").toString() << "\n";
            }
        }
        return 0;
    }

    // Status also reports busy tuners, which needs one more request.
    QTimer::singleShot(0, &tuner, [&] { tuner.setPolling(true); });
    QObject::connect(&tuner, &HdHomeRun::tunersChanged, &loop, &QEventLoop::quit);
    QTimer::singleShot(1500, &loop, &QEventLoop::quit);
    loop.exec();

    QJsonArray tiles;
    for (const Tile &tile : backend.tiles())
        tiles.append(QJsonObject::fromVariantMap(tile.toMap()));
    if (parser.isSet(json)) {
        const QJsonObject status{{"address", tuner.address()}, {"device", tuner.deviceName()},
                                 {"tuners", tuner.tunerCount()}, {"tunersInUse", tuner.tunersInUse()},
                                 {"channels", tuner.channels().size()}, {"tiles", tiles},
                                 {"defaultPreset", backend.defaultPreset()}};
        out << QJsonDocument(status).toJson();
    } else {
        out << tuner.deviceName() << " at " << tuner.address() << ": " << tuner.channels().size() << " channels, "
            << tuner.tunersInUse() << " of " << tuner.tunerCount() << " tuners in use\n";
        out << "Grid: " << backend.count() << " tiles"
            << (backend.defaultPreset().isEmpty() ? QString() : ", opens with preset \"" + backend.defaultPreset() + "\"") << "\n";
        for (const Tile &tile : backend.tiles())
            out << "  " << (tile.number.isEmpty() ? QString() : tile.number + " ") << tile.name << "  " << tile.url << "\n";
    }
    return 0;
}
