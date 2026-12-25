/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Item {
    id: panel
    implicitWidth: root.width
    // As if the field had its full height; it gives way when there is less room
    implicitHeight: root.implicitHeight - field.height + 270

    Column {
        id: root
        width: 340
        spacing: 12

        // Hue is kept here, because a grey or black has none of its own and the
        // field would jump to red whenever the pen passes through it.
        property real h: 0
        property real s: 0
        property real v: 0
        property bool own: false
        property color before

        function read() {
            var c = studio.color;
            if (c.hsvSaturation > 0.001 && c.hsvValue > 0.001 && c.hsvHue >= 0) h = c.hsvHue;
            if (c.hsvValue > 0.001) s = c.hsvSaturation;
            v = c.hsvValue;
        }
        function write() { own = true; studio.color = Qt.hsva(h, s, v, 1); own = false; }
        Component.onCompleted: { before = studio.color; read(); }
        Connections { target: studio; function onColorChanged() { if (!root.own) root.read(); } }

        Item {
            id: field
            width: root.width; height: Math.max(130, 270 - Math.max(0, panel.implicitHeight - panel.height))
            Rectangle {
                anchors.fill: parent; radius: 10
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#ffffff" }
                    GradientStop { position: 1; color: Qt.hsva(root.h, 1, 1, 1) }
                }
            }
            Rectangle {
                anchors.fill: parent; radius: 10
                gradient: Gradient {
                    GradientStop { position: 0; color: "#00000000" }
                    GradientStop { position: 1; color: "#ff000000" }
                }
            }
            Rectangle {
                x: root.s * parent.width - width / 2; y: (1 - root.v) * parent.height - height / 2
                width: 30; height: 30; radius: 15
                color: studio.color
                border { width: 3; color: "#ffffff" }
                Rectangle { anchors.fill: parent; anchors.margins: -1; radius: 16; color: "transparent"; border { width: 1; color: "#80000000" } }
            }
            MouseArea {
                anchors.fill: parent
                preventStealing: true
                function pick(m) {
                    root.s = Math.max(0, Math.min(1, m.x / width));
                    root.v = 1 - Math.max(0, Math.min(1, m.y / height));
                    root.write();
                }
                onPressed: pick(mouse)
                onPositionChanged: pick(mouse)
            }
        }

        Item {
            width: root.width; height: 40
            Rectangle {
                anchors { fill: parent; topMargin: 6; bottomMargin: 6 }
                radius: height / 2
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0 / 6; color: "#ff0000" }
                    GradientStop { position: 1 / 6; color: "#ffff00" }
                    GradientStop { position: 2 / 6; color: "#00ff00" }
                    GradientStop { position: 3 / 6; color: "#00ffff" }
                    GradientStop { position: 4 / 6; color: "#0000ff" }
                    GradientStop { position: 5 / 6; color: "#ff00ff" }
                    GradientStop { position: 6 / 6; color: "#ff0000" }
                }
            }
            Rectangle {
                x: root.h * (parent.width - width); anchors.verticalCenter: parent.verticalCenter
                width: 34; height: 34; radius: 17
                color: Qt.hsva(root.h, 1, 1, 1)
                border { width: 3; color: "#ffffff" }
            }
            MouseArea {
                anchors.fill: parent
                preventStealing: true
                function pick(m) { root.h = Math.max(0, Math.min(0.9999, (m.x - 17) / (width - 34))); root.write(); }
                onPressed: pick(mouse)
                onPositionChanged: pick(mouse)
            }
        }

        Row {
            spacing: 8
            // Left: now. Right: when the panel opened; tap it to go back.
            Rectangle { width: 86; height: 44; radius: 10; color: studio.color }
            Rectangle {
                width: 60; height: 44; radius: 10; color: root.before
                MouseArea { anchors.fill: parent; onClicked: studio.color = root.before }
            }
            Rectangle {
                width: 178; height: 44; radius: 10; color: Theme.raised
                Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: "#"; color: Theme.soft; font.pixelSize: Theme.text + 1 }
                TextInput {
                    anchors { fill: parent; leftMargin: 26 }
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.ink
                    font.pixelSize: Theme.text + 1
                    maximumLength: 7
                    inputMethodHints: Qt.ImhNoPredictiveText
                    text: ("" + studio.color).substr(1)
                    onAccepted: {
                        var t = text.replace("#", "");
                        if (/^[0-9a-fA-F]{6}$/.test(t)) studio.color = "#" + t;
                        text = Qt.binding(function() { return ("" + studio.color).substr(1); });
                        focus = false;
                    }
                }
            }
        }

        Column {
            spacing: 8
            visible: studio.colorHistory.length > 0
            Text { text: "Recently painted with"; color: Theme.soft; font.pixelSize: Theme.small }
            Grid {
                columns: 8
                spacing: 6
                Repeater {
                    model: studio.colorHistory.slice(0, 16)
                    Rectangle {
                        width: 37; height: 37; radius: 8; color: modelData
                        border { width: 1; color: Theme.line }
                        MouseArea { anchors.fill: parent; onClicked: studio.color = modelData }
                    }
                }
            }
        }
        Row {
            spacing: 8
            TextButton { width: 166; text: "Swap with second"; onClicked: studio.trigger("toggle_fg_bg") }
            TextButton { width: 166; text: "Black and white"; onClicked: studio.trigger("reset_fg_bg") }
        }

        // One of Krita's palettes, or an own one
        Column {
            id: palette
            width: root.width
            spacing: 8
            property bool choosing: false
            readonly property var palettes: studio.palettes
            Row {
                spacing: 8
                TextButton {
                    width: root.width - 104
                    text: palette.choosing ? "Choose a palette" : (palette.palettes.name === "" ? "Palettes" : palette.palettes.name)
                    checked: palette.choosing
                    onClicked: palette.choosing = !palette.choosing
                }
                TextButton {
                    width: 96
                    text: palette.choosing ? "New" : "Add color"
                    onClicked: {
                        if (palette.choosing) { palette.palettes.createPalette(); palette.choosing = false; }
                        else palette.palettes.addColor();
                    }
                }
            }
            ListView {
                visible: palette.choosing
                width: parent.width; height: 168
                clip: true
                model: palette.choosing ? palette.palettes.names : []
                delegate: Rectangle {
                    width: root.width; height: 42; radius: 9
                    readonly property bool current: index === palette.palettes.current
                    color: current ? Theme.active : (choice.pressed ? Theme.pressed : "transparent")
                    Text {
                        anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
                        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        text: modelData; color: parent.current ? Theme.activeInk : Theme.ink; font.pixelSize: Theme.text + 1
                    }
                    MouseArea { id: choice; anchors.fill: parent; onClicked: { palette.palettes.current = index; palette.choosing = false; } }
                }
            }
            GridView {
                id: swatches
                visible: !palette.choosing && count > 0
                width: 8 * 42.5; height: Math.min(4, Math.ceil(count / 8)) * 43
                cellWidth: 42.5; cellHeight: 43
                clip: true
                model: palette.palettes.colors
                delegate: Item {
                    width: swatches.cellWidth; height: swatches.cellHeight
                    Rectangle {
                        width: 37; height: 37; radius: 8; color: modelData
                        border { width: 1; color: Theme.line }
                        Text {
                            // Held: the next tap takes it out of the palette
                            visible: swatches.removing === index
                            anchors.centerIn: parent
                            text: "\u00d7"; font.pixelSize: 26
                            color: modelData.hslLightness > 0.55 ? "#000000" : "#ffffff"
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (swatches.removing === index) { swatches.removing = -1; palette.palettes.removeColor(index); }
                                else { swatches.removing = -1; palette.palettes.pick(index); }
                            }
                            onPressAndHold: swatches.removing = index
                        }
                    }
                }
                property int removing: -1
            }
            Text {
                visible: !palette.choosing && palette.palettes.name !== "" && swatches.count === 0
                text: "Empty. Add the colors you paint with."
                color: Theme.soft; font.pixelSize: Theme.small + 1
            }
        }
    }
}
