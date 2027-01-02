import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur
import OkurSunum

// Kitaplık: uygulamayla gelen kitaplar (Okur'un Kütüphane ekranının ızgarası ve ölçüleri), başında grupla
// paylaşılan kitapların rafı. "Okumaya devam et", süzgeçler,
// ilerleme ve kitap ekleme yok: burada kimsenin okuması tutulmaz.
FocusScope {
    id: ekran
    objectName: "sunumKitapligi"

    readonly property url okumaEkrani: Qt.resolvedUrl("SunumOkuma.qml")
    readonly property alias model: kutuphane
    readonly property real yanBosluk: 40
    readonly property real izgaraAraligi: 24
    readonly property real enAzSutun: 150
    readonly property real icGenislik: Math.max(enAzSutun, width - 2 * yanBosluk)
    readonly property int sutun: Math.max(1, Math.floor((icGenislik + izgaraAraligi) / (enAzSutun + izgaraAraligi)))
    readonly property real hucreGenisligi: (icGenislik - (sutun - 1) * izgaraAraligi) / sutun

    focus: true
    function kitapAc(kimlik) { Gezgin.ac(okumaEkrani, { kitap: kimlik }) }
    function ara(sorgu) {
        const s = sorgu.trim()
        if (s.length > 0)
            Gezgin.ac("Arama", { sorgu: s, okumaEkrani: okumaEkrani, notSuzgeci: false })
    }
    function kisiAc(kimlik) { Gezgin.ac(Qt.resolvedUrl("SunumKisi.qml"), { kimlik: kimlik }) }
    function baglantiAc() { Gezgin.ac(Qt.resolvedUrl("SunumKurulum.qml"), { duzenleme: true }) }

    SunumKutuphanesi {
        id: kutuphane
        sutun: ekran.sutun
    }

    Keys.onPressed: (olay) => {
        if (olay.key === Qt.Key_F && (olay.modifiers & Qt.ControlModifier)) {
            arama.forceActiveFocus()
            olay.accepted = true
        }
    }

    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 18
        yanBosluk: 40
        RowLayout {
            width: parent.width
            spacing: 12
            Yazi {
                text: "Okur Sunum"
                baslik: true
                punto: 26
                color: Tema.ustYazi
                Accessible.role: Accessible.Heading
            }
            Item { Layout.fillWidth: true }
            AramaAlani {
                id: arama
                objectName: "kitaplikAramasi"
                Layout.preferredWidth: 350
                Layout.maximumWidth: 350
                Layout.minimumWidth: 200
                Layout.fillWidth: true
                yerTutucu: "Kitap ya da cümle ara"
                ad: "Kitaplıkta ara"
                onKabul: (metin) => ekran.ara(metin)
            }
            IkinciDugme {
                objectName: "baglantiDugmesi"
                simge: "anahtar"
                yukseklik: arama.height
                focusPolicy: Qt.TabFocus
                Accessible.name: "Bağlantı ve anahtar"
                onClicked: ekran.baglantiAc()
                SunumIpucu {
                    visible: parent.hovered
                    delay: 600
                    text: "Bağlantı ve anahtar"
                }
            }
            KisilerDugmesi {
                panelBoslugu: 26
                yukseklik: arama.height
                punto: 14
                onKapandi: ekran.forceActiveFocus()
                onKisiAc: (kimlik) => ekran.kisiAc(kimlik)
            }
        }
    }

    ListView {
        id: liste
        objectName: "kitapListesi"
        anchors.top: ust.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        model: kutuphane.satirlar
        reuseItems: true
        cacheBuffer: 0
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        ScrollBar.vertical: ScrollBar {
            id: kaydirma
            policy: ScrollBar.AsNeeded
            contentItem: Rectangle {
                implicitWidth: 6
                radius: 3
                color: Tema.soluk
                opacity: kaydirma.pressed ? 0.6 : kaydirma.active ? 0.4 : 0
                Behavior on opacity { NumberAnimation { duration: 200 } }
            }
        }
        // Raf gelip gidince baştaysa başta kalır.
        property bool basta: true
        onMovementEnded: basta = atYBeginning
        header: Item {
            width: liste.width
            height: baslik.y + baslik.height + 22
            onHeightChanged: if (liste.basta) Qt.callLater(liste.positionViewAtBeginning)
            Yazi {
                id: grupBasligi
                x: ekran.yanBosluk
                y: 36
                visible: gruptakiler.count > 0
                text: "Gruptan"
                baslik: true
                punto: 26
                Accessible.role: Accessible.Heading
            }
            Flow {
                id: grupRafi
                objectName: "grupRafi"
                x: ekran.yanBosluk
                y: grupBasligi.y + grupBasligi.height + 22
                width: ekran.icGenislik + 1
                spacing: ekran.izgaraAraligi
                visible: gruptakiler.count > 0
                Repeater {
                    id: gruptakiler
                    model: SunumVerisi.grupRafi
                    KitapKarti {
                        required property var modelData
                        objectName: "kart_" + modelData.kimlik
                        width: ekran.hucreGenisligi
                        kitap: modelData
                        acilir: modelData.hazir
                        durum: modelData.durum
                        hatali: modelData.hatali
                        onAc: ekran.kitapAc(modelData.kimlik)
                    }
                }
            }
            Yazi {
                id: baslik
                x: ekran.yanBosluk
                y: gruptakiler.count > 0 ? grupRafi.y + grupRafi.height + 36 : 36
                text: "Kitaplar"
                baslik: true
                punto: 26
                Accessible.role: Accessible.Heading
            }
        }
        delegate: Item {
            id: satir
            required property string tur
            required property string etiket
            required property var kitaplar
            required property int index
            readonly property bool raf: tur === "raf"
            width: liste.width
            height: raf ? rafBasligi.height + (index > 0 ? 12 : 0) + 14 : kartlar.height + ekran.izgaraAraligi
            Yazi {
                id: rafBasligi
                visible: satir.raf
                x: ekran.yanBosluk
                y: satir.index > 0 ? 12 : 0
                text: satir.etiket
                punto: 13
                agirlik: 700
                harfAraligi: 0.08
                color: Tema.soluk
                Accessible.role: Accessible.Heading
            }
            Row {
                id: kartlar
                visible: !satir.raf
                x: ekran.yanBosluk
                spacing: ekran.izgaraAraligi
                Repeater {
                    model: satir.raf ? 0 : satir.kitaplar.length
                    KitapKarti {
                        required property int index
                        objectName: "kart_" + (kitap.kimlik || "")
                        width: ekran.hucreGenisligi
                        kitap: satir.kitaplar[index] || ({})
                        onAc: ekran.kitapAc(kitap.kimlik)
                    }
                }
            }
        }
        footer: Item {
            width: liste.width
            height: bosMetin.visible ? bosMetin.height + 48 : 12
            Yazi {
                id: bosMetin
                objectName: "bosMetin"
                x: ekran.yanBosluk
                y: 12
                width: parent.width - 2 * ekran.yanBosluk
                visible: kutuphane.yuklendi && liste.count === 0
                wrapMode: Text.Wrap
                punto: 15
                color: Tema.soluk
                text: kutuphane.hata.length > 0 ? "Kitaplar okunamadı: " + kutuphane.hata
                                                : "Bu kurulumda kitap yok."
            }
        }
    }

    component KitapKarti: Item {
        id: kart
        property var kitap: ({})
        property bool acilir: true
        property string durum        // grubun kitabı inerken; yazarın yerinde durur
        property bool hatali: false
        signal ac()
        function bas() { if (acilir) ac() }
        height: kolon.height
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: (kitap.baslik || "") + (kitap.yazar ? ", " + kitap.yazar : "") + (durum.length > 0 ? ", " + durum : "")
        Accessible.onPressAction: kart.bas()
        Keys.onReturnPressed: kart.bas()
        Keys.onEnterPressed: kart.bas()
        Keys.onSpacePressed: kart.bas()
        Column {
            id: kolon
            width: parent.width
            spacing: 8
            Kapak {
                width: parent.width
                height: Math.round(width * 1.5)
                kaynak: kart.kitap.kapak || ""
                baslik: kart.kitap.baslik || ""
                yazar: kart.kitap.yazar || ""
                sira: kart.kitap.sira === undefined ? 0 : kart.kitap.sira
                perde: !kart.acilir
            }
            Column {
                width: parent.width
                spacing: 3
                Yazi {
                    width: parent.width
                    text: kart.kitap.baslik || ""
                    punto: 14
                    agirlik: 700
                    elide: Text.ElideRight
                }
                Yazi {
                    width: parent.width
                    objectName: "kartAltYazisi"
                    text: kart.durum || kart.kitap.yazar || ""
                    punto: 12
                    color: kart.hatali ? Tema.hata : Tema.soluk
                    elide: Text.ElideRight
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: kart.acilir ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: kart.bas()
        }
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -6
            radius: Tema.yaricap + 6
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: kart.activeFocus
        }
    }
}
