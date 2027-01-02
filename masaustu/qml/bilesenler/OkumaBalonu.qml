import QtQuick

// Okuma ekranındaki küçük, opak hap: kenar sürüklenirken ölçü (GenislikOnizleme), kısayoldan sonra ölçü ya da arka planın adı
// (Okuma.qml). Opaktır: altındaki metin yazıya karışmaz.
Rectangle {
    id: kok

    property string metin

    width: Math.round(yazi.width) + 32
    height: 38
    radius: height / 2
    color: Tema.kagit
    border.width: 1
    border.color: Tema.vurguCizgisi
    antialiasing: true
    KartGolgesi { anchors.fill: parent; yaricap: kok.radius; z: -1 }
    Yazi {
        id: yazi
        objectName: kok.objectName + "Yazisi"
        anchors.centerIn: parent
        text: kok.metin
        punto: 14
        agirlik: 600
    }
}
