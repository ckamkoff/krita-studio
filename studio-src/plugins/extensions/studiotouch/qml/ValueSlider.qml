/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// Wide horizontal slider with its name and value inside the bar.
Rectangle {
    id: root
    property string label: ""
    property string valueText: Math.round(value * 100) + "%"
    property real value: 0                 // 0..1, set from outside
    signal moved(real value)
    signal finished()

    implicitHeight: 44
    radius: 10
    color: Theme.raised
    clip: true

    Rectangle {
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: Math.max(root.radius, root.width * Math.max(0, Math.min(1, root.value)))
        radius: root.radius
        color: Theme.pressed
    }
    Text {
        anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
        text: root.label; color: Theme.ink; font.pixelSize: Theme.text
    }
    Text {
        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
        text: root.valueText; color: Theme.ink; font.pixelSize: Theme.text
    }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        function send(x) { root.moved(Math.max(0, Math.min(1, x / width))); }
        onPressed: send(mouse.x)
        onPositionChanged: send(mouse.x)
        onReleased: root.finished()
    }
}
