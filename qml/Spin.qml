// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A number with two digits: type it, or change it with the arrows or the wheel.
Item {
    id: spin
    property int value: 0
    property int from: 0
    property int to: 59
    property bool padded: true
    property bool round: true // after the last comes the first
    property string label
    property real size: 54
    property Item after // gets the keyboard after two digits
    signal moved(int value)
    implicitWidth: size * 1.36
    implicitHeight: size * 1.38 + (name.visible ? 20 : 0)
    function step(by) {
        const next = value + by, count = to - from + 1;
        moved(round ? (next - from + count * 100) % count + from : Math.max(from, Math.min(to, next)));
    }
    function show() { input.text = padded ? String(value).padStart(2, "0") : String(value); }
    function take() { input.forceActiveFocus(); input.selectAll(); }
    onValueChanged: if (!input.typing) show()
    onPaddedChanged: show()
    Component.onCompleted: show()

    Rectangle {
        width: parent.width
        height: spin.size * 1.38
        radius: 14
        color: input.activeFocus ? Qt.alpha(Theme.accent, 0.16) : hover.hovered ? Theme.hover : Theme.action
        border.width: input.activeFocus ? 1.5 : 0
        border.color: Theme.accent
        Behavior on color { ColorAnimation { duration: Theme.quick } }
        HoverHandler { id: hover; cursorShape: Qt.IBeamCursor }
        WheelHandler {
            property real turned: 0
            onWheel: event => {
                turned += event.angleDelta.y;
                for (; Math.abs(turned) >= 120; turned -= 120 * Math.sign(turned))
                    spin.step(Math.sign(turned));
            }
        }
        TextInput {
            id: input
            property bool typing: false
            anchors.fill: parent
            horizontalAlignment: TextInput.AlignHCenter
            verticalAlignment: TextInput.AlignVCenter
            activeFocusOnTab: true
            selectByMouse: true
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator { regularExpression: /[0-9]{0,2}/ }
            color: Theme.text
            selectionColor: Qt.alpha(Theme.accent, 0.5)
            selectedTextColor: Theme.text
            font.pixelSize: spin.size
            font.weight: Font.Light
            font.features: ({ "tnum": 1 })
            Accessible.role: Accessible.SpinBox
            Accessible.name: spin.label
            onActiveFocusChanged: activeFocus ? selectAll() : spin.show()
            onTextEdited: {
                if (text === "")
                    return;
                typing = true;
                spin.moved(Math.max(spin.from, Math.min(spin.to, Number(text))));
                typing = false;
                if (Number(text) > spin.to)
                    spin.show();
                if (text.length === 2 && spin.after)
                    spin.after.take();
            }
            Keys.onUpPressed: spin.step(1)
            Keys.onDownPressed: spin.step(-1)
            Keys.onPressed: event => {
                if (event.text !== ":" || !spin.after)
                    return;
                event.accepted = true;
                spin.after.take();
            }
        }
    }
    Text {
        id: name
        visible: spin.label !== ""
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
        text: spin.label
        color: Theme.dim
        font.pixelSize: 11
    }
}
