// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Item {
    id: page
    required property var app
    readonly property var cities: app.state.cities ?? []
    Tiles {
        id: list
        anchors.fill: parent
        count: page.cities.length
        tall: 104
        head: [
            Item {
                width: list.width
                height: 172
                Dial {
                    id: here
                    readonly property var now: new Date(page.app.now)
                    width: 148
                    height: 148
                    thick: 5
                    track: Theme.track
                    color: Theme.accent
                    hands: Theme.text
                    hour: now.getHours()
                    minute: now.getMinutes()
                    second: now.getSeconds()
                    part: now.getSeconds() / 60
                }
                Column {
                    anchors { left: here.right; leftMargin: 22; right: parent.right; verticalCenter: here.verticalCenter }
                    spacing: 3
                    Text { text: Say.time(page.app.now); color: Theme.text; font.pixelSize: page.app.compact ? 34 : 44; font.weight: Font.Light; font.features: ({ "tnum": 1 }) }
                    Text { width: parent.width; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; text: Say.date(page.app.now); color: Theme.dim; font.pixelSize: 14 }
                    Text { width: parent.width; elide: Text.ElideRight; text: qsTr("Here: %1").arg((page.app.state.zone ?? "").split("/").pop().replace(/_/g, " ")); color: Theme.faint; font.pixelSize: 12 }
                }
            }
        ]
        card: Tile {
            id: tile
            property int index: 0
            readonly property string zone: page.cities[index] ?? ""
            readonly property var city: zone ? page.app.clock.city(zone, page.app.minute) : ({ name: "", land: "", hour: 0, minute: 0, day: 0, ahead: 0 })
            readonly property bool day: city.hour >= 6 && city.hour < 18
            label: city.name + ", " + Say.hour(city.hour, city.minute)
            onOpened: menu(mapToItem(null, width / 2, height / 2))
            onDropped: page.app.dropCity(zone)
            onMenu: at => page.app.cityMenu(zone, at)
            Dial { id: face; x: 16; anchors.verticalCenter: parent.verticalCenter; width: 60; height: 60; thick: 2.5; track: Theme.track; hands: Theme.text; hour: tile.city.hour; minute: tile.city.minute }
            Column {
                anchors { left: face.right; leftMargin: 14; right: clock.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                spacing: 2
                Text { width: parent.width; elide: Text.ElideRight; text: tile.city.name; color: Theme.text; font.pixelSize: 15; font.weight: Font.Medium }
                Text { width: parent.width; elide: Text.ElideRight; text: Say.apart(tile.city.ahead); color: Theme.dim; font.pixelSize: 12 }
            }
            Column {
                id: clock
                anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                spacing: 2
                Text { anchors.right: parent.right; text: Say.hour(tile.city.hour, tile.city.minute); color: Theme.text; font.pixelSize: Say.half ? 19 : 25; font.weight: Font.Light; font.features: ({ "tnum": 1 }) }
                Row {
                    anchors.right: parent.right
                    spacing: 5
                    Text { visible: tile.city.day !== 0; text: tile.city.day > 0 ? qsTr("Tomorrow") : qsTr("Yesterday"); color: Theme.dim; font.pixelSize: 11 }
                    Glyph { size: 14; name: tile.day ? "light-mode" : "bedtime"; color: tile.day ? Theme.warning : Theme.dim }
                }
            }
        }
    }
    Thumb { list: list }
    Empty { shown: page.app.clock.ready && !page.cities.length; glyph: "public"; text: qsTr("Choose cities to see what time it is there."); action: qsTr("Add a city"); onAct: page.app.addCity(); y: Math.max(200, parent.height * 0.5) }
}
