// Duim omhoog of omlaag bij een film of serie (4.26; sinds 4.32 ook bij titels van de tv-aanbieder); telt mee bij Aanbevolen.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

PillButton {
    property var item: null
    property int value: 1
    readonly property bool chosen: item !== null && (ratings.revision, ratings.rating(item)) === value
    signal rated(string message)

    checked: chosen
    icon: value > 0 ? "\uE8E1" : "\uE8E0"
    Accessible.name: value > 0 ? qsTr("Duim omhoog") : qsTr("Duim omlaag")
    onClicked: {
        ratings.rate(item, value)
        rated(!chosen ? qsTr("Duim weggehaald") : value > 0 ? qsTr("Je ziet hier vaker iets van bij Aanbevolen") : qsTr("Je ziet hier minder van bij Aanbevolen"))
    }
}
