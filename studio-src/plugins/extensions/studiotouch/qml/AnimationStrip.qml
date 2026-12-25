/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Pill {
    id: root
    implicitWidth: 1180
    implicitHeight: lane.y + lane.height + 4 + (extra.visible ? 48 : 0)
    readonly property var anim: studio.animation
    property string more: ""               // the row at the bottom: "onion", "export", "fps" or "frames"
    readonly property bool wide: width >= left.width + right.width + 20

    function toggle(row) { more = more === row ? "" : row; typed = ""; }

    component Labelled: IconButton { width: 58; height: 56 }

    Row {
        id: left
        anchors { left: parent.left; leftMargin: 6; top: parent.top; topMargin: 4 }
        Labelled {
            icon: root.anim.playing ? "icon/animation_pause" : "icon/animation_play"
            label: root.anim.playing ? "Pause" : "Play"
            onClicked: root.anim.togglePlay()
        }
        Labelled { icon: "icon/prevkeyframe"; label: "Previous"; onClicked: root.anim.flip(-1) }
        Labelled { icon: "icon/nextkeyframe"; label: "Next"; onClicked: root.anim.flip(1) }
        Text {
            height: 56; width: 80
            verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter
            text: (root.anim.frame + 1) + " / " + (root.anim.end + 1)
            color: Theme.ink; font.pixelSize: Theme.text + 1
        }
        NumberStepper {
            y: 4
            value: root.anim.fps; from: 1; to: 120; unit: " fps"
            captionWidth: 62
            open: root.more === "fps"
            onTapped: root.toggle("fps")
            onPicked: root.anim.fps = value
        }
        NumberStepper {
            y: 4
            value: root.anim.end + 1; from: root.anim.start + 1; to: 9999; unit: value === 1 ? " frame" : " frames"
            captionWidth: 88
            open: root.more === "frames"
            onTapped: root.toggle("frames")
            onPicked: root.anim.end = value - 1
        }
    }
    // Beside the first group when there is room, otherwise below it.
    Row {
        id: right
        x: root.wide ? root.width - width - 6 : 6
        y: root.wide ? 4 : 62
        Labelled { icon: "icon/addblankframe"; label: "New"; onClicked: root.anim.addDrawing(false) }
        Labelled { icon: "icon/addduplicateframe"; label: "Copy"; onClicked: root.anim.addDrawing(true) }
        Labelled { icon: "icon/insert-hold-frame"; label: "Longer"; onClicked: root.anim.changeHold(1) }
        Labelled { icon: "icon/remove-hold-frame"; label: "Shorter"; onClicked: root.anim.changeHold(-1) }
        Labelled { icon: "icon/deletekeyframe"; label: "Delete"; onClicked: root.anim.removeDrawing() }
        Item { width: 6; height: 1 }
        TextButton { y: 8; text: "Onion skin"; checked: root.more === "onion"; onClicked: root.toggle("onion") }
        Item { width: 6; height: 1 }
        TextButton { y: 8; text: "Export"; checked: root.more === "export"; onClicked: root.toggle("export") }
        IconButton { y: 4; icon: "icon/close-tab"; onClicked: studio.animationStrip = false }
    }

    // Drawings as blocks, as long as they are held. Drag anywhere to flip through.
    Item {
        id: lane
        anchors { left: parent.left; right: parent.right; leftMargin: 10; rightMargin: 10 }
        y: (root.wide ? left : right).y + 60
        height: 60
        clip: true
        readonly property real cell: 26
        property real scroll: 0
        // Keeps the current frame in view with some room on either side.
        function follow() {
            var x = root.anim.frame * cell, room = 4 * cell;
            if (x - scroll < room) scroll = Math.max(0, x - room);
            else if (x - scroll > width - room) scroll = x - width + room;
        }
        onWidthChanged: follow()
        Connections { target: root.anim; function onFrameChanged() { lane.follow(); } }

        Item {
            x: -lane.scroll
            height: parent.height
            Rectangle { width: (root.anim.end + 1) * lane.cell; height: 44; y: 14; radius: 6; color: "#303030" }
            Repeater {
                // Numbers for the visible part only.
                model: Math.ceil(lane.width / (6 * lane.cell)) + 2
                Text {
                    readonly property int number: (Math.floor(lane.scroll / (6 * lane.cell)) + index) * 6
                    x: number * lane.cell + 4
                    text: number + 1; color: Theme.faint; font.pixelSize: 10
                }
            }
            Repeater {
                model: root.anim.drawings
                Rectangle {
                    x: modelData.time * lane.cell + 1; y: 16
                    width: modelData.hold * lane.cell - 2; height: 40; radius: 5
                    readonly property bool now: root.anim.frame >= modelData.time && root.anim.frame < modelData.time + modelData.hold
                    color: now ? "#8a8a8a" : "#5a5a5a"
                    Rectangle { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Theme.ink }
                }
            }
            Rectangle {
                x: root.anim.frame * lane.cell; y: 12
                width: lane.cell; height: 48; radius: 6
                color: "transparent"; border { width: 2; color: Theme.ink }
            }
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            function at(x) { return Math.max(0, Math.min(root.anim.end, Math.floor((x + lane.scroll) / lane.cell))); }
            onPressed: root.anim.scrub(at(mouse.x))
            onPositionChanged: root.anim.scrub(at(mouse.x))
            onReleased: root.anim.finishScrub()
            onCanceled: root.anim.finishScrub()
        }
    }

    // The number being typed, with our own keys: Android's keyboard would cover
    // the strip, and would keep the keys away from the canvas.
    property string typed: ""

    Row {
        id: extra
        visible: root.more !== ""
        anchors { left: parent.left; leftMargin: 10; right: parent.right; rightMargin: 10; bottom: parent.bottom; bottomMargin: 4 }
        height: 44
        spacing: root.more === "frames" ? 5 : 10

        Repeater {
            model: root.more === "fps" ? [6, 8, 12, 15, 24, 25, 30, 60] : []
            TextButton {
                width: 64
                text: modelData
                checked: root.anim.fps === modelData
                onClicked: { root.anim.fps = modelData; root.more = ""; }
            }
        }

        Rectangle {
            visible: root.more === "frames"
            width: 92; height: 40; radius: 10; color: "#1c1c1c"
            Text {
                anchors.centerIn: parent
                text: root.typed === "" ? "Frames" : root.typed
                color: root.typed === "" ? Theme.soft : Theme.ink; font.pixelSize: Theme.text + 2
            }
        }
        Repeater {
            model: root.more === "frames" ? ["1", "2", "3", "4", "5", "6", "7", "8", "9", "0"] : []
            TextButton {
                width: 48; text: modelData
                onClicked: if (root.typed.length < 4 && root.typed + modelData !== "0") root.typed += modelData
            }
        }
        TextButton {
            visible: root.more === "frames"
            width: 48; text: "\u232b"; enabled: root.typed !== ""
            onClicked: root.typed = root.typed.slice(0, -1)
        }
        TextButton {
            visible: root.more === "frames"
            width: 80; text: "Set"; enabled: root.typed !== ""
            onClicked: { root.anim.end = Math.max(root.anim.start, parseInt(root.typed) - 1); root.toggle("frames"); }
        }

        TextButton {
            visible: root.more === "onion"
            text: root.anim.onionSkin ? "On for this layer" : "Off for this layer"
            checked: root.anim.onionSkin
            onClicked: root.anim.onionSkin = !root.anim.onionSkin
        }
        NumberStepper {
            visible: root.more === "onion"
            y: -4
            value: root.anim.onionCount; from: 1; to: 10
            unit: (shown === 1 ? " drawing" : " drawings") + " each way"
            onPicked: root.anim.onionCount = value
        }
        Repeater {
            model: root.more === "onion" ? ["Before", "After"] : []
            Row {
                spacing: 6
                readonly property bool before: index === 0
                Text { height: 40; verticalAlignment: Text.AlignVCenter; text: modelData; color: Theme.soft; font.pixelSize: Theme.text }
                Repeater {
                    model: ["#e04040", "#e08a20", "#30a050", "#3078e0", "#a050d0"]
                    Rectangle {
                        width: 34; height: 34; y: 3; radius: 17; color: modelData
                        readonly property color used: parent.before ? root.anim.onionBefore : root.anim.onionAfter
                        border { width: Qt.colorEqual(used, modelData) ? 3 : 0; color: Theme.ink }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: parent.parent.before ? root.anim.onionBefore = modelData : root.anim.onionAfter = modelData
                        }
                    }
                }
            }
        }
        Repeater {
            model: root.more === "export" ? root.anim.exportPresets() : []
            TextButton { text: modelData.name; onClicked: { root.anim.exportAs(modelData.id); root.more = ""; } }
        }
    }
}
