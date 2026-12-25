/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
import QtQuick 2.15
import "qrc:/studiotouch/qml"

// The slider of the touch interface, for a panel that scrolls: it only moves
// on a tap or a sideways drag, so scrolling across it doesn't change anything.
Item {
    id: root
    property alias label: bar.label
    property alias valueText: bar.valueText
    property alias value: bar.value         // 0..1, set from outside
    signal moved(real value)
    implicitHeight: bar.implicitHeight
    opacity: enabled ? 1 : 0.4

    ValueSlider { id: bar; anchors.fill: parent; enabled: false }
    MouseArea {
        anchors.fill: parent
        property real startX
        property bool dragging: false
        preventStealing: dragging
        function send(x) { root.moved(Math.max(0, Math.min(1, x / width))); }
        onPressed: { startX = mouse.x; dragging = false; }
        onPositionChanged: {
            if (Math.abs(mouse.x - startX) > 6) dragging = true;
            if (dragging) send(mouse.x);
        }
        onReleased: { send(mouse.x); dragging = false; }
        onCanceled: dragging = false
    }
}
