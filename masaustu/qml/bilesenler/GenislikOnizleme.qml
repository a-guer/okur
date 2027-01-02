import QtQuick

// Okuma alanının yeni sınırı (kenar tutamağı ya da Aa panelinin kaydırıcısı sürerken): kâğıdın gideceği yerde iki ince
// çizgi ve ortada ölçüyü yazan balon. Metin o sırada yerinde durur. Okuma ekranını kaplar; `px` eksiyken görünmez.
// Çizgiler ortaX ± (px / carpan + disPay)'dadır: tek sayfada carpan 2, disPay 84; çift sayfada 1 ve 106.
Item {
    id: kok

    property real ortaX: 0
    property real px: -1
    property real disPay: 84
    property real carpan: 2
    property string metin
    readonly property real uzaklik: px / carpan + disPay

    visible: px >= 0

    // İmleç tutamağın 12 px'inden çıkınca da ↔ kalsın.
    HoverHandler { cursorShape: Qt.SizeHorCursor }

    Kilavuz { objectName: "kilavuzSol"; x: kok.ortaX - kok.uzaklik - width / 2 }
    Kilavuz { objectName: "kilavuzSag"; x: kok.ortaX + kok.uzaklik - width / 2 }

    OkumaBalonu {
        objectName: "genislikBalonu"
        x: kok.ortaX - width / 2
        y: Math.round(kok.height * 0.4)
        metin: kok.metin
    }

    component Kilavuz: Rectangle {
        width: 2
        height: kok.height
        color: Tema.vurgu
        opacity: 0.85
    }
}
