import QtQuick

// Ekranın üst çubuğu (tuvaldeki `ust`): background ust; color ustYazi; border-bottom kalin solid cizgi;
// backdrop-filter bulanik. Köşesiz, gölgesiz. İç boşluk ekrana göre değişir (Kütüphane 18/40, Okuma 10/28,
// Arama 24·18/32, Ayarlar 16/32, İçindekiler 14/28). Yükseklik içerikten gelir: içerik öğeleri genişliği
// `parent.width` alır, yüksekliği kendisi verir (ör. RowLayout { width: parent.width }).
Item {
    id: cubuk
    default property alias icerik: yer.data
    property real ustBosluk: 18
    property real altBosluk: ustBosluk
    property real yanBosluk: 40
    // Camın bulandırdığı öğe (CamPanel.kaynak; boşsa pencerenin ArkaPlan'ı). Orman: kendi zemin geçişi.
    property alias camKaynagi: cam.kaynak

    implicitHeight: yer.childrenRect.y + yer.childrenRect.height + ustBosluk + altBosluk + Tema.kalin

    CamPanel {
        id: cam
        anchors.fill: parent
        yaricap: 0
        golgeli: false
        kenarli: false
        dolgu: Tema.ust
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Tema.kalin
        color: Tema.cizgi
    }

    Item {
        id: yer
        x: cubuk.yanBosluk
        y: cubuk.ustBosluk
        width: cubuk.width - 2 * cubuk.yanBosluk
        height: cubuk.height - cubuk.ustBosluk - cubuk.altBosluk - Tema.kalin
    }
}
