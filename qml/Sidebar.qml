// Zwevend zijmenu van het Apple TV-thema: profiel en klok, de vaste onderdelen en daaronder zenders en apps.
// Opent met Links vanaf de eerste tegel of met de knop linksboven; Rechts of Terug sluit het.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: side

    property real unit: 10
    property Item behind: null
    property string profile: ""
    property string time: ""
    property var entries: []               // { label, glyph, icon, accent, action } of { header }
    property Item returnFocusTo: null
    property bool shown: false
    signal chosen(string action)

    anchors.fill: parent
    z: 60
    visible: shown || panel.opacity > 0

    function open(focusItem) {
        if (shown) return
        returnFocusTo = focusItem
        shown = true
        list.currentIndex = Math.max(0, entries.findIndex(e => e.action === "home"))
        list.positionViewAtBeginning()
        list.forceActiveFocus()
        console.info("Sidebar opened", entries.length)
    }
    function close() {
        if (!shown) return
        shown = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function choose(action) {
        close()
        chosen(action)
    }
    function move(by) {
        let i = list.currentIndex + by
        while (i >= 0 && i < entries.length && entries[i].header) i += by
        if (i >= 0 && i < entries.length) list.currentIndex = i
        if (list.currentIndex <= 1) list.positionViewAtBeginning()
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: side.shown ? 0.25 : 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
        MouseArea { anchors.fill: parent; enabled: side.shown; acceptedButtons: Qt.AllButtons; onClicked: side.close() }
    }

    Item {
        id: panel
        x: side.unit * 3 - (side.shown ? 0 : side.unit * 6)
        y: side.unit * 3
        width: side.unit * 33 * Math.max(1, appModel.fontScale * 0.95)
        height: parent.height - side.unit * 6
        opacity: side.shown ? 1 : 0
        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 160 } }

        Glass {
            anchors.fill: parent
            behind: side.behind
            track: panel.x
            radius: side.unit * 3
            tint: behind ? "#991c1d22" : "#f01c1d22"
            rimOpacity: 0.16
        }
        MouseArea { anchors.fill: parent }

        Item {
            id: top
            x: side.unit * 2
            y: side.unit * 1.8
            width: parent.width - side.unit * 4
            height: side.unit * 5
            Rectangle {
                id: avatar
                anchors.verticalCenter: parent.verticalCenter
                width: side.unit * 4.4
                height: width
                radius: width / 2
                color: "#f3c5dd"
                Text {
                    textFormat: Text.PlainText
                    anchors.centerIn: parent
                    color: "#3a2030"
                    font.pixelSize: side.unit * 2.4
                    font.weight: Font.Bold
                    text: side.profile.charAt(0).toUpperCase()
                }
            }
            Text {
                textFormat: Text.PlainText
                anchors.left: avatar.right
                anchors.leftMargin: side.unit * 1.2
                anchors.right: clock.left
                anchors.rightMargin: side.unit
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                color: "#e8eaed"
                font.pixelSize: side.unit * 2.3 * appModel.fontScale
                font.weight: Font.Medium
                text: side.profile
            }
            Text {
                id: clock
                textFormat: Text.PlainText
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                color: "#a8ffffff"
                font.pixelSize: side.unit * 2.2 * appModel.fontScale
                text: side.time
            }
        }

        ListView {
            id: list
            anchors.top: top.bottom
            anchors.topMargin: side.unit * 1.6
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: side.unit
            anchors.rightMargin: side.unit
            anchors.bottomMargin: side.unit * 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: false
            highlightMoveDuration: 120
            highlightFollowsCurrentItem: true
            model: side.entries
            Keys.onUpPressed: side.move(-1)
            Keys.onDownPressed: side.move(1)
            Keys.onLeftPressed: (event) => { event.accepted = true }
            Keys.onRightPressed: side.close()
            Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) side.choose(side.entries[currentIndex].action) }
            Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) side.choose(side.entries[currentIndex].action) }
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Backspace) {
                    side.close()
                    event.accepted = true
                }
            }
            delegate: Item {
                id: row
                required property int index
                required property var modelData
                readonly property bool isHeader: !!modelData.header
                readonly property bool here: index === list.currentIndex
                readonly property string plate: modelData.icon ? artColor.plateOf(modelData.icon) : ""
                width: list.width
                height: side.unit * (isHeader ? 5 : 5.8)
                Text {
                    textFormat: Text.PlainText
                    visible: row.isHeader
                    x: side.unit * 1.2
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: side.unit * 0.8
                    color: "#80ffffff"
                    font.pixelSize: side.unit * 1.9 * appModel.fontScale
                    font.weight: Font.DemiBold
                    text: row.modelData.header || ""
                }
                Rectangle {
                    visible: !row.isHeader
                    anchors.fill: parent
                    anchors.topMargin: side.unit * 0.2
                    anchors.bottomMargin: side.unit * 0.2
                    radius: side.unit * 1.3
                    color: row.here ? "#f2f2f4" : area.containsMouse ? "#22ffffff" : "transparent"
                }
                Rectangle {
                    id: badge
                    visible: !row.isHeader
                    x: side.unit * 1.1
                    anchors.verticalCenter: parent.verticalCenter
                    width: side.unit * 3.9
                    height: width
                    radius: width / 2
                    color: row.modelData.icon ? (row.plate !== "" ? row.plate : row.modelData.accent || "#333333") : row.here ? "#22000000" : "#26ffffff"
                    Text {
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        visible: !row.modelData.icon
                        color: row.here ? "#111318" : "#e8eaed"
                        font.family: "Segoe MDL2 Assets"
                        font.pixelSize: side.unit * 1.9
                        text: row.modelData.glyph || ""
                    }
                    Image {
                        anchors.centerIn: parent
                        width: parent.width * 0.68
                        height: width
                        source: row.modelData.icon || ""
                        sourceSize: Qt.size(128, 128)
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        mipmap: true
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    visible: !row.isHeader
                    anchors.left: badge.right
                    anchors.leftMargin: side.unit * 1.3
                    anchors.right: parent.right
                    anchors.rightMargin: side.unit
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    color: row.here ? "#111318" : "#e8eaed"
                    font.pixelSize: side.unit * 2.3 * appModel.fontScale
                    font.weight: Font.Medium
                    text: row.modelData.label || ""
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    enabled: !row.isHeader
                    hoverEnabled: true
                    onEntered: if (root.mouseMoved()) list.currentIndex = row.index
                    onClicked: side.choose(row.modelData.action)
                }
            }
        }
    }
}
