import QtQuick

// Okuma kâğıdı (herkul.org okuyucusu): okuyucu paletinin opak yüzeyi, 1 px çizgi, köşe 3 px, gölge
// `0 24px 54px -28px rgba(18,28,58,.35)` (Karanlık'ta siyah .55). Arkasında cam yoktur; buzlu cam kâğıdın dışında kalır.
Rectangle {
    id: kagit
    property var palet: Tema.okuyucu

    color: palet.yuzey
    radius: 3
    border.width: 1
    border.color: palet.cizgi
    antialiasing: true

    Golge {
        anchors.fill: parent
        yaricap: kagit.radius
        oteleme: 24
        bulanik: 54
        yayilma: -28
        renk: Tema.okumaTemasi === 2 ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(18 / 255, 28 / 255, 58 / 255, 0.35)
    }
}
