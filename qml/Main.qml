// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
import QtQuick
import QtQuick.Window

Window {
    id: window
    required property var clock // Mirror
    readonly property var state: clock.state
    readonly property bool filled: visibility === Window.Maximized || visibility === Window.FullScreen
    readonly property bool compact: width < 660 // the pages are below, not beside
    readonly property int sideWidth: compact ? 0 : 214
    readonly property bool seen: visible && visibility !== Window.Minimized
    readonly property bool sheetOpen: rings.open || [alarmSheet, timerSheet, preferences, files, picker].some(s => s.open)

    property string page: "alarms"
    property double now: Date.now()
    property double boot: clock.boot()
    readonly property double minute: Math.floor(now / 60000) * 60000 // changes less often
    readonly property var pages: [
        { key: "alarms", name: qsTr("Alarms"), glyph: "alarm", note: soon ? Say.ahead(soon - now) : "" },
        { key: "timers", name: qsTr("Timers"), glyph: "timer", note: running.length ? Say.left(Math.min(...running.map(timerLeft))) : "" },
        { key: "stopwatch", name: qsTr("Stopwatch"), glyph: "avg-pace", note: state.stopwatch?.running ? Say.left(Math.floor((state.stopwatch.sum + boot - state.stopwatch.start) / 1000) * 1000) : "" },
        { key: "world", name: qsTr("World clock"), short: qsTr("World"), glyph: "public", note: "" }]
    readonly property var running: (state.timers ?? []).filter(t => t.state === "running")
    readonly property double soon: Math.min(...(state.alarms ?? []).filter(a => a.next > 0).map(a => a.next), Infinity) % Infinity || 0

    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: pages.find(p => p.key === page).name + " — Vitro Clock"
    width: 940
    height: 640
    minimumWidth: 340
    minimumHeight: 560
    visible: true
    Settings { property alias page: window.page }

    function come() {
        visibility === Window.Minimized ? showNormal() : show();
        raise();
        requestActivate();
        tick();
    }
    function tick() { // only while it is seen, and at the moment that something changes
        now = Date.now();
        boot = clock.boot();
        if (!seen)
            return;
        let wait = 1000 - now % 1000;
        for (const timer of running)
            wait = Math.min(wait, (timer.end - boot) % 1000 || 1000);
        beat.interval = Math.max(5, Math.ceil(wait) + 1);
        beat.restart();
    }
    Timer { id: beat; onTriggered: window.tick() }
    onSeenChanged: tick()
    onStateChanged: tick()

    function rest() { home.forceActiveFocus(); }
    function toast(text, glyph, action, run) { note.show(text, glyph, action, run); }
    function go(key) {
        if (page !== key)
            turn.restart();
        page = key;
        rest();
    }
    function timerLeft(timer) { return timer.state === "running" ? Math.max(0, timer.end - boot) : timer.state === "paused" ? timer.left : timer.length; }

    function editAlarm(alarm) { alarmSheet.show(alarm); }
    function editTimer(timer) { timerSheet.show(timer); }
    function quickTimer(minutes) { clock.tell("SetTimer", { length: minutes * 60000, sound: "marimba", start: true, once: true }); }
    function dropAlarm(id) {
        const alarm = state.alarms.find(a => a.id === id);
        clock.act("RemoveAlarm", id);
        toast(qsTr("Deleted: %1").arg(alarm.label || Say.alarm(alarm.time).text), "delete", qsTr("Undo"), () => clock.tell("SetAlarm", alarm));
        rest();
    }
    function dropTimer(timer) {
        clock.act("RemoveTimer", timer.id);
        if (!timer.pomodoro)
            toast(qsTr("Deleted: %1").arg(Say.timer(timer)), "delete", qsTr("Undo"), () => clock.tell("SetTimer", { id: timer.id, length: timer.length, label: timer.label, sound: timer.sound, once: timer.once }));
        rest();
    }
    function toggleTimer(timer) { clock.act(timer.state === "running" ? "PauseTimer" : "StartTimer", timer.id); }
    function toggleWatch() { clock.act("Stopwatch", state.stopwatch.running ? "pause" : "start"); }
    function lapOrReset() { clock.act("Stopwatch", state.stopwatch.running ? "lap" : "reset"); }
    function addCity() {
        const all = clock.zones();
        picker.show(all, -1, i => clock.setCities([...state.cities, all[i].zone]));
    }
    function dropCity(zone) {
        const before = state.cities;
        clock.setCities(before.filter(c => c !== zone));
        toast(qsTr("Removed: %1").arg(clock.city(zone, now).name), "delete", qsTr("Undo"), () => clock.setCities(before));
        rest();
    }
    function menu(all, at) { picker.show(all, -1, i => all[i].act(), at); }
    function alarmMenu(alarm, at) {
        menu([{ name: qsTr("Edit"), glyph: "edit", act: () => editAlarm(alarm) }, { name: alarm.on ? qsTr("Turn off") : qsTr("Turn on"), glyph: alarm.on ? "alarm-off" : "alarm", act: () => clock.enable(alarm.id, !alarm.on) },
            { name: qsTr("Delete"), glyph: "delete", danger: true, line: true, act: () => dropAlarm(alarm.id) }], at);
    }
    function timerMenu(timer, at) {
        menu([{ name: qsTr("Edit"), glyph: "edit", off: !!timer.pomodoro, act: () => editTimer(timer) }, { name: timer.state === "running" ? qsTr("Pause") : qsTr("Start"), glyph: timer.state === "running" ? "pause" : "play-arrow", act: () => toggleTimer(timer) },
            { name: qsTr("Delete"), glyph: "delete", danger: true, line: true, act: () => dropTimer(timer) }], at);
    }
    function cityMenu(zone, at) {
        const cities = state.cities, i = cities.indexOf(zone), move = by => { const next = [...cities]; next.splice(i, 1); next.splice(i + by, 0, zone); clock.setCities(next); };
        menu([{ name: qsTr("Move back"), glyph: "arrow-upward", off: i === 0, act: () => move(-1) }, { name: qsTr("Move forward"), glyph: "arrow-downward", off: i === cities.length - 1, act: () => move(1) }, { name: qsTr("Remove"), glyph: "delete", danger: true, line: true, act: () => dropCity(zone) }], at);
    }
    function add() { page === "alarms" ? editAlarm(null) : page === "timers" ? editTimer(null) : page === "world" ? addCity() : toggleWatch(); }
    function saveFile() { files.save(); }
    function loadFile() { files.load(); }

    Component.onCompleted: { Theme.pace = clock.pace; Theme.weekStart = clock.weekStart; tick(); }
    Connections { target: window.clock; function onFailed(text) { window.toast(text, "error"); } }
    Frame { id: frame; window: window; radius: 12 }

    Shortcut { sequences: [StandardKey.Quit, StandardKey.Close]; onActivated: window.close() }
    Shortcut { sequences: [StandardKey.New]; enabled: !window.sheetOpen; onActivated: window.add() }
    Shortcut { sequence: "Ctrl+,"; enabled: !window.sheetOpen; onActivated: preferences.open = true }
    Shortcut { sequence: "Space"; enabled: !window.sheetOpen && window.page === "stopwatch"; onActivated: window.toggleWatch() }
    Shortcut { sequences: ["L", "R"]; enabled: !window.sheetOpen && window.page === "stopwatch"; onActivated: window.lapOrReset() }
    Repeater {
        model: window.pages.length
        Item { required property int index; Shortcut { sequence: "Ctrl+" + (index + 1); enabled: !window.sheetOpen; onActivated: window.go(window.pages[index].key) } }
    }

    Rectangle {
        anchors.fill: parent
        radius: window.filled ? 0 : 12
        color: Theme.glass(frame.blur)
        border.width: window.filled ? 0 : 1
        border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(0, 0, 0, 0.1)
    }
    Rectangle {
        visible: !window.compact
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; margins: window.filled ? 0 : 1 }
        width: window.sideWidth - 1
        topLeftRadius: window.filled ? 0 : 11
        bottomLeftRadius: topLeftRadius
        color: Theme.side()
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
    }
    MouseArea { // any empty spot moves the window
        anchors.fill: parent
        property point from
        onPressed: mouse => { from = Qt.point(mouse.x, mouse.y); window.rest(); }
        onPositionChanged: mouse => {
            if (pressed && Math.hypot(mouse.x - from.x, mouse.y - from.y) > 5)
                window.startSystemMove();
        }
        onDoubleClicked: mouse => {
            if (mouse.y < 48)
                window.filled ? window.showNormal() : window.showMaximized();
        }
    }
    Item { id: home; focus: true; Keys.onDownPressed: nextItemInFocusChain(true).forceActiveFocus() }

    component Entry: Rectangle {
        id: entry
        required property int index
        readonly property var target: window.pages[index]
        readonly property bool on: window.page === target.key
        radius: 11
        color: on ? Qt.alpha(Theme.accent, Theme.dark ? 0.24 : 0.16) : over.containsMouse ? Theme.hover : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.quick } }
        border.width: activeFocus ? 2 : 0
        border.color: Theme.accent
        activeFocusOnTab: true
        Accessible.role: Accessible.PageTab
        Accessible.name: target.name
        Accessible.onPressAction: window.go(target.key)
        Keys.onReturnPressed: window.go(target.key)
        Keys.onSpacePressed: window.go(target.key)
        Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
        Keys.onDownPressed: nextItemInFocusChain(true).forceActiveFocus()
        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: window.go(entry.target.key) }
    }
    Column { // beside
        visible: !window.compact
        enabled: !window.sheetOpen // or Tab would leave the sheet
        x: 9
        y: 52
        width: window.sideWidth - 18
        spacing: 3
        Repeater {
            model: window.pages.length
            Entry {
                id: wide
                width: parent.width
                height: 36
                Glyph { x: 11; anchors.verticalCenter: parent.verticalCenter; size: 18; name: wide.target.glyph; color: wide.on ? Theme.accent : Theme.dim }
                Text { x: 38; anchors.verticalCenter: parent.verticalCenter; width: parent.width - x - beside.width - 14; elide: Text.ElideRight; text: wide.target.name; color: Theme.text; font.pixelSize: 13; font.weight: wide.on ? Font.DemiBold : Font.Normal }
                Text { id: beside; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: wide.target.note; color: Theme.dim; font.pixelSize: 11; font.features: ({ "tnum": 1 }) }
            }
        }
    }
    Row { // or below
        id: below
        visible: window.compact
        enabled: !window.sheetOpen
        anchors { bottom: parent.bottom; bottomMargin: 8; horizontalCenter: parent.horizontalCenter }
        height: 50
        spacing: 4
        Repeater {
            model: window.pages.length
            Entry {
                id: narrow
                width: Math.min(120, (window.width - 28) / 4)
                height: 50
                Glyph { anchors.horizontalCenter: parent.horizontalCenter; y: 7; size: 20; name: narrow.target.glyph; color: narrow.on ? Theme.accent : Theme.dim }
                Text { width: parent.width - 6; x: 3; y: 30; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: narrow.target.note || narrow.target.short || narrow.target.name; color: narrow.on ? Theme.text : Theme.dim; font.pixelSize: 11; font.features: ({ "tnum": 1 }) }
            }
        }
    }

    Item {
        id: main
        enabled: !window.sheetOpen
        anchors { fill: parent; leftMargin: window.sideWidth + (window.compact ? 16 : 24); rightMargin: window.compact ? 16 : 22; topMargin: 12; bottomMargin: window.compact ? 66 : 14 }
        Text { x: window.compact ? 72 : 0; height: 30; verticalAlignment: Text.AlignVCenter; text: window.pages.find(p => p.key === window.page).name; color: Theme.text; font.pixelSize: 17; font.weight: Font.DemiBold }
        Row {
            anchors.right: parent.right
            y: 1
            spacing: 4
            GlyphButton { visible: window.page !== "stopwatch"; glyph: "add"; size: 21; tint: Theme.accent; label: window.page === "alarms" ? qsTr("New alarm") : window.page === "timers" ? qsTr("New timer") : qsTr("Add a city"); onClicked: window.add() }
            GlyphButton { glyph: "settings"; label: qsTr("Preferences"); onClicked: preferences.open = true }
        }
        Rectangle { // what was missed, until it is read
            id: bar
            readonly property var notices: window.state.notices ?? []
            readonly property bool shown: notices.length > 0
            property string words
            onNoticesChanged: if (shown) words = notices.slice(0, 3).map(n => Say.notice(n, window.now)).join("\n") + (notices.length > 3 ? "\n" + qsTr("And %n more.", "", notices.length - 3) : "")
            y: 40
            width: parent.width
            height: shown ? said.height + 20 : 0
            Behavior on height { NumberAnimation { duration: Theme.calm; easing.type: Easing.OutCubic } }
            clip: true
            radius: 12
            color: Qt.alpha(Theme.warning, 0.14)
            border.width: shown ? 1 : 0
            border.color: Qt.alpha(Theme.warning, 0.35)
            Accessible.role: Accessible.AlertMessage
            Accessible.name: words
            Glyph { x: 12; y: 10; size: 18; name: "warning"; color: Theme.warning }
            Text { id: said; x: 40; y: 10; width: parent.width - 84; wrapMode: Text.Wrap; lineHeight: 1.12; text: bar.words; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 12 }
            GlyphButton { anchors { right: parent.right; rightMargin: 6 } y: 5; glyph: "close"; label: qsTr("I saw it"); onClicked: window.clock.clearNotices() }
        }
        Item {
            id: holder
            anchors { fill: parent; topMargin: bar.y + bar.height + (bar.height > 0 ? 12 : 4) }
            transform: Translate { id: slide }
            ParallelAnimation {
                id: turn
                NumberAnimation { target: holder; property: "opacity"; from: 0.2; to: 1; duration: Theme.calm; easing.type: Easing.OutCubic }
                NumberAnimation { target: slide; property: "y"; from: 10; to: 0; duration: Theme.calm; easing.type: Easing.OutCubic }
            }
            Loader { anchors.fill: parent; sourceComponent: ({ alarms: alarmPage, timers: timerPage, stopwatch: watchPage, world: worldPage })[window.page] }
            Component { id: alarmPage; Alarms { app: window } }
            Component { id: timerPage; Timers { app: window } }
            Component { id: watchPage; Stopwatch { app: window } }
            Component { id: worldPage; World { app: window } }
        }
    }
    WindowButtons { x: 18; y: 17.5; window: window }

    Toast { id: note; z: 30; lift: window.compact ? 72 : 24 }
    AlarmSheet { id: alarmSheet; app: window }
    TimerSheet { id: timerSheet; app: window }
    PreferencesSheet { id: preferences; app: window }
    ImportSheet { id: files; app: window }
    Picker { id: picker; onClosed: window.rest() }
    RingSheet { id: rings; z: 60; anchors.fill: parent; app: window }

    Repeater { // the edges resize the window
        model: window.filled ? [] : [Qt.TopEdge, Qt.BottomEdge, Qt.LeftEdge, Qt.RightEdge, Qt.TopEdge | Qt.LeftEdge, Qt.TopEdge | Qt.RightEdge, Qt.BottomEdge | Qt.LeftEdge, Qt.BottomEdge | Qt.RightEdge]
        MouseArea {
            required property int modelData
            readonly property bool atLeft: modelData & Qt.LeftEdge
            readonly property bool atRight: modelData & Qt.RightEdge
            readonly property bool atTop: modelData & Qt.TopEdge
            readonly property bool atBottom: modelData & Qt.BottomEdge
            readonly property bool corner: (atLeft || atRight) && (atTop || atBottom)
            readonly property int thick: corner ? 10 : 5
            x: atRight ? window.width - thick : atLeft ? 0 : 10
            y: atBottom ? window.height - thick : atTop ? 0 : 10
            width: atLeft || atRight ? thick : window.width - 20
            height: atTop || atBottom ? thick : window.height - 20
            cursorShape: !corner ? (atLeft || atRight ? Qt.SizeHorCursor : Qt.SizeVerCursor) : atLeft === atTop ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(modelData)
        }
    }
}
