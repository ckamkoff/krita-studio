/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
import QtQuick 2.15
import QtQuick.Window 2.15
import "."

Item {
    id: root
    implicitWidth: 360
    implicitHeight: header.height + 8 + Math.max(4, Math.min(8, list.count)) * 60 + 8 + footer.height
    property bool pickBlend: false
    property bool allModes: false
    readonly property bool selecting: studio.layers.selecting

    Row {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: Theme.button
        Item {
            width: parent.width - 5 * Theme.button
            height: parent.height
            TextButton {
                width: parent.width - 8
                anchors.verticalCenter: parent.verticalCenter
                text: root.selecting ? "Done (" + studio.layers.selectedCount + ")" : "Select"
                checked: root.selecting
                onClicked: studio.layers.selecting = !root.selecting
            }
        }
        IconButton { actionId: "add_new_paint_layer"; icon: "icon/list-add" }
        IconButton { actionId: "create_quick_group" }
        IconButton { actionId: "duplicatelayer" }
        IconButton { actionId: "merge_layer"; icon: "icon/merge-layer-below" }
        IconButton { actionId: "remove_layer"; icon: "icon/edit-delete" }
    }

    ListView {
        id: list
        visible: !root.pickBlend
        anchors { left: parent.left; right: parent.right; top: header.bottom; topMargin: 8; bottom: footer.top; bottomMargin: 8 }
        clip: true
        model: studio.layers
        interactive: dragFrom < 0
        property int dragFrom: -1
        property int dropRow: -1       // the row it would land above
        property bool dropInto: false
        property bool dragSelected: false

        delegate: Item {
            id: row
            width: list.width; height: 60
            opacity: list.dragFrom === index || (list.dragFrom >= 0 && list.dragSelected && isSelected) ? 0.4 : 1
            readonly property bool lit: root.selecting ? !!isSelected : !!isActive
            Rectangle {
                anchors { fill: parent; topMargin: 2; bottomMargin: 2; leftMargin: depth * 18 }
                radius: 10
                color: row.lit ? Theme.active : (rowArea.pressed ? Theme.pressed : Theme.raised)
                border.width: list.dropInto && list.dropRow === index ? 2 : 0
                border.color: Theme.ink

                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    onClicked: root.selecting ? studio.layers.toggleSelected(index) : studio.layers.activate(index)
                    onPressAndHold: { if (root.selecting) return; studio.layers.activate(index); nameField.visible = true; nameField.text = name; nameField.forceActiveFocus(); nameField.selectAll(); }
                }
                Rectangle {
                    id: paper
                    x: 7; anchors.verticalCenter: parent.verticalCenter
                    width: 42; height: 42; radius: 5; color: "#bdbdbd"; clip: true
                    Image {
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        source: thumb
                        cache: false
                    }
                    Rectangle {
                        visible: root.selecting
                        anchors { right: parent.right; bottom: parent.bottom; margins: 2 }
                        width: 20; height: 20; radius: 10
                        color: row.lit ? Theme.activeInk : "#80ffffff"
                        border { width: 2; color: row.lit ? "#ffffff" : Theme.faint }
                        Text { visible: row.lit; anchors.centerIn: parent; text: "\u2713"; color: "#ffffff"; font { pixelSize: 13; bold: true } }
                    }
                }
                Column {
                    anchors { left: paper.right; leftMargin: 10; right: side.left; verticalCenter: parent.verticalCenter }
                    Text {
                        width: parent.width; text: name; elide: Text.ElideRight
                        visible: !nameField.visible
                        color: row.lit ? Theme.activeInk : Theme.ink
                        opacity: shown ? 1 : 0.5
                        font.pixelSize: Theme.text + 1
                    }
                    TextInput {
                        id: nameField
                        visible: false
                        width: parent.width
                        color: row.lit ? Theme.activeInk : Theme.ink
                        font.pixelSize: Theme.text + 1
                        selectByMouse: true
                        onAccepted: { studio.layers.rename(index, text); visible = false; }
                        onActiveFocusChanged: if (!activeFocus) visible = false
                    }
                    Text {
                        visible: info !== ""
                        width: parent.width; text: info; elide: Text.ElideRight
                        color: row.lit ? "#505050" : Theme.soft; font.pixelSize: Theme.small
                    }
                }
                Row {
                    id: side
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    IconButton {
                        visible: isGroup; width: 36
                        icon: isCollapsed ? "icon/arrow-right" : "icon/arrow-down"
                        checked: row.lit
                        onClicked: studio.layers.toggleCollapsed(index)
                    }
                    IconButton {
                        width: 42
                        icon: shown ? "icon/visible" : "icon/novisible"
                        checked: row.lit
                        onClicked: studio.layers.toggleVisible(index)
                    }
                    Item {
                        width: 34; height: Theme.button
                        Column {
                            anchors.centerIn: parent; spacing: 4
                            Repeater { model: 3; Rectangle { width: 16; height: 2; radius: 1; color: row.lit ? "#606060" : Theme.faint } }
                        }
                        MouseArea {
                            anchors.fill: parent
                            preventStealing: true
                            onPressed: { list.dragSelected = isSelected; list.dragFrom = index; list.dropRow = index; }
                            onPositionChanged: {
                                var p = mapToItem(list.contentItem, mouse.x, mouse.y);
                                var at = Math.max(0, Math.min(list.count, p.y / row.height));
                                var over = Math.floor(at);
                                var part = at - over;
                                var item = list.itemAtIndex(over);
                                // The middle of a group drops into it; edges drop between rows.
                                list.dropInto = !!item && item.group && over !== index && part > 0.3 && part < 0.7;
                                list.dropRow = list.dropInto ? over : Math.round(at);
                                if (mapToItem(list, 0, mouse.y).y < 30) list.contentY = Math.max(0, list.contentY - 6);
                                else if (mapToItem(list, 0, mouse.y).y > list.height - 30)
                                    list.contentY = Math.min(Math.max(0, list.contentHeight - list.height), list.contentY + 6);
                            }
                            onReleased: {
                                var from = list.dragFrom, to = list.dropRow, into = list.dropInto;
                                list.dragFrom = -1; list.dropRow = -1; list.dropInto = false;
                                if (into) studio.layers.moveInto(from, to);
                                else if (to !== from && to !== from + 1) studio.layers.moveAbove(from, to);
                            }
                            onCanceled: { list.dragFrom = -1; list.dropRow = -1; list.dropInto = false; }
                        }
                    }
                }
            }
            readonly property bool group: isGroup
        }
        Rectangle {
            parent: list.contentItem
            visible: list.dragFrom >= 0 && !list.dropInto
            y: list.dropRow * 60 - 1
            width: list.width; height: 3; radius: 1.5; color: Theme.ink; z: 5
        }
    }

    ListView {
        id: modes
        visible: root.pickBlend
        anchors.fill: list
        clip: true
        model: root.pickBlend ? studio.layers.blendModes(root.allModes) : []
        section.property: "modelData.category"
        delegate: Rectangle {
            width: modes.width; height: 42; radius: 9
            readonly property bool current: modelData.id === studio.layers.activeBlendMode
            color: current ? Theme.active : (modeArea.pressed ? Theme.pressed : "transparent")
            Text {
                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                text: modelData.name; color: parent.current ? Theme.activeInk : Theme.ink; font.pixelSize: Theme.text + 1
            }
            Text {
                anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                text: modelData.category; color: Theme.faint; font.pixelSize: Theme.small
            }
            MouseArea { id: modeArea; anchors.fill: parent; onClicked: { studio.layers.setBlendMode(modelData.id); root.pickBlend = false; } }
        }
        footer: TextButton {
            visible: !root.allModes
            width: modes.width
            text: "Show all blending modes"
            onClicked: root.allModes = true
        }
    }

    Column {
        id: footer
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        spacing: 8
        ValueSlider {
            id: opacitySlider
            width: parent.width
            label: studio.layers.selectedCount > 1 ? "Opacity of all " + studio.layers.selectedCount : "Layer opacity"
            property real pending: -1
            value: pending >= 0 ? pending : studio.layers.activeOpacity
            // One undo step per drag, not one per pixel.
            onMoved: pending = value
            onFinished: { studio.layers.activeOpacity = pending; pending = -1; }
        }
        Row {
            width: parent.width
            spacing: 6
            TextButton {
                width: parent.width - 3 * (Theme.button + 6)
                height: Theme.button
                text: root.pickBlend ? "Back to layers" : studio.layers.activeBlendName
                onClicked: { root.pickBlend = !root.pickBlend; root.allModes = false; }
            }
            IconButton { actionId: "toggle_layer_alpha_lock"; icon: "icon/alpha-lock"; checked: studio.layers.activeAlphaLocked }
            IconButton { actionId: "toggle_layer_inherit_alpha"; icon: "icon/transparency-enabled"; checked: studio.layers.activeClipped }
            IconButton { actionId: "toggle_layer_lock"; icon: "icon/layer-locked"; checked: studio.layers.activeLocked }
        }
        Row {
            width: parent.width
            spacing: 6
            TextButton { width: (parent.width - 12) / 3; text: root.selecting ? "Select all" : "Mask"; onClicked: root.selecting ? studio.layers.selectAll() : studio.trigger("add_new_transparency_mask") }
            TextButton { width: (parent.width - 12) / 3; text: "Clip group"; onClicked: studio.trigger("create_quick_clipping_group") }
            TextButton { width: (parent.width - 12) / 3; text: "More"; onClicked: { studio.openMenu("Layer"); } }
        }
    }
}
