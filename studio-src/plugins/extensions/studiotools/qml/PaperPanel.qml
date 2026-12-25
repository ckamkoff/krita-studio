/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
import QtQuick 2.15
import "qrc:/studiotouch/qml"

// The paper of the document, in the Studio panel of the touch interface.
// "feature" is a KisStudioPaperPanel.
Column {
    id: root
    width: parent ? parent.width : 380
    spacing: 8
    Component.onCompleted: feature.open()

    function percent(value) { return Math.round(value * 100) + "%"; }

    // Two rows that scroll sideways, while the panel itself scrolls up and down
    GridView {
        id: grid
        width: parent.width
        height: 2 * cellHeight
        flow: GridView.FlowTopToBottom
        clip: true
        cellWidth: 100
        cellHeight: 124
        enabled: feature.hasDocument
        opacity: enabled ? 1 : 0.4
        model: feature.papers
        cacheBuffer: 1200
        // Keep the paper in use in sight, also when it was just imported
        readonly property int chosen: feature.current
        function showChosen() { if (chosen >= 0) positionViewAtIndex(chosen, GridView.Contain); }
        onChosenChanged: Qt.callLater(showChosen)
        Component.onCompleted: Qt.callLater(showChosen)
        delegate: Item {
            width: grid.cellWidth; height: grid.cellHeight
            readonly property bool chosen: index === feature.current
            Rectangle {
                anchors { fill: parent; margins: 2 }
                radius: 10
                color: parent.chosen ? Theme.active : (tile.pressed ? Theme.pressed : Theme.raised)
            }
            Rectangle {
                id: frame
                x: 6; y: 6; width: 88; height: 82
                color: index === 0 ? "white" : Theme.pressed
                clip: true
                Image { width: 88; height: 88; source: picture; asynchronous: true }
                Rectangle {
                    visible: index === 0
                    anchors.centerIn: parent
                    width: 76; height: 2; rotation: -43
                    color: "#aaaaaa"; antialiasing: true
                }
            }
            Text {
                anchors { left: parent.left; right: parent.right; top: frame.bottom; bottom: parent.bottom; leftMargin: 5; rightMargin: 5; bottomMargin: 3 }
                text: name
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                lineHeight: 0.9
                elide: Text.ElideRight
                color: parent.chosen ? Theme.activeInk : Theme.ink
                font.pixelSize: Theme.small
            }
            MouseArea { id: tile; anchors.fill: parent; onClicked: feature.use(index) }
        }
    }

    Row {
        width: parent.width
        spacing: 8
        readonly property real part: (width - (remove.visible ? 2 : 1) * spacing) / (remove.visible ? 3 : 2)
        TextButton { width: parent.part; height: 44; text: "Import"; enabled: feature.hasDocument; onClicked: feature.importPaper() }
        TextButton {
            width: parent.part; height: 44
            text: feature.rotation === 0 ? "Turn" : "Turned " + feature.rotation + "\u00b0"
            enabled: feature.active; onClicked: feature.rotate()
        }
        TextButton { id: remove; width: parent.part; height: 44; text: "Delete"; visible: feature.currentImported; onClicked: feature.removeCurrent() }
    }

    TextButton {
        visible: feature.active && feature.paperColor !== ""
        width: parent.width; height: 44
        text: "Color the background like this paper"
        onClicked: feature.colorBackground()
    }

    ToggleRow {
        visible: feature.hasPaper
        width: parent.width
        label: "Draw on paper"
        detail: feature.name
        checked: feature.active
        onToggled: feature.active = !feature.active
    }

    // 25% to 400%, with 100% in the middle
    PanelSlider {
        width: parent.width; label: "Grain size"; enabled: feature.active
        value: Math.log(feature.scale * 4) / Math.log(16); valueText: root.percent(feature.scale)
        onMoved: feature.scale = Math.round(Math.pow(16, value) / 4 * 100) / 100
    }
    PanelSlider {
        width: parent.width; label: "Tooth"; enabled: feature.active
        value: feature.tooth / 2; valueText: root.percent(feature.tooth)
        onMoved: feature.tooth = Math.round(value * 200) / 100
    }
    PanelSlider {
        width: parent.width; label: "Visible grain"; enabled: feature.active
        value: feature.shadow; valueText: root.percent(feature.shadow)
        onMoved: feature.shadow = Math.round(value * 100) / 100
    }
    PanelSlider {
        width: parent.width; label: "Highlights"; enabled: feature.active
        value: feature.highlight; valueText: root.percent(feature.highlight)
        onMoved: feature.highlight = Math.round(value * 100) / 100
    }

    ToggleRow {
        width: parent.width
        enabled: feature.active; opacity: enabled ? 1 : 0.4
        label: "Give smooth brushes tooth too"
        checked: feature.allBrushes
        onToggled: feature.allBrushes = !feature.allBrushes
    }
    ToggleRow {
        width: parent.width
        enabled: feature.visibleGrain; opacity: enabled ? 1 : 0.4
        label: "Show the grain in exported pictures"
        checked: feature.includeInExport
        onToggled: feature.includeInExport = !feature.includeInExport
    }
}
