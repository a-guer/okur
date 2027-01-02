import QtQuick

// herkul.org kart gölgesi: iki katman üst üste (`0 2px 4px …, 0 6px 16px …`). Katmanlar Tema.kartGolgesi'nden gelir;
// her biri ayrı bir Golge.
Item {
    id: kok
    objectName: "kartGolgesi"
    property real yaricap: Tema.yaricap

    Repeater {
        model: Tema.kartGolgesi
        delegate: Golge {
            required property var modelData
            anchors.fill: kok
            yaricap: kok.yaricap
            oteleme: modelData.y
            bulanik: modelData.bulanik
            renk: modelData.renk
        }
    }
}
