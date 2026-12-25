/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
// What the size/opacity preview beside the rail shows while a finger drags.
pragma Singleton
import QtQuick 2.15

QtObject {
    property bool shown: false
    property string label: ""
    property real diameter: 0
    property real strength: 1
}
