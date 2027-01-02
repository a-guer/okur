import QtQuick
import QtQuick.Controls.Basic
import KelamOkur
import OkurSunum

// Kâğıdın sol boşluğundaki @isim etiketleri: her satırda bir tane, o satırda başlayan izlerin kişisi; başkaları da varsa
// "@Ali +2". Notu olan dolu, yalnız kelimeye bakmış olan düz yazıdır. Metnin dışında durur, sayfayla kayar, görünümün
// kenarında solar. Tek izliyse basınca o iz, çok izliyse listesi açılır; üstüne gelinen etiketin izleri kâğıtta öne çıkar.
// Klavye: Sekme ile gelinir, ↑ ↓ gezer, Enter açar, Esc okumaya döner.
Item {
    id: alan
    objectName: "kisiEtiketleri"

    property KisiKatmani katman
    property var palet: Tema.okuyucu
    property real kaydirma: 0
    property var acikIzler: []           // paneli açık olan izler ("kimlik/anahtar"): etiketten çekilince bunlar öne çıkar
    property bool dar: false             // panel açıkken kâğıda az yer kaldı: yazı biraz küçülür
    readonly property int olaganPunto: Math.max(13, Math.min(19, Math.round(Ayarlar.punto * 0.72)))
    readonly property int punto: dar ? puntoDar : olaganPunto
    readonly property int puntoDar: Math.max(13, olaganPunto - 3)
    // Görünen kişilerin en uzun etiketinin ("@Nurbanu +2") eni: ekran sol boşluğu buna göre açar. Sayfadakilere değil bütün
    // görünenlere bakar: kâğıt sayfa çevrilince kaymaz. Çok uzun ad sınırda kesilir, tamamı ipucundadır.
    readonly property real gereken: gerekenEn(olaganPunto)
    readonly property real gerekenDar: gerekenEn(puntoDar)
    function gerekenEn(p) {
        const l = SunumVerisi.gorunenEtiketler
        const ad = l.reduce((en, e) => Math.max(en, olcu.advanceWidth(e)), 0)
        const sayi = l.length > 1 ? olcu.advanceWidth("+" + (l.length - 1)) + 100 * araBosluk / p : 0
        return Math.ceil(Math.min(14 * p, 1.02 * (ad + sayi) * p / 100 + 2 * yanBosluk + 2))
    }
    readonly property int yanBosluk: 9
    readonly property int araBosluk: 5
    FontMetrics {   // sabit boyda ölçülür: Aa değişirken yazı tipinin eski boyu okunmaz
        id: olcu
        font.family: Tema.arayuzAilesi
        font.pixelSize: 100
        font.weight: 700
        font.variableAxes: ({ "wght": 700 })
    }
    readonly property alias liste: liste
    signal izSecildi(var iz)
    signal birakildi()

    function izAnahtarlari(izler) { return izler.map(i => i.kimlik + "/" + i.anahtar) }
    property var ustundeki: []
    Binding {
        target: alan.katman
        property: "odak"
        value: liste.visible ? alan.izAnahtarlari(liste.izler) : alan.ustundeki.length > 0 ? alan.ustundeki : alan.acikIzler
    }

    function ac(izler, oge) {
        if (izler.length === 1)
            alan.izSecildi(izler[0])
        else
            liste.ac(izler, oge)
    }

    Connections {
        target: alan.katman
        function onEtiketlerDegisti() {
            alan.ustundeki = []
            if (liste.visible)
                liste.ele()
        }
    }

    Repeater {
        id: etiketler
        model: alan.katman ? alan.katman.etiketler : []
        delegate: Item {
            id: etiket
            required property var modelData
            required property int index
            readonly property color renk: SunumVerisi.cizgiRengi(modelData.yuva, Tema.okumaTemasi)
            readonly property bool dolu: modelData.notlu
            readonly property color yaziRengi: dolu ? alan.palet.yuzey : renk
            readonly property real satirBoyu: modelData.alt - modelData.ust
            // Görünümün içinde kalan pay: kenarda yarım satırla birlikte solar.
            readonly property real gorunurluk: Math.max(0, Math.min(1, (Math.min(y + height, alan.height - y) - 6) / height))
            function bas() { alan.ac(modelData.izler, etiket) }
            function gec(yon) {
                for (let i = index + yon; i >= 0 && i < etiketler.count; i += yon) {
                    const o = etiketler.itemAt(i)
                    if (o && o.visible) {
                        o.forceActiveFocus(Qt.TabFocusReason)
                        return
                    }
                }
            }

            objectName: "kisiEtiketi"
            width: Math.min(alan.width, ic.implicitWidth + 2 * ic.x)
            height: Math.round(Math.min(satirBoyu, alan.punto * 1.7))
            x: alan.width - width
            y: Math.round((modelData.ust + modelData.alt - height) / 2 - alan.kaydirma)
            opacity: gorunurluk
            visible: gorunurluk > 0
            activeFocusOnTab: visible
            Accessible.role: Accessible.Button
            Accessible.focusable: true
            Accessible.name: modelData.etiket + (modelData.digerleri > 0 ? " ve " + modelData.digerleri + " kişi" : "")
                             + (modelData.notlu ? ", not" : ", bakılan kelime")
            Accessible.onPressAction: bas()
            Keys.onReturnPressed: bas()
            Keys.onEnterPressed: bas()
            Keys.onSpacePressed: bas()
            Keys.onUpPressed: gec(-1)
            Keys.onDownPressed: gec(1)
            Keys.onEscapePressed: alan.birakildi()
            onActiveFocusChanged: alan.ustundeki = activeFocus ? alan.izAnahtarlari(modelData.izler) : []
            Component.onDestruction: if (activeFocus) Qt.callLater(alan.birakildi)

            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: etiket.dolu ? etiket.renk : SunumVerisi.dolguRengi(etiket.modelData.yuva, Tema.okumaTemasi)
                opacity: etiket.dolu ? 1 : fare.containsMouse || etiket.activeFocus ? 1 : 0
                antialiasing: true
                Behavior on opacity { NumberAnimation { duration: 120 } }
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: -3
                radius: height / 2
                color: "transparent"
                border.width: 2
                border.color: alan.palet.vurgu
                antialiasing: true
                visible: etiket.activeFocus
            }
            Row {
                id: ic
                x: alan.yanBosluk
                anchors.verticalCenter: parent.verticalCenter
                spacing: alan.araBosluk
                Yazi {
                    id: ad
                    objectName: "etiketAdi"
                    width: Math.min(implicitWidth, alan.width - 2 * ic.x - (sayi.visible ? sayi.implicitWidth + ic.spacing : 0))
                    text: etiket.modelData.etiket
                    elide: Text.ElideRight
                    punto: alan.punto
                    agirlik: etiket.dolu ? 700 : 600
                    color: etiket.yaziRengi
                }
                Yazi {
                    id: sayi
                    visible: etiket.modelData.digerleri > 0
                    text: "+" + etiket.modelData.digerleri
                    punto: alan.punto
                    agirlik: 700
                    color: etiket.yaziRengi
                }
            }
            SunumIpucu {
                objectName: "etiketIpucu"
                visible: ad.truncated && (fare.containsMouse || etiket.activeFocus)
                delay: 400
                text: etiket.modelData.etiket
            }
            MouseArea {
                id: fare
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onEntered: alan.ustundeki = alan.izAnahtarlari(etiket.modelData.izler)
                onExited: alan.ustundeki = []
                onClicked: etiket.bas()
            }
        }
    }

    // Etiketin izleri.
    Popup {
        id: liste
        objectName: "etiketListesi"
        property var izler: []
        function ac(l, oge) {
            izler = l
            satirlar.currentIndex = 0
            x = oge.x
            y = oge.y + oge.height + 8
            open()
        }
        // Kişi düştü ya da izini sildi: satırı gider, kalmadıysa liste kapanır.
        function ele() {
            const l = izler.filter(i => alan.katman.iz(i.kimlik, i.anahtar).anahtar !== undefined)
            if (l.length === 0)
                close()
            if (l.length !== izler.length)
                izler = l
        }
        width: 380
        padding: 10
        margins: 12
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
        property var secilen: null
        onClosed: {
            const s = secilen
            secilen = null
            izler = []
            if (s)
                alan.izSecildi(s)
            else
                alan.birakildi()
        }
        background: CamPanel {}
        contentItem: ListView {
            id: satirlar
            implicitHeight: Math.min(contentHeight, 440)
            clip: true
            focus: true
            boundsBehavior: Flickable.StopAtBounds
            model: liste.izler
            keyNavigationEnabled: true
            highlightMoveDuration: 0
            Keys.onReturnPressed: if (currentItem) currentItem.clicked()
            Keys.onEnterPressed: if (currentItem) currentItem.clicked()
            Keys.onSpacePressed: if (currentItem) currentItem.clicked()
            delegate: IzSatiri {
                required property var modelData
                required property int index
                width: satirlar.width
                focusPolicy: Qt.NoFocus
                iz: modelData
                secili: ListView.isCurrentItem
                onHoveredChanged: if (hovered) satirlar.currentIndex = index
                onClicked: {
                    liste.secilen = modelData
                    liste.close()
                }
            }
        }
    }
}
