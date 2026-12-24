// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Cards in as many columns as there is room for. The rows stay the same objects when the data changes, so that a click is never lost.
Flickable {
    id: tiles
    property int count: 0
    property int least: 250 // width of a card
    property int tall: 116
    property Component card // gets an index
    property alias head: top.data
    acceptedButtons: Qt.NoButton
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    contentHeight: top.height + grid.height + 8
    readonly property int columns: Math.max(1, Math.floor((width + 12) / (least + 12)))
    Column { id: top; width: parent.width }
    Grid {
        id: grid
        y: top.height
        width: parent.width
        columns: tiles.columns
        spacing: 12
        Repeater {
            model: tiles.count
            Loader {
                id: spot
                required property int index
                width: (grid.width - 12 * (tiles.columns - 1)) / tiles.columns
                height: tiles.tall
                sourceComponent: tiles.card
                Binding { target: spot.item; property: "index"; value: spot.index }
                NumberAnimation on opacity { from: 0; to: 1; duration: Theme.calm }
            }
        }
    }
}
