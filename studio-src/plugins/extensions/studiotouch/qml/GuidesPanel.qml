/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import org.krita.studio 1.0
import "."

// Symmetry, and Krita's painting assistants as guides that are ready to use.
Item {
    id: root
    implicitWidth: 400
    implicitHeight: Math.min(790, content.height)
    readonly property var helpers: studio.helpers

    component Heading: Text { color: Theme.ink; font.pixelSize: Theme.title; topPadding: 8; bottomPadding: 2 }

    Flickable {
        anchors.fill: parent
        contentHeight: content.height
        clip: true
        Column {
            id: content
            width: parent.width
            spacing: 6
            enabled: root.helpers.hasDocument
            opacity: enabled ? 1 : 0.4

            Heading { text: "Symmetry"; topPadding: 0 }
            Row {
                spacing: 8
                TextButton {
                    width: (content.width - 16) / 3; height: 44; text: "Left and right"
                    checked: root.helpers.mirrorSides
                    onClicked: root.helpers.mirrorSides = !root.helpers.mirrorSides
                }
                TextButton {
                    width: (content.width - 16) / 3; height: 44; text: "Top and bottom"
                    checked: root.helpers.mirrorTopBottom
                    onClicked: root.helpers.mirrorTopBottom = !root.helpers.mirrorTopBottom
                }
                TextButton {
                    width: (content.width - 16) / 3; height: 44; text: "In a circle"
                    checked: root.helpers.radial
                    onClicked: root.helpers.radial = !root.helpers.radial
                }
            }
            Row {
                visible: root.helpers.radial
                spacing: 8
                NumberStepper {
                    y: -2
                    value: root.helpers.radialCount; from: 2; to: 24; unit: " times"
                    captionWidth: content.width / 2 - 92
                    onPicked: root.helpers.radialCount = value
                }
                TextButton {
                    width: content.width / 2 - 4; height: 44; text: "Mirror each part"
                    checked: root.helpers.radialMirrored
                    onClicked: root.helpers.radialMirrored = !root.helpers.radialMirrored
                }
            }
            Row {
                spacing: 8
                visible: root.helpers.mirrorSides || root.helpers.mirrorTopBottom || root.helpers.radial
                TextButton { width: (content.width - 8) / 2; height: 44; text: "Back to the middle"; onClicked: root.helpers.centerSymmetry() }
                TextButton {
                    visible: root.helpers.mirrorSides || root.helpers.mirrorTopBottom
                    width: (content.width - 8) / 2; height: 44; text: "Lock the lines"
                    checked: root.helpers.mirrorLocked
                    onClicked: root.helpers.mirrorLocked = !root.helpers.mirrorLocked
                }
            }

            Heading { text: "Add a guide" }
            Grid {
                columns: 2
                spacing: 8
                Repeater {
                    model: [
                        { kind: "ruler", name: "Ruler" },
                        { kind: "infinite ruler", name: "Endless line" },
                        { kind: "parallel ruler", name: "Parallel lines" },
                        { kind: "perspective", name: "Perspective grid" },
                        { kind: "vanishing point", name: "1-point perspective" },
                        { kind: "two point", name: "2-point perspective" },
                        { kind: "ellipse", name: "Ellipse" },
                        { kind: "concentric ellipse", name: "Ellipses in each other" }
                    ]
                    TextButton {
                        width: (content.width - 8) / 2; height: 44
                        text: modelData.name
                        onClicked: root.helpers.addGuide(modelData.kind)
                    }
                }
            }

            Column {
                width: parent.width
                visible: root.helpers.guides.length > 0
                spacing: 6
                ToggleRow {
                    width: parent.width
                    label: "Strokes follow the guides"
                    checked: root.helpers.snapping
                    onToggled: root.helpers.snapping = !root.helpers.snapping
                }
                ToggleRow {
                    width: parent.width
                    label: "Show the guides"
                    checked: root.helpers.guidesShown
                    onToggled: root.helpers.guidesShown = !root.helpers.guidesShown
                }
                Row {
                    spacing: 8
                    TextButton {
                        // Drags the round handles; choosing a brush goes back to painting.
                        width: (content.width - 8) / 2; height: 44
                        text: moving ? "Done moving" : "Move them"
                        readonly property bool moving: studio.toolId === "KisAssistantTool"
                        checked: moving
                        onClicked: studio.trigger(moving ? "studio:brush" : "KisAssistantTool")
                    }
                    TextButton { width: (content.width - 8) / 2; height: 44; text: "Remove all"; onClicked: root.helpers.removeGuides() }
                }
                Repeater {
                    model: root.helpers.guides
                    Item {
                        width: content.width; height: 44
                        Text { x: 4; anchors.verticalCenter: parent.verticalCenter; text: modelData; color: Theme.ink; font.pixelSize: Theme.text + 1 }
                        IconButton { anchors { right: parent.right; verticalCenter: parent.verticalCenter } icon: "icon/edit-delete"; onClicked: root.helpers.removeGuide(index) }
                    }
                }
            }

            Heading { text: "Grid" }
            GridSwitch { width: parent.width; label: "Show a grid"; actionId: "view_grid" }
            GridSwitch { width: parent.width; label: "Strokes and shapes snap to it"; actionId: "view_snap_to_grid" }
        }
    }

    component GridSwitch: Item {
        property alias label: row.label
        property alias actionId: act.actionId
        implicitHeight: row.implicitHeight
        StudioAction { id: act }
        ToggleRow { id: row; anchors.fill: parent; checked: act.checked; onToggled: act.trigger() }
    }
}
