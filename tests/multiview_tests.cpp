#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "hdhomerun.h"
#include "playlist.h"
#include "server.h"
#include <QSignalSpy>
#include "theme.h"
#include "translator.h"

class MultiviewTests : public QObject {
    Q_OBJECT

private slots:
    void tilesAddReplaceRemoveAndUndo()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("multiview.json"));
        QCOMPARE(backend.addTile({{"url", "http://tuner/auto/v3.1"}, {"number", "3.1"}, {"name", "One"}}), 0);
        QCOMPARE(backend.addTile({{"url", "http://tuner/auto/v9.1"}, {"number", "9.1"}, {"name", "Nine"}}), 1);
        QCOMPARE(backend.addTile({{"url", ""}}), -1);
        QCOMPARE(backend.count(), 2);

        // Replacing a tile updates its row in place, so its delegate survives.
        QSignalSpy changed(&backend, &QAbstractItemModel::dataChanged);
        QSignalSpy removed(&backend, &QAbstractItemModel::rowsRemoved);
        backend.replaceTile(1, {{"url", "http://tuner/auto/v16.1"}, {"number", "16.1"}, {"name", "Sixteen"}});
        QCOMPARE(changed.count(), 1);
        QCOMPARE(removed.count(), 0);
        QCOMPARE(backend.tile(1).value("number").toString(), QString("16.1"));

        backend.removeTile(0);
        QCOMPARE(backend.count(), 1);
        QCOMPARE(backend.tile(0).value("name").toString(), QString("Sixteen"));

        backend.undo();
        QCOMPARE(backend.count(), 2);
        QCOMPARE(backend.tile(0).value("name").toString(), QString("One"));
        backend.undo();
        QCOMPARE(backend.tile(1).value("name").toString(), QString("Nine"));
        backend.redo();
        QCOMPARE(backend.tile(1).value("name").toString(), QString("Sixteen"));
        QVERIFY(backend.canRedo());
    }

    void tilesMoveWithoutRecreating()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("multiview.json"));
        for (const char *name : {"a", "b", "c"})
            backend.addTile({{"url", QString("http://x/") + name}, {"name", name}});
        QSignalSpy moved(&backend, &QAbstractItemModel::rowsMoved);
        QSignalSpy removed(&backend, &QAbstractItemModel::rowsRemoved);
        backend.moveTile(0, 2);
        QCOMPARE(moved.count(), 1);
        QCOMPARE(removed.count(), 0);
        QCOMPARE(backend.tile(2).value("name").toString(), QString("a"));
        QCOMPARE(backend.tile(0).value("name").toString(), QString("b"));
        backend.undo();
        QCOMPARE(backend.tile(0).value("name").toString(), QString("a"));
    }

    void tilesSwapWithoutRecreating()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("multiview.json"));
        for (const char *name : {"a", "b", "c", "d"})
            backend.addTile({{"url", QString("http://x/") + name}, {"name", name}});
        QSignalSpy removed(&backend, &QAbstractItemModel::rowsRemoved);
        QSignalSpy changed(&backend, &QAbstractItemModel::dataChanged);
        backend.swapTiles(3, 0);
        QCOMPARE(removed.count(), 0);
        QCOMPARE(changed.count(), 0);
        auto names = [&] {
            QString out;
            for (int i = 0; i < backend.count(); ++i)
                out += backend.tile(i).value("name").toString();
            return out;
        };
        QCOMPARE(names(), QString("dbca"));
        backend.swapTiles(1, 2);
        QCOMPARE(names(), QString("dcba"));
        backend.undo();
        backend.undo();
        QCOMPARE(names(), QString("abcd"));
    }

    void presetsSaveLoadAndDelete()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("multiview.json"));
        QVERIFY(!backend.savePreset("Empty"));
        backend.addTile({{"url", "http://x/a"}, {"number", "3.1"}, {"name", "One"}});
        backend.addTile({{"url", "http://x/b"}, {"name", "Two"}});
        QVERIFY(backend.savePreset("  News  "));
        QVERIFY(backend.hasPreset("News"));
        QCOMPARE(backend.presets().size(), 1);
        const QVariantMap preset = backend.presets().first().toMap();
        QCOMPARE(preset.value("count").toInt(), 2);
        QCOMPARE(preset.value("summary").toString(), QString("3.1 One · Two"));

        backend.removeTile(0);
        QVERIFY(backend.loadPreset("News"));
        QCOMPARE(backend.count(), 2);
        // Loading is an ordinary edit, so it can be undone.
        backend.undo();
        QCOMPARE(backend.count(), 1);
        QVERIFY(!backend.loadPreset("Missing"));

        backend.setDefaultPreset("Missing");
        QVERIFY(backend.defaultPreset().isEmpty());
        backend.setDefaultPreset("News");
        QCOMPARE(backend.defaultPreset(), QString("News"));
        backend.deletePreset("News");
        QVERIFY(backend.presets().isEmpty());
        QVERIFY(backend.defaultPreset().isEmpty());
    }

    void defaultPresetOpensAtLaunch()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("multiview.json");
        {
            Backend backend(path);
            backend.addTile({{"url", "http://x/a"}, {"name", "Sports"}});
            backend.savePreset("Game day");
            backend.addTile({{"url", "http://x/b"}, {"name", "Other"}});
            backend.savePreset("Both");
        }
        {
            // Without a default, the last grid comes back.
            Backend backend(path);
            QCOMPARE(backend.count(), 2);
            QCOMPARE(backend.presets().size(), 2);
            backend.setDefaultPreset("Game day");
            backend.addTile({{"url", "http://x/c"}, {"name", "Third"}});
        }
        Backend restored(path);
        QCOMPARE(restored.defaultPreset(), QString("Game day"));
        QCOMPARE(restored.count(), 1);
        QCOMPARE(restored.tile(0).value("name").toString(), QString("Sports"));
    }

    void puttingAwayKeepsTheLastGrid()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("multiview.json");
        {
            Backend backend(path);
            backend.putAway();
            QVERIFY(backend.lastGrid().isEmpty());
            backend.addTile({{"url", "http://x/a"}, {"name", "A"}});
            backend.putAway();
            QCOMPARE(backend.count(), 0);
            QCOMPARE(backend.lastGrid().size(), 1);
        }
        // Quitting from the menu, twice over, loses nothing.
        for (int i = 0; i < 2; ++i) {
            Backend backend(path);
            QCOMPARE(backend.count(), 1);
            backend.putAway();
        }
        Backend backend(path);
        backend.putAway();
        backend.setTiles(backend.lastGrid());
        QCOMPARE(backend.tile(0).value("name").toString(), QString("A"));
    }

    void addUrlNamesTheTile()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("multiview.json"));
        QCOMPARE(backend.addUrl("https://example.com/live/news.m3u8"), 0);
        QCOMPARE(backend.tile(0).value("name").toString(), QString("news.m3u8"));
        QCOMPARE(backend.addUrl("rtsp://camera.local"), 1);
        QCOMPARE(backend.tile(1).value("name").toString(), QString("camera.local"));
        QCOMPARE(backend.addUrl("   "), -1);
    }

    void settingsPersist()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("sub/multiview.json");
        {
            Backend backend(path);
            QCOMPARE(backend.hdhomerunAddress(), QString("192.168.7.20"));
            backend.addTile({{"url", "http://tuner/auto/v3.1"}, {"number", "3.1"}, {"name", "One"}, {"silent", true}});
            backend.setVolume(70);
            backend.setMuted(true);
            backend.setHdhomerunAddress("10.0.0.5");
            backend.setPlaylistUrl(" http://iptv/output/m3u ");
        }
        Backend restored(path);
        QCOMPARE(restored.count(), 1);
        QCOMPARE(restored.tile(0).value("silent").toBool(), true);
        QCOMPARE(restored.volume(), 70);
        QVERIFY(restored.muted());
        QCOMPARE(restored.hdhomerunAddress(), QString("10.0.0.5"));
        QCOMPARE(restored.playlistUrl(), QString("http://iptv/output/m3u"));
    }

    void failuresAreExplained()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("multiview.json"));
        QCOMPARE(backend.describeFailure("http: HTTP error 503 Service Unavailable"),
                 QString("All tuners are busy, or the channel has no signal"));
        QCOMPARE(backend.describeFailure("Connection refused"), QString("Can't reach the stream"));
        QCOMPARE(backend.describeFailure("something odd"), QString("something odd"));
    }

    void lineupParses()
    {
        const QByteArray json = R"([{"GuideNumber":"3.1","GuideName":"WBTV-DT","VideoCodec":"MPEG2","AudioCodec":"AC3","HD":1,"URL":"http://t:5004/auto/v3.1"}, {"GuideNumber":"103.1","GuideName":"WBTV","VideoCodec":"HEVC","AudioCodec":"AC4","HD":1,"DRM":1,"URL":"http://t:5004/auto/v103.1"}, {"GuideNumber":"146.1","GuideName":"WJZY","VideoCodec":"HEVC","AudioCodec":"AC4","URL":"http://t:5004/auto/v146.1"}, {"GuideNumber":"0.0","GuideName":"broken"}])";
        QString error;
        const QVariantList channels = HdHomeRun::parseLineup(json, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(channels.size(), 3);
        QVERIFY(channels[0].toMap().value("hd").toBool());
        QVERIFY(channels[0].toMap().value("playable").toBool());
        QVERIFY(!channels[1].toMap().value("playable").toBool());
        QVERIFY(channels[2].toMap().value("silent").toBool());
        HdHomeRun::parseLineup("{nope", &error);
        QVERIFY(!error.isEmpty());
    }

    void playlistParses()
    {
        const QByteArray m3u = "#EXTM3U x-tvg-url=\"http://iptv/epg\"\r\n"
            "#EXTINF:-1 tvg-id=\"a\" tvg-name=\"News\" tvg-chno=\"101\" group-title=\"News, Local\",News, Live\r\n"
            "#EXTVLCOPT:http-user-agent=x\r\n"
            "http://iptv/proxy/ts/stream/abc\r\n\r\n"
            "#EXTINF:-1 tvg-name=\"Sports\",\n/stream/2?a=1&b=2\n"
            "http://iptv/bare.ts\n";
        QString error;
        const QVariantList channels = Playlist::parse(m3u, QUrl("http://iptv/output/m3u"), &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(channels.size(), 3);
        QCOMPARE(channels[0].toMap().value("number").toString(), QString("101"));
        QCOMPARE(channels[0].toMap().value("name").toString(), QString("News, Live"));
        QCOMPARE(channels[0].toMap().value("url").toString(), QString("http://iptv/proxy/ts/stream/abc"));
        QCOMPARE(channels[1].toMap().value("name").toString(), QString("Sports"));
        QCOMPARE(channels[1].toMap().value("url").toString(), QString("http://iptv/stream/2?a=1&b=2"));
        QCOMPARE(channels[2].toMap().value("name").toString(), QString("bare.ts"));
        QVERIFY(channels[2].toMap().value("number").toString().isEmpty());
        QCOMPARE(HdHomeRun::adjacentIn(channels, "http://iptv/bare.ts", 1).value("number").toString(), QString("101"));

        QVERIFY(Playlist::parse("{\"error\": \"Forbidden\"}", {}, &error).isEmpty());
        QVERIFY(!error.isEmpty());
        error.clear();
        QVERIFY(Playlist::parse("#EXTM3U\n#EXT-X-VERSION:3\n#EXTINF:6,\nseg0.ts\n", {}, &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void serverAddressesAndIds()
    {
        QCOMPARE(Server::baseUrl("10.0.0.2"), QString("http://10.0.0.2:8791"));
        QCOMPARE(Server::baseUrl(" 10.0.0.2:80/ "), QString("http://10.0.0.2:80"));
        QCOMPARE(Server::baseUrl("http://multiview.home.arpa/"), QString("http://multiview.home.arpa"));
        QVERIFY(Server::baseUrl("  ").isEmpty());
        // Ids match the server's: a channel number, or a hash of the path.
        QCOMPARE(Server::idFromUrl("http://192.168.7.20:5004/auto/v3.1"), QString("hd:3.1"));
        QCOMPARE(Server::idFromUrl("http://a:9191/proxy/ts/stream/abc"), Server::idFromUrl("http://b/proxy/ts/stream/abc"));
        QCOMPARE(Server::idFromUrl("http://a/x"), QString("tv:629e2b1dc0b2"));
        QVERIFY(Server::idFromUrl("rtsp://camera").isEmpty());
    }

    void serverListsParse()
    {
        const QVariantList channels = Server::parseChannels(
            R"([{"id":"hd:3.1","number":"3.1","name":"WBTV","source":"Antenna","audio":true,"art":"hd:3.1"},
                {"id":"tv:ab","number":"","name":"News","source":"Playlist","audio":false,"art":null}, {"name":"broken"}])", "http://s:1");
        QCOMPARE(channels.size(), 2);
        QCOMPARE(channels[0].toMap().value("url").toString(), QString("http://s:1/api/play?id=hd:3.1"));
        QCOMPARE(channels[0].toMap().value("logo").toString(), QString("hd:3.1"));
        QVERIFY(channels[1].toMap().value("silent").toBool());
        QVERIFY(channels[1].toMap().value("logo").toString().isEmpty());

        const QVariantList library = Server::parseLibrary(
            R"([{"title":"Next up","items":[{"id":"jf:a","name":"A","year":null,"art":null},{"id":"jf:b","name":"B","year":1999}]},
                {"title":"Library","items":[{"id":"jf:c","name":"C","folder":true}]}])");
        QCOMPARE(library.size(), 3);
        QCOMPARE(library[0].toMap().value("heading").toString(), QString("Next up"));
        QVERIFY(library[1].toMap().value("heading").toString().isEmpty());
        QCOMPARE(library[1].toMap().value("year").toInt(), 1999);
        QCOMPARE(library[2].toMap().value("heading").toString(), QString("Library"));
        QVERIFY(Server::parseLibrary("nope").isEmpty());
    }

    void serverTakesOverItsOwnChannels()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("multiview.json");
        {
            Backend backend(path);
            backend.addTile({{"url", "http://tuner:5004/auto/v3.1"}, {"number", "3.1"}, {"name", "One"}});
            backend.addTile({{"url", "rtsp://camera"}, {"name", "Camera"}});
            backend.savePreset("Mine");
            backend.setServerAddress("10.0.0.1");
            backend.setLogos(false);
            backend.setResolver([](const Tile &tile) {
                Tile adopted = tile;
                if (Server::idFromUrl(tile.url) == "hd:3.1" || tile.id == "hd:3.1") {
                    adopted.id = "hd:3.1";
                    adopted.url = "http://server/api/play?id=hd:3.1";
                }
                return adopted;
            });
            const bool couldUndo = backend.canUndo();
            backend.resolve();
            QCOMPARE(backend.canUndo(), couldUndo);
            QCOMPARE(backend.tile(0).value("url").toString(), QString("http://server/api/play?id=hd:3.1"));
            QCOMPARE(backend.tile(1).value("url").toString(), QString("rtsp://camera"));
            // A preset saved before there was a server goes through it too.
            backend.removeTile(1);
            QVERIFY(backend.loadPreset("Mine"));
            QCOMPARE(backend.tileMaps().at(0).toMap().value("id").toString(), QString("hd:3.1"));
            QCOMPARE(backend.count(), 2);
            backend.setTiles({QVariantMap{{"url", "http://x/a"}, {"name", "A"}}});
            QCOMPARE(backend.count(), 1);
            backend.undo();
            QCOMPARE(backend.count(), 2);
        }
        Backend restored(path);
        QCOMPARE(restored.serverAddress(), QString("10.0.0.1"));
        QVERIFY(!restored.logos());
        QCOMPARE(restored.tile(0).value("id").toString(), QString("hd:3.1"));
        QVERIFY(!restored.tile(1).contains("id"));
    }

    void serverSaysWhyTheTvCant()
    {
        Server server;
        QVERIFY(!server.whyNot({QVariantMap{{"id", "hd:3.1"}}}).isEmpty());
        QSignalSpy failed(&server, &Server::failed);
        server.send({QVariantMap{{"id", "hd:3.1"}}}, 0, {});
        QCOMPARE(failed.count(), 1);
        QVERIFY(!server.sending());
        QVERIFY(server.playUrl("hd:3.1").isEmpty());
    }

    void tunerStatusCountsBusyTuners()
    {
        QCOMPARE(HdHomeRun::parseTunersInUse(R"([{"Resource":"tuner0"},{"Resource":"tuner1","VctNumber":"3.2","TargetIP":"1.2.3.4"}])"), 1);
        QCOMPARE(HdHomeRun::parseTunersInUse("garbage"), -1);
        QCOMPARE(HdHomeRun::normalizeAddress(" http://192.168.7.20/ "), QString("192.168.7.20"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(MultiviewTests)
#include "multiview_tests.moc"
