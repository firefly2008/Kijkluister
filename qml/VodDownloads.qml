// Lijst met downloads van de tv-aanbieder (4.27.1), over VodScreen.qml heen. Gegevens: downloads.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Dialogs

FocusScope {
    id: panel

    property real unit: 10
    property int menuRow: -1
    property color ambient: "#14161c"
    property color accent: "#aab4ff"
    signal closed()
    signal playRequested(var job)

    anchors.fill: parent
    visible: false

    function open() {
        visible = true
        list.currentIndex = 0
        focusList()
    }
    function focusList() {
        if (list.count > 0) list.forceActiveFocus()
        else folderButton.forceActiveFocus()
    }
    // true = er was nog iets open
    function back() {
        if (rowMenu.visible) rowMenu.close()
        else {
            visible = false
            closed()
        }
    }
    function choose(row) {
        const job = downloads.jobAt(row)
        if (!job.key) return
        if (job.state === "done") playRequested(job)
        else openMenu(row)
    }
    function openMenu(row) {
        const job = downloads.jobAt(row)
        if (!job.key) return
        menuRow = row
        const entries = []
        if (job.state === "done") entries.push({ label: qsTr("Afspelen"), action: "play" })
        else if (job.state === "failed" || job.state === "missing") entries.push({ label: qsTr("Opnieuw proberen"), action: "retry" })
        entries.push({ label: job.state === "done" ? qsTr("Verwijderen, ook van de schijf") : qsTr("Download stoppen en weghalen"), action: "remove" })
        entries.push({ label: qsTr("Terug"), action: "" })
        rowMenu.open(job.label, entries, list, job.detail)
    }

    Rectangle { anchors.fill: parent; color: panel.ambient }
    MouseArea { anchors.fill: parent }

    Text {
        id: title
        textFormat: Text.PlainText
        x: panel.unit * 8
        y: panel.unit * 6
        color: "white"
        font.pixelSize: (panel.unit * 4.6) * appModel.fontScale
        font.weight: Font.Bold
        text: qsTr("Downloads")
    }
    Row {
        id: buttons
        anchors.left: title.left
        anchors.top: title.bottom
        anchors.topMargin: panel.unit * 2
        spacing: panel.unit * 1.2
        PillButton {
            id: folderButton
            unit: panel.unit * 0.85
            icon: "\uE8B7"
            text: qsTr("Map kiezen")
            onClicked: folderDialog.open()
            KeyNavigation.right: openButton
            KeyNavigation.down: list
        }
        PillButton {
            id: openButton
            unit: panel.unit * 0.85
            icon: "\uE838"
            text: qsTr("Map openen")
            onClicked: downloads.openFolder()
            KeyNavigation.left: folderButton
            KeyNavigation.down: list
        }
        Text {
            textFormat: Text.PlainText
            anchors.verticalCenter: parent.verticalCenter
            color: "#c8ccd3"
            font.pixelSize: (panel.unit * 2) * appModel.fontScale
            text: downloads.folder
        }
    }
    ListView {
        id: list
        anchors.left: title.left
        anchors.right: parent.right
        anchors.rightMargin: panel.unit * 8
        anchors.top: buttons.bottom
        anchors.topMargin: panel.unit * 3
        anchors.bottom: hint.top
        anchors.bottomMargin: panel.unit * 2
        clip: true
        spacing: panel.unit
        keyNavigationEnabled: true
        highlightMoveDuration: 120
        model: downloads
        onCountChanged: if (count > 0 && currentIndex < 0) currentIndex = 0
        delegate: Rectangle {
            id: row
            required property int index
            required property var modelData
            readonly property bool current: list.activeFocus && list.currentIndex === index
            width: list.width
            height: Math.max(panel.unit * 13, lines.height + panel.unit * 2)
            radius: panel.unit * 1.4
            color: Qt.tint(panel.ambient, current ? "#38ffffff" : "#12ffffff")   // dekkend, voor de ronde hoeken van de poster
            border.width: current ? Math.max(2, panel.unit * 0.3) : 0
            border.color: "white"
            RoundedImage {
                id: poster
                x: panel.unit * 1.2
                anchors.verticalCenter: parent.verticalCenter
                width: panel.unit * 7
                height: width * 1.5
                radius: panel.unit * 0.8
                ground: row.color
                empty: "#24ffffff"
                source: row.modelData.item ? row.modelData.item.poster || "" : ""
            }
            Column {
                id: lines
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: poster.right
                anchors.leftMargin: panel.unit * 2.4
                width: parent.width - panel.unit * 13
                spacing: panel.unit * 0.7
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (panel.unit * 2.5) * appModel.fontScale
                    font.weight: Font.DemiBold
                    text: row.modelData.label || ""
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: row.modelData.state === "failed" ? "#ff9c8f" : row.current ? "#e8eaed" : "#b8bcc4"
                    font.pixelSize: (panel.unit * 1.9) * appModel.fontScale
                    text: row.modelData.detail || ""
                }
                Rectangle {
                    width: parent.width
                    height: panel.unit * 0.6
                    radius: height / 2
                    visible: row.modelData.state === "active" || row.modelData.state === "waiting"
                    color: "#40ffffff"
                    Rectangle {
                        width: parent.width * Math.min(1, row.modelData.fraction || 0)
                        height: parent.height
                        radius: height / 2
                        color: panel.accent
                    }
                }
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (mouse) => {
                    list.currentIndex = row.index
                    list.forceActiveFocus()
                    if (mouse.button === Qt.RightButton) panel.openMenu(row.index)
                    else panel.choose(row.index)
                }
            }
        }
        Keys.onReturnPressed: panel.choose(currentIndex)
        Keys.onEnterPressed: panel.choose(currentIndex)
        Keys.onMenuPressed: panel.openMenu(currentIndex)
        Keys.onRightPressed: panel.openMenu(currentIndex)
        Keys.onUpPressed: (event) => {
            if (currentIndex <= 0) folderButton.forceActiveFocus()
            else event.accepted = false
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            width: parent.width * 0.7
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: list.count === 0
            color: "#c8ccd3"
            font.pixelSize: (panel.unit * 2.6) * appModel.fontScale
            text: qsTr("Nog geen downloads. Kies een film of serie en dan Downloaden.")
        }
    }
    Text {
        id: hint
        textFormat: Text.PlainText
        anchors.left: title.left
        anchors.bottom: parent.bottom
        anchors.bottomMargin: panel.unit * 4
        color: "#b8bcc4"
        font.pixelSize: (panel.unit * 1.9) * appModel.fontScale
        text: qsTr("OK: afspelen   Rechts of Menu: verwijderen   Terug: sluiten")
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Map voor downloads kiezen")
        onAccepted: downloads.folder = downloads.toPath(selectedFolder)
    }
    MenuOverlay {
        id: rowMenu
        onChosen: (action) => {
            const row = panel.menuRow
            if (action === "play") panel.playRequested(downloads.jobAt(row))
            else if (action === "retry") downloads.retry(row)
            else if (action === "remove") {
                downloads.remove(row)
                list.currentIndex = Math.min(row, list.count - 1)
                panel.focusList()
            }
        }
    }
}
