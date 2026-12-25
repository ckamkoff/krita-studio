/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Pill {
    implicitWidth: row.implicitWidth + 8
    implicitHeight: Theme.button + 8
    Row {
        id: row
        anchors.centerIn: parent
        IconButton { actionId: "studio:commands" }
        Text {
            height: Theme.button
            width: Math.min(implicitWidth, 200) + 12
            verticalAlignment: Text.AlignVCenter
            leftPadding: 4
            text: studio.documentName
            color: Theme.ink
            font.pixelSize: Theme.text + 1
            elide: Text.ElideRight
            // Krita's Window menu lists the open files.
            MouseArea { anchors.fill: parent; onClicked: studio.openMenu("window") }
        }
        IconButton { actionId: "file_save" }
        IconButton { actionId: "studio:focus" }
        IconButton { actionId: "studio:settings" }
    }
}
