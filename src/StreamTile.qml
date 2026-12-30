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
    // The server's id; a video's starts with "jf:".
    property string channelId
    readonly property bool isVideo: channelId.indexOf("jf:") === 0
    property string logo
    property bool focused: false
    property bool showFocus: true
    property alias muted: video.muted
    property alias volume: video.volume

    // Set by the grid while a tile is dragged: this one is being carried, or
    // would trade places with it on release.
    property bool dragging: false
    property bool dropTarget: false

    // A video starts where Jellyfin says it was left, so ask first.
    property string lookupError
    property real savedPlace: 0
    property bool handedOver: false
    function begin() {
        lookupError = ""
        retry.stop()
        handedOver = false
        video.source = ""
        video.live = !isVideo
        // Internet channels come in bursts, seconds apart; the antenna doesn't.
        video.reserve = !isVideo && /^https?:/.test(streamUrl) && channelId.indexOf("hd:") !== 0
                        && !hdhomerun.ownsUrl(streamUrl) ? 10 : 0
        if (isVideo)
            server.lookup(channelId)
        else
            video.source = streamUrl
    }
    function keepPlace() {
        if (isVideo && !handedOver && video.source !== "" && Math.abs(video.position - savedPlace) >= 5) {
            savedPlace = video.position
            server.savePlace(channelId, savedPlace)
        }
    }
    function togglePause() {
        if (!isVideo)
            return
        // Finished, or watched further on the TV since.
        if (video.status === MpvVideo.Finished || handedOver) {
            begin()
            return
        }
        video.paused = !video.paused
        if (video.paused)
            keepPlace()
    }
    function skip(seconds) {
        if (isVideo)
            video.seek(video.position + seconds)
    }
    // The TV has this video now: stop here without keeping the place again.
    function handOver() {
        if (isVideo) {
            video.paused = true
            handedOver = true
        }
    }
    readonly property real place: video.position
    readonly property bool placeKnown: isVideo && !handedOver && lookupError === "" && video.source !== ""
    function clock(seconds) {
        var s = Math.max(0, Math.floor(seconds)), pad = function (n) { return (n < 10 ? "0" : "") + n }
        return (s >= 3600 ? Math.floor(s / 3600) + ":" + pad(Math.floor(s / 60) % 60) : Math.floor(s / 60)) + ":" + pad(s % 60)
    }

    Component.onCompleted: begin()
    Component.onDestruction: keepPlace()
    Timer { id: retry; interval: 5000; onTriggered: tile.begin() }
    Timer { interval: 10000; repeat: true; running: tile.isVideo; onTriggered: tile.keepPlace() }
    Connections {
        target: server
        enabled: tile.isVideo
        function onItemFound(id, item) {
            if (id !== tile.channelId || video.source !== "" )
                return
            tile.savedPlace = item.position
            video.startAt = item.position
            video.audioTrack = item.track + 1
            video.source = tile.streamUrl
        }
        function onItemFailed(id, error) {
            if (id !== tile.channelId || video.source !== "")
                return
            tile.lookupError = error
            retry.start()
        }
    }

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
        onStatusChanged: if (status === MpvVideo.Finished) tile.keepPlace()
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
    onStreamUrlChanged: {
        labelTimer.restart()
        begin()
    }

    Rectangle {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 10
        anchors.bottomMargin: progress.visible ? 22 : 10
        width: labelRow.implicitWidth + 20
        height: labelRow.implicitHeight + 10
        radius: Math.min(4, theme.radius)
        color: "#c0101014"
        opacity: labelTimer.running || tile.hovered || video.paused || video.status !== MpvVideo.Playing ? 1 : 0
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
                visible: tile.isVideo && video.duration > 0
                text: (video.paused ? qsTr("Paused") + " · " : "") + tile.clock(video.position) + " / " + tile.clock(video.duration)
                color: "#d0d0d8"
                font.pixelSize: 11
            }
            Label {
                visible: tile.noAudio && !tile.isVideo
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

    // Where the TV has it too; the server draws the plate that makes it readable.
    Image {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Math.round(width * 0.2)
        width: Math.round(Math.max(56, Math.min(176, tile.width * 0.115)))
        height: Math.round(width * 4 / 7)
        source: tile.logo
        asynchronous: true
        smooth: true
        mipmap: true
        visible: status === Image.Ready && video.status === MpvVideo.Playing
    }

    Item {
        id: progress
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 18
        visible: tile.isVideo && video.duration > 0 && (tile.hovered || video.paused)
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 5
            color: "#90303036"
            Rectangle {
                height: parent.height
                width: parent.width * Math.min(1, video.position / Math.max(1, video.duration))
                color: theme.accent
            }
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: function (mouse) { video.seek(video.duration * mouse.x / width) }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: video.status === MpvVideo.Finished || tile.handedOver
        text: tile.handedOver ? qsTr("Playing on the TV") : qsTr("Finished")
        font.pixelSize: 18
        font.weight: Font.DemiBold
        padding: 10
        background: Rectangle { color: "#c0101014"; radius: Math.min(4, theme.radius) }
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: video.status === MpvVideo.Loading || video.buffering || tile.isVideo && video.source === "" && tile.lookupError === ""
        visible: running
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 32, 420)
        visible: video.status === MpvVideo.Failed || tile.lookupError !== ""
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
            text: tile.lookupError || backend.describeFailure(video.errorString)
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

        component TileButton: Button {
            flat: true
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.radius
            background: Rectangle { color: parent.hovered ? "#e0202026" : "#c0101014"; radius: Math.min(4, theme.radius) }
        }
        TileButton { visible: tile.isVideo; text: "−10 s"; onClicked: tile.skip(-10) }
        TileButton {
            visible: tile.isVideo
            text: video.paused || tile.handedOver || video.status === MpvVideo.Finished ? qsTr("Play") : qsTr("Pause")
            onClicked: tile.togglePause()
        }
        TileButton { visible: tile.isVideo; text: "+30 s"; onClicked: tile.skip(30) }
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
