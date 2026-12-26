import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur

// İçindekiler (tuvaldeki EkranIcindekiler): üst çubuk (kitap + "İçindekiler", iç boşluk 14/28); solda cam panel
// (420 px; iç boşluk 24: "Kitap", kitap başlığı 36 px, `Bölüm ara` süzgeci (katliAnahtar içerir), liste: satır
// 10 12 iç boşluk, 15 px, aralık 2; okunan satır vurgu dolgulu, 700); sağda "Şu an buradasın" kâğıt kartı (40 48:
// üst başlık 32 px, geçerli sayfanın ilk ~200 karakteri, `Kaldığın yerden oku` / `Bölümün başına git`) ve
// `Kitap ilerlemesi` paneli (20 24, 8 px ilerleme). Okuyucunun denetleyicisiyle çalışır; satır seçilince ya da
// düğmelerle okumaya döner (Esc de döner). Tuvalden sapma: seçili satırdaki durum yazısı okunur renkte (tuvalde
// soluk rengi vurgu dolgusunda kayboluyordu).
// Yer imleri (okuma araçları Task 6; plan Karar 6, tuvalde yok): listenin üstünde iki sekme (34 px, 0/12, 13 px, aralık
// 6; seçili `Dugme`, diğeri `IkinciDugme`) `İçindekiler` | `Yer imleri · N`. Yer imi satırı (iç boşluk 10/12):
// başlık 15 px, `<bölüm başlığı> · <d MMMM>` 12 px soluk, sağda `Kaldır` (13 px IkinciDugme); satıra basınca o yer
// imine gidilir ve okumaya dönülür; boşken `Henüz yer imi yok`.
FocusScope {
    id: ekran
    objectName: "icindekilerEkrani"

    readonly property bool okumaCercevesi: true   // yalnız okumadan açılır: onun çerçevesinde (Gezgin)
    property OkuyucuDenetleyici denetleyici
    readonly property var satirlar: {
        const t = denetleyici ? denetleyici.icindekiler : []
        const s = denetleyici ? denetleyici.katliAnahtar(arama.metin) : ""
        const l = []
        for (let i = 0; i < t.length; ++i)
            if (s.length === 0 || t[i].katli.indexOf(s) >= 0)
                l.push(Object.assign({ satir: i }, t[i]))
        return l
    }

    property string sekme: "icindekiler"   // | "yerimleri"
    readonly property var yerImleri: denetleyici ? denetleyici.yerImleri : []

    focus: true
    function geri() { Gezgin.geri() }
    function yerImineGit(anahtar) {
        denetleyici.yerImineGit(anahtar)
        geri()
    }
    // "<bölüm başlığı> · <d MMMM>" (Türkçe ay adı).
    function yerImiAlti(y) {
        const l = []
        if (y.bolumBasligi)
            l.push(y.bolumBasligi)
        if (y.tarih)
            l.push(y.tarih.toLocaleDateString(Qt.locale("tr_TR"), "d MMMM"))
        return l.join(" · ")
    }

    IsaretDenetleyici {
        id: isaretci
        okuyucu: ekran.denetleyici
        onBildirim: (metin) => Bildirim.goster(metin)
    }
    function git(satir) {
        denetleyici.icindekilerdenGit(satir)
        geri()
    }

    Keys.onEscapePressed: geri()
    StackView.onActivated: arama.forceActiveFocus()

    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 14
        yanBosluk: 28
        Row {
            spacing: 12
            Yazi {
                anchors.verticalCenter: parent.verticalCenter
                text: ekran.denetleyici ? ekran.denetleyici.kitapBasligi : ""
                punto: 14
                agirlik: 700
                color: Tema.ustYazi
            }
            Yazi {
                anchors.verticalCenter: parent.verticalCenter
                text: "İçindekiler"
                punto: 13
                color: Tema.soluk
            }
        }
    }

    // ---- Sol: içindekiler paneli (border-box 420) ----
    CamPanel {
        id: panel
        objectName: "icindekilerPaneli"
        x: 28
        y: ust.height + 28
        width: Math.min(420, ekran.width / 2 - 42)
        height: ekran.height - y - 28
        Accessible.role: Accessible.Grouping
        Accessible.name: "İçindekiler"

        ColumnLayout {
            x: Tema.kalin + 24
            y: Tema.kalin + 24
            width: parent.width - 2 * x
            height: parent.height - 2 * y
            spacing: 16

            Column {
                Layout.fillWidth: true
                spacing: 4
                Yazi { text: "KİTAP"; punto: 12; harfAraligi: 0.08; color: Tema.soluk }
                Yazi {
                    width: parent.width
                    text: ekran.denetleyici ? ekran.denetleyici.kitapBasligi : ""
                    baslik: true
                    punto: 36
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
            }

            Row {
                objectName: "sekmeler"
                Layout.fillWidth: true
                spacing: 6
                DugmeTemeli {
                    objectName: "icindekilerSekmesi"
                    birincil: ekran.sekme === "icindekiler"
                    text: "İçindekiler"
                    yukseklik: 34
                    yatayBosluk: 12
                    punto: 13
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.PageTab
                    onClicked: ekran.sekme = "icindekiler"
                }
                DugmeTemeli {
                    objectName: "yerImleriSekmesi"
                    birincil: ekran.sekme === "yerimleri"
                    text: "Yer imleri · " + ekran.yerImleri.length
                    yukseklik: 34
                    yatayBosluk: 12
                    punto: 13
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.PageTab
                    onClicked: ekran.sekme = "yerimleri"
                }
            }

            AramaAlani {
                id: arama
                objectName: "bolumArama"
                visible: ekran.sekme === "icindekiler"
                Layout.fillWidth: true
                yerTutucu: "Bölüm ara"
                yatayBosluk: 12
                focus: true
                onKabul: if (ekran.satirlar.length > 0) ekran.git(ekran.satirlar[0].satir)
            }

            ListView {
                id: liste
                objectName: "icindekilerListesi"
                visible: ekran.sekme === "icindekiler"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: ekran.satirlar
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1
                // Açılınca okunan satır görünür: üstünde birkaç okunmuş satır kalacak biçimde (tuvaldeki gibi).
                property bool konumlandi: false
                onHeightChanged: if (!konumlandi && height > 0) Qt.callLater(konumla)
                function konumla() {
                    konumlandi = true
                    for (let i = 0; i < count; ++i)
                        if (ekran.satirlar[i].durum === "okunuyor") {
                            positionViewAtIndex(Math.max(0, i - 2), ListView.Beginning)
                            return
                        }
                }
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

                delegate: Item {
                    id: satir
                    required property var modelData
                    readonly property bool secili: modelData.durum === "okunuyor"
                    readonly property bool gidilir: modelData.bolum >= 0
                    // A3-40: bölümü henüz dönüştürülmedi (paket v3): soluk, "Bekleniyor"; yine gidilir (BOLUM_BEKLIYOR).
                    readonly property bool bekliyor: modelData.bekliyor === true
                    width: liste.width
                    height: 10 + ad.height + 10
                    activeFocusOnTab: gidilir
                    Accessible.role: Accessible.Link
                    Accessible.name: ad.text + (modelData.sayfa ? ", sayfa " + modelData.sayfa : "")
                                     + (bekliyor ? ", " + KitapVekili.metinler.BOLUM_BEKLENIYOR_ISARETI : "")
                    Accessible.onPressAction: if (gidilir) ekran.git(modelData.satir)
                    Keys.onReturnPressed: if (gidilir) ekran.git(modelData.satir)
                    Keys.onEnterPressed: if (gidilir) ekran.git(modelData.satir)

                    Rectangle {
                        anchors.fill: parent
                        radius: Tema.yaricap
                        antialiasing: true
                        color: satir.secili ? Tema.vurgu : Tema.murekkep
                        opacity: satir.secili ? 1 : fare.containsMouse && satir.gidilir ? 0.06 : 0
                    }
                    Yazi {
                        id: ad
                        x: 12 + Math.max(0, satir.modelData.derinlik - 1) * 14
                        y: 10
                        width: sag.x - 12 - x
                        text: (satir.modelData.derinlik > 0 ? "— " : "") + satir.modelData.baslik
                        punto: 15
                        agirlik: satir.secili ? 700 : 400
                        elide: Text.ElideRight
                        color: satir.secili ? Tema.vurguYazi : satir.bekliyor ? Tema.soluk : Tema.murekkep
                    }
                    Row {
                        id: sag
                        x: parent.width - 12 - width
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10
                        // Bekleyen bölümün işareti: soluk çerçeveli küçük hap (soluk ≥ 4.5 kontrast).
                        Rectangle {
                            objectName: "bekleniyorIsareti"
                            anchors.verticalCenter: parent.verticalCenter
                            visible: satir.bekliyor
                            width: bekleniyorYazisi.implicitWidth + 16
                            height: bekleniyorYazisi.implicitHeight + 4
                            radius: height / 2
                            color: "transparent"
                            border.width: Tema.kalin
                            border.color: satir.secili ? Tema.vurguYazi : Tema.cizgi
                            Yazi {
                                id: bekleniyorYazisi
                                anchors.centerIn: parent
                                text: KitapVekili.metinler.BOLUM_BEKLENIYOR_ISARETI
                                punto: 12
                                color: satir.secili ? Tema.vurguYazi : Tema.soluk
                            }
                        }
                        Yazi {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: text.length > 0
                            text: satir.modelData.durum
                            punto: 12
                            color: satir.secili ? Tema.vurguYazi : Tema.soluk
                            opacity: satir.secili ? 0.8 : 1
                        }
                        Yazi {
                            anchors.verticalCenter: parent.verticalCenter
                            text: satir.modelData.sayfa
                            punto: 15
                            agirlik: satir.secili ? 700 : 400
                            color: satir.secili ? Tema.vurguYazi : Tema.murekkep
                        }
                    }
                    MouseArea {
                        id: fare
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: satir.gidilir
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.git(satir.modelData.satir)
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -2
                        radius: Tema.yaricap + 2
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: satir.activeFocus
                    }
                }
            }

            ListView {
                id: yerListesi
                objectName: "yerImleriListesi"
                visible: ekran.sekme === "yerimleri"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: ekran.yerImleri
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1

                Yazi {
                    objectName: "yerImiYok"
                    visible: yerListesi.count === 0
                    x: 12
                    y: 10
                    width: parent.width - 24
                    wrapMode: Text.Wrap
                    text: "Henüz yer imi yok"
                    punto: 14
                    color: Tema.soluk
                }

                delegate: Item {
                    id: yerSatiri
                    required property var modelData
                    required property int index
                    objectName: "yerImiSatiri" + index
                    width: yerListesi.width
                    height: 10 + Math.max(yerMetinleri.height, kaldir.height) + 10
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Link
                    Accessible.name: yerBasligi.text + ", " + yerAlti.text
                    Accessible.onPressAction: ekran.yerImineGit(modelData.anahtar)
                    Keys.onReturnPressed: ekran.yerImineGit(modelData.anahtar)
                    Keys.onEnterPressed: ekran.yerImineGit(modelData.anahtar)

                    Rectangle {
                        anchors.fill: parent
                        radius: Tema.yaricap
                        antialiasing: true
                        color: Tema.murekkep
                        opacity: yerFaresi.containsMouse ? 0.06 : 0
                    }
                    MouseArea {
                        id: yerFaresi
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.yerImineGit(yerSatiri.modelData.anahtar)
                    }
                    Column {
                        id: yerMetinleri
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        width: kaldir.x - 12 - x
                        spacing: 2
                        Yazi {
                            id: yerBasligi
                            objectName: "yerImiBasligi"
                            width: parent.width
                            text: yerSatiri.modelData.baslik || "Yer imi"
                            punto: 15
                            elide: Text.ElideRight
                        }
                        Yazi {
                            id: yerAlti
                            objectName: "yerImiAlti"
                            width: parent.width
                            visible: text.length > 0
                            text: ekran.yerImiAlti(yerSatiri.modelData)
                            punto: 12
                            color: Tema.soluk
                            elide: Text.ElideRight
                        }
                    }
                    IkinciDugme {
                        id: kaldir
                        objectName: "yerImiKaldir"
                        x: parent.width - 12 - width
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Kaldır"
                        punto: 13
                        yukseklik: 32
                        yatayBosluk: 12
                        focusPolicy: Qt.TabFocus
                        Accessible.name: "Yer imini kaldır"
                        onClicked: isaretci.yerImiSil(yerSatiri.modelData.anahtar)
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -2
                        radius: Tema.yaricap + 2
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: yerSatiri.activeFocus
                    }
                }
            }
        }
    }

    // ---- Sağ: şu an buradasın + kitap ilerlemesi ----
    Column {
        id: ozet
        x: panel.x + panel.width + 28
        y: panel.y
        width: ekran.width - x - 28
        spacing: 20

        KagitPanel {
            id: kart
            objectName: "suAnKarti"
            width: parent.width
            height: kartIcerik.height + 80 + 2 * Tema.kalin
            ColumnLayout {
                id: kartIcerik
                x: 48 + Tema.kalin
                y: 40 + Tema.kalin
                width: parent.width - 2 * x
                spacing: 0
                Yazi { text: "ŞU AN BURADASIN"; punto: 12; harfAraligi: 0.1; color: Tema.kagitSoluk }
                Yazi {
                    objectName: "suAnBasligi"
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    text: ekran.denetleyici ? ekran.denetleyici.ustBaslik : ""
                    baslik: true
                    punto: 32
                    color: Tema.kagitYazi
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                Yazi {
                    objectName: "alinti"
                    Layout.fillWidth: true
                    Layout.topMargin: 18
                    text: ekran.denetleyici ? ekran.denetleyici.alinti : ""
                    govde: true
                    punto: Tema.metin
                    satirAraligi: Tema.satir
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    color: Tema.kagitYazi
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.topMargin: 24
                    spacing: 10
                    Dugme {
                        objectName: "kaldiginYerdenOku"
                        text: "Kaldığın yerden oku"
                        yukseklik: 44
                        yatayBosluk: 20
                        punto: 14
                        agirlik: 700
                        onClicked: ekran.geri()
                    }
                    IkinciDugme {
                        objectName: "bolumBasinaGit"
                        text: "Bölümün başına git"
                        yukseklik: 44
                        yatayBosluk: 20
                        punto: 14
                        onClicked: {
                            ekran.denetleyici.bolumBasinaGit()
                            ekran.geri()
                        }
                    }
                }
            }
        }

        CamPanel {
            objectName: "ilerlemePaneli"
            width: parent.width
            height: 20 + ilerlemeIcerik.height + 20 + 2 * Tema.kalin
            Column {
                id: ilerlemeIcerik
                x: 24 + Tema.kalin
                y: 20 + Tema.kalin
                width: parent.width - 2 * x
                spacing: 10
                Item {
                    width: parent.width
                    height: ilerlemeAdi.height
                    Yazi { id: ilerlemeAdi; text: "Kitap ilerlemesi"; punto: 14 }
                    Yazi {
                        anchors.right: parent.right
                        text: ekran.denetleyici ? ekran.denetleyici.sayfaEtiketi : ""
                        punto: 14
                        color: Tema.soluk
                    }
                }
                IlerlemeCubugu {
                    width: parent.width
                    kalinlik: 8
                    deger: ekran.denetleyici ? ekran.denetleyici.ilerleme : 0
                    ad: "Kitap ilerlemesi"
                }
            }
        }
    }
}
