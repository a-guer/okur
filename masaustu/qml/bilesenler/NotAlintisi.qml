import QtQuick
import KelamOkur

// Notun bağlı olduğu söz: solunda ince vurgu çizgisi (vurgu notunda vurgunun rengi), kitap yazısıyla soluk metin.
Item {
    id: alinti
    property alias text: yazi.text
    property alias satirSayisi: yazi.maximumLineCount
    property alias punto: yazi.punto
    property var palet: Tema.okuyucu
    property color cizgiRengi: palet.vurguCizgisi
    implicitHeight: yazi.height
    height: implicitHeight
    Rectangle {
        width: 2
        height: parent.height
        radius: 1
        color: alinti.cizgiRengi
    }
    Yazi {
        id: yazi
        x: 12
        width: parent.width - x
        wrapMode: Text.Wrap
        // Arapça söz de çizginin yanından başlar (sağa yaslanıp çizgiden kopmasın; Görev 9b).
        horizontalAlignment: Text.AlignLeft
        maximumLineCount: 2
        elide: Text.ElideRight
        govde: true
        punto: 13
        satirAraligi: 1.45
        color: alinti.palet.soluk
    }
}
