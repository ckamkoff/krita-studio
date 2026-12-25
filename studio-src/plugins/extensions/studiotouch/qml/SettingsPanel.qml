/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Item {
    implicitWidth: root.width
    implicitHeight: root.implicitHeight

    Column {
        id: root
        width: 380
        spacing: 6
        Text { text: "Interface"; color: Theme.ink; font.pixelSize: Theme.title; bottomPadding: 4 }
        ToggleRow {
            width: parent.width
            label: "Left-handed"
            detail: "Moves the size and opacity rail to the right and the tools to the left."
            checked: studio.leftHanded
            onToggled: studio.leftHanded = !studio.leftHanded
        }
        ToggleRow {
            width: parent.width
            label: "Only the pen paints"
            detail: "Fingers move, zoom and turn the canvas. Turn off to paint with a finger too."
            checked: studio.penOnly
            onToggled: studio.penOnly = !studio.penOnly
        }
        ToggleRow {
            width: parent.width
            label: "Switch automatically"
            detail: "Desktop interface with a keyboard, mouse, DeX or external display. " + studio.hardwareText + "."
            checked: studio.autoSwitch
            onToggled: studio.autoSwitch = !studio.autoSwitch
        }
        ToggleRow {
            width: parent.width
            label: "Animation strip"
            checked: studio.animationStrip
            onToggled: studio.animationStrip = !studio.animationStrip
        }
        Item { width: 1; height: 4 }
        TextButton { width: parent.width; height: 44; text: "Desktop interface"; onClicked: studio.showDesktop() }
        TextButton { width: parent.width; height: 44; text: "Krita settings"; onClicked: { studio.closePanel(); studio.trigger("options_configure"); } }
        TextButton { width: parent.width; height: 44; text: "Put all buttons back as they were"; onClicked: studio.resetButtons() }
        Text {
            width: parent.width
            topPadding: 6
            wrapMode: Text.WordWrap
            text: "Hold a button on the rail, the left of the tool bar or the pen menu to give it another command."
            color: Theme.soft; font.pixelSize: Theme.small + 1
        }
    }
}
