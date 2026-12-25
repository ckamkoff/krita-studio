/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// Krita's complete menus, by menu or by search. Also the picker when a button
// is being given a new command.
Item {
    id: root
    implicitWidth: 600
    implicitHeight: 720
    readonly property bool picking: studio.editingSlot !== ""

    Column {
        id: top
        anchors { left: parent.left; right: parent.right; top: parent.top }
        spacing: 10
        Text {
            visible: root.picking
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Choose what replaces \u201c" + studio.editingSlot + "\u201d"
            color: Theme.ink; font.pixelSize: Theme.title
        }
        SearchField {
            width: parent.width
            hint: "Search every command"
            text: studio.commands.search
            onTextChanged: studio.commands.search = text
        }
    }

    ListView {
        id: menus
        anchors { left: parent.left; top: top.bottom; topMargin: 10; bottom: bottomRow.top; bottomMargin: 10 }
        width: 130
        clip: true
        model: studio.commands.menus
        spacing: 2
        delegate: Rectangle {
            readonly property bool current: studio.commands.search === "" && studio.commands.menu === modelData
            width: menus.width; height: 44; radius: 9
            color: current ? Theme.active : (menuArea.pressed ? Theme.pressed : "transparent")
            Text {
                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                text: modelData; color: parent.current ? Theme.activeInk : Theme.ink; font.pixelSize: Theme.text + 1
            }
            MouseArea { id: menuArea; anchors.fill: parent; onClicked: { studio.commands.menu = modelData; list.positionViewAtBeginning(); } }
        }
    }

    ListView {
        id: list
        anchors { left: menus.right; leftMargin: 10; right: parent.right; top: menus.top; bottom: menus.bottom }
        clip: true
        model: studio.commands
        delegate: Item {
            width: list.width; height: 52
            readonly property bool usable: root.picking ? assignable : available
            opacity: usable ? 1 : 0.4
            Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 9; color: commandArea.pressed ? Theme.pressed : "transparent" }
            Image {
                x: 10; anchors.verticalCenter: parent.verticalCenter
                width: 22; height: 22; sourceSize: Qt.size(44, 44)
                source: commandId === "" ? "" : "image://studio/action/" + commandId + "?a8a8a8"
            }
            Column {
                anchors { left: parent.left; leftMargin: 44; right: tick.left; verticalCenter: parent.verticalCenter }
                Text { width: parent.width; text: model.text; color: Theme.ink; font.pixelSize: Theme.text + 1; elide: Text.ElideRight }
                Text {
                    // The menu itself is already named on the left.
                    readonly property string where: studio.commands.search === "" ? path.split("  \u203a  ").slice(1).join("  \u203a  ") : path
                    visible: where !== ""
                    width: parent.width; text: where; color: Theme.soft; font.pixelSize: Theme.small; elide: Text.ElideRight
                }
            }
            Text { id: tick; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: ticked ? "On" : ""; color: Theme.soft; font.pixelSize: Theme.small }
            MouseArea {
                id: commandArea
                anchors.fill: parent
                enabled: parent.usable
                onClicked: root.picking ? studio.assignButton(commandId) : studio.commands.run(index)
            }
        }
    }
    Text {
        visible: list.count === 0
        anchors.centerIn: list
        text: "Nothing matches."
        color: Theme.soft; font.pixelSize: Theme.text
    }

    Row {
        id: bottomRow
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        spacing: 8
        TextButton {
            visible: !root.picking
            width: (parent.width - 8) / 2
            height: 44
            text: "Desktop interface"
            onClicked: studio.showDesktop()
        }
        TextButton {
            visible: !root.picking
            width: (parent.width - 8) / 2
            height: 44
            text: studio.animationStrip ? "Hide animation strip" : "Show animation strip"
            onClicked: { studio.animationStrip = !studio.animationStrip; studio.closePanel(); }
        }
        TextButton { visible: root.picking; width: parent.width; height: 44; text: "Cancel"; onClicked: studio.closePanel() }
    }
}
