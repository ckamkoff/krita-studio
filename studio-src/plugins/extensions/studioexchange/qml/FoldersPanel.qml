/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
import QtQuick 2.15
import "qrc:/studiotouch/qml"

// The visible folder "Krita Studio": quick exports, and what is new in it.
// "feature" is a KisStudioFolders.
Column {
    id: root
    width: parent ? parent.width : 380
    spacing: 8
    Component.onCompleted: feature.refresh()

    Text {
        width: parent.width
        text: "Export the picture, without a question, into the folder Krita Studio, exports."
        color: Theme.soft; font.pixelSize: Theme.text; wrapMode: Text.WordWrap
    }
    Row {
        width: parent.width
        spacing: 8
        Repeater {
            model: [{ name: "PNG", id: "png" }, { name: "JPEG", id: "jpg" }, { name: "Photoshop", id: "psd" }]
            TextButton {
                width: (root.width - 16) / 3; height: 44
                text: modelData.name; enabled: feature.hasDocument && feature.hasAccess
                onClicked: feature.exportAs(modelData.id)
            }
        }
    }
    TextButton { visible: !feature.hasAccess; width: parent.width; height: 44; text: "Allow access to the folder"; onClicked: feature.allowAccess() }

    Text {
        visible: feature.newResources.length > 0
        width: parent.width; topPadding: 4
        text: "New in resources: " + feature.newResources.slice(0, 6).join(", ") + (feature.newResources.length > 6 ? " and " + (feature.newResources.length - 6) + " more" : "")
        textFormat: Text.PlainText
        color: Theme.ink; font.pixelSize: Theme.text; wrapMode: Text.WordWrap
    }
    TextButton {
        visible: feature.newResources.length > 0
        width: parent.width; height: 44
        text: feature.newResources.length === 1 ? "Add it" : "Add these " + feature.newResources.length + " files"
        onClicked: feature.addResources()
    }
    Repeater {
        model: feature.newPlugins
        TextButton { width: root.width; height: 44; text: "Install the plugin " + modelData; onClicked: feature.installPlugin(index) }
    }
    Text {
        visible: text !== ""
        width: parent.width
        text: feature.message; textFormat: Text.PlainText
        color: Theme.soft; font.pixelSize: Theme.text; wrapMode: Text.WordWrap
    }
    Text {
        visible: feature.hasAccess && feature.newResources.length === 0 && feature.newPlugins.length === 0 && feature.message === ""
        width: parent.width
        text: "Put brushes and palettes into resources, and plugins into plugins. They appear here."
        color: Theme.soft; font.pixelSize: Theme.small + 1; wrapMode: Text.WordWrap
    }
}
