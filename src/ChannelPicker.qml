import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: picker
    objectName: "channelPicker"
    // -1 adds a tile; otherwise the index of the tile being changed.
    property int replaceIndex: -1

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

    readonly property var filtered: {
        var query = search.text.trim().toLowerCase()
        var all = hdhomerun.channels
        if (!query)
            return all
        return all.filter(function (c) {
            return c.number.indexOf(query) === 0 || c.name.toLowerCase().indexOf(query) >= 0
        })
    }

    function choose(channel) {
        if (!channel || !channel.playable)
            return
        var tile = { url: channel.url, number: channel.number, name: channel.name, silent: channel.silent }
        if (replaceIndex >= 0) {
            backend.replaceTile(replaceIndex, tile)
        } else {
            var index = backend.addTile(tile)
            if (index >= 0)
                win.focusIndex = index
        }
        close()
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
        close()
    }

    onOpened: {
        search.text = ""
        customUrl.text = ""
        list.currentIndex = 0
        search.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            text: picker.replaceIndex >= 0 ? qsTr("Change channel") : qsTr("Add a channel")
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        RowLayout {
            Layout.fillWidth: true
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

        TextField {
            id: search
            Keys.onEscapePressed: picker.close()
            Layout.fillWidth: true
            placeholderText: qsTr("Search by number or name")
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onReturnPressed: picker.choose(picker.filtered[list.currentIndex])
            Keys.onEnterPressed: picker.choose(picker.filtered[list.currentIndex])
            onTextChanged: list.currentIndex = 0
        }

        ListView {
            id: list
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
                visible: list.count === 0 && !hdhomerun.loading
                text: hdhomerun.channels.length === 0 ? qsTr("No channels yet") : qsTr("No channel matches")
                color: "#808088"
            }
        }

        TextField {
            id: customUrl
            Keys.onEscapePressed: picker.close()
            Layout.fillWidth: true
            placeholderText: qsTr("Or paste a stream URL (http, rtsp, udp, m3u8)")
            onAccepted: picker.chooseUrl(text)
        }
    }
}
