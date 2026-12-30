import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Jellyfin's movies, shows and recordings, as the server lists them.
ListView {
    id: view
    clip: true
    model: server.library
    highlightMoveDuration: 0
    ScrollBar.vertical: ScrollBar {}

    // The folders that were opened to get here, each {id, name}.
    property var trail: []
    property string search: ""
    signal chosen(var entry)

    function load() {
        server.browse(search === "" && trail.length > 0 ? trail[trail.length - 1].id : "", search)
    }
    function reset() {
        trail = []
        search = ""
        load()
    }
    function open(entry) {
        if (!entry)
            return
        if (!entry.folder) {
            chosen(entry)
            return
        }
        trail = trail.concat([{ id: entry.id, name: entry.name }])
        load()
    }
    function back() {
        trail = trail.slice(0, -1)
        load()
    }
    function clock(seconds) {
        var minutes = Math.round(seconds / 60)
        return minutes >= 60 ? qsTr("%1 h %2 min").arg(Math.floor(minutes / 60)).arg(minutes % 60) : qsTr("%1 min").arg(minutes)
    }
    onModelChanged: currentIndex = 0

    delegate: Column {
        id: row
        required property var modelData
        required property int index
        width: ListView.view.width

        Label {
            visible: row.modelData.heading !== "" && view.trail.length === 0
            text: row.modelData.heading === "Continue watching" ? qsTr("Continue watching")
                : row.modelData.heading === "Next up" ? qsTr("Next up")
                : row.modelData.heading === "Library" ? qsTr("Library") : row.modelData.heading
            color: "#909098"
            font.pixelSize: 12
            font.weight: Font.DemiBold
            topPadding: 10
            bottomPadding: 4
        }
        ItemDelegate {
            width: parent.width
            highlighted: row.ListView.isCurrentItem
            onClicked: view.open(row.modelData)

            contentItem: RowLayout {
                spacing: 12
                Rectangle {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 60
                    color: "#26262c"
                    radius: Math.min(3, theme.radius)
                    Image {
                        anchors.fill: parent
                        source: server.artUrl(row.modelData.art)
                        sourceSize.height: 120
                        fillMode: Image.PreserveAspectCrop
                        clip: true
                        asynchronous: true
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label {
                        Layout.fillWidth: true
                        text: row.modelData.name
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: {
                            var parts = []
                            if (row.modelData.year > 0)
                                parts.push(row.modelData.year)
                            if (row.modelData.seconds > 0 && !row.modelData.folder)
                                parts.push(view.clock(row.modelData.seconds))
                            if (row.modelData.position > 0 && row.modelData.seconds > 0)
                                parts.push(qsTr("%1 left").arg(view.clock(row.modelData.seconds - row.modelData.position)))
                            else if (row.modelData.played)
                                parts.push(qsTr("Watched"))
                            return parts.join(" · ")
                        }
                        color: "#909098"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
                Label {
                    visible: row.modelData.folder
                    text: "›"
                    color: "#909098"
                    font.pixelSize: 20
                }
            }
        }
    }

    Label {
        anchors.centerIn: parent
        width: parent.width - 40
        visible: view.count === 0
        text: server.libraryLoading ? qsTr("Loading…") : server.libraryError ? server.libraryError : qsTr("Nothing here")
        color: server.libraryError ? "#ff8a80" : "#808088"
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }
}
