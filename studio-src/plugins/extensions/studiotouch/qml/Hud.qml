/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// Shows the real brush size on this canvas while the rail is being dragged.
Item {
    id: root
    implicitWidth: 280
    implicitHeight: 320
    readonly property real room: 264

    Item {
        anchors.fill: parent
        visible: HudState.shown
        Rectangle {
            anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.verticalCenter; verticalCenterOffset: -20 }
            width: Math.max(2, Math.min(root.room, HudState.diameter))
            height: width
            radius: width / 2
            color: Qt.rgba(0.5, 0.5, 0.5, 0.15 + 0.6 * HudState.strength)
            border { width: 1.5; color: "#ffffff" }
            Rectangle {
                anchors.fill: parent; anchors.margins: -1.5
                radius: width / 2; color: "transparent"
                border { width: 1; color: "#80000000" }
            }
        }
        Rectangle {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
            width: caption.implicitWidth + 28; height: 36; radius: 18
            color: Theme.surface
            Text {
                id: caption
                anchors.centerIn: parent
                // Past the edge of this preview the circle stops growing; say so.
                text: HudState.label + (HudState.diameter > root.room ? " (larger than shown)" : "")
                color: Theme.ink; font.pixelSize: Theme.text
            }
        }
    }
}
