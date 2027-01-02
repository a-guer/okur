import QtQuick
import KelamOkur

// Gösterilecek bir şey olmayan yer: daire içinde simge, ne olduğu, gerekiyorsa açıklaması. Altına düğme konabilir.
Column {
    id: bos
    property string simge
    property bool hatali: false
    property string baslik
    property string aciklama
    property string baslikAdi: ""      // sınamalar için objectName
    spacing: 12
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        width: 56
        height: 56
        radius: 28
        color: Tema.boya
        border.width: Tema.kalin
        border.color: Tema.cizgi
        antialiasing: true
        Simge {
            anchors.centerIn: parent
            ad: bos.simge
            boyut: 24
            renk: bos.hatali ? Tema.hata : Tema.vurgu
        }
    }
    Yazi {
        objectName: bos.baslikAdi
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: bos.baslik
        baslik: true
        punto: 20
    }
    Yazi {
        visible: text.length > 0
        x: 12
        width: parent.width - 24
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: bos.aciklama
        punto: 15
        satirAraligi: 1.5
        color: Tema.soluk
    }
}
