/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Item {
    id: root
    property string label: ""
    property string detail: ""
    property bool checked: false
    signal toggled()
    implicitHeight: detail === "" ? 48 : 60

    Column {
        anchors { left: parent.left; right: knobTrack.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        spacing: 2
        Text { width: parent.width; text: root.label; color: Theme.ink; font.pixelSize: Theme.text + 1; elide: Text.ElideRight }
        Text { visible: text !== ""; width: parent.width; text: root.detail; color: Theme.soft; font.pixelSize: Theme.small; wrapMode: Text.WordWrap }
    }
    Rectangle {
        id: knobTrack
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 48; height: 28; radius: 14
        color: root.checked ? Theme.active : Theme.raised
        border.width: 1
        border.color: root.checked ? Theme.active : Theme.faint
        Rectangle {
            width: 20; height: 20; radius: 10
            y: 4
            x: root.checked ? 24 : 4
            color: root.checked ? Theme.activeInk : Theme.soft
        }
    }
    MouseArea { anchors.fill: parent; onClicked: root.toggled() }
}
