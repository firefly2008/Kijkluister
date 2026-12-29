// Zoekveld met schermtoetsenbord over een lijst heen; de lijst eronder loopt mee terwijl je typt.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: box

    property real unit: 10
    property string title
    property alias text: field.text
    property string hint: ""
    // true: een naam of adres invullen in plaats van zoeken. OK = accepted, Terug = laten zoals het was
    property bool entry: false
    property alias caps: keyboard.caps
    // Wachtwoord: bolletjes, alleen de laatst getypte letter is even te zien
    property bool secret: false
    signal searched(string text)
    signal accepted(string text)
    signal closed()

    anchors.fill: parent
    visible: false
    z: 20

    function open(start) {
        field.text = start || ""
        keyboard.currentRow = 1
        keyboard.currentCol = 0
        visible = true
        keyboard.forceActiveFocus()
    }
    function close(ok) {
        if (!visible) return
        visible = false
        delay.stop()
        if (!entry) box.searched(field.text)
        box.closed()
        if (entry && ok === true) box.accepted(field.text)
    }

    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()

    Rectangle {
        anchors.fill: parent
        color: "#c00b0c0f"
        MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: box.close() }
    }
    Rectangle {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.rightMargin: box.unit * 4
        width: column.width + box.unit * 6
        height: column.height + box.unit * 6
        radius: box.unit * 2
        color: "#1b1d22"
        border.color: "#33ffffff"
        MouseArea { anchors.fill: parent }
        Column {
            id: column
            anchors.centerIn: parent
            spacing: box.unit * 2
            Text {
                textFormat: Text.PlainText
                width: keyboard.width
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (box.unit * 3) * appModel.fontScale
                font.weight: Font.DemiBold
                text: box.title
            }
            Rectangle {
                width: keyboard.width
                height: box.unit * 7
                radius: box.unit
                color: "#2a2d33"
                border.color: "#3d6fb4"
                border.width: 2
                TextInput {
                    id: field
                    anchors.fill: parent
                    anchors.margins: box.unit * 1.5
                    verticalAlignment: TextInput.AlignVCenter
                    color: box.secret ? "transparent" : "white"
                    font.pixelSize: (box.unit * 3) * appModel.fontScale
                    clip: true
                    echoMode: box.secret ? TextInput.Password : TextInput.Normal
                    property int before: 0
                    onTextChanged: {
                        if (box.visible && !box.entry) delay.restart()
                        if (box.secret && text.length > before) peek.restart()
                        else peek.stop()
                        before = text.length
                    }
                    Timer { id: peek; interval: 1200 }
                    Text {
                        textFormat: Text.PlainText
                        visible: box.secret
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideLeft
                        color: "white"
                        font.pixelSize: field.font.pixelSize
                        text: field.text === "" ? "" : "•".repeat(field.text.length - 1) + (peek.running ? field.text.slice(-1) : "•")
                    }
                }
            }
            Timer { id: delay; interval: 250; onTriggered: box.searched(field.text) }
            OnScreenKeyboard {
                id: keyboard
                unit: box.unit
                target: field
                focus: true
                capsKey: box.entry
                onAccepted: box.close(true)
            }
            Text {
                textFormat: Text.PlainText
                visible: box.hint !== ""
                width: keyboard.width
                wrapMode: Text.Wrap
                color: "#9fb4d0"
                font.pixelSize: (box.unit * 2) * appModel.fontScale
                text: box.hint
            }
        }
    }
}
