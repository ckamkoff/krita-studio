/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Item {
    id: root
    implicitWidth: 516
    implicitHeight: Math.min(790, content.height)

    Flickable {
        anchors.fill: parent
        contentHeight: content.height
        clip: true
        Column {
            id: content
            width: parent.width
            spacing: 6
            Text { text: "Helpers"; color: Theme.soft; font.pixelSize: Theme.small; leftPadding: 4 }
            Row {
                Repeater {
                    model: ["studio:guides", "studio:references", "studio:filters", "studio:animation", "studio:tooloptions"]
                    IconButton {
                        width: content.width / 6; height: 76
                        actionId: modelData
                        label: text
                        // These open in place of this panel, or beside the canvas
                        onClicked: studio.closePanel()
                    }
                }
            }
            Repeater {
                id: sections
                model: {
                    var out = [], m = studio.tools;
                    for (var i = 0; i < m.rowCount(); ++i) {
                        var idx = m.index(i, 0);
                        var s = m.data(idx, 259);
                        if (!out.length || out[out.length - 1].title !== s) out.push({ title: s, tools: [] });
                        out[out.length - 1].tools.push({ id: m.data(idx, 257), text: m.data(idx, 258) });
                    }
                    return out;
                }
                Column {
                    width: content.width
                    spacing: 2
                    Text { text: modelData.title; color: Theme.soft; font.pixelSize: Theme.small; topPadding: 6; leftPadding: 4 }
                    Flow {
                        width: parent.width
                        Repeater {
                            model: modelData.tools
                            IconButton {
                                width: content.width / 6; height: 76
                                actionId: modelData.id
                                label: modelData.text
                                onClicked: studio.closePanel()
                            }
                        }
                    }
                }
            }
        }
    }
}
