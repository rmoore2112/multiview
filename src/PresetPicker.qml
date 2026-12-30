import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: presets

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(600, parent.width - 32)
    height: Math.min(560, parent.height - 32)
    modal: true
    padding: 20
    Material.roundedScale: theme.radius

    background: Rectangle {
        color: "#18181c"
        border.color: "#2a2a30"
        radius: theme.radius
    }
    Overlay.modal: Rectangle { color: "#b0000000" }

    // The preset waiting for a second click before it is deleted.
    property string confirmingDelete: ""
    readonly property string typedName: nameField.text.trim()
    readonly property bool overwriting: typedName !== "" && (sharing ? server.hasPreset(typedName) : backend.hasPreset(typedName))
    // Grids on the server are the TV's and the phones' too.
    readonly property string obstacle: opened && server.connected ? server.whyNot(backend.count > 0 ? backend.tileMaps() : []) : ""
    readonly property bool sharing: server.connected && share.checked && obstacle === ""
    readonly property var all: server.presets.concat(backend.presets)
    property bool confirmingShared: false

    function save() {
        if (typedName === "" || backend.count === 0)
            return
        if (sharing) {
            server.savePreset(typedName, backend.tileMaps())
            nameField.text = ""
            close()
        } else if (backend.savePreset(typedName)) {
            nameField.text = ""
            close()
        }
    }
    function load(preset) {
        if (preset.shared)
            backend.setTiles(server.presetTiles(preset.name))
        if (preset.shared || backend.loadPreset(preset.name)) {
            win.maximizedIndex = -1
            win.focusIndex = 0
            close()
        }
    }
    function current() {
        return list.currentIndex >= 0 && list.currentIndex < all.length
            ? all[list.currentIndex] : null
    }

    onOpened: {
        nameField.text = ""
        confirmingDelete = ""
        if (server.connected)
            server.refresh()
        list.currentIndex = all.length > 0 ? 0 : -1
        nameField.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            text: qsTr("Presets")
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            TextField {
                id: nameField
                Keys.onEscapePressed: presets.close()
                Layout.fillWidth: true
                enabled: backend.count > 0
                placeholderText: backend.count > 0 ? qsTr("Save the current grid as…") : qsTr("Add channels to save a preset")
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onUpPressed: list.decrementCurrentIndex()
                // Enter saves what was typed, or loads the highlighted preset
                // when nothing was.
                Keys.onReturnPressed: presets.typedName ? presets.save() : (presets.current() && presets.load(presets.current()))
                Keys.onEnterPressed: presets.typedName ? presets.save() : (presets.current() && presets.load(presets.current()))
            }
            Button {
                text: presets.overwriting ? qsTr("Replace") : qsTr("Save")
                highlighted: true
                enabled: presets.typedName !== "" && backend.count > 0
                onClicked: presets.save()
            }
        }

        CheckBox {
            id: share
            visible: server.connected && backend.count > 0
            enabled: presets.obstacle === ""
            checked: true
            text: presets.obstacle === "" ? qsTr("Share with the TV") : presets.obstacle
        }

        Label {
            Layout.fillWidth: true
            visible: presets.overwriting
            text: qsTr("“%1” already exists; saving replaces it with the current grid.").arg(presets.typedName)
            color: "#ffcc80"
            wrapMode: Text.Wrap
            font.pixelSize: 12
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: presets.all
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}

            delegate: ItemDelegate {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                highlighted: ListView.isCurrentItem
                onClicked: presets.load(modelData)

                contentItem: RowLayout {
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        RowLayout {
                            spacing: 8
                            Label {
                                text: row.modelData.name
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.maximumWidth: list.width * 0.45
                            }
                            Label {
                                visible: !!row.modelData.shared
                                text: qsTr("Shared with the TV")
                                color: theme.accent
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                            Label {
                                visible: row.modelData.isDefault
                                text: qsTr("Opens at launch")
                                color: theme.accentForeground
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                leftPadding: 6; rightPadding: 6; topPadding: 1; bottomPadding: 1
                                background: Rectangle { color: theme.accent; radius: Math.min(3, theme.radius) }
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("%n streams", "", row.modelData.count) + " · " + row.modelData.summary
                            color: "#909098"
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    Button {
                        flat: true
                        visible: !row.modelData.shared
                        text: row.modelData.isDefault ? qsTr("Unset default") : qsTr("Make default")
                        onClicked: backend.setDefaultPreset(row.modelData.isDefault ? "" : row.modelData.name)
                    }
                    Button {
                        flat: true
                        readonly property bool confirming: presets.confirmingDelete === row.modelData.name
                                                           && presets.confirmingShared === !!row.modelData.shared
                        text: confirming ? qsTr("Really delete?") : qsTr("Delete")
                        Material.foreground: confirming ? "#ff8a80" : "#e8e8ec"
                        onClicked: {
                            if (confirming) {
                                presets.confirmingDelete = ""
                                if (row.modelData.shared)
                                    server.deletePreset(row.modelData.name)
                                else
                                    backend.deletePreset(row.modelData.name)
                            } else {
                                presets.confirmingShared = !!row.modelData.shared
                                presets.confirmingDelete = row.modelData.name
                            }
                        }
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                width: parent.width - 40
                visible: list.count === 0
                text: qsTr("No presets yet. Name the current grid above to save one.")
                color: "#808088"
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: "#808088"
            font.pixelSize: 12
            text: backend.defaultPreset
                  ? qsTr("Multiview opens with “%1”. Loading a preset can be undone with Ctrl+Z.").arg(backend.defaultPreset)
                  : qsTr("Without a default, Multiview starts with a menu. Loading a preset can be undone with Ctrl+Z.")
        }
    }
}
