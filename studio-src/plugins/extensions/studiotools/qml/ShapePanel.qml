/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
import QtQuick 2.15
import "qrc:/studiotouch/qml"

// QuickShape, in the Studio panel of the touch interface.
// "feature" is a KisStudioShapePanel.
Column {
    width: parent ? parent.width : 380
    spacing: 8

    ToggleRow {
        width: parent.width
        label: "QuickShape"
        detail: "Hold the pen still at the end of a stroke to snap it to a clean shape."
        checked: feature.quickShape
        onToggled: feature.quickShape = !feature.quickShape
    }
    PanelSlider {
        width: parent.width; label: "Hold for"; enabled: feature.quickShape
        value: (feature.holdTime - 0.3) / 1.7; valueText: feature.holdTime.toFixed(1) + " s"
        onMoved: feature.holdTime = 0.3 + value * 1.7
    }
    ToggleRow {
        width: parent.width
        enabled: feature.quickShape; opacity: enabled ? 1 : 0.4
        label: "Tidy up circles, squares and level lines"
        checked: feature.perfect
        onToggled: feature.perfect = !feature.perfect
    }
}
