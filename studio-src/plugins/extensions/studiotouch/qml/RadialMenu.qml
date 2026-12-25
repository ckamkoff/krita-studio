/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import QtQuick.Window 2.15
import org.krita.studio 1.0
import "."

// Eight commands round the pen. C++ (StudioRadialFilter) feeds the pen while
// the side button is held; after a release without sliding it takes taps.
Item {
    id: root
    implicitWidth: 336
    implicitHeight: 336
    property bool open: false
    property bool sticky: false
    property int chosen: -1
    property real fromX: 0
    property real fromY: 0
    signal finished(string actionId)

    function start(x, y) { fromX = x; fromY = y; chosen = -1; sticky = false; open = true; }
    // By direction from where the pen went down, so the same flick always means
    // the same command, even where the menu had to move away from an edge.
    function track(x, y) { chosen = sector(x - fromX, y - fromY, 34); }
    function sector(dx, dy, dead) {
        if (Math.sqrt(dx * dx + dy * dy) < dead) return -1;
        var turn = (Math.atan2(dy, dx) + Math.PI / 2) / (2 * Math.PI);
        return (Math.round(turn * 8) + 8) % 8;
    }
    function release() {
        if (chosen >= 0) { root.finished(studio.buttons.radial[chosen]); return true; }
        sticky = true;
        return false;
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: width / 2
        color: Theme.surface
        border { width: 1; color: Theme.line }
    }
    Repeater {
        model: studio.buttons.radial
        Item {
            readonly property real angle: index * Math.PI / 4 - Math.PI / 2
            readonly property bool hot: root.chosen === index
            width: 76; height: 76
            x: root.width / 2 + Math.cos(angle) * 118 - width / 2
            y: root.height / 2 + Math.sin(angle) * 118 - height / 2
            opacity: act.enabled ? 1 : 0.35
            StudioAction { id: act; actionId: modelData }
            Rectangle { anchors.fill: parent; radius: width / 2; color: parent.hot ? Theme.active : (act.checked ? Theme.pressed : Theme.raised) }
            Image {
                anchors.centerIn: parent
                width: 30; height: 30
                sourceSize: Qt.size(30 * Screen.devicePixelRatio, 30 * Screen.devicePixelRatio)
                source: "image://studio/" + act.icon + "?" + Theme.hex(parent.hot ? Theme.activeInk : Theme.ink)
            }
        }
    }
    StudioAction { id: hotAction; actionId: root.chosen >= 0 ? studio.buttons.radial[root.chosen] : "" }
    Text {
        anchors.centerIn: parent
        width: 124
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: root.chosen >= 0 ? hotAction.text : (root.sticky ? "Tap one, or tap outside to close" : "")
        color: root.chosen >= 0 ? Theme.ink : Theme.soft
        font.pixelSize: root.chosen >= 0 ? Theme.text + 1 : Theme.small
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: root.chosen = root.sector(mouse.x - width / 2, mouse.y - height / 2, 76)
        onPositionChanged: root.chosen = root.sector(mouse.x - width / 2, mouse.y - height / 2, 76)
        onReleased: if (!held) root.finished(root.chosen >= 0 ? studio.buttons.radial[root.chosen] : "")
        property bool held: false
        onPressAndHold: {
            if (root.chosen < 0) return;
            var slot = root.chosen;
            held = true;
            root.finished("");
            studio.editButton("radial", slot);
            held = false;
        }
    }
}
