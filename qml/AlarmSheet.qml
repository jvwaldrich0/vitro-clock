// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A new alarm, or one that is changed.
Sheet {
    id: sheet
    required property var app
    property string key // empty for a new one
    property int hour: 7
    property int minute: 0
    property var days: []
    property string sound: "dawn"
    readonly property string time: Say.pad(hour) + ":" + Say.pad(minute)
    glyph: "alarm"
    cardWidth: 430
    light: true
    title: key ? qsTr("Alarm") : qsTr("New alarm")
    subtitle: days.length ? Say.days(days) : qsTr("Rings once")
    first: hours
    function show(alarm) {
        const soon = new Date(app.now + 3600000), at = alarm ? Say.alarm(alarm.time) : { h: soon.getHours(), m: 0 };
        key = alarm?.id ?? "";
        hour = at.h;
        minute = at.m;
        days = alarm?.days ?? [];
        sound = alarm?.sound ?? "dawn";
        name.text = alarm?.label ?? "";
        open = true;
        hours.take();
    }
    onAccepted: {
        open = false;
        const fields = { time: time, days: days, label: name.text, sound: sound };
        if (key)
            fields.id = key;
        app.clock.tell("SetAlarm", fields);
        app.rest();
    }
    onDismissed: app.rest()

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 8
        Spin {
            id: hours
            label: qsTr("Hour")
            from: Say.half ? 1 : 0
            to: Say.half ? 12 : 23
            padded: !Say.half
            value: Say.half ? sheet.hour % 12 || 12 : sheet.hour
            onMoved: value => sheet.hour = Say.half ? value % 12 + (sheet.hour < 12 ? 0 : 12) : value
            after: minutes
        }
        Text { height: hours.size * 1.38; verticalAlignment: Text.AlignVCenter; text: Say.between; color: Theme.dim; font.pixelSize: hours.size * 0.8; font.weight: Font.Light }
        Spin { id: minutes; label: qsTr("Minute"); value: sheet.minute; onMoved: value => sheet.minute = value }
        Column {
            visible: Say.half
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -10
            spacing: 4
            Repeater {
                model: 2
                Chip { required property int index; enter: false; width: 46; text: Say.tail(index * 12); tint: Theme.accent; set: (sheet.hour >= 12) === (index === 1); onClicked: sheet.hour = sheet.hour % 12 + index * 12 }
            }
        }
    }
    Row { // the days
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 6
        Repeater {
            model: Say.week()
            Rectangle {
                id: day
                required property int modelData
                readonly property bool on: sheet.days.includes(modelData)
                width: Math.min(40, (sheet.width - 32 - 40 - 36) / 7)
                height: width
                radius: width / 2
                color: on ? Theme.accent : over.containsMouse ? Theme.hover : Theme.action
                Behavior on color { ColorAnimation { duration: Theme.quick } }
                border.width: activeFocus ? 2 : 0
                border.color: Theme.text
                activeFocusOnTab: true
                Accessible.role: Accessible.CheckBox
                Accessible.name: Say.dayName(modelData, Locale.LongFormat)
                Accessible.checked: on
                Accessible.onPressAction: turn()
                Keys.onSpacePressed: turn()
                function turn() { sheet.days = on ? sheet.days.filter(d => d !== modelData) : [...sheet.days, modelData].sort(); }
                Text { anchors.centerIn: parent; text: Say.dayName(day.modelData).slice(0, 3); color: day.on ? "#ffffff" : Theme.dim; font.pixelSize: 11; font.weight: Font.Medium }
                MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: day.turn() }
            }
        }
    }
    TextBox { id: name; width: parent.width; label: qsTr("Label"); hint: qsTr("Optional"); input.maximumLength: 200; onAccepted: sheet.accepted() }
    SoundRow { width: parent.width; app: sheet.app; sound: sheet.sound; onPicked: sound => sheet.sound = sound }
    buttons: [
        PillButton { primary: true; text: qsTr("Save"); onClicked: sheet.accepted() },
        PillButton { text: qsTr("Cancel"); onClicked: sheet.dismiss() },
        PillButton { visible: sheet.key !== ""; danger: true; glyph: "delete"; text: qsTr("Delete"); onClicked: { sheet.open = false; sheet.app.dropAlarm(sheet.key); } }
    ]
}
