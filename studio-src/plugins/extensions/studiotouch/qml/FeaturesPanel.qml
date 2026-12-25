/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import org.krita.studio 1.0
import "."

// Controls contributed by the other Krita Studio plugins (see StudioFeatureModel).
Item {
    implicitWidth: 380
    implicitHeight: Math.min(720, content.height)
    Flickable {
        anchors.fill: parent
        contentHeight: content.height
        clip: true
        Column {
            id: content
            width: parent.width
            spacing: 4
            Repeater {
                model: studio.features
                Column {
                    id: entry
                    width: content.width
                    property string wantedSection: section
                    readonly property bool first: index === 0
                        || studio.features.data(studio.features.index(index - 1, 0), 258) !== section
                    Text {
                        visible: entry.first
                        text: section; color: Theme.ink; font.pixelSize: Theme.title
                        topPadding: index === 0 ? 0 : 14; bottomPadding: 6
                    }
                    StudioAction { id: act; actionId: featureId }
                    Loader {
                        width: parent.width
                        property var feature: panelObject
                        source: panelUrl
                        active: ("" + panelUrl) !== ""
                        visible: active
                    }
                    ToggleRow {
                        visible: ("" + panelUrl) === "" && checkable
                        width: parent.width
                        label: act.text; checked: act.checked; onToggled: act.trigger()
                    }
                    TextButton {
                        visible: ("" + panelUrl) === "" && !checkable
                        width: parent.width; height: 44
                        text: act.text; enabled: act.enabled; onClicked: act.trigger()
                    }
                }
            }
        }
    }
}
