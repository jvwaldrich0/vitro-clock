// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A card that can be opened, with the keyboard too.
Rectangle {
    id: tile
    property string label // for screen readers
    signal opened
    signal menu(point at)
    signal dropped // the key Delete
    signal toggled // the space bar
    radius: 18
    color: area.containsMouse ? Qt.tint(Theme.card, Theme.hover) : Theme.card
    Behavior on color { ColorAnimation { duration: Theme.quick } }
    border.width: activeFocus ? 2 : 1
    border.color: activeFocus ? Theme.accent : Theme.edge
    activeFocusOnTab: true
    onActiveFocusChanged: if (activeFocus) reveal()
    function reveal() { // in the list that holds it
        for (let up = parent; up; up = up.parent)
            if (up.contentY !== undefined && up.contentHeight > up.height) {
                const at = mapToItem(up.contentItem, 0, 0).y;
                up.contentY = Math.max(0, Math.min(up.contentHeight - up.height, Math.max(at + height + 10 - up.height, Math.min(at - 10, up.contentY))));
                return;
            }
    }
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.onPressAction: opened()
    Keys.onReturnPressed: opened()
    Keys.onEnterPressed: opened()
    Keys.onSpacePressed: toggled()
    Keys.onDeletePressed: dropped()
    Keys.onMenuPressed: menu(mapToItem(null, width / 2, height / 2))
    Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
    Keys.onLeftPressed: nextItemInFocusChain(false).forceActiveFocus()
    Keys.onDownPressed: nextItemInFocusChain(true).forceActiveFocus()
    Keys.onRightPressed: nextItemInFocusChain(true).forceActiveFocus()
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => mouse.button === Qt.RightButton ? tile.menu(mapToItem(null, mouse.x, mouse.y)) : tile.opened()
    }
}
