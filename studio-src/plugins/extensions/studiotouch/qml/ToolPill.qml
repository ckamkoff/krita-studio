/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import org.krita.studio 1.0
import "."

Pill {
    implicitWidth: row.implicitWidth + 8
    implicitHeight: Theme.button + 8

    component Divider: Item {
        width: 9; height: Theme.button
        Rectangle { anchors.centerIn: parent; width: 1; height: 26; color: Theme.line }
    }
    Row {
        id: row
        anchors.centerIn: parent
        Repeater {
            model: studio.buttons.bar
            IconButton { actionId: modelData; editGroup: "bar"; editIndex: index }
        }
        IconButton { actionId: "studio:tools" }
        IconButton { actionId: "studio:tooloptions" }
        Divider {}
        // Tapping the brush while already painting opens the brush library.
        IconButton {
            StudioAction { id: paint; actionId: "studio:brush" }
            icon: "action/studio:brush"
            checked: paint.checked
            onClicked: paint.checked ? studio.togglePanel("brushes") : paint.trigger()
            onHeld: studio.togglePanel("brushes")
        }
        IconButton { actionId: "studio:eraser" }
        IconButton { actionId: "studio:layers" }
        IconButton { actionId: "studio:features"; visible: studio.features.count > 0 }
        // Taps and color drags go to ColorButtonArea in StudioOverlay.cpp.
        Item {
            objectName: "colorButton"
            width: Theme.button; height: Theme.button
            Rectangle {
                anchors.centerIn: parent
                width: 32; height: 32; radius: 16
                color: studio.color
                border { width: 2; color: studio.panel === "color" ? Theme.active : Theme.faint }
            }
        }
    }
}
