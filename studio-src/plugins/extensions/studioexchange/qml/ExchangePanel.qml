/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
import QtQuick 2.15
import "qrc:/studiotouch/qml"

// Sharing, and assignments of the learning app, in the Studio panel of the
// touch interface. "feature" is a KisStudioAssignments.
Column {
    id: root
    width: parent ? parent.width : 380
    spacing: 8
    // A long list would push the paper and the shapes out of sight
    property bool listed: !feature.hasCurrent && feature.count <= 3
    Component.onCompleted: feature.refresh()

    TextButton { width: parent.width; height: 44; text: "Share picture"; enabled: feature.hasDocument; onClicked: feature.share() }

    // The assignment that is open
    Column {
        visible: feature.hasCurrent
        width: parent.width
        spacing: 8
        Text {
            width: parent.width; topPadding: 6
            text: feature.currentTitle; textFormat: Text.PlainText
            color: Theme.ink; font.pixelSize: Theme.text + 2; wrapMode: Text.WordWrap
        }
        Text {
            visible: text !== ""
            width: parent.width
            text: feature.currentBrief; textFormat: Text.PlainText
            color: Theme.ink; font.pixelSize: Theme.text; wrapMode: Text.WordWrap
        }
        Row {
            width: parent.width
            spacing: 8
            TextButton { width: (parent.width - 8) / 2; height: 44; text: "Save a stage"; onClicked: feature.saveStage() }
            TextButton { width: (parent.width - 8) / 2; height: 44; text: "Hand in"; onClicked: feature.handIn() }
        }
        TextButton {
            width: parent.width; height: 44
            text: root.listed ? "Hide other assignments" : "Other assignments"
            onClicked: { root.listed = !root.listed; if (root.listed) feature.refresh(); }
        }
    }
    Text {
        visible: text !== ""
        width: parent.width
        text: feature.message; textFormat: Text.PlainText
        color: Theme.soft; font.pixelSize: Theme.text; wrapMode: Text.WordWrap
    }

    TextButton {
        visible: !feature.hasCurrent && feature.count > 3
        width: parent.width; height: 44
        text: root.listed ? "Hide assignments" : "Assignments (" + feature.count + ")"
        onClicked: root.listed = !root.listed
    }
    TextButton { visible: !feature.hasAccess; width: parent.width; height: 44; text: "Allow access to the exchange folder"; onClicked: feature.allowAccess() }
    Text {
        visible: root.listed && feature.hasAccess && feature.count === 0
        width: parent.width
        text: "No assignments from the learning app yet. They go into Krita Studio, learning-exchange, in."
        color: Theme.soft; font.pixelSize: Theme.text; wrapMode: Text.WordWrap
    }
    Repeater {
        model: root.listed ? feature : null
        Rectangle {
            width: root.width
            height: lines.height + 20
            radius: 10
            color: tile.pressed ? Theme.pressed : Theme.raised
            Column {
                id: lines
                anchors { left: parent.left; right: progress.left; top: parent.top; leftMargin: 14; rightMargin: 10; topMargin: 10 }
                spacing: 2
                Text { width: parent.width; text: title; textFormat: Text.PlainText; color: Theme.ink; font.pixelSize: Theme.text + 1; elide: Text.ElideRight }
                Text {
                    visible: text !== ""
                    width: parent.width; text: brief; textFormat: Text.PlainText
                    color: Theme.soft; font.pixelSize: Theme.small
                    wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
                }
            }
            Text { id: progress; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: status; color: Theme.soft; font.pixelSize: Theme.small }
            MouseArea { id: tile; anchors.fill: parent; onClicked: feature.open(index) }
        }
    }
}
