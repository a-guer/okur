import QtQuick

// Kişinin rengindeki küçük daire: adının yanında onu kâğıttaki izlerine bağlar.
Rectangle {
    objectName: "kisiBenegi"
    property int yuva: 0
    property real boyut: 12
    implicitWidth: boyut
    implicitHeight: boyut
    radius: boyut / 2
    color: KisiRengi.al(yuva)
    antialiasing: true
}
