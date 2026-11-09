import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Multiview

Rectangle {
    id: tile
    color: "black"

    property string streamUrl
    property string channelNumber
    property string channelName
    property bool noAudio: false
    property bool focused: false
    property bool showFocus: true
    property alias muted: video.muted
    property alias volume: video.volume

    // Set by the grid while a tile is dragged: this one is being carried, or
    // would trade places with it on release.
    property bool dragging: false
    property bool dropTarget: false

    signal activated()
    signal dragMoved(point scenePosition)
    signal dragFinished(bool cancelled)
    signal toggleMaximize()
    signal changeRequested()
    signal removeRequested()

    readonly property bool hovered: hover.hovered

    MpvVideo {
        id: video
        anchors.fill: parent
        source: tile.streamUrl
    }

    HoverHandler { id: hover }
    TapHandler {
        onTapped: tile.activated()
        onDoubleTapped: tile.toggleMaximize()
    }
    // The tile itself stays put; the grid follows the pointer and shows where
    // it will land, so the video never jumps around mid-drag.
    DragHandler {
        id: drag
        target: null
        onCentroidChanged: if (active) tile.dragMoved(centroid.scenePosition)
        onActiveChanged: if (!active) tile.dragFinished(false)
        onCanceled: tile.dragFinished(true)
    }
    opacity: dragging ? 0.45 : 1

    // The channel label shows when the tile is new, hovered, or just focused,
    // then gets out of the way of the picture.
    Timer { id: labelTimer; interval: 3000; running: true }
    onFocusedChanged: if (focused) labelTimer.restart()
    onStreamUrlChanged: labelTimer.restart()

    Rectangle {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 10
        width: labelRow.implicitWidth + 20
        height: labelRow.implicitHeight + 10
        radius: Math.min(4, theme.radius)
        color: "#c0101014"
        opacity: labelTimer.running || tile.hovered || video.status !== MpvVideo.Playing ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        RowLayout {
            id: labelRow
            anchors.centerIn: parent
            spacing: 8
            Label {
                visible: tile.channelNumber !== ""
                text: tile.channelNumber
                color: theme.accent
                font.weight: Font.DemiBold
            }
            Label {
                text: tile.channelName
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.maximumWidth: tile.width * 0.6
            }
            Label {
                visible: video.videoFormat !== ""
                text: video.videoFormat
                color: "#909098"
                font.pixelSize: 11
            }
            Label {
                visible: tile.noAudio
                text: qsTr("No audio (AC-4)")
                color: "#909098"
                font.pixelSize: 11
            }
            Label {
                visible: tile.focused && !tile.muted && !tile.noAudio
                text: qsTr("Audio")
                color: theme.accentForeground
                font.pixelSize: 11
                font.weight: Font.DemiBold
                leftPadding: 6; rightPadding: 6; topPadding: 1; bottomPadding: 1
                background: Rectangle { color: theme.accent; radius: Math.min(3, theme.radius) }
            }
        }
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: video.status === MpvVideo.Loading
        visible: running
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 32, 420)
        visible: video.status === MpvVideo.Failed
        spacing: 6

        Label {
            Layout.fillWidth: true
            text: qsTr("Can't play %1").arg(tile.channelName || tile.streamUrl)
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: backend.describeFailure(video.errorString)
            color: "#ff8a80"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("Trying again in a few seconds")
            color: "#808088"
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
        }
    }

    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 6
        spacing: 4
        visible: tile.hovered && !drag.active

        Button {
            text: qsTr("Change")
            flat: true
            Material.roundedScale: theme.radius
            onClicked: tile.changeRequested()
            background: Rectangle { color: parent.hovered ? "#e0202026" : "#c0101014"; radius: Math.min(4, theme.radius) }
        }
        Button {
            text: qsTr("Remove")
            flat: true
            Material.roundedScale: theme.radius
            onClicked: tile.removeRequested()
            background: Rectangle { color: parent.hovered ? "#e0202026" : "#c0101014"; radius: Math.min(4, theme.radius) }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.color: theme.accent
        border.width: tile.focused && tile.showFocus ? 3 : 0
        radius: Math.min(4, theme.radius)
    }

    Rectangle {
        anchors.fill: parent
        visible: tile.dropTarget
        color: Qt.rgba(0, 0, 0, 0.7)
        border.color: theme.accent
        border.width: 3
        radius: Math.min(4, theme.radius)

        Label {
            anchors.centerIn: parent
            text: qsTr("Swap here")
            font.pixelSize: 18
            font.weight: Font.DemiBold
            color: theme.accent
        }
    }
}
