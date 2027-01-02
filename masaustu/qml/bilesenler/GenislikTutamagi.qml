import QtQuick

// Okuma alanının kenar tutamağı: kâğıdın (çift sayfada kitabın) sol ya da sağ kenarında 12 px'lik alan, 8'i dışarıda 4'ü
// içeride (kullanan verir: solda x = kenar − 8, sağda x = kenar − 4; y ve height kâğıdınki). Üstüne gelince imleç ↔ olur,
// kenarın ortasında tutamak belirir. Sürerken yalnız `px` değişir (metin dizilmez; kılavuzu GenislikOnizleme çizer),
// bırakınca `birakildi`; çift tık `otomatikIstendi`. Ayar yazmaz. Esc, `acik`ın kapanması, pencerenin ya da sayfa düzeninin
// değişmesi, çift tık ve vazgec() sürüklemeyi bırakır:
// fare basılı kalsa da yeni basışa dek hiçbir şey olmaz.
// İki kenar birlikte açılır: tek sayfada kenar ölçü / 2 + 84'te (imleç 1 px → ölçü 2 px, `carpan` 2), çift sayfada
// ölçü + 106'da (`carpan` 1).
Item {
    id: kok

    property bool solda: false
    property int yon: solda ? -1 : 1
    property real baslangic: 660    // ekranda görünen metin ölçüsü
    property real carpan: 2
    property real enCok: 1600
    property bool acik: true
    readonly property bool suruyor: surukle.active && !vazgecildi && acik
    readonly property real px: !suruyor ? -1
        : Math.max(560, Math.min(enCok, baslangic0 + yon * carpan * (surukle.centroid.scenePosition.x
                                                                     - surukle.centroid.scenePressPosition.x)))
    signal birakildi(real px)
    signal otomatikIstendi()

    property real baslangic0: 660      // basıştaki ölçü
    property real son: -1              // süren sürüklemenin son ölçüsü (bırakılınca px −1'dir)
    property bool vazgecildi: false    // bu basışta; yeni basış sıfırlar

    function vazgec() {
        vazgecildi = true
        son = -1
    }
    onAcikChanged: if (!acik) vazgec()
    // Sürerken pencerenin eni ya da sayfa düzeni değişti: basıştaki ölçü ve kenarın yeri artık geçersizdir.
    onXChanged: vazgec()
    onEnCokChanged: vazgec()
    onCarpanChanged: vazgec()
    onPxChanged: if (px >= 0) son = px

    width: 12
    visible: acik
    Accessible.role: Accessible.Grip
    Accessible.name: "Okuma alanının kenarı"

    HoverHandler {
        id: uzeri
        objectName: "tutamakUzeri"
        cursorShape: Qt.SizeHorCursor
    }
    // Basışı alır: altındaki sayfa (seçim, paneli bırakma) görmez. Sürükleme eşiği aşınca basışı DragHandler devralır.
    MouseArea {
        objectName: "tutamakAlani"
        anchors.fill: parent
        cursorShape: Qt.SizeHorCursor
        onPressed: {
            kok.baslangic0 = kok.baslangic
            kok.son = -1
            kok.vazgecildi = false
        }
        onDoubleClicked: {
            kok.vazgec()   // ikinci basışta titreyen el, seçilen Otomatik'in üstüne ölçü yazmasın
            kok.otomatikIstendi()
        }
    }
    DragHandler {
        id: surukle
        target: null
        yAxis.enabled: false
        dragThreshold: 3
        onCanceled: kok.vazgec()
        onActiveChanged: {
            if (active || kok.vazgecildi || kok.son < 0)
                return
            const olcu = kok.son
            kok.son = -1
            if (Math.abs(olcu - kok.baslangic0) >= 5)
                kok.birakildi(olcu)
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: kok.suruyor
        onActivated: kok.vazgec()
        onActivatedAmbiguously: kok.vazgec()
    }

    Rectangle {
        objectName: "tutamakPulu"
        x: (kok.solda ? 8 : 4) - width / 2   // kâğıdın kenarında
        y: (kok.height - height) / 2
        width: 4
        height: 56
        radius: 2
        color: Tema.vurgu
        antialiasing: true
        opacity: uzeri.hovered && !kok.suruyor ? 1 : 0   // sürerken yerini kılavuz alır
        Behavior on opacity { NumberAnimation { duration: Yardimci.hareketAzalt ? 0 : 120 } }
    }
}
