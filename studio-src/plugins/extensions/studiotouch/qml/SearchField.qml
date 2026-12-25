/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Rectangle {
    id: root
    property alias text: input.text
    property string hint: "Search"
    implicitHeight: 44
    radius: 10
    color: Theme.raised
    border.width: input.activeFocus ? 1 : 0
    border.color: Theme.soft

    TextInput {
        id: input
        anchors { fill: parent; leftMargin: 14; rightMargin: 40 }
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.ink
        selectionColor: Theme.faint
        font.pixelSize: Theme.text + 1
        clip: true
        inputMethodHints: Qt.ImhNoPredictiveText
    }
    Text {
        visible: input.text === ""
        anchors { fill: parent; leftMargin: 14 }
        verticalAlignment: Text.AlignVCenter
        text: root.hint
        color: Theme.soft
        font.pixelSize: Theme.text + 1
    }
    Text {
        visible: input.text !== ""
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 40
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: "\u00d7"
        color: Theme.soft
        font.pixelSize: 22
        MouseArea { anchors.fill: parent; onClicked: input.text = "" }
    }
}
