/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
// One place for sizes and colours. The greys are neutral on purpose: a tinted
// interface shifts how colours in the painting are seen.
pragma Singleton
import QtQuick 2.15

QtObject {
    readonly property int button: 48        // smallest thing a finger has to hit
    readonly property int icon: 24
    readonly property int radius: 14
    readonly property int pad: 12
    readonly property int text: 14
    readonly property int small: 12
    readonly property int title: 17

    readonly property color surface: "#f2262626"
    readonly property color raised: "#363636"
    readonly property color pressed: "#4a4a4a"
    readonly property color line: "#454545"
    readonly property color ink: "#ececec"
    readonly property color soft: "#a8a8a8"
    readonly property color faint: "#6e6e6e"
    readonly property color active: "#e2e2e2"
    readonly property color activeInk: "#1c1c1c"

    function hex(c) { return Qt.colorEqual(c, activeInk) ? "1c1c1c" : Qt.colorEqual(c, soft) ? "a8a8a8" : "ececec"; }
}
