/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import QtQuick.Window 2.15
import org.krita.studio 1.0
import "."

// A button for one action by name; see StudioAction.
Item {
    id: root
    property string actionId: ""
    property string icon: action.icon      // "action/<id>" or "icon/<name>"
    property string label: ""              // optional text below the icon
    property bool checked: action.checked
    property bool dim: actionId !== "" && !action.enabled
    // Set these to let a long press give the button another command.
    property string editGroup: ""
    property int editIndex: -1
    property alias text: action.text
    signal clicked()
    signal held()

    implicitWidth: Theme.button
    implicitHeight: Theme.button
    opacity: dim ? 0.35 : 1

    StudioAction { id: action; actionId: root.actionId }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 3
        radius: Theme.radius - 4
        color: root.checked ? Theme.active : (area.pressed ? Theme.pressed : "transparent")
    }
    Image {
        id: picture
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: root.label === "" ? 0 : -15
        width: Theme.icon
        height: Theme.icon
        sourceSize: Qt.size(Theme.icon * Screen.devicePixelRatio, Theme.icon * Screen.devicePixelRatio)
        source: root.icon === "" ? "" : "image://studio/" + root.icon + "?" + Theme.hex(root.checked ? Theme.activeInk : Theme.ink)
    }
    Text {
        visible: root.label !== ""
        anchors { left: parent.left; right: parent.right; top: picture.bottom; topMargin: 3; leftMargin: 3; rightMargin: 3 }
        text: root.label
        color: root.checked ? Theme.activeInk : Theme.soft
        font.pixelSize: Theme.small
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        wrapMode: Text.WordWrap
        maximumLineCount: 2
        lineHeight: 0.95
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: {
            if (root.dim) return;
            root.clicked();
            if (root.actionId !== "") action.trigger();
        }
        onPressAndHold: {
            if (root.editIndex >= 0) studio.editButton(root.editGroup, root.editIndex);
            root.held();
        }
    }
}
