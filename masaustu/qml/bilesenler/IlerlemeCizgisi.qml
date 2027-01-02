import QtQuick
import KelamOkur

// Sunucuya sorulan soru sürerken ince, gezen çizgi (TdvAramaCubugu ve SozlukAramaKutusu). Hareket azaltma açıksa durağandır.
Rectangle {
    id: cizgi
    property color zemin: Tema.soluk
    height: 2
    radius: 1
    clip: true
    color: Qt.rgba(zemin.r, zemin.g, zemin.b, 0.2)
    Rectangle {
        width: Yardimci.hareketAzalt ? parent.width : parent.width * 0.3
        height: parent.height
        radius: 1
        color: Tema.vurgu
        opacity: Yardimci.hareketAzalt ? 0.5 : 1
        NumberAnimation on x {
            running: cizgi.visible && !Yardimci.hareketAzalt
            loops: Animation.Infinite
            from: -cizgi.width * 0.3
            to: cizgi.width
            duration: 1200
            easing.type: Easing.InOutQuad
        }
    }
}
