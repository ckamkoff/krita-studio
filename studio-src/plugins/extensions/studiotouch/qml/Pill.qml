/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import "."

Rectangle {
    color: Theme.surface
    radius: Theme.radius
    border.width: 1
    border.color: Theme.line
    // A tap between two buttons must not fall through to the window below.
    MouseArea { anchors.fill: parent; z: -1; acceptedButtons: Qt.AllButtons }
}
