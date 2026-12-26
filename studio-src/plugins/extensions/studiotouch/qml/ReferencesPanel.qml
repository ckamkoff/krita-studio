/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// Reference pictures: Krita keeps them beside or over the painting, with the file.
Item {
    id: root
    implicitWidth: 400
    implicitHeight: Math.min(720, top.height + (grid.visible ? 10 + Math.ceil(grid.count / 3) * grid.cellHeight : 0))
    readonly property var helpers: studio.helpers
    Component.onCompleted: helpers.refreshFiles()

    Column {
        id: top
        width: parent.width
        spacing: 8
        enabled: root.helpers.hasDocument
        opacity: enabled ? 1 : 0.4
        Text { text: "Reference pictures"; color: Theme.ink; font.pixelSize: Theme.title }

        TextButton { width: parent.width; height: 44; text: "Choose a picture"; onClicked: { studio.closePanel(); root.helpers.pickReference(); } }
        TextButton {
            width: parent.width; height: 44; text: "Use this layer as a reference"
            onClicked: studio.trigger("create_reference_image_from_active_layer")
        }
        Column {
            width: parent.width
            spacing: 8
            visible: root.helpers.referenceCount > 0
            ToggleRow {
                width: parent.width
                label: root.helpers.referenceCount === 1 ? "Show the picture" : "Show the " + root.helpers.referenceCount + " pictures"
                checked: root.helpers.referencesShown
                onToggled: root.helpers.referencesShown = !root.helpers.referencesShown
            }
            ValueSlider {
                width: parent.width
                label: "Opacity"
                property real pending: -1
                value: pending >= 0 ? pending : root.helpers.referenceOpacity
                onMoved: pending = value
                onFinished: { root.helpers.referenceOpacity = pending; pending = -1; }
            }
            Row {
                spacing: 8
                TextButton {
                    readonly property bool moving: studio.toolId === "ToolReferenceImages"
                    width: (top.width - 8) / 2; height: 44
                    text: moving ? "Done moving" : "Move and resize"
                    checked: moving
                    onClicked: studio.trigger(moving ? "studio:brush" : "ToolReferenceImages")
                }
                TextButton { width: (top.width - 8) / 2; height: 44; text: "Remove all"; onClicked: root.helpers.removeReferences() }
            }
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            topPadding: 4
            text: root.helpers.referenceFiles.length > 0 ? "From your folder. Tap one to add it."
                : root.helpers.hasReferenceFolder ? "Pictures that you put in the folder Krita Studio, references, appear here."
                : "Allow Krita Studio access to all files, and pictures in its references folder appear here."
            color: Theme.soft; font.pixelSize: Theme.small + 1
        }
    }
    GridView {
        id: grid
        visible: count > 0
        anchors { left: parent.left; right: parent.right; top: top.bottom; topMargin: 10; bottom: parent.bottom }
        clip: true
        cellWidth: Math.floor(width / 3); cellHeight: 110
        model: root.helpers.referenceFiles
        delegate: Item {
            width: grid.cellWidth; height: grid.cellHeight
            Rectangle {
                anchors { fill: parent; margins: 3 }
                radius: 8; color: tile.pressed ? Theme.pressed : Theme.raised
                Image {
                    anchors { fill: parent; margins: 4 }
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    autoTransform: true
                    sourceSize: Qt.size(260, 200)
                    source: studio.helpers.fileUrl(modelData)
                }
                MouseArea { id: tile; anchors.fill: parent; enabled: root.helpers.hasDocument; onClicked: root.helpers.addReference(modelData) }
            }
        }
    }
}
