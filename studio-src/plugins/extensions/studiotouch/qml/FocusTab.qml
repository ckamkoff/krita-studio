/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

// All that is left of the interface in focus mode.
Item {
    implicitWidth: 64
    implicitHeight: 64
    Rectangle {
        width: 44; height: 44; radius: 22
        anchors.centerIn: parent
        color: Theme.surface
        opacity: 0.45
    }
    IconButton { anchors.centerIn: parent; actionId: "studio:focus"; checked: false; opacity: 0.7 }
}
