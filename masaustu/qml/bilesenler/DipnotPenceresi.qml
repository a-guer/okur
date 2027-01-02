import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Dipnot metni için açılır pencere, okuma temasının kâğıdında (`palet`: yuzey, cizgi, govde, vurgulu): basılan hapın
// satırının altında, sığmazsa üstünde, kâğıdın içinde, en çok 480 px; gövde yazısı 0.85 × punto, satır 1.5; biçim sayfa
// altındaki listedeki gibi (NotMetni). İki yana da sığmayan not geniş yandaki boşluk kadar açılır ve başlığın altında
// kayar: tekerlek, dokunma, ↑/↓, PgUp/PgDn, Home/End. Dışarı basınca ya da Esc ile kapanır.
Popup {
    id: pencere
    objectName: "dipnotPenceresi"

    property string metin    // NotMetni gövdesi (HTML; stil burada)
    property string numara   // işaretin numarası: başlıkta ("DİPNOT 1")
    property var palet: Tema.okuyucu
    property rect yer        // hapın eni ve satırının boyu
    property rect alan       // kâğıdın görünen kısmı (ikisi de ebeveyn koordinatında)

    readonly property int kenar: 16   // pencere ve kâğıt kenarından
    readonly property int ara: 6      // hapın satırından
    readonly property real altBosluk: (parent ? parent.height : 0) - kenar - ara - yer.y - yer.height
    readonly property real ustBosluk: yer.y - ara - kenar
    readonly property real tamBoy: baslik.implicitHeight + icerik.aralik + govde.implicitHeight + topPadding + bottomPadding
    readonly property bool altta: tamBoy <= altBosluk || (tamBoy > ustBosluk && altBosluk >= ustBosluk)

    // Metin yoksa açılmaz.
    function goster(yeniMetin, yeniYer, yeniAlan, yeniNumara) {
        if (yeniMetin.length === 0)
            return
        metin = yeniMetin
        numara = yeniNumara === undefined ? "" : yeniNumara
        yer = yeniYer
        alan = yeniAlan
        kaydirma.cancelFlick()
        kaydirma.contentY = 0
        open()
    }

    width: Math.min(480, alan.width - 2 * kenar)
    height: Math.max(0, Math.min(tamBoy, altta ? altBosluk : ustBosluk))
    x: Math.max(alan.x + kenar, Math.min(yer.x + yer.width / 2 - width / 2, alan.x + alan.width - width - kenar))
    y: altta ? yer.y + yer.height + ara : yer.y - ara - height

    padding: 20 + Tema.kalin
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }

    background: Item {
        KartGolgesi {
            anchors.fill: parent
            yaricap: zemin.radius
        }
        Rectangle {
            id: zemin
            objectName: "dipnotZemini"
            anchors.fill: parent
            radius: 12
            // Karanlıkta pencere kâğıtla aynı renkte kaybolur (gölge koyu kâğıtta görünmez): bir kat açık yüzey (ic) ve
            // soluk yazı renginde %30 kenar.
            readonly property color soluk: pencere.palet.soluk
            color: pencere.palet.koyu ? pencere.palet.ic : pencere.palet.yuzey
            border.width: Tema.kalin
            border.color: pencere.palet.koyu ? Qt.rgba(soluk.r, soluk.g, soluk.b, 0.3) : pencere.palet.cizgi
            antialiasing: true
        }
    }

    contentItem: Item {
        id: icerik
        readonly property int aralik: 8
        focus: true
        Keys.onPressed: (olay) => {
            const sayfa = kaydirma.height - 2 * govde.satirBoyu
            const adim = olay.key === Qt.Key_Down ? 2 * govde.satirBoyu
                       : olay.key === Qt.Key_Up ? -2 * govde.satirBoyu
                       : olay.key === Qt.Key_PageDown || olay.key === Qt.Key_Space ? sayfa
                       : olay.key === Qt.Key_PageUp ? -sayfa
                       : olay.key === Qt.Key_Home ? -kaydirma.contentHeight
                       : olay.key === Qt.Key_End ? kaydirma.contentHeight : 0
            if (adim === 0)
                return
            kaydirma.kaydir(adim)
            olay.accepted = true
        }
        Yazi {
            id: baslik
            objectName: "dipnotBasligi"
            text: pencere.numara.length > 0 ? "DİPNOT " + pencere.numara : "DİPNOT"
            punto: 11
            harfAraligi: 0.12
            color: pencere.palet.soluk
        }
        KenarSolmasi { hedef: kaydirma }
        Flickable {
            id: kaydirma
            objectName: "dipnotKaydirma"
            y: baslik.implicitHeight + icerik.aralik
            width: parent.width
            height: parent.height - y
            contentWidth: width
            contentHeight: govde.implicitHeight
            clip: interactive
            interactive: contentHeight > height + 0.5
            boundsBehavior: Flickable.StopAtBounds
            function kaydir(fark) {
                const hedef = Math.max(0, Math.min((hareket.running ? hareket.to : contentY) + fark, contentHeight - height))
                cancelFlick()
                hareket.to = hedef
                hareket.restart()
            }
            NumberAnimation { id: hareket; target: kaydirma; property: "contentY"; duration: 120; easing.type: Easing.OutCubic }
            onMovementStarted: hareket.stop()
            ScrollIndicator.vertical: ScrollIndicator {
                objectName: "dipnotGostergesi"
                visible: kaydirma.interactive
                parent: kaydirma.parent
                x: kaydirma.x + kaydirma.width + 8
                y: kaydirma.y
                height: kaydirma.height
                contentItem: Rectangle {
                    implicitWidth: 4
                    radius: 2
                    color: pencere.palet.soluk
                    opacity: 0.35
                }
            }
            // Satır aralığı orantılı: Mushaf satırı uzar, gövde satırları 1.5 kalır (oran yazının kendi satır yüksekliğine
            // göredir).
            Text {
                id: govde
                objectName: "dipnotMetni"
                readonly property int punto: Math.round(Ayarlar.punto * 0.85)
                readonly property real satirBoyu: 1.5 * punto
                width: kaydirma.width
                textFormat: Text.RichText
                text: "<style>" + Yardimci.notStili(Tema.govdeAilesi, punto, pencere.palet.vurgulu) + "</style>" + pencere.metin
                wrapMode: Text.Wrap
                lineHeightMode: Text.ProportionalHeight
                lineHeight: Math.max(1, satirBoyu / olcu.height)
                FontMetrics { id: olcu; font: govde.font }
                color: pencere.palet.govde
                font.family: Tema.govdeAilesi
                font.pixelSize: punto
                // wght ekseni verilmez: kalın parçalar da 400 çizilirdi.
                font.variableAxes: Tema.govdeOptikBoy ? { "opsz": punto } : {}
            }
        }
    }
}
