/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// Under the free hand: size, opacity and three buttons of choice.
Pill {
    id: root
    implicitWidth: Theme.button + 12
    implicitHeight: 6 + 230 + 6 + buttons.implicitHeight + 6 + 170 + 6

    // Brush sizes feel even on a curve: half way up is about 70 px, not 500.
    readonly property real curve: 2.6
    function toSlider(px) { return Math.pow(Math.max(0, px - 1) / (studio.maxBrushSize - 1), 1 / curve); }
    function toSize(v) { return 1 + Math.pow(v, curve) * (studio.maxBrushSize - 1); }
    function sizeText(px) { return (px < 10 ? px.toFixed(1) : Math.round(px)) + " px"; }

    Timer { id: hide; interval: 500; onTriggered: HudState.shown = false }
    function preview(label) {
        HudState.label = label;
        HudState.diameter = studio.sizeOnScreen(studio.brushSize);
        HudState.strength = studio.opacity;
        HudState.shown = true;
        hide.stop();
    }

    RailSlider {
        id: sizeSlider
        anchors { top: parent.top; topMargin: 6; horizontalCenter: parent.horizontalCenter }
        height: (root.height - buttons.height - 24) * 0.575
        value: root.toSlider(studio.brushSize)
        onStarted: root.preview(root.sizeText(studio.brushSize))
        onMoved: { studio.brushSize = root.toSize(value); root.preview(root.sizeText(studio.brushSize)); }
        onFinished: hide.restart()
    }
    Column {
        id: buttons
        anchors { top: sizeSlider.bottom; topMargin: 6; horizontalCenter: parent.horizontalCenter }
        Repeater {
            model: studio.buttons.rail
            IconButton { actionId: modelData; editGroup: "rail"; editIndex: index }
        }
    }
    RailSlider {
        anchors { top: buttons.bottom; topMargin: 6; bottom: parent.bottom; bottomMargin: 6; horizontalCenter: parent.horizontalCenter }
        value: studio.opacity
        onStarted: root.preview(Math.round(studio.opacity * 100) + "% opacity")
        onMoved: { studio.opacity = value; root.preview(Math.round(value * 100) + "% opacity"); }
        onFinished: hide.restart()
    }
}
