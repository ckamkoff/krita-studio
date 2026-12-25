/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Pill {
    id: root
    implicitWidth: 1180
    implicitHeight: onionRow.visible ? 176 : 128
    readonly property var anim: studio.animation
    property bool onionOpen: false
    property bool exportOpen: false

    component Stepper: Row {
        id: stepper
        property string caption
        signal step(int by)
        height: Theme.button
        IconButton { width: 38; icon: "icon/arrow-left"; onClicked: stepper.step(-1) }
        Text {
            height: Theme.button; width: Math.max(62, implicitWidth)
            verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter
            text: stepper.caption; color: Theme.ink; font.pixelSize: Theme.text
        }
        IconButton { width: 38; icon: "icon/arrow-right"; onClicked: stepper.step(1) }
    }

    Row {
        id: left
        anchors { left: parent.left; leftMargin: 6; top: parent.top; topMargin: 4 }
        IconButton { icon: root.anim.playing ? "icon/animation_pause" : "icon/animation_play"; onClicked: root.anim.togglePlay() }
        IconButton { icon: "icon/prevkeyframe"; onClicked: root.anim.flip(-1) }
        IconButton { icon: "icon/nextkeyframe"; onClicked: root.anim.flip(1) }
        Text {
            height: Theme.button; width: 86
            verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter
            text: (root.anim.frame + 1) + " / " + (root.anim.end + 1)
            color: Theme.ink; font.pixelSize: Theme.text + 1
        }
        Stepper { caption: root.anim.fps + " fps"; onStep: root.anim.fps = root.anim.fps + by }
        Stepper { caption: (root.anim.end + 1) + " frames"; onStep: root.anim.end = root.anim.end + by }
    }
    Row {
        anchors { right: parent.right; rightMargin: 6; top: parent.top; topMargin: 4 }
        IconButton { icon: "icon/addblankframe"; onClicked: root.anim.addDrawing(false) }
        IconButton { icon: "icon/addduplicateframe"; onClicked: root.anim.addDrawing(true) }
        IconButton { icon: "icon/insert-hold-frame"; onClicked: root.anim.changeHold(1) }
        IconButton { icon: "icon/remove-hold-frame"; onClicked: root.anim.changeHold(-1) }
        IconButton { icon: "icon/deletekeyframe"; onClicked: root.anim.removeDrawing() }
        TextButton { height: 40; y: 4; text: "Onion skin"; checked: root.onionOpen; onClicked: { root.onionOpen = !root.onionOpen; root.exportOpen = false; } }
        Item { width: 6; height: 1 }
        TextButton { height: 40; y: 4; text: "Export"; checked: root.exportOpen; onClicked: { root.exportOpen = !root.exportOpen; root.onionOpen = false; } }
        IconButton { icon: "icon/close-tab"; onClicked: studio.animationStrip = false }
    }

    // Drawings as blocks, as long as they are held. Drag anywhere to flip through.
    Item {
        id: lane
        anchors { left: parent.left; right: parent.right; top: left.bottom; leftMargin: 10; rightMargin: 10; topMargin: 4 }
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

    Row {
        id: onionRow
        visible: root.onionOpen || root.exportOpen
        anchors { left: parent.left; leftMargin: 10; right: parent.right; rightMargin: 10; bottom: parent.bottom; bottomMargin: 4 }
        height: 44
        spacing: 10
        TextButton {
            visible: root.onionOpen
            text: root.anim.onionSkin ? "On for this layer" : "Off for this layer"
            checked: root.anim.onionSkin
            onClicked: root.anim.onionSkin = !root.anim.onionSkin
        }
        Stepper {
            visible: root.onionOpen
            y: -4
            caption: root.anim.onionCount + (root.anim.onionCount === 1 ? " drawing" : " drawings") + " each way"
            onStep: root.anim.onionCount = root.anim.onionCount + by
        }
        Repeater {
            model: root.onionOpen ? ["Before", "After"] : []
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
            model: root.exportOpen ? root.anim.exportPresets() : []
            TextButton { text: modelData.name; onClicked: { root.anim.exportAs(modelData.id); root.exportOpen = false; } }
        }
    }
}
