import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: picker
    objectName: "channelPicker"
    // -1 adds a tile; otherwise the index of the tile being changed.
    property int replaceIndex: -1
    // Making a new grid: stays open for one pick after another.
    property bool building: false

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(600, parent.width - 32)
    height: Math.min(680, parent.height - 32)
    modal: true
    padding: 20
    Material.roundedScale: theme.radius

    background: Rectangle {
        color: "#18181c"
        border.color: "#2a2a30"
        radius: theme.radius
    }
    Overlay.modal: Rectangle { color: "#b0000000" }

    // Showing Jellyfin's library rather than the channels.
    property bool library: false
    onLibraryChanged: {
        search.text = ""
        search.forceActiveFocus()
        if (library)
            shelves.reset()
    }

    // The server lists the tuner's channels and the playlist's by itself.
    readonly property var channels: server.connected ? server.channels : hdhomerun.channels.concat(playlist.channels)
    readonly property var filtered: {
        var query = search.text.trim().toLowerCase()
        var all = channels
        if (!query)
            return all
        return all.filter(function (c) {
            return c.number.indexOf(query) === 0 || c.name.toLowerCase().indexOf(query) >= 0
        })
    }

    function choose(channel) {
        if (!channel || !channel.playable)
            return
        var tile = { url: channel.url, number: channel.number, name: channel.name, silent: channel.silent,
                     id: channel.id || "" }
        place(tile)
    }
    function chooseVideo(entry) {
        place({ url: server.playUrl(entry.id), name: entry.name, silent: !entry.audio, id: entry.id })
    }
    function place(tile) {
        if (replaceIndex >= 0) {
            backend.replaceTile(replaceIndex, tile)
        } else {
            var index = backend.addTile(tile)
            if (index >= 0)
                win.focusIndex = index
        }
        pickedOne()
    }
    function pickedOne() {
        if (!building) {
            close()
            return
        }
        win.focusIndex = 0
        search.text = ""
        customUrl.text = ""
        search.forceActiveFocus()
    }

    function chooseUrl(text) {
        if (!text.trim())
            return
        if (replaceIndex >= 0) {
            backend.replaceTile(replaceIndex, { url: text.trim(), name: text.trim() })
        } else {
            var index = backend.addUrl(text)
            if (index < 0)
                return
            win.focusIndex = index
        }
        pickedOne()
    }

    onClosed: building = false
    onOpened: {
        library = false
        search.text = ""
        customUrl.text = ""
        list.currentIndex = 0
        search.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: picker.building ? backend.count > 0 ? qsTr("New grid: %1 picked").arg(backend.count) : qsTr("New grid")
                    : picker.replaceIndex >= 0 ? qsTr("Change channel") : qsTr("Add a channel")
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Button {
                visible: picker.building && backend.count > 0
                text: qsTr("Done")
                highlighted: true
                focusPolicy: Qt.NoFocus
                onClicked: picker.close()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            TextField {
                Keys.onEscapePressed: picker.close()
                Layout.preferredWidth: 220
                placeholderText: qsTr("Multiview server address")
                text: backend.serverAddress
                onAccepted: {
                    if (text.trim() === backend.serverAddress)
                        server.refresh()
                    backend.serverAddress = text
                    search.forceActiveFocus()
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: server.error ? "#ff8a80" : "#b0b0b8"
                text: server.error ? server.error
                    : server.connected ? hdhomerun.deviceName
                        ? qsTr("%1 channels · %2 of %3 tuners in use").arg(server.channels.length).arg(hdhomerun.tunersInUse).arg(hdhomerun.tunerCount)
                        : qsTr("%1 channels").arg(server.channels.length)
                    : server.loading ? qsTr("Connecting…") : qsTr("Optional: adds the TV, Jellyfin and shared grids")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !server.connected
            spacing: 12

            TextField {
                id: address
                Keys.onEscapePressed: picker.close()
                Layout.preferredWidth: 220
                placeholderText: qsTr("HDHomeRun address")
                text: backend.hdhomerunAddress
                onAccepted: {
                    if (text.trim() === backend.hdhomerunAddress)
                        hdhomerun.refresh()
                    backend.hdhomerunAddress = text
                    search.forceActiveFocus()
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: hdhomerun.error ? "#ff8a80" : "#b0b0b8"
                text: hdhomerun.loading ? qsTr("Connecting…")
                    : hdhomerun.error ? hdhomerun.error
                    : qsTr("%1 · %2 of %3 tuners in use").arg(hdhomerun.deviceName).arg(hdhomerun.tunersInUse).arg(hdhomerun.tunerCount)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !server.connected
            spacing: 12

            TextField {
                id: playlistUrl
                Keys.onEscapePressed: picker.close()
                Layout.preferredWidth: 220
                placeholderText: qsTr("M3U playlist URL")
                text: backend.playlistUrl
                onAccepted: {
                    if (text.trim() === backend.playlistUrl)
                        playlist.refresh()
                    backend.playlistUrl = text
                    search.forceActiveFocus()
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: playlist.error ? "#ff8a80" : "#b0b0b8"
                text: playlist.loading ? qsTr("Connecting…")
                    : playlist.error ? playlist.error
                    : backend.playlistUrl ? qsTr("%1 channels").arg(playlist.channels.length) : ""
            }
        }

        RowLayout {
            visible: server.jellyfin
            spacing: 8
            Button {
                text: qsTr("Channels")
                flat: picker.library
                highlighted: !picker.library
                focusPolicy: Qt.NoFocus
                onClicked: picker.library = false
            }
            Button {
                text: qsTr("Movies & shows").replace("&", "&&")   // a single one marks a mnemonic
                flat: !picker.library
                highlighted: picker.library
                focusPolicy: Qt.NoFocus
                onClicked: picker.library = true
            }
        }
        Shortcut {
            sequence: "Ctrl+Tab"
            enabled: picker.opened && server.jellyfin
            onActivated: picker.library = !picker.library
        }

        TextField {
            id: search
            Keys.onEscapePressed: picker.close()
            Layout.fillWidth: true
            placeholderText: picker.library ? qsTr("Search movies and shows") : qsTr("Search by number or name")
            readonly property ListView target: picker.library ? shelves : list
            function choose() {
                if (picker.library)
                    shelves.open(server.library[shelves.currentIndex])
                else
                    picker.choose(picker.filtered[list.currentIndex])
            }
            Keys.onDownPressed: target.incrementCurrentIndex()
            Keys.onUpPressed: target.decrementCurrentIndex()
            Keys.onReturnPressed: choose()
            Keys.onEnterPressed: choose()
            // With nothing typed, Backspace leaves the folder.
            Keys.onPressed: function (event) {
                if (event.key === Qt.Key_Backspace && text === "" && picker.library && shelves.trail.length > 0) {
                    shelves.back()
                    event.accepted = true
                }
            }
            onTextChanged: {
                list.currentIndex = 0
                if (picker.library)
                    typing.restart()
            }
            Timer {
                id: typing
                interval: 300
                onTriggered: {
                    if (!picker.library || search.text.trim() === shelves.search)
                        return
                    shelves.search = search.text.trim()
                    shelves.load()
                }
            }
        }

        Button {
            visible: picker.library && shelves.trail.length > 0 && shelves.search === ""
            flat: true
            focusPolicy: Qt.NoFocus
            text: "‹ " + (shelves.trail.length > 0 ? shelves.trail[shelves.trail.length - 1].name : "")
            onClicked: shelves.back()
        }

        LibraryView {
            id: shelves
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: picker.library
            onChosen: function (entry) { picker.chooseVideo(entry) }
        }

        ListView {
            id: list
            visible: !picker.library
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: picker.filtered
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}

            delegate: ItemDelegate {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                enabled: modelData.playable
                highlighted: ListView.isCurrentItem
                onClicked: picker.choose(modelData)

                contentItem: RowLayout {
                    spacing: 12
                    Label {
                        text: row.modelData.number
                        color: row.enabled ? theme.accent : "#606068"
                        font.weight: Font.DemiBold
                        Layout.preferredWidth: 52
                    }
                    Image {
                        visible: !!row.modelData.logo
                        source: row.modelData.logo ? server.artUrl(row.modelData.logo) : ""
                        sourceSize.height: 48
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 24
                    }
                    Label {
                        text: row.modelData.name
                        color: row.enabled ? "white" : "#606068"
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Label {
                        text: !row.modelData.playable ? qsTr("Encrypted")
                            : row.modelData.silent ? qsTr("No audio") : ""
                        visible: text !== ""
                        color: "#909098"
                        font.pixelSize: 11
                    }
                    Label {
                        text: row.modelData.videoCodec === "MPEG2" ? "MPEG-2" : row.modelData.videoCodec
                        color: "#909098"
                        font.pixelSize: 11
                    }
                    Label {
                        text: "HD"
                        visible: row.modelData.hd
                        color: "#909098"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                visible: list.count === 0 && !server.loading && (server.connected || !hdhomerun.loading && !playlist.loading)
                text: picker.channels.length === 0 ? qsTr("No channels yet") : qsTr("No channel matches")
                color: "#808088"
            }
        }

        TextField {
            id: customUrl
            visible: !picker.library
            Keys.onEscapePressed: picker.close()
            Layout.fillWidth: true
            placeholderText: qsTr("Or paste a stream URL (http, rtsp, udp, m3u8)")
            onAccepted: picker.chooseUrl(text)
        }
    }
}
