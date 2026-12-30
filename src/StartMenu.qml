import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// What to watch, asked while the grid is empty: nothing plays, and no tuner is
// taken, until something is picked.
Item {
    id: menu

    signal oneChannel()
    signal newGrid()
    signal started()

    readonly property var entries: {
        var list = [
            { kind: "channel", title: qsTr("One channel"), detail: qsTr("Pick a channel or a video and watch it full size"), tiles: [] },
            { kind: "grid", title: qsTr("New grid"), detail: qsTr("Pick several to watch side by side"), tiles: [] }
        ]
        if (backend.lastGrid.length > 0)
            list.push({ kind: "last", title: qsTr("Carry on"), detail: names(backend.lastGrid), tiles: backend.lastGrid })
        var saved = server.presets.concat(backend.presets)
        for (var i = 0; i < saved.length; ++i)
            list.push({ kind: "preset", title: saved[i].name, detail: saved[i].summary, tiles: saved[i].tiles || [],
                        shared: !!saved[i].shared, heading: i === 0 ? qsTr("Saved grids") : "" })
        return list
    }
    function names(tiles) {
        return tiles.map(function (t) { return t.number ? t.number + " " + t.name : t.name }).join(" · ")
    }
    function move(step) {
        list.currentIndex = Math.max(0, Math.min(list.count - 1, list.currentIndex + step))
    }
    function choose(entry) {
        if (!entry)
            return
        if (entry.kind === "channel") {
            oneChannel()
        } else if (entry.kind === "grid") {
            newGrid()
        } else {
            if (entry.kind === "last")
                backend.setTiles(backend.lastGrid)
            else if (entry.shared)
                backend.setTiles(server.presetTiles(entry.title))
            else
                backend.loadPreset(entry.title)
            started()
        }
    }
    function chooseCurrent() { choose(entries[list.currentIndex]) }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 48)
        height: Math.min(implicitHeight, parent.height - 32)
        spacing: 16

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("What would you like to watch?")
            font.pixelSize: 28
            font.weight: Font.DemiBold
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: contentHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            // Saved grids arrive with the server's answer; that must not move
            // the choice, as a new list of entries otherwise would.
            model: menu.entries.length
            ScrollBar.vertical: ScrollBar { policy: list.contentHeight > list.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

            delegate: Column {
                id: row
                required property int index
                readonly property var entry: menu.entries[index] || ({ tiles: [], title: "", detail: "" })
                width: ListView.view.width

                Label {
                    visible: !!row.entry.heading
                    text: row.entry.heading || ""
                    color: "#909098"
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    topPadding: 14
                    bottomPadding: 4
                    leftPadding: 4
                }
                ItemDelegate {
                    id: button
                    width: parent.width
                    focusPolicy: Qt.NoFocus
                    onClicked: menu.choose(row.entry)
                    background: Rectangle {
                        color: button.hovered || row.ListView.isCurrentItem ? "#26262c" : "#18181c"
                        border.color: row.ListView.isCurrentItem ? theme.accent : "#2a2a30"
                        border.width: row.ListView.isCurrentItem ? 2 : 1
                        radius: theme.radius
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            RowLayout {
                                spacing: 8
                                Label {
                                    text: row.entry.title
                                    font.pixelSize: 16
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: list.width * 0.5
                                }
                                Label {
                                    visible: !!row.entry.shared
                                    text: qsTr("Shared with the TV")
                                    color: theme.accent
                                    font.pixelSize: 11
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: row.entry.detail
                                color: "#909098"
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                        Repeater {
                            model: row.entry.tiles.slice(0, 4)
                            Image {
                                required property var modelData
                                visible: status === Image.Ready
                                source: server.channels ? server.logoUrl(modelData.id || "") : ""
                                asynchronous: true
                                mipmap: true
                                Layout.preferredWidth: 49
                                Layout.preferredHeight: 28
                            }
                        }
                    }
                }
                Item { width: 1; height: 8 }
            }
        }

        Label {
            Layout.fillWidth: true
            readonly property string problem: backend.serverAddress !== "" ? server.error
                : hdhomerun.deviceName ? "" : hdhomerun.error
            text: problem !== "" ? problem
                : server.connected ? qsTr("Connected to the server with %1 channels").arg(server.channels.length)
                : backend.serverAddress !== "" ? qsTr("Connecting…")
                : hdhomerun.deviceName ? qsTr("%1 found with %2 channels").arg(hdhomerun.deviceName).arg(hdhomerun.channels.length)
                : qsTr("Looking for the tuner…")
            color: problem !== "" ? "#ff8a80" : "#808088"
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }
        Label {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Arrows and Enter to choose, ? for all shortcuts")
            color: "#808088"
            font.pixelSize: 12
        }
    }
}
