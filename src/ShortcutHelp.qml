import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: help
    color: "#d0000000"
    signal closed()

    readonly property var shortcuts: [
        ["A", qsTr("Add a channel")],
        ["N", qsTr("Back to the start menu")],
        ["Enter / C", qsTr("Change the focused tile's channel")],
        ["PgUp / PgDn", qsTr("Next or previous channel")],
        ["Space", qsTr("Maximize the focused tile")],
        ["Arrows / HJKL", qsTr("Move focus; audio follows it")],
        ["Shift + Arrows", qsTr("Swap the focused tile with its neighbor")],
        [qsTr("Drag"), qsTr("Drag a tile onto another to swap them")],
        ["P / Ctrl+S", qsTr("Presets: save, load, or set the default grid")],
        ["T", qsTr("Send the grid to the TV")],
        ["Shift + Space", qsTr("Pause or play a video")],
        [", / .", qsTr("Skip back or ahead in a video")],
        ["G", qsTr("Show or hide channel logos")],
        ["1 – 9", qsTr("Focus a tile")],
        ["X / Delete", qsTr("Remove the focused tile")],
        ["M", qsTr("Mute")],
        ["− / =", qsTr("Volume down or up")],
        ["F", qsTr("Fullscreen")],
        ["Ctrl+Z / Ctrl+Shift+Z", qsTr("Undo or redo")],
        ["?", qsTr("Show these shortcuts")],
        ["Q", qsTr("Quit")]
    ]

    TapHandler { onTapped: help.closed() }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 32, layout.implicitWidth + 48)
        height: layout.implicitHeight + 48
        color: "#18181c"
        radius: theme.radius

        ColumnLayout {
            id: layout
            anchors.centerIn: parent
            spacing: 14

            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            GridLayout {
                columns: 2
                columnSpacing: 24
                rowSpacing: 8
                Repeater {
                    model: help.shortcuts
                    delegate: Label {
                        required property var modelData
                        required property int index
                        Layout.row: index
                        Layout.column: 0
                        text: modelData[0]
                        color: theme.accent
                        font.weight: Font.DemiBold
                    }
                }
                Repeater {
                    model: help.shortcuts
                    delegate: Label {
                        required property var modelData
                        required property int index
                        Layout.row: index
                        Layout.column: 1
                        text: modelData[1]
                    }
                }
            }
        }
    }
}
