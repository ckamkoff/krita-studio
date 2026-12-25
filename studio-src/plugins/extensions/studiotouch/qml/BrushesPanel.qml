/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import QtQuick.Window 2.15
import "."

Item {
    id: root
    implicitWidth: 520
    implicitHeight: 700

    SearchField {
        id: search
        anchors { left: parent.left; right: edit.left; rightMargin: 8; top: parent.top }
        hint: "Search brushes"
        onTextChanged: studio.presets.setSearch(text)
        Component.onDestruction: studio.presets.setSearch("")
    }
    TextButton {
        id: edit
        anchors { right: parent.right; top: parent.top }
        height: 44
        text: "Edit brush"
        onClicked: { studio.closePanel(); studio.trigger("show_brush_editor"); }
    }

    ListView {
        id: tags
        anchors { left: parent.left; top: search.bottom; topMargin: 10; bottom: footer.top; bottomMargin: 10 }
        width: 132
        clip: true
        model: studio.tags
        spacing: 2
        delegate: Rectangle {
            width: tags.width; height: 40; radius: 9
            color: studio.tags.current === index ? Theme.active : (tagArea.pressed ? Theme.pressed : "transparent")
            Text {
                anchors { fill: parent; leftMargin: 12; rightMargin: 8 }
                verticalAlignment: Text.AlignVCenter
                text: name
                color: studio.tags.current === index ? Theme.activeInk : Theme.ink
                font.pixelSize: Theme.text
                elide: Text.ElideRight
            }
            MouseArea { id: tagArea; anchors.fill: parent; onClicked: { studio.tags.current = index; grid.positionViewAtBeginning(); } }
        }
    }

    GridView {
        id: grid
        anchors { left: tags.right; leftMargin: 10; right: parent.right; top: tags.top; bottom: tags.bottom }
        clip: true
        cellWidth: width / 4
        cellHeight: cellWidth + 26
        model: studio.presets
        cacheBuffer: cellHeight * 2
        delegate: Item {
            width: grid.cellWidth; height: grid.cellHeight
            readonly property bool current: resourceId === studio.presetId
            Rectangle {
                anchors { fill: parent; margins: 3 }
                radius: 10
                color: parent.current ? Theme.active : (tile.pressed ? Theme.pressed : Theme.raised)
            }
            Image {
                id: thumb
                x: 9; y: 9
                width: parent.width - 18; height: width
                sourceSize: Qt.size(width * Screen.devicePixelRatio, width * Screen.devicePixelRatio)
                source: "image://studio/preset/" + index + "/" + resourceId
            }
            Text {
                anchors { left: parent.left; right: parent.right; top: thumb.bottom; topMargin: 3; leftMargin: 8; rightMargin: 8 }
                text: name
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                color: parent.current ? Theme.activeInk : Theme.soft
                font.pixelSize: Theme.small
            }
            MouseArea {
                id: tile
                anchors.fill: parent
                onClicked: studio.usePreset(index)
                onDoubleClicked: studio.closePanel()
            }
        }
        Component.onCompleted: {
            var row = studio.presets.rowOf(studio.presetId);
            if (row >= 0) positionViewAtIndex(row, GridView.Center);
        }
    }
    Text {
        visible: grid.count === 0
        anchors.centerIn: grid
        width: grid.width - 40
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: search.text === "" ? "No brushes in this group." : "No brush matches \u201c" + search.text + "\u201d in this group."
        color: Theme.soft
        font.pixelSize: Theme.text
    }

    Column {
        id: footer
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        spacing: 8
        Row {
            width: parent.width
            Text {
                width: parent.width - reload.width
                height: 40
                verticalAlignment: Text.AlignVCenter
                text: studio.presetName
                color: Theme.ink
                font.pixelSize: Theme.text + 1
                elide: Text.ElideRight
            }
            TextButton { id: reload; text: "Undo brush changes"; onClicked: studio.trigger("reload_preset_action") }
        }
        ValueSlider { width: parent.width; label: "Flow"; value: studio.flow; onMoved: studio.flow = value }
    }
}
