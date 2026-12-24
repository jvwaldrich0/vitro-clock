// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
import QtQuick
import QtQuick.Dialogs

// The alarms to a file, and from one.
Sheet {
    id: sheet
    required property var app
    property var inside: ({}) // what the file has: { alarms, timers, cities }
    readonly property url documents: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
    readonly property bool some: (app.state.alarms ?? []).length + (app.state.timers ?? []).length > 0
    glyph: "download"
    light: true
    title: qsTr("Import")
    subtitle: [qsTr("%n alarm(s)", "", inside.alarms ?? 0), qsTr("%n timer(s)", "", inside.timers ?? 0), qsTr("%n city(s)", "", inside.cities ?? 0)].join(", ")

    function save() {
        out.active = true;
        out.item.selectedFile = documents + "/vitro-clock-" + Qt.formatDate(new Date(), "yyyy-MM-dd") + ".json";
        out.item.open();
    }
    function load() { from.active = true; from.item.open(); }
    function bring(replace) {
        open = false;
        app.clock.bring(replace);
    }
    onAccepted: bring(false)
    onDismissed: app.rest()
    Connections {
        target: sheet.app.clock
        function onExported(problem) { sheet.app.toast(problem || qsTr("Exported"), problem ? "error" : ""); }
        function onImported(what) { sheet.app.toast(what.problem ?? qsTr("Imported: %1").arg([qsTr("%n alarm(s)", "", what.alarms), qsTr("%n timer(s)", "", what.timers), qsTr("%n city(s)", "", what.cities)].join(", ")), what.problem ? "error" : ""); }
    }
    Loader { // made when it is needed: the dialog of KDE takes a while
        id: out
        active: false
        sourceComponent: FileDialog { currentFolder: sheet.documents; title: qsTr("Export"); fileMode: FileDialog.SaveFile; defaultSuffix: "json"; nameFilters: [qsTr("Vitro Clock (*.json)")]; onAccepted: sheet.app.clock.exportTo(selectedFile) }
    }
    Loader {
        id: from
        active: false
        sourceComponent: FileDialog {
            currentFolder: sheet.documents
            title: qsTr("Import")
            nameFilters: [qsTr("Vitro Clock (*.json)")]
            onAccepted: {
                const found = sheet.app.clock.look(selectedFile);
                if (found.problem)
                    return sheet.app.toast(found.problem, "error");
                sheet.inside = found;
                sheet.open = true;
            }
        }
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        lineHeight: 1.12
        text: qsTr("Adding keeps what is here and brings only what is missing.") + (sheet.some ? " " + qsTr("Replacing takes everything from here out, after a copy of it.") : "")
        color: Theme.text
        font.pixelSize: 13
    }
    buttons: [
        PillButton { primary: true; text: qsTr("Add to mine"); onClicked: sheet.bring(false) },
        PillButton { visible: sheet.some; danger: true; text: qsTr("Replace everything"); onClicked: sheet.bring(true) },
        PillButton { text: qsTr("Cancel"); onClicked: sheet.dismiss() }
    ]
}
