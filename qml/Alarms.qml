// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Item {
    id: page
    required property var app
    readonly property var alarms: app.state.alarms ?? []
    readonly property var next: alarms.filter(a => a.next > 0).sort((a, b) => a.next - b.next)[0] ?? null

    Tiles {
        id: list
        anchors.fill: parent
        count: page.alarms.length
        head: [
            Item {
                width: list.width
                height: page.app.compact ? 148 : 158
                Row {
                    id: face
                    spacing: 6
                    readonly property var now: new Date(page.app.now)
                    readonly property int size: page.app.compact ? 64 : 84
                    Text { text: Say.digits(face.now.getHours(), face.now.getMinutes()); color: Theme.text; font.pixelSize: face.size; font.weight: Font.ExtraLight; font.letterSpacing: -2; font.features: ({ "tnum": 1 }) }
                    Column {
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: face.size * 0.2
                        Text { visible: Say.half; text: Say.tail(face.now.getHours()); color: Theme.dim; font.pixelSize: face.size * 0.2; font.weight: Font.Medium }
                        Text { text: Say.pad(face.now.getSeconds()); color: Theme.accent; font.pixelSize: face.size * 0.3; font.features: ({ "tnum": 1 }) }
                    }
                }
                Text {
                    y: face.height - 6
                    width: parent.width
                    elide: Text.ElideRight
                    text: Say.date(page.app.now) + (page.app.compact ? "\n" : "  ·  ") + (page.next ? qsTr("Next alarm in %1").arg(Say.ahead(page.next.next - page.app.now)) : qsTr("No alarm is on"))
                    color: Theme.dim
                    font.pixelSize: 14
                }
            }
        ]
        card: Tile {
            id: tile
            property int index: 0
            readonly property var alarm: page.alarms[index] ?? ({ time: "00:00", days: [], label: "" })
            readonly property var at: Say.alarm(alarm.time)
            readonly property var ring: (page.app.state.rings ?? []).find(r => r.id === alarm.id && r.snoozed) ?? null
            readonly property bool lit: alarm.on === true || ring !== null
            label: at.text + ", " + (alarm.label || Say.days(alarm.days))
            onOpened: page.app.editAlarm(alarm)
            onToggled: page.app.clock.enable(alarm.id, !alarm.on)
            onDropped: page.app.dropAlarm(alarm.id)
            onMenu: at => page.app.alarmMenu(alarm, at)
            Text {
                id: digits
                x: 18
                y: 10
                text: tile.at.digits
                color: tile.lit ? Theme.text : Theme.faint
                font.pixelSize: 40
                font.weight: Font.Light
                font.features: ({ "tnum": 1 })
                Behavior on color { ColorAnimation { duration: Theme.calm } }
            }
            Text { anchors { left: digits.right; leftMargin: 5; baseline: digits.baseline } text: tile.at.tail; color: Theme.dim; font.pixelSize: 14 }
            Toggle { anchors { right: parent.right; rightMargin: 18; verticalCenter: digits.verticalCenter } on: tile.alarm.on === true; label: tile.label; onToggled: tile.toggled() }
            Column {
                x: 18
                width: parent.width - 36
                anchors { bottom: parent.bottom; bottomMargin: 13 }
                spacing: 2
                Text { width: parent.width; visible: text !== ""; elide: Text.ElideRight; text: tile.alarm.label; textFormat: Text.PlainText; color: tile.lit ? Theme.text : Theme.dim; font.pixelSize: 13; font.weight: Font.Medium }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: tile.ring ? qsTr("Snoozed: rings in %1").arg(Say.ahead(tile.ring.until - page.app.boot)) : tile.alarm.days.length ? Say.days(tile.alarm.days) : tile.alarm.next ? Say.when(tile.alarm.next, page.app.now) : qsTr("Once")
                    color: tile.ring ? Theme.warning : Theme.dim
                    font.pixelSize: 12
                }
            }
        }
    }
    Thumb { list: list }
    Empty { shown: page.app.clock.ready && !page.alarms.length; glyph: "alarm"; text: qsTr("No alarms yet. They ring with this window closed too."); action: qsTr("New alarm"); onAct: page.app.editAlarm(null) }
}
