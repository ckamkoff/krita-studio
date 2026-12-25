/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// The current brush: its main settings, what pressure does, and the smoothing
// of strokes. The test pad below it is a surface of its own (StudioOverlay).
Item {
    id: root
    readonly property var brush: studio.brush
    property bool naming: false
    implicitWidth: 460
    implicitHeight: header.height + 10 + list.contentHeight + 10 + footer.height

    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 44
        TextButton { id: back; height: parent.height; text: "\u2039 Brushes"; onClicked: studio.panel = "brushes" }
        Text {
            anchors { left: back.right; right: all.left; leftMargin: 12; rightMargin: 12; verticalCenter: parent.verticalCenter }
            text: studio.presetName
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            color: Theme.ink
            font.pixelSize: Theme.title
        }
        TextButton {
            id: all
            anchors.right: parent.right
            height: parent.height
            text: "All settings"
            onClicked: { studio.closePanel(); studio.trigger("show_brush_editor"); }
        }
    }

    ListView {
        id: list
        anchors { left: parent.left; right: parent.right; top: header.bottom; topMargin: 10; bottom: footer.top; bottomMargin: 10 }
        clip: true
        spacing: 8
        boundsBehavior: Flickable.StopAtBounds
        model: root.brush
        section.property: "section"
        section.delegate: Text {
            width: list.width; height: 30
            verticalAlignment: Text.AlignVCenter
            text: section; color: Theme.soft; font.pixelSize: Theme.text
        }
        delegate: Loader {
            width: list.width
            sourceComponent: kind === "slider" ? sliderRow : kind === "switch" ? switchRow : choiceRow
            Component {
                id: sliderRow
                PanelSlider { label: model.label; value: model.position; valueText: model.shown; onMoved: root.brush.set(index, value) }
            }
            Component {
                id: switchRow
                ToggleRow { label: model.label; checked: model.position > 0.5; onToggled: root.brush.set(index, checked ? 0 : 1) }
            }
            Component {
                id: choiceRow
                TextButton { height: 44; text: model.label + ": " + model.shown; onClicked: root.brush.next(index) }
            }
        }

        footer: Column {
            width: list.width
            spacing: 8
            topPadding: 8
            Text { height: 30; verticalAlignment: Text.AlignVCenter; text: "Steady strokes, for every brush"; color: Theme.soft; font.pixelSize: Theme.text }
            Row {
                width: parent.width
                spacing: 6
                Repeater {
                    model: ["Off", "Basic", "Weighted", "Stabilizer", "Pixel"]
                    TextButton {
                        width: (list.width - 4 * 6) / 5; height: 44
                        text: modelData
                        checked: root.brush.smoothing === index
                        onClicked: root.brush.smoothing = index
                    }
                }
            }
            PanelSlider {
                visible: root.brush.smoothing === 2 || root.brush.smoothing === 3
                width: parent.width
                label: "Steadiness"
                value: root.brush.smoothingAmount
                valueText: root.brush.smoothingDistance
                onMoved: root.brush.smoothingAmount = value
            }
            ToggleRow {
                visible: root.brush.smoothing === 2 || root.brush.smoothing === 3
                width: parent.width
                label: "Even out pressure too"
                checked: root.brush.smoothPressure
                onToggled: root.brush.smoothPressure = !root.brush.smoothPressure
            }
            ToggleRow {
                visible: root.brush.smoothing === 3
                width: parent.width
                label: "Pull the brush on a string"
                detail: "The line only moves once the pen is a little ahead of it. Good for sharp corners."
                checked: root.brush.pulledString
                onToggled: root.brush.pulledString = !root.brush.pulledString
            }
        }
    }

    // Shows that there is more below
    Rectangle {
        visible: list.contentHeight > list.height
        anchors { right: parent.right; rightMargin: -8 }
        width: 4; radius: 2
        color: Theme.soft; opacity: 0.6
        height: list.height * list.visibleArea.heightRatio
        y: list.y + list.height * list.visibleArea.yPosition
    }

    Column {
        id: footer
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        spacing: 8
        Text {
            visible: text !== ""
            width: parent.width
            text: root.brush.message
            color: Theme.soft; font.pixelSize: Theme.text; elide: Text.ElideRight
        }
        Row {
            visible: !root.naming
            width: parent.width
            spacing: 8
            readonly property real part: (width - 3 * spacing) / 4
            TextButton { width: parent.part; height: 44; text: "Undo"; enabled: root.brush.changed; onClicked: studio.trigger("reload_preset_action") }
            TextButton { width: parent.part; height: 44; text: "Save"; enabled: root.brush.changed; onClicked: root.brush.save() }
            TextButton { width: parent.part; height: 44; text: "Save as new"; onClicked: { newName.text = studio.presetName + " 2"; root.naming = true; } }
            TextButton { width: parent.part; height: 44; text: "Clear pad"; onClicked: root.brush.clearPad() }
        }
        Row {
            visible: root.naming
            width: parent.width
            spacing: 8
            SearchField { id: newName; width: parent.width - 2 * 90 - 16; hint: "Name of the new brush" }
            TextButton { width: 90; height: 44; text: "Cancel"; onClicked: root.naming = false }
            TextButton { width: 90; height: 44; text: "Save"; enabled: newName.text.trim() !== ""; onClicked: { root.naming = false; root.brush.saveAs(newName.text); } }
        }
    }
}
