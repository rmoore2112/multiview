import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1280
    height: 760
    minimumWidth: 640
    minimumHeight: 400
    visible: true
    title: "Multiview"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    // The focused tile is the one you hear and the one keys act on.
    property int focusIndex: 0
    property int maximizedIndex: -1
    readonly property bool gridKeys: !picker.opened && !presetPicker.opened && !helpVisible
    // Mouse re-arranging: the tile being dragged and the one under the pointer.
    property int dragIndex: -1
    property int dropIndex: -1

    // After a grid is sent, its sound is on the TV and not here as well.
    property bool soundOnTv: false
    // The buttons over the grid show while the mouse is moving.
    readonly property bool chrome: chromeTimer.running || sendButton.hovered || menuButton.hovered

    function tileItem(index) { return tiles.itemAt(index) }
    function sendToTv() {
        if (backend.serverAddress === "") {
            openPicker(false)
            say(qsTr("Add the Multiview server's address first"), true)
            return
        }
        var places = {}
        for (var i = 0; i < tiles.count; ++i) {
            var tile = tiles.itemAt(i)
            if (tile && tile.placeKnown)
                places[tile.channelId] = tile.place
        }
        server.send(backend.tileMaps(), focusIndex, places)
    }
    function say(text, problem) {
        notice.text = text
        notice.problem = problem
        noticeTimer.restart()
    }
    function toggleMute() {
        if (soundOnTv)
            soundOnTv = false
        else
            backend.muted = !backend.muted
    }

    Connections {
        target: server
        function onSent(playerOnline) {
            for (var i = 0; i < tiles.count; ++i)
                tiles.itemAt(i).handOver()
            win.soundOnTv = true
            win.say(playerOnline ? qsTr("On the TV. Its sound is off here; M brings it back.")
                                 : qsTr("Sent, but the TV's player isn't connected"), !playerOnline)
        }
        function onFailed(error) { win.say(error, true) }
    }

    function clampFocus() {
        focusIndex = Math.max(0, Math.min(focusIndex, backend.count - 1))
        if (maximizedIndex >= backend.count)
            maximizedIndex = -1
    }
    function moveFocus(dx, dy) {
        if (backend.count === 0) {
            startMenu.move(dy)
            return
        }
        maximizedIndex = -1
        var col = focusIndex % grid.cols, row = Math.floor(focusIndex / grid.cols)
        col = Math.max(0, Math.min(grid.cols - 1, col + dx))
        row = Math.max(0, Math.min(grid.rows - 1, row + dy))
        focusIndex = Math.min(backend.count - 1, row * grid.cols + col)
    }
    function moveTile(dx, dy) {
        if (backend.count < 2)
            return
        var target = focusIndex + dx + dy * grid.cols
        if (target < 0 || target >= backend.count)
            return
        backend.swapTiles(focusIndex, target)
        focusIndex = target
    }
    function tileAt(scenePosition) {
        var p = grid.mapFromItem(null, scenePosition.x, scenePosition.y)
        var item = grid.childAt(p.x, p.y)
        return item && item.index !== undefined ? item.index : -1
    }
    function stepChannel(step) {
        var tile = backend.tile(focusIndex)
        var next = server.connected ? hdhomerun.adjacentChannelIn(server.channels, tile.url || "", step) : {}
        if (!next.url)
            next = hdhomerun.adjacentChannel(tile.url || "", step)
        if (!next.url)
            next = playlist.adjacentChannel(tile.url || "", step)
        if (next.url)
            backend.replaceTile(focusIndex, next)
    }
    function openPicker(replacing) {
        picker.replaceIndex = replacing && backend.count > 0 ? focusIndex : -1
        picker.open()
    }
    function toggleMaximize() {
        if (backend.count > 0)
            maximizedIndex = maximizedIndex === focusIndex ? -1 : focusIndex
    }

    Connections {
        target: backend
        function onCountChanged() {
            win.clampFocus()
            if (backend.count === 0)
                win.soundOnTv = false
        }
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !picker.opened && !presetPicker.opened; onActivated: Qt.quit() }
    Shortcut { sequences: ["P", StandardKey.Save]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: presetPicker.open() }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: !picker.opened && !presetPicker.opened && (win.helpVisible || win.maximizedIndex >= 0 || win.visibility === Window.FullScreen)
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (win.maximizedIndex >= 0) win.maximizedIndex = -1
            else win.showNormal()
        }
    }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.openPicker(false) }
    Shortcut { sequences: ["Return", "Enter", "C"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: backend.count > 0 ? win.openPicker(true) : startMenu.chooseCurrent() }
    Shortcut { sequence: "N"; context: Qt.ApplicationShortcut; enabled: win.gridKeys && backend.count > 0; onActivated: backend.putAway() }
    Shortcut { sequences: ["Delete", "X"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys && backend.count > 0; onActivated: backend.removeTile(win.focusIndex) }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.toggleMaximize() }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut; enabled: win.gridKeys
        onActivated: win.visibility === Window.FullScreen ? win.showNormal() : win.showFullScreen() }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.toggleMute() }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; enabled: win.gridKeys && backend.count > 0 && !server.sending; onActivated: win.sendToTv() }
    Shortcut { sequence: "G"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: backend.logos = !backend.logos }
    Shortcut { sequence: "Shift+Space"; context: Qt.ApplicationShortcut; enabled: win.gridKeys && backend.count > 0; onActivated: win.tileItem(win.focusIndex).togglePause() }
    Shortcut { sequence: ","; context: Qt.ApplicationShortcut; enabled: win.gridKeys && backend.count > 0; onActivated: win.tileItem(win.focusIndex).skip(-10) }
    Shortcut { sequence: "."; context: Qt.ApplicationShortcut; enabled: win.gridKeys && backend.count > 0; onActivated: win.tileItem(win.focusIndex).skip(30) }
    Shortcut { sequences: ["=", "+"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: backend.volume += 5 }
    Shortcut { sequence: "-"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: backend.volume -= 5 }
    Shortcut { sequences: ["PgUp", "]"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.stepChannel(1) }
    Shortcut { sequences: ["PgDown", "["]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.stepChannel(-1) }
    Shortcut { sequences: ["Left", "H"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveFocus(-1, 0) }
    Shortcut { sequences: ["Right", "L"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveFocus(1, 0) }
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveFocus(0, -1) }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveFocus(0, 1) }
    Shortcut { sequence: "Shift+Left"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveTile(-1, 0) }
    Shortcut { sequence: "Shift+Right"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveTile(1, 0) }
    Shortcut { sequence: "Shift+Up"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveTile(0, -1) }
    Shortcut { sequence: "Shift+Down"; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: win.moveTile(0, 1) }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Shift+Z"]; context: Qt.ApplicationShortcut; enabled: win.gridKeys; onActivated: backend.redo() }
    Repeater {
        model: 9
        Item {
            required property int index
            Shortcut {
                sequence: String(index + 1)
                context: Qt.ApplicationShortcut
                enabled: win.gridKeys && index < backend.count
                onActivated: { win.maximizedIndex = -1; win.focusIndex = index }
            }
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        Item {
            id: grid
            anchors.fill: parent
            readonly property int gap: 2
            readonly property int cols: Math.max(1, Math.ceil(Math.sqrt(backend.count)))
            readonly property int rows: Math.max(1, Math.ceil(backend.count / cols))
            readonly property real cellWidth: (width - gap * (cols - 1)) / cols
            readonly property real cellHeight: (height - gap * (rows - 1)) / rows
            // A short last row is centered rather than hugging the left edge.
            readonly property int lastRowCount: backend.count - (rows - 1) * cols

            Repeater {
                id: tiles
                model: backend
                delegate: StreamTile {
                    id: cell
                    required property int index
                    required property string url
                    required property string number
                    required property string name
                    required property bool silent
                    channelId: model.channelId
                    required property var model
                    // Naming the channels makes the logos follow the list.
                    logo: backend.logos && server.channels ? server.logoUrl(model.channelId) : ""

                    readonly property int col: index % grid.cols
                    readonly property int row: Math.floor(index / grid.cols)
                    readonly property bool maximized: win.maximizedIndex === index
                    readonly property real rowOffset: row === grid.rows - 1
                        ? (grid.cols - grid.lastRowCount) * (grid.cellWidth + grid.gap) / 2 : 0

                    // Tiles behind a maximized one keep playing underneath it,
                    // so un-maximizing is instant.
                    x: maximized ? 0 : rowOffset + col * (grid.cellWidth + grid.gap)
                    y: maximized ? 0 : row * (grid.cellHeight + grid.gap)
                    width: maximized ? grid.width : grid.cellWidth
                    height: maximized ? grid.height : grid.cellHeight
                    z: maximized ? 2 : focused ? 1 : 0

                    streamUrl: url
                    channelNumber: number
                    channelName: name
                    noAudio: silent
                    focused: win.focusIndex === index
                    showFocus: backend.count > 1 && win.maximizedIndex < 0
                    muted: backend.muted || win.soundOnTv || win.focusIndex !== index
                    volume: backend.volume
                    dragging: win.dragIndex === index
                    dropTarget: win.dragIndex >= 0 && win.dropIndex === index && win.dropIndex !== win.dragIndex

                    onActivated: { win.focusIndex = index }
                    onToggleMaximize: { win.focusIndex = index; win.toggleMaximize() }
                    onChangeRequested: { win.focusIndex = index; win.openPicker(true) }
                    onRemoveRequested: backend.removeTile(index)
                    onDragMoved: function (scenePosition) {
                        if (win.maximizedIndex >= 0 || backend.count < 2)
                            return
                        win.dragIndex = index
                        win.dropIndex = win.tileAt(scenePosition)
                    }
                    onDragFinished: function (cancelled) {
                        var from = win.dragIndex, to = win.dropIndex
                        win.dragIndex = -1
                        win.dropIndex = -1
                        if (!cancelled && from >= 0 && to >= 0 && from !== to) {
                            backend.swapTiles(from, to)
                            win.focusIndex = to
                        }
                    }
                }
            }
        }

        StartMenu {
            id: startMenu
            anchors.fill: parent
            visible: backend.count === 0
            onOneChannel: win.openPicker(false)
            onNewGrid: { picker.building = true; win.openPicker(false) }
            onStarted: { win.maximizedIndex = -1; win.focusIndex = 0 }
        }

        HoverHandler {
            property point last
            onPointChanged: {
                if (point.position.x !== last.x || point.position.y !== last.y)
                    chromeTimer.restart()
                last = point.position
            }
        }
        Timer { id: chromeTimer; interval: 2500 }

        Button {
            id: menuButton
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.margins: 6
            z: 5
            visible: backend.count > 0 && win.chrome
            text: qsTr("Menu")
            flat: true
            background: Rectangle { color: parent.hovered ? "#f0202026" : "#d0101014"; radius: Math.min(4, theme.radius) }
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.radius
            onClicked: backend.putAway()
        }

        Button {
            id: sendButton
            anchors.top: parent.top
            anchors.left: menuButton.right
            anchors.margins: 6
            z: 5
            visible: backend.serverAddress !== "" && backend.count > 0 && (win.chrome || server.sending)
            enabled: !server.sending
            text: server.sending ? qsTr("Sending…") : qsTr("Send to TV")
            highlighted: true
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.radius
            onClicked: win.sendToTv()
        }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 24
            width: Math.min(parent.width - 48, notice.implicitWidth + 32)
            height: notice.implicitHeight + 16
            radius: theme.radius
            color: "#f0141418"
            opacity: noticeTimer.running ? 1 : 0
            visible: opacity > 0
            z: 30
            Behavior on opacity { NumberAnimation { duration: 150 } }
            Label {
                id: notice
                property bool problem: false
                anchors.centerIn: parent
                width: Math.min(implicitWidth, parent.width - 32)
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                color: problem ? "#ff8a80" : "white"
            }
            Timer { id: noticeTimer; interval: 5000 }
        }

        // Volume changes flash briefly in the corner.
        Rectangle {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            width: toastLabel.implicitWidth + 32
            height: toastLabel.implicitHeight + 16
            radius: theme.radius
            color: "#e0141418"
            opacity: toastTimer.running ? 1 : 0
            visible: opacity > 0
            z: 10
            Behavior on opacity { NumberAnimation { duration: 150 } }

            Label {
                id: toastLabel
                anchors.centerIn: parent
                text: backend.muted ? qsTr("Muted") : qsTr("Volume %1%").arg(backend.volume)
            }
            Timer { id: toastTimer; interval: 1200 }
            Connections {
                target: backend
                function onVolumeChanged() { toastTimer.restart() }
                function onMutedChanged() { toastTimer.restart() }
            }
        }

        ChannelPicker {
            id: picker
        }

        PresetPicker {
            id: presetPicker
        }

        ShortcutHelp {
            anchors.fill: parent
            visible: win.helpVisible
            z: 20
            onClosed: win.helpVisible = false
        }
    }
}
