/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Pill {
    id: root
    readonly property var files: ({
        brushes: "BrushesPanel.qml", layers: "LayersPanel.qml", color: "ColorPanel.qml",
        tools: "ToolsPanel.qml", commands: "CommandsPanel.qml", features: "FeaturesPanel.qml",
        settings: "SettingsPanel.qml", brush: "BrushEditPanel.qml",
        guides: "GuidesPanel.qml", references: "ReferencesPanel.qml", filters: "FiltersPanel.qml"
    })
    implicitWidth: (loader.item ? loader.item.implicitWidth : 340) + 2 * Theme.pad
    implicitHeight: (loader.item ? loader.item.implicitHeight : 200) + 2 * Theme.pad

    Loader {
        id: loader
        anchors.fill: parent
        anchors.margins: Theme.pad
        source: root.files[studio.panel] || ""
    }
}
