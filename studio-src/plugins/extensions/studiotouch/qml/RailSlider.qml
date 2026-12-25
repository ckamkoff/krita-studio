/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// Vertical slider for the thumb. It moves by how far the thumb travels, not to
// where it lands, so resting a thumb on it never makes the brush jump. Pull
// the thumb away sideways while dragging for finer steps.
Item {
    id: root
    property real value: 0                  // 0..1, set from outside
    signal moved(real value)
    signal started()
    signal finished()
    implicitWidth: Theme.button

    Rectangle {
        id: track
        anchors { fill: parent; leftMargin: 7; rightMargin: 7 }
        radius: width / 2
        color: Theme.raised
        clip: true
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: track.width + (track.height - track.width) * Math.max(0, Math.min(1, root.value))
            radius: width / 2
            color: area.pressed ? Theme.faint : Theme.pressed
            Rectangle {
                anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 7 }
                width: parent.width - 14; height: width; radius: width / 2
                color: Theme.ink
            }
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        preventStealing: true
        property real lastY
        property real current
        onPressed: { lastY = mouse.y; current = root.value; root.started(); }
        onPositionChanged: {
            var away = Math.max(0, Math.abs(mouse.x - width / 2) - width);
            var speed = 1 / (1 + away / 60);
            current = Math.max(0, Math.min(1, current + (lastY - mouse.y) * speed / (height - track.width)));
            lastY = mouse.y;
            root.moved(current);
        }
        onReleased: root.finished()
        onCanceled: root.finished()
    }
}
