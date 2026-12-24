// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Item {
    id: page
    required property var app
    readonly property var timers: app.state.timers ?? []
    Tiles {
        id: list
        anchors.fill: parent
        count: page.timers.length
        least: 270
        tall: 148
        head: [
            Flow {
                width: list.width
                spacing: 8
                bottomPadding: 16
                Repeater {
                    model: [1, 3, 5, 10, 15, 25, 45]
                    PillButton { required property int modelData; text: qsTr("%1 min").arg(modelData); Accessible.description: qsTr("Starts a timer"); onClicked: page.app.quickTimer(modelData) }
                }
                PillButton { glyph: "timelapse"; text: qsTr("Pomodoro"); onClicked: page.app.clock.tell("StartPomodoro", {}) }
            }
        ]
        card: Tile {
            id: tile
            property int index: 0
            readonly property var timer: page.timers[index] ?? ({ state: "idle", length: 1000, total: 1000, label: "" })
            readonly property bool running: timer.state === "running"
            readonly property bool idle: timer.state === "idle"
            readonly property real rest: page.app.timerLeft(timer)
            readonly property color tint: timer.pomodoro && timer.pomodoro.phase !== "work" ? Theme.good : timer.state === "paused" ? Theme.warning : Theme.accent
            readonly property bool ringing: (page.app.state.rings ?? []).some(r => r.id === timer.id)
            label: Say.timer(timer) + ", " + Say.left(rest)
            onOpened: timer.pomodoro ? toggled() : page.app.editTimer(timer)
            onToggled: page.app.toggleTimer(timer)
            onDropped: page.app.dropTimer(timer)
            onMenu: at => page.app.timerMenu(timer, at)
            Dial {
                id: ring
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                width: 116
                height: 116
                thick: 7
                track: Theme.track
                color: tile.ringing ? Theme.warning : tile.tint
                part: tile.ringing ? 1 : tile.idle ? 0 : tile.rest / tile.timer.total
                Text { anchors.centerIn: parent; text: Say.left(tile.rest); color: Theme.text; font.pixelSize: tile.rest >= 3600000 ? 21 : 26; font.weight: Font.Light; font.features: ({ "tnum": 1 }) }
            }
            Column {
                anchors { left: ring.right; leftMargin: 14; right: parent.right; rightMargin: 10; top: parent.top; topMargin: 22 }
                spacing: 2
                Text { width: parent.width; elide: Text.ElideRight; text: Say.timer(tile.timer); textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 14; font.weight: Font.Medium }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: tile.ringing ? qsTr("The time is up") : tile.running ? qsTr("Ends at %1").arg(Say.time(page.app.now + tile.rest)) : tile.timer.state === "paused" ? qsTr("Paused") : tile.timer.label ? Say.length(tile.timer.length) : qsTr("Ready")
                    color: Theme.dim
                    font.pixelSize: 12
                }
            }
            Row {
                anchors { left: ring.right; leftMargin: 10; bottom: parent.bottom; bottomMargin: 18 }
                spacing: 4
                GlyphButton { width: 38; height: 38; size: 24; active: true; glyph: tile.running ? "pause" : "play-arrow"; label: tile.running ? qsTr("Pause") : qsTr("Start"); onClicked: tile.toggled() }
                GlyphButton { width: 38; height: 38; size: 21; visible: !tile.idle; glyph: tile.timer.once ? "close" : "replay"; label: tile.timer.once ? qsTr("Cancel") : qsTr("Reset"); onClicked: page.app.clock.act("ResetTimer", tile.timer.id) }
                GlyphButton { width: 38; height: 38; size: 21; visible: !!tile.timer.pomodoro; glyph: "skip-next"; label: qsTr("Next phase"); onClicked: page.app.clock.act("SkipPhase", tile.timer.id) }
                GlyphButton { width: 38; height: 38; size: 21; visible: tile.idle; glyph: "delete"; label: qsTr("Delete"); onClicked: tile.dropped() }
                Item {
                    visible: !tile.idle && !tile.timer.pomodoro
                    width: more.width
                    height: 38
                    Chip { id: more; anchors.verticalCenter: parent.verticalCenter; text: qsTr("+1 min"); onClicked: page.app.clock.addTime(tile.timer.id, 60000) }
                }
            }
        }
    }
    Thumb { list: list }
    Empty { shown: page.app.clock.ready && !page.timers.length; glyph: "timer"; text: qsTr("Start one from above, or make one with a name. They go on with this window closed."); action: qsTr("New timer"); onAct: page.app.editTimer(null) }
}
