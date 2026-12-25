/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// A number between two arrows. Holding an arrow counts on, faster and faster;
// tapping the number itself asks for other ways to set it.
Row {
    id: root
    property int value: 0                  // set from outside
    property int from: 0
    property int to: 100
    property string unit: ""
    property bool open: false
    property int captionWidth: 74
    readonly property int shown: pending >= 0 ? pending : value
    property int pending: -1
    signal picked(int value)
    signal tapped()
    height: Theme.button

    function step(by) {
        pending = Math.max(from, Math.min(to, shown + by));
        commit.restart();
    }
    // Taps in a row become one change, and nothing is set while still counting.
    Timer {
        id: commit
        interval: 250
        onTriggered: {
            if (root.pending >= 0 && root.pending !== root.value) root.picked(root.pending);
            root.pending = -1;
        }
    }

    component Arrow: Item {
        id: arrow
        property int by: 1
        width: 44; height: Theme.button
        IconButton { anchors.fill: parent; icon: arrow.by < 0 ? "icon/arrow-left" : "icon/arrow-right" }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            onPressed: { repeat.count = 0; repeat.interval = 400; root.step(arrow.by); commit.stop(); repeat.start(); }
            onReleased: { repeat.stop(); commit.restart(); }
            onCanceled: { repeat.stop(); commit.restart(); }
        }
        Timer {
            id: repeat
            property int count: 0
            repeat: true
            onTriggered: {
                interval = 80;
                ++count;
                root.step(arrow.by * (count < 10 ? 1 : count < 25 ? 2 : count < 45 ? 5 : 20));
                commit.stop();
            }
        }
    }

    Arrow { by: -1 }
    Rectangle {
        width: Math.max(root.captionWidth, caption.implicitWidth + 16); height: 40; y: 4; radius: 10
        color: root.open ? Theme.active : (area.pressed ? Theme.pressed : "transparent")
        Text {
            id: caption
            anchors.centerIn: parent
            text: root.shown + root.unit
            color: root.open ? Theme.activeInk : Theme.ink; font.pixelSize: Theme.text
        }
        MouseArea { id: area; anchors.fill: parent; onClicked: root.tapped() }
    }
    Arrow { by: 1 }
}
