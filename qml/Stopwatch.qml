// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Item {
    id: page
    required property var app
    readonly property var watch: app.state.stopwatch ?? ({ running: false, sum: 0, start: 0, laps: [] })
    readonly property bool fresh: !watch.running && !watch.sum
    readonly property var laps: watch.laps.map((at, i) => at - (i ? watch.laps[i - 1] : 0))
    readonly property real best: Math.min(...laps)
    readonly property real worst: Math.max(...laps)
    property real shown: watch.sum
    function look() { shown = watch.sum + (watch.running ? app.clock.boot() - watch.start : 0); }
    onWatchChanged: look()
    Timer { interval: 33; repeat: true; running: page.watch.running && page.visible && page.app.seen; onTriggered: page.look() }

    readonly property bool side: width > 620 && laps.length > 0 // the laps beside it
    Item {
        id: face
        width: page.side ? page.width - 300 : page.width
        height: page.side ? page.height : dial.height + 86
        Dial {
            id: dial
            anchors.horizontalCenter: parent.horizontalCenter
            y: page.side ? Math.max(0, (parent.height - height - 86) / 2) : page.laps.length ? 4 : Math.max(4, (page.height - height - 100) / 2)
            width: Math.min(270, parent.width - 20, page.height - (page.laps.length && !page.side ? 230 : 110))
            height: width
            thick: 8
            track: Theme.track
            color: Theme.accent
            part: page.shown % 60000 / 60000
            Text { anchors.centerIn: parent; text: Say.lasted(page.shown); color: Theme.text; font.pixelSize: dial.width * (page.shown >= 3600000 ? 0.145 : 0.18); font.weight: Font.Light; font.features: ({ "tnum": 1 }) }
            Text {
                anchors { horizontalCenter: parent.horizontalCenter; top: parent.verticalCenter; topMargin: dial.width * 0.15 }
                visible: page.laps.length > 0
                text: qsTr("Lap %1").arg(page.laps.length + 1) + "  " + Say.lasted(page.shown - (page.watch.laps[page.laps.length - 1] ?? 0))
                color: Theme.dim
                font.pixelSize: 13
                font.features: ({ "tnum": 1 })
            }
        }
        Row {
            anchors { horizontalCenter: parent.horizontalCenter; top: dial.bottom; topMargin: 24 }
            spacing: 10
            PillButton { height: 38; enabled: !page.fresh; glyph: page.watch.running ? "flag" : "replay"; text: page.watch.running ? qsTr("Lap") : qsTr("Reset"); onClicked: page.app.lapOrReset() }
            PillButton { height: 38; primary: true; glyph: page.watch.running ? "pause" : "play-arrow"; text: page.watch.running ? qsTr("Pause") : page.fresh ? qsTr("Start") : qsTr("Resume"); onClicked: page.app.toggleWatch() }
        }
    }
    ListView {
        id: list
        acceptedButtons: Qt.NoButton
        visible: page.laps.length > 0
        anchors { top: page.side ? parent.top : face.bottom; bottom: parent.bottom; right: parent.right; left: page.side ? face.right : parent.left }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: page.laps.length
        delegate: Item {
            id: row
            required property int index
            readonly property int lap: page.laps.length - 1 - index
            readonly property real lasted: page.laps[lap] ?? 0
            readonly property color tint: page.laps.length < 3 ? Theme.text : lasted === page.best ? Theme.good : lasted === page.worst ? Theme.danger : Theme.text
            width: list.width - 8
            height: 38
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.edge }
            Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Lap %1").arg(row.lap + 1) + (page.laps.length < 3 ? "" : row.lasted === page.best ? "  " + qsTr("fastest") : row.lasted === page.worst ? "  " + qsTr("slowest") : ""); color: Theme.dim; font.pixelSize: 13 }
            Text { anchors { right: parent.right; rightMargin: 96; verticalCenter: parent.verticalCenter } text: Say.lasted(row.lasted); color: row.tint; font.pixelSize: 14; font.features: ({ "tnum": 1 }) }
            Text { anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: Say.lasted(page.watch.laps[row.lap] ?? 0); color: Theme.faint; font.pixelSize: 13; font.features: ({ "tnum": 1 }) }
        }
    }
    Thumb { list: list }
}
