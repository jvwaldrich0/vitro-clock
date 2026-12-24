// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Sheet {
    id: sheet
    required property var app
    readonly property var settings: app.state.settings ?? ({ snooze: 10, wake: true })
    glyph: "settings"
    light: true
    title: qsTr("Preferences")
    subtitle: "Vitro Clock " + Qt.application.version
    onAccepted: open = false
    onDismissed: app.rest()
    component Words: Text { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.12; color: Theme.dim; font.pixelSize: 12 }
    component Group: Rectangle {
        default property alias content: inside.data
        width: parent.width
        height: inside.height + 24
        radius: 14
        color: Theme.row
        border.color: Theme.edge
        Column { id: inside; x: 14; y: 12; width: parent.width - 28; spacing: 8 }
    }
    Group {
        Item {
            width: parent.width
            height: 30
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Snooze"); color: Theme.text; font.pixelSize: 13 }
            Row {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 6
                Repeater {
                    model: [5, 10, 15]
                    Chip { required property int modelData; text: qsTr("%1 min").arg(modelData); tint: Theme.accent; set: sheet.settings.snooze === modelData; onClicked: sheet.app.clock.tell("SetSettings", { snooze: modelData }) }
                }
            }
        }
    }
    Group {
        Item {
            width: parent.width
            height: 26
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Wake from sleep"); color: Theme.text; font.pixelSize: 13 }
            Toggle { anchors { right: parent.right; verticalCenter: parent.verticalCenter } enabled: sheet.app.state.wake === true; on: enabled && sheet.settings.wake; label: qsTr("Wake from sleep"); onToggled: on => sheet.app.clock.tell("SetSettings", { wake: on }) }
        }
        Words { text: sheet.app.state.wake ? qsTr("For alarms and timers, if the computer can do it. It can't when it is off or hibernates. What was due in the last 10 minutes rings when it is back, and before that you are told.") : qsTr("The system doesn't allow it here. What was due in the last 10 minutes rings when the computer is back, and before that you are told.") }
    }
    Group {
        Words { text: qsTr("A service of the system keeps your alarms on this computer and rings them, with or without this window, and makes a copy each day.") }
        Flow {
            width: parent.width
            spacing: 8
            PillButton { glyph: "upload"; text: qsTr("Export"); onClicked: { sheet.open = false; sheet.app.saveFile(); } }
            PillButton { glyph: "download"; text: qsTr("Import"); onClicked: { sheet.open = false; sheet.app.loadFile(); } }
        }
    }
    buttons: PillButton { primary: true; text: qsTr("Done"); onClicked: sheet.dismiss() }
}
