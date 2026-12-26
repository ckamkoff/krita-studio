/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import org.krita.studio 1.0
import "."

// Krita's filters. Each opens its own window with a preview on the picture.
Item {
    id: root
    implicitWidth: 460
    implicitHeight: 720
    property string search: ""
    property var all: []
    Component.onCompleted: all = studio.helpers.filters()

    SearchField { id: field; width: parent.width; hint: "Search filters"; onTextChanged: root.search = text.toLowerCase() }
    Flickable {
        anchors { left: parent.left; right: parent.right; top: field.bottom; topMargin: 8; bottom: parent.bottom }
        contentHeight: content.height
        clip: true
        Column {
            id: content
            width: parent.width
            spacing: 6
            TextButton {
                visible: root.search === ""
                width: parent.width; height: 44
                text: again.text; enabled: again.enabled
                onClicked: { studio.closePanel(); again.trigger(); }
                StudioAction { id: again; actionId: "filter_apply_again" }
            }
            Repeater {
                model: root.all
                Column {
                    // Without the first group, which repeats some of the others
                    readonly property var shown: root.search === "" ? modelData.filters
                        : index === 0 ? [] : modelData.filters.filter(function(f) { return f.name.toLowerCase().indexOf(root.search) >= 0; })
                    visible: shown.length > 0
                    width: content.width
                    spacing: 6
                    Text { text: modelData.title; color: Theme.soft; font.pixelSize: Theme.small; topPadding: 6; leftPadding: 4 }
                    Grid {
                        columns: 2
                        spacing: 6
                        Repeater {
                            model: parent.parent.shown
                            TextButton {
                                width: (content.width - 6) / 2; height: 44
                                text: modelData.name; enabled: act.enabled
                                // Closed first, so that the window comes up over the picture
                                onClicked: { studio.closePanel(); act.trigger(); }
                                StudioAction { id: act; actionId: modelData.id }
                            }
                        }
                    }
                }
            }
        }
    }
}
