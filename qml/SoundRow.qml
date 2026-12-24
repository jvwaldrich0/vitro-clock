// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The sounds. A click chooses one, and plays it.
Flow {
    id: row
    required property var app
    property string sound
    signal picked(string sound)
    spacing: 6
    Text { height: 28; rightPadding: 6; verticalAlignment: Text.AlignVCenter; text: qsTr("Sound"); color: Theme.dim; font.pixelSize: 12 }
    Repeater {
        model: Say.sounds
        Chip { required property string modelData; enter: false; glyph: set ? "volume-up" : ""; text: Say.sound(modelData); tint: Theme.accent; set: row.sound === modelData; onClicked: { row.picked(modelData); row.app.clock.act("Preview", modelData); } }
    }
}
