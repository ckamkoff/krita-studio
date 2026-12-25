/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Rectangle {
    id: root
    property alias text: caption.text
    property bool checked: false
    signal clicked()

    implicitWidth: caption.implicitWidth + 28
    implicitHeight: 40
    radius: 10
    color: checked ? Theme.active : (area.pressed ? Theme.pressed : Theme.raised)
    opacity: enabled ? 1 : 0.4

    Text {
        id: caption
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        color: root.checked ? Theme.activeInk : Theme.ink
        font.pixelSize: Theme.text
    }
    MouseArea { id: area; anchors.fill: parent; onClicked: root.clicked() }
}
