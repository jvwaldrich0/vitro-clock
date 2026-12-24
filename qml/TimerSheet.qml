// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A new timer, or one that is changed.
Sheet {
    id: sheet
    required property var app
    property string key
    property int h: 0
    property int m: 5
    property int s: 0
    property string sound: "marimba"
    readonly property int length: ((h * 60 + m) * 60 + s) * 1000
    glyph: "timer"
    cardWidth: 430
    light: true
    title: key ? qsTr("Timer") : qsTr("New timer")
    first: minutes
    function show(timer) {
        const all = Math.round((timer?.length ?? 300000) / 1000);
        key = timer?.id ?? "";
        h = Math.floor(all / 3600);
        m = Math.floor(all / 60) % 60;
        s = all % 60;
        sound = timer?.sound ?? "marimba";
        name.text = timer?.label ?? "";
        open = true;
        minutes.take();
    }
    function save(start) {
        if (!length)
            return;
        open = false;
        const fields = { length: length, label: name.text, sound: sound, start: start };
        if (key)
            fields.id = key;
        app.clock.tell("SetTimer", fields);
        app.rest();
    }
    onAccepted: save(!key)
    onDismissed: app.rest()
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 8
        component Colon: Text { height: minutes.size * 1.38; verticalAlignment: Text.AlignVCenter; text: ":"; color: Theme.dim; font.pixelSize: minutes.size * 0.8; font.weight: Font.Light }
        Spin { label: qsTr("Hours"); to: 99; value: sheet.h; onMoved: value => sheet.h = value; after: minutes; size: minutes.size }
        Colon {}
        Spin { id: minutes; size: sheet.width < 380 ? 44 : 54; label: qsTr("Minutes"); value: sheet.m; onMoved: value => sheet.m = value; after: seconds }
        Colon {}
        Spin { id: seconds; size: minutes.size; label: qsTr("Seconds"); value: sheet.s; onMoved: value => sheet.s = value }
    }
    TextBox { id: name; width: parent.width; label: qsTr("Label"); hint: qsTr("Optional"); input.maximumLength: 200; onAccepted: sheet.accepted() }
    SoundRow { width: parent.width; app: sheet.app; sound: sheet.sound; onPicked: sound => sheet.sound = sound }
    buttons: [
        PillButton { visible: sheet.key === ""; primary: true; glyph: "play-arrow"; enabled: sheet.length > 0; text: qsTr("Start"); onClicked: sheet.save(true) },
        PillButton { primary: sheet.key !== ""; enabled: sheet.length > 0; text: qsTr("Save"); onClicked: sheet.save(false) },
        PillButton { text: qsTr("Cancel"); onClicked: sheet.dismiss() }
    ]
}
