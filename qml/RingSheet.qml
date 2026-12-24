// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Over everything while something rings. It leaves when nothing does, wherever it was answered.
Item {
    id: sheet
    required property var app
    readonly property var rings: (app.state.rings ?? []).filter(r => !r.snoozed)
    readonly property bool open: rings.length > 0
    property var last: ({ kind: "alarm", due: 0, label: "" }) // while it fades
    readonly property var ring: rings[0] ?? last
    onRingsChanged: if (rings.length) last = rings[0]
    property Item before // had the keyboard
    onOpenChanged: {
        if (open) {
            before = Window.activeFocusItem;
            hush.forceActiveFocus();
        } else {
            before ? before.forceActiveFocus() : app.rest();
        }
    }
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.calm } }
    Item { id: hush } // what was being typed when it came doesn't answer it
    Timer { interval: 700; running: sheet.open; onTriggered: stop.forceActiveFocus() }
    Keys.onPressed: event => {
        if (hush.activeFocus)
            return;
        if (event.key === Qt.Key_S || event.key === Qt.Key_Z)
            sheet.app.clock.act("Snooze");
        else if (event.key === Qt.Key_Escape)
            sheet.app.clock.act("Stop");
        else
            return;
        event.accepted = true;
    }
    Rectangle { anchors.fill: parent; radius: sheet.app.filled ? 0 : 12; color: Theme.dark ? Qt.rgba(0.05, 0.05, 0.07, 0.94) : Qt.rgba(0.96, 0.96, 0.98, 0.95) }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: {} }
    Column {
        anchors.centerIn: parent
        width: Math.min(420, parent.width - 40)
        spacing: 8
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 96
            height: 110
            Rectangle {
                anchors.centerIn: bell
                width: 84
                height: 84
                radius: 42
                color: Qt.alpha(Theme.accent, 0.25)
                SequentialAnimation on scale {
                    running: sheet.open && sheet.app.seen && Theme.pace > 0
                    loops: Animation.Infinite
                    NumberAnimation { from: 0.8; to: 1.14; duration: 700; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 1.14; to: 0.8; duration: 700; easing.type: Easing.InOutSine }
                }
            }
            Rectangle { id: bell; anchors.horizontalCenter: parent.horizontalCenter; y: 14; width: 68; height: 68; radius: 34; color: Theme.accent; Glyph { anchors.centerIn: parent; size: 36; name: sheet.ring.kind === "timer" ? "timer" : "alarm"; color: "#ffffff" } }
        }
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: sheet.ring.kind === "timer" ? qsTr("The time is up") : Say.time(sheet.ring.due); color: Theme.text; font.pixelSize: sheet.ring.kind === "timer" ? 34 : 58; font.weight: Font.Light; font.features: ({ "tnum": 1 }) }
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight; text: Say.ring(sheet.ring); textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 18; font.weight: Font.Medium }
        Text {
            visible: sheet.rings.length > 1
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            text: qsTr("And also: %1").arg(sheet.rings.slice(1).map(r => Say.ring(r) + (r.kind === "alarm" ? " " + Say.time(r.due) : "")).join(", "))
            textFormat: Text.PlainText
            color: Theme.dim
            font.pixelSize: 13
        }
        Item { width: 1; height: 14 }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12
            PillButton { height: 46; glyph: "snooze"; text: sheet.rings.length === 1 && sheet.ring.kind === "timer" ? qsTr("1 more minute") : qsTr("Snooze %n minute(s)", "", sheet.app.state.settings?.snooze ?? 10); onClicked: sheet.app.clock.act("Snooze"); KeyNavigation.right: stop }
            PillButton { id: stop; height: 46; primary: true; glyph: "stop"; text: sheet.rings.length > 1 ? qsTr("Stop all") : qsTr("Stop"); onClicked: sheet.app.clock.act("Stop") }
        }
    }
}
