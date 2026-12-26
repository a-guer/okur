import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur

// `Aa` açılır paneli: 312 px cam, iç boşluk 24, çerçeve paleti. Sırayla: TEMA (okuma temasının üç örneği,
// Ayarlar.okumaTemasi; okuma ekranının çerçevesi onu izler, uygulamanın teması değişmez), YAZI BOYU (A− / A+, 15–27 px,
// bir sonraki tek sayıya; yedi basamaklı çubuk), SATIR
// ARALIĞI (Sık 1.6, Normal 1.85, Ferah 2.15; başka kayıtlı değerde hiçbiri seçili değildir), SAYFA GENİŞLİĞİ (Dar / Normal /
// Geniş), YAZI TİPİ (Lora, Literata, Herkul Souven; her satır kendi yazısıyla), SAYFA DÜZENİ (Tek / Çift; çift yalnız
// ≥ 1200 px pencerede görünür). Değerler Ayarlar'a yazılır; okuyucu yeniden dizer, okunan yer korunur.
// Klavye: Sekme ya da ok tuşlarıyla dolaşılır, Boşluk / Enter seçer, Esc kapatır. Panel pencereye sığmazsa içi kayar ve
// odaktaki seçenek görünür tutulur.
Popup {
    id: panel
    objectName: "aaPaneli"

    // Düğmenin (ve çubuğun alt çizgisinin) altına, sağ kenarı düğmeyle hizalı açılır; pencere boyu değişince düğmeyi izler.
    // Açıkken Tek / Çift değişirse açan düğmeye göre yerinde kalır: seçenekler imlecin altından kaçmaz.
    function ac(acan) {
        dugme = acan
        govde.contentY = 0
        open()
    }
    // Aç/kapa düğmesi: basış paneli zaten kapatır (CloseOnPressOutside), o basışın bırakılışı yeniden açmaz.
    function dugmeBasildi() { basisKapatti = opened || yeniKapandi }
    function dugmeTiklandi(acan) {
        const kapat = opened || basisKapatti
        basisKapatti = false
        kapat ? close() : ac(acan)
    }
    property Item dugme: null
    property bool basisKapatti: false
    property bool yeniKapandi: false   // bu olayda (basışta) kapandı
    // Açılıyor ya da açık (kapanış canlandırması başlayınca false): Aa düğmesi buna göre basılı görünür.
    property bool acik: false
    onAboutToShow: acik = true
    onAboutToHide: {
        acik = false
        yeniKapandi = true
        Qt.callLater(() => { yeniKapandi = false })
    }

    // Düğmenin sağ alt köşesi; atalarının yerine bağlıdır (mapToItem yerleşim değişince yenilenmez).
    readonly property point kose: {
        let sag = dugme ? dugme.width : 0, alt = dugme ? dugme.height : 0
        for (let o = dugme; o && o !== parent; o = o.parent) {
            sag += o.x
            alt += o.y
        }
        return Qt.point(sag, alt)
    }
    x: Math.max(16, kose.x - width)
    y: kose.y + 16

    width: 312
    height: Math.min(implicitHeight, (parent ? parent.height : implicitHeight) - y - 16)
    padding: Tema.kalin
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }

    background: CamPanel {}

    contentItem: Flickable {
        id: govde
        objectName: "aaGovdesi"

        readonly property int icBosluk: 24
        readonly property Item odaktaki: Window.activeFocusItem
        onOdaktakiChanged: {
            let ust = odaktaki
            while (ust && ust !== bolumler)
                ust = ust.parent
            if (!ust)
                return
            const y = odaktaki.mapToItem(contentItem, 0, 0).y
            contentY = Math.max(0, Math.min(contentHeight - height,
                                            Math.max(y + odaktaki.height + icBosluk - height, Math.min(contentY, y - icBosluk))))
        }

        implicitHeight: contentHeight
        contentWidth: width
        contentHeight: bolumler.height + 2 * icBosluk
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        clip: interactive
        ScrollBar.vertical: ScrollBar { policy: govde.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

        SekmeCiti { id: cit; pencere: panel }

        Column {
            id: bolumler
            x: govde.icBosluk
            y: govde.icBosluk
            width: govde.width - 2 * govde.icBosluk
            spacing: 22
            // Odaktaki düğmenin almadığı tuşlar: oklar komşuya geçer, Enter da seçer.
            Keys.onPressed: (olay) => {
                const ileri = olay.key === Qt.Key_Right || olay.key === Qt.Key_Down
                if (ileri || olay.key === Qt.Key_Left || olay.key === Qt.Key_Up) {
                    cit.gec(ileri)
                    olay.accepted = true
                } else if (olay.key === Qt.Key_Return || olay.key === Qt.Key_Enter) {
                    govde.odaktaki.click()
                    olay.accepted = true
                }
            }

            Bolum {
                ad: "Tema"
                Row {
                    id: temalar
                    width: parent.width
                    spacing: 10
                    TemaKutusu { objectName: "temaAydinlik"; text: "Aydınlık"; tema: 0; zemin: "#FFFFFF"; yazi: "#121C3A" }
                    TemaKutusu { objectName: "temaSepya"; text: "Sepya"; tema: 1; zemin: "#FBF5E9"; yazi: "#2E2417" }
                    TemaKutusu { objectName: "temaKaranlik"; text: "Karanlık"; tema: 2; zemin: "#171C28"; yazi: "#F2F5FC" }
                }
            }

            Bolum {
                ad: "Yazı boyu"
                deger: Ayarlar.punto + " px"
                RowLayout {
                    width: parent.width
                    spacing: 14
                    BoyDugmesi {
                        id: eksi
                        objectName: "puntoEksi"
                        text: "A−"
                        punto: 13
                        kapali: Ayarlar.punto <= 15
                        Accessible.name: "Yazıyı küçült"
                        obur: arti
                        onClicked: degistir(Ayarlar.punto - (Ayarlar.punto % 2 ? 2 : 1))
                    }
                    Row {
                        id: basamaklar
                        objectName: "puntoBasamaklari"
                        readonly property int dolu: Math.floor((Ayarlar.punto - 15) / 2) + 1
                        Layout.fillWidth: true
                        spacing: 4
                        Accessible.role: Accessible.ProgressBar
                        Accessible.name: "Yazı boyu " + Ayarlar.punto + " piksel"
                        Repeater {
                            model: 7
                            Rectangle {
                                required property int index
                                objectName: "basamak" + index
                                width: (basamaklar.width - 6 * basamaklar.spacing) / 7
                                height: 6
                                radius: 3
                                color: index < basamaklar.dolu ? Tema.vurgu : Tema.vurguCizgisi
                                antialiasing: true
                                Behavior on color { ColorAnimation { duration: 120 } }
                            }
                        }
                    }
                    BoyDugmesi {
                        id: arti
                        objectName: "puntoArti"
                        text: "A+"
                        punto: 17
                        kapali: Ayarlar.punto >= 27
                        Accessible.name: "Yazıyı büyüt"
                        obur: eksi
                        onClicked: degistir(Ayarlar.punto + (Ayarlar.punto % 2 ? 2 : 1))
                    }
                }
            }

            Bolum {
                ad: "Satır aralığı"
                SecimSatiri {
                    secenekler: [{ nesne: "satirSik", ad: "Sık", deger: 1.6 },
                                 { nesne: "satirNormal", ad: "Normal", deger: 1.85 },
                                 { nesne: "satirFerah", ad: "Ferah", deger: 2.15 }]
                    secili: secenekler.findIndex(s => Math.abs(s.deger - Ayarlar.satir) < 0.001)
                    onSecildi: (deger) => Ayarlar.satir = deger
                }
            }

            Bolum {
                ad: "Sayfa genişliği"
                SecimSatiri {
                    secenekler: [{ nesne: "genislikDar", ad: "Dar", deger: 0 },
                                 { nesne: "genislikNormal", ad: "Normal", deger: 1 },
                                 { nesne: "genislikGenis", ad: "Geniş", deger: 2 }]
                    secili: Ayarlar.sayfaGenisligi
                    onSecildi: (deger) => Ayarlar.sayfaGenisligi = deger
                }
            }

            Bolum {
                ad: "Yazı tipi"
                Column {
                    x: -12   // satırın yazısı bölüm adıyla hizalı, zemini iki yana taşar
                    width: parent.width + 24
                    spacing: 2
                    YaziSatiri { objectName: "yaziLora"; text: "Lora"; yazi: 2 }
                    YaziSatiri { objectName: "yaziLiterata"; text: "Literata"; yazi: 0 }
                    YaziSatiri { objectName: "yaziSouven"; text: "Herkul Souven"; yazi: 1 }
                }
            }

            Bolum {
                ad: "Sayfa düzeni"
                SecimSatiri {
                    secenekler: [{ nesne: "duzenTek", ad: "Tek sayfa", deger: false },
                                 { nesne: "duzenCift", ad: "Çift sayfa", deger: true }]
                    secili: Ayarlar.ciftSayfa ? 1 : 0
                    onSecildi: (deger) => Ayarlar.ciftSayfa = deger
                }
                Yazi {
                    objectName: "ciftSayfaNotu"
                    width: parent.width
                    visible: Ayarlar.ciftSayfa && panel.parent !== null && panel.parent.width < 1200
                    text: "En az 1200 px genişlikte görünür."
                    wrapMode: Text.Wrap
                    punto: 12
                    satirAraligi: 1.4
                    color: Tema.soluk
                }
            }
        }
    }

    // Bölüm: adı (11 px, büyük harf), sağında istenirse değeri, altında seçenekleri.
    component Bolum: Column {
        id: bolum
        property string ad
        property string deger
        width: parent.width
        spacing: 10
        Accessible.role: Accessible.Grouping
        Accessible.name: ad
        Item {
            width: parent.width
            height: etiket.height
            Yazi {
                id: etiket
                objectName: "aaBolumAdi"
                text: Yardimci.buyukHarf(bolum.ad)
                punto: 11
                agirlik: 700
                harfAraligi: 0.14
                color: Tema.soluk   // dahaSoluk açık temada 3,6 kontrastta kalıyor
            }
            Yazi {
                anchors.right: parent.right
                anchors.baseline: etiket.baseline
                text: bolum.deger
                punto: 12
                color: Tema.soluk
            }
        }
    }

    // Seçeneklerin ortak gövdesi: radyo düğmesi.
    component Secenek: AbstractButton {
        id: secenek
        property bool secili: false
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true
        padding: 0
        Accessible.role: Accessible.RadioButton
        Accessible.name: text
        Accessible.checkable: true
        Accessible.checked: secili
        Accessible.onToggleAction: click()   // radyo düğmesinin ilk eylemi; karşılıksızsa yalnız iç `checked` değişirdi
    }

    component OdakHalkasi: Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        color: "transparent"
        border.width: 2
        border.color: Tema.vurgu
        antialiasing: true
    }

    component TemaKutusu: Secenek {
        id: kutu
        property int tema
        property color zemin
        property color yazi
        width: (parent.width - 2 * 10) / 3
        implicitHeight: 56 + 7 + temaAdi.height
        secili: Tema.okumaTemasi === tema
        onClicked: Ayarlar.okumaTemasi = tema
        background: Item {
            Rectangle {
                id: ornek
                objectName: kutu.objectName + "Ornegi"
                width: parent.width
                height: 56
                radius: 12
                color: kutu.zemin
                border.width: kutu.secili ? 2 : 1
                border.color: kutu.secili ? Tema.vurgu : kutu.hovered ? Tema.enSoluk : Tema.vurguCizgisi
                antialiasing: true
                Yazi {
                    anchors.centerIn: parent
                    text: "Aa"
                    font.family: "Lora"
                    punto: 22
                    agirlik: 500
                    color: kutu.yazi
                    Accessible.ignored: true
                }
                OdakHalkasi { radius: 15; visible: kutu.visualFocus }
            }
            Yazi {
                id: temaAdi
                y: 56 + 7
                anchors.horizontalCenter: parent.horizontalCenter
                text: kutu.text
                punto: 12
                agirlik: kutu.secili ? 700 : 400
                color: kutu.secili ? Tema.murekkep : Tema.soluk
            }
        }
    }

    component BoyDugmesi: IkinciDugme {
        Accessible.description: "Şu an " + Ayarlar.punto + " piksel"
        property Item obur   // sınıra gelip kapanınca klavye odağı ona geçer
        yukseklik: 36
        yatayBosluk: 0
        agirlik: 600
        Layout.preferredWidth: 48
        function degistir(punto) {
            const odakli = visualFocus
            Ayarlar.punto = punto
            if (odakli && !enabled)
                obur.forceActiveFocus(Qt.TabFocusReason)
        }
    }

    // Yan yana seçenekler: ortak oluk, seçilinin altında kayan vurgu. secili −1: hiçbiri.
    component SecimSatiri: Rectangle {
        id: satir
        property var secenekler: []
        property int secili: -1
        signal secildi(var deger)
        readonly property real pay: 3
        readonly property real en: (width - 2 * pay) / Math.max(1, secenekler.length)
        width: parent.width
        height: 36
        radius: height / 2
        color: Tema.yumusakVurgu
        antialiasing: true
        Rectangle {
            visible: satir.secili >= 0
            property real yer: Math.max(0, satir.secili)
            x: satir.pay + yer * satir.en
            y: satir.pay
            width: satir.en
            height: satir.height - 2 * satir.pay
            radius: height / 2
            color: Tema.vurgu
            antialiasing: true
            Behavior on yer { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
        Repeater {
            model: satir.secenekler
            Secenek {
                id: dilim
                required property var modelData
                required property int index
                objectName: modelData.nesne
                text: modelData.ad
                secili: satir.secili === index
                x: satir.pay + index * satir.en
                y: satir.pay
                width: satir.en
                height: satir.height - 2 * satir.pay
                onClicked: satir.secildi(modelData.deger)
                background: Rectangle {
                    radius: height / 2
                    color: Tema.vurgu
                    opacity: dilim.secili ? 0 : dilim.down ? 0.16 : dilim.hovered ? 0.08 : 0
                    antialiasing: true
                }
                contentItem: Item {
                    Yazi {
                        anchors.centerIn: parent
                        text: dilim.text
                        punto: 13
                        agirlik: dilim.secili ? 700 : 500
                        color: dilim.secili ? Tema.vurguYazi : Tema.murekkep
                    }
                    OdakHalkasi { radius: height / 2; visible: dilim.visualFocus }
                }
            }
        }
    }

    component YaziSatiri: Secenek {
        id: yaziSatiri
        property int yazi   // Ayarlar.kitapYazisi değeri
        width: parent.width
        implicitHeight: 38
        secili: Ayarlar.kitapYazisi === yazi
        onClicked: Ayarlar.kitapYazisi = yazi
        background: Rectangle {
            radius: 12
            color: yaziSatiri.secili || yaziSatiri.hovered || yaziSatiri.down ? Tema.yumusakVurgu : "transparent"
            opacity: yaziSatiri.secili || yaziSatiri.down ? 1 : 0.55
            antialiasing: true
        }
        contentItem: Item {
            Yazi {
                objectName: yaziSatiri.objectName + "Adi"
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                text: yaziSatiri.text
                punto: 16
                font.family: Tema.yaziAilesi(yaziSatiri.yazi)
                font.variableAxes: yaziSatiri.yazi === 1 ? {} : yaziSatiri.yazi === 0 ? { "wght": 400, "opsz": punto }
                                                                                     : { "wght": 400 }
                color: Tema.murekkep
            }
            Simge {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                visible: yaziSatiri.secili
                ad: "tamam"
                boyut: 16
                kalinlik: 2.6
                renk: Tema.gucluVurgu
            }
            OdakHalkasi { anchors.margins: -1; radius: 13; visible: yaziSatiri.visualFocus }
        }
    }
}
