import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import KelamOkur

// Notlar (tuvaldeki EkranNotlar): üst çubuk (iç boşluk 14 28, aralık 12): kitap (14 px 700; kitap seçimi) + `Notlar ve
// vurgular` (13 px soluk). Gövde (iç boşluk 28, aralık 24): solda cam panel (flex 1 1 340px, en çok 400; iç boşluk 20,
// aralık 14): `Bu kitaptaki işaretlerin` (22 px baslikFont), sekmeler (34 px, 0 12, 13 px, aralık 6; seçili Dugme,
// öbürleri IkinciDugme): `Tümü · N`, `Vurgular · N`, `Notlar · N`, `Yer imleri · N`; kartlar (yuzey2, 12 14, aralık 6:
// 10 px vurgu nokta + yer 12 px soluk, alıntı 16 px gövde satır 1.5, not 14 px satır 1.5 üst kenarlı 6 px üst boşluk),
// liste aralığı 10; altta `Dışa aktar` (IkinciDugme) + `Yeni not` (Dugme 700) 44 px, aralık 8. Sağda (flex 999 1 560px)
// ortalı kâğıt (en çok 720, iç boşluk 56; gövde yazısı ayardaki punto/satır), panelin üst kenarından sayfanın altına:
// seçili işaretin bloğu ± bir blok, işaret Tema.isaret dolgulu; uzun bağlam kâğıdın içinde kayar.
// Tuvalden sapmalar (raporda): sol üstte geri düğmesi (Kelimeler'deki gibi); kitap adı açılır seçimdir (başlıklar
// gelene dek gizli); dördüncü sekme `Yer imleri · N` (panel dört sekme tek satıra sığacak kadar genişler, en çok 400);
// seçili kart vurgu kenarlı ve 10 satıra dek açık (öbürleri 4); kâğıdın altında `Okumaya git` / `Not ekle` |
// `Notu düzenle` / `Sil` (kâğıt bu sıra kadar kısa); tuvaldeki kâğıt üstü seçim çubuğu bu ekranda yok (seçim
// okuyucuda); seçili satır yokken ortada yönlendirme.
//
// Davranış: tek tık seçer (sağda bağlam); çift tık, Enter ya da `Okumaya git` okuyucuyu o yerde açar (okuyucudan
// gelindiyse ona döner); ↑/↓ gezer; Delete siler (notlu işaret onayla); `Yeni not` not düzenleyiciyi alıntısız açar
// (kitabın kayıtlı konumunda bölüm notu); `Dışa aktar` dosya kaydetme penceresi (telefon biçiminde düz metin). Esc geri.
// Not yazımı (Görev 9, §5.4): düzenleyici notun Defter'deki biçimli hâlini açar (DefterModeli.notDurumu; model ilk
// düzenlemede kurulur, notlar okunana dek düğme "Açılıyor…"; kitap metni gerekmez, kitabı bu bilgisayarda olmayan not da
// düzenlenir), Kaydet Defter'in yazım yolundan gider (DefterModeli.notYaz: kaydın düz metni, biçimli hâli, Anytype'a `not_yaz`);
// Defter açılmaz. Salt okunur not burada da düzenlenmez. Bütün yazısı silinen not sorulup silinir (DefterModeli.notSil).
FocusScope {
    id: ekran
    objectName: "notlarEkrani"

    property string kitap                 // boş: varsayılan kitap (IsaretlerModeli)
    property var okuyucuEkrani: null       // okuyucudan gelindiyse o ekran (Okumaya git ona döner)
    property var okumaEkrani: "Okuma"
    readonly property bool okumaCercevesi: okuyucuEkrani !== null   // okumadan açıldıysa onun çerçevesinde (Gezgin)
    readonly property alias model: isaretler
    readonly property alias notDuzenleyici: notDuzenleyiciOgesi
    readonly property alias defterModeli: notDefteri
    readonly property alias silPenceresi: silPenceresiOgesi
    readonly property alias disaAktarPenceresi: disaAktarPenceresiOgesi

    // Tuval ölçüleri (1440'ta panel 340.46, ana alan 1019.54, kâğıt 720).
    readonly property real yan: 28
    readonly property real aralik: 24
    // Panel: flex 1 1 340px, en çok 400; dört sekme tek satıra sığacak kadar genişler (en çok 400). 400 de yetmezse
    // sekmelerin yan boşluğu 12'den 6'ya dek daralır.
    readonly property real sekmeAraligi: 6
    readonly property real panelIc: 20 + Tema.kalin
    readonly property real sekmeMetinleri: {
        let t = 0
        // itemAt bildirim vermez; count öğeler kurulunca bağlamayı yeniler, implicitContentWidth sayılar değişince.
        for (let i = 0; i < sekmeTekrari.count; ++i) {
            const s = sekmeTekrari.itemAt(i)
            t += s ? s.implicitContentWidth : 0
        }
        return t
    }
    readonly property real tekSatirSekmeler: sekmeMetinleri + 8 * 12 + 3 * sekmeAraligi
    readonly property real solGenislik: Math.min(400, Math.max(340 + Math.max(0, width - 2 * yan - 340 - 560 - aralik) / 1000,
                                                               Math.ceil(tekSatirSekmeler + 2 * panelIc)))
    readonly property real sekmeBoslugu: Math.max(6, Math.min(12, Math.floor((solGenislik - 2 * panelIc - sekmeMetinleri
                                                                              - 3 * sekmeAraligi) / 8 * 2) / 2))
    readonly property real anaX: yan + solGenislik + aralik
    readonly property real anaGenislik: Math.max(0, width - yan - anaX)
    readonly property var secili: isaretler.seciliSatir

    focus: true

    function geri() { Gezgin.geri() }
    function okumayaGit(satir) {
        const g = isaretler.git(satir)
        if (g.kitap === undefined || g.kitap.length === 0)
            return
        const neden = KitapVekili.acilmazNedeni(g.kitap)   // eklenen kitap silinmiş ya da bu cihazda hazır değil
        if (neden.length > 0) {
            Bildirim.goster(neden, 4000)
            return
        }
        if (okuyucuEkrani) {
            const o = okuyucuEkrani
            Gezgin.geri()
            o.git(g.kitap, g.bolum, g.ham, g.uzunluk)
        } else {
            Gezgin.ac(okumaEkrani, { kitap: g.kitap, hedef: { bolum: g.bolum, ham: g.ham, uzunluk: g.uzunluk } })
        }
    }
    // Seçili satırın odak halkası yalnız klavyeyle gezinilince.
    property bool klavyeyle: false
    function sec(satir) {
        klavyeyle = false
        liste.forceActiveFocus()
        isaretler.secili = satir
    }
    function kaydir(fark) {
        if (liste.count === 0)
            return
        const yeni = Math.max(0, Math.min(liste.count - 1, isaretler.secili + fark))
        klavyeyle = true
        isaretler.secili = yeni
        liste.positionViewAtIndex(yeni, ListView.Contain)
    }
    // Tek cihazda açık (§5.5): kaydetmeyen kipte not yazılmaz ve silinmez; açıklama gösterilir (veri servisi zaten yazmaz).
    function yazabilir() {
        if (AnytypeVekili.kaydediyor)
            return true
        Bildirim.goster(AnytypeVekili.kaydetmiyorMetni(), 4000)
        return false
    }
    // Düzenleyici notun Defter'deki hâliyle açılır: Defter modeli hazır değilse hazır olunca.
    property var acilacakNot: null
    function notAc() {
        const s = isaretler.seciliSatir
        if (!s.anahtar || s.yerImi || !yazabilir())
            return
        acilacakNot = { anahtar: s.anahtar, secili: s.secili }
        acilacakNotuAc()
    }
    function acilacakNotuAc() {
        if (!acilacakNot)
            return
        if (notDefteri.kitap !== isaretler.kitap) {
            notDefteri.kitapAyarla(isaretler.kitap)   // tembel: ilk düzenlemede
            return
        }
        if (!notDefteri.notlarHazir)
            return
        const a = acilacakNot
        acilacakNot = null
        const d = notDefteri.notDurumu(a.anahtar)
        if (d.metin === undefined)
            return   // işaret o arada silindi
        notDuzenleyiciOgesi.ac(a.secili, d.metin, a.anahtar, d.saltOkunur)
    }
    function yeniNotAc() {
        if (isaretler.kitap.length > 0 && yazabilir())
            notDuzenleyiciOgesi.ac("", "", "")
    }
    function silIste() {
        // Değerler önce kopyalanır: seciliSatir (QVariantMap) JS'te yeniden okunan bir başvurudur; silince değişir.
        const s = isaretler.seciliSatir
        const anahtar = s.anahtar || ""
        const yerImi = s.yerImi === true
        const notlu = s.notlu === true
        const notMetni = s.not || ""
        const boyanmaz = s.boyanmaz === true
        if (anahtar.length === 0 || !yazabilir())
            return
        if (notlu) {
            silPenceresiOgesi.sor(anahtar, notMetni, !boyanmaz && !yerImi)
            return
        }
        isaretler.sil(anahtar)
        if (yerImi)
            Bildirim.goster("Yer imi kaldırıldı")
    }
    function disaAktarAc() {
        if (isaretler.kitap.length === 0 || isaretler.disaAktariliyor)
            return
        disaAktarPenceresiOgesi.currentFolder = isaretler.klasor()
        disaAktarPenceresiOgesi.selectedFile = isaretler.dosyaAdresi()
        disaAktarPenceresiOgesi.open()
    }
    function disaAktar(adres) { isaretler.disaAktar(adres) }

    Keys.onEscapePressed: geri()
    StackView.onActivated: liste.forceActiveFocus()
    Component.onCompleted: liste.forceActiveFocus()

    // Notların Defter'deki hâli ve yazım yolu (Görev 9): seçili kitabın Defter modeli (panel yok; ilk düzenlemede kurulur,
    // Anytype'tan çekim istemez).
    DefterModeli {
        id: notDefteri
        anytypeCek: false
        onHazirDegisti: ekran.acilacakNotuAc()
    }

    IsaretlerModeli {
        id: isaretler
        kitap: ekran.kitap
        isaretRengi: Tema.isaret
        punto: Ayarlar.punto
        onDisaAktarildi: (basarili) => Bildirim.goster(basarili ? "Dışa aktarıldı" : "Dışa aktarılamadı; yeniden dene.")
        onBildirim: (metin) => Bildirim.goster(metin)
    }

    // ---- Üst çubuk ----
    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 14
        yanBosluk: ekran.yan

        Row {
            spacing: 12
            height: 30

            IkinciDugme {
                id: geriDugmesi
                objectName: "geriDugmesi"
                anchors.verticalCenter: parent.verticalCenter
                simge: "geri"
                simgeBoyu: 16
                yukseklik: 30
                width: 30
                focusPolicy: Qt.TabFocus
                Accessible.name: "Geri"
                onClicked: ekran.geri()
            }

            // Kitap: tuvalde 14 px 700 yazı; burada açılır seçim (işaretli kitaplar). Kenarsız, üstüne gelince boya.
            Secim {
                id: kitapSecimi
                objectName: "kitapSecimi"
                anchors.verticalCenter: parent.verticalCenter
                visible: count > 0
                model: isaretler.kitaplar
                textRole: "baslik"
                valueRole: "kimlik"
                currentIndex: indexOfValue(isaretler.kitap)
                yukseklik: 30
                leftPadding: 8
                rightPadding: 8 + 12 + 6
                implicitWidth: kitapAdi.implicitWidth + leftPadding + rightPadding
                focusPolicy: Qt.TabFocus
                Accessible.name: "Kitap: " + isaretler.kitapBasligi
                onActivated: (i) => {
                    isaretler.kitap = valueAt(i)
                    liste.forceActiveFocus()
                }

                contentItem: Yazi {
                    id: kitapAdi
                    objectName: "kitapAdi"
                    text: isaretler.kitapBasligi
                    punto: 14
                    agirlik: 700
                    color: Tema.ustYazi
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                indicator: Simge {
                    x: kitapSecimi.width - width - 8
                    anchors.verticalCenter: parent.verticalCenter
                    ad: "asagi"
                    boyut: 12
                    kalinlik: 2.4
                    renk: Tema.soluk
                }
                background: Rectangle {
                    radius: Math.min(Tema.yaricap, 8)
                    color: kitapSecimi.hovered || kitapSecimi.popup.visible ? Tema.boya : "transparent"
                    border.width: kitapSecimi.visualFocus ? 2 : 0
                    border.color: Tema.vurgu
                }
                delegate: ItemDelegate {
                    id: secenek
                    required property var modelData
                    required property int index
                    width: ListView.view ? ListView.view.width : kitapSecimi.width
                    height: 40
                    highlighted: kitapSecimi.highlightedIndex === index
                    contentItem: Item {
                        Yazi {
                            anchors.left: parent.left
                            anchors.right: sayiYazisi.left
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: secenek.modelData.baslik
                            punto: 14
                            agirlik: kitapSecimi.currentIndex === secenek.index ? 700 : 400
                            elide: Text.ElideRight
                        }
                        Yazi {
                            id: sayiYazisi
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: secenek.modelData.sayi
                            punto: 13
                            color: Tema.soluk
                        }
                    }
                    background: Rectangle {
                        radius: Tema.yaricap
                        color: secenek.highlighted ? Tema.boya : "transparent"
                    }
                }
                Component.onCompleted: popup.width = Qt.binding(() => Math.max(280, kitapSecimi.width))
            }

            Yazi {
                objectName: "ekranAltBasligi"
                anchors.verticalCenter: parent.verticalCenter
                text: "Notlar ve vurgular"
                punto: 13
                color: Tema.soluk
                Accessible.role: Accessible.Heading
            }
        }
    }

    // ---- Sol: işaretler paneli (flex 1 1 340px, en çok 400; sayfanın altına dek, liste kendi içinde kayar) ----
    CamPanel {
        id: panel
        objectName: "isaretPaneli"
        readonly property real ic: ekran.panelIc
        x: ekran.yan
        y: ust.height + 28
        width: ekran.solGenislik
        height: Math.max(0, ekran.height - y - 28)
        Accessible.role: Accessible.Grouping
        Accessible.name: "İşaretlerim"

        Yazi {
            id: panelBasligi
            objectName: "panelBasligi"
            x: panel.ic
            y: panel.ic
            width: parent.width - 2 * panel.ic
            text: "Bu kitaptaki işaretlerin"
            baslik: true
            punto: 22
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
        }

        Flow {
            id: sekmeler
            x: panel.ic
            y: panelBasligi.y + panelBasligi.height + 14
            width: parent.width - 2 * panel.ic
            spacing: ekran.sekmeAraligi
            Accessible.role: Accessible.PageTabList
            Accessible.name: "Tür"

            Repeater {
                id: sekmeTekrari
                model: 4
                DugmeTemeli {
                    required property int index
                    objectName: "sekme_" + index
                    birincil: isaretler.sekme === index
                    text: index === 0 ? "Tümü · " + isaretler.tumu
                          : index === 1 ? "Vurgular · " + isaretler.vurgular
                          : index === 2 ? "Notlar · " + isaretler.notlar
                          : "Yer imleri · " + isaretler.yerImleri
                    yukseklik: 34
                    yatayBosluk: ekran.sekmeBoslugu
                    punto: 13
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.PageTab
                    Accessible.selected: birincil
                    onClicked: {
                        liste.forceActiveFocus()
                        isaretler.sekme = index
                    }
                }
            }
        }

        ListView {
            id: liste
            objectName: "isaretListesi"
            x: panel.ic
            y: sekmeler.y + sekmeler.height + 14
            width: parent.width - 2 * panel.ic
            height: Math.max(0, altDugmeler.y - 14 - y)
            clip: true
            spacing: 10
            model: isaretler
            // Önbellek tamponu yok (Kelimeler'deki gibi: Qt 6.8'de sıfırlanan modelde DelegateModel::cancel uyarısı).
            cacheBuffer: 0
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: false
            currentIndex: isaretler.secili
            highlightFollowsCurrentItem: false
            Accessible.role: Accessible.List
            Accessible.name: "İşaretler"
            Keys.onUpPressed: ekran.kaydir(-1)
            Keys.onDownPressed: ekran.kaydir(1)
            Keys.onReturnPressed: ekran.okumayaGit(isaretler.secili)
            Keys.onEnterPressed: ekran.okumayaGit(isaretler.secili)
            Keys.onDeletePressed: ekran.silIste()
            Connections {
                target: isaretler
                function onModelReset() { liste.positionViewAtBeginning() }
                function onSeciliDegisti() {
                    if (isaretler.secili >= 0)
                        liste.positionViewAtIndex(isaretler.secili, ListView.Contain)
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
                id: kart
                required property int index
                required property string anahtar
                required property string tur
                required property string yer
                required property string alinti
                required property string alintiErisim   // ekran okuyucu biçimi (hücreler ", ")
                required property string not
                required property bool notlu
                required property bool yerImi
                readonly property bool secili: index === isaretler.secili
                // Alıntı gövde yazısı; bölüm notunda ve yer iminde bölüm başlığı (arayüz yazısı).
                readonly property bool baslikAlinti: yerImi || tur === "section"

                objectName: "kart"
                width: liste.width
                height: kolon.height + 24
                Accessible.role: Accessible.ListItem
                Accessible.name: alintiErisim + (notlu ? ", not: " + not : "") + ", " + yer
                Accessible.selected: secili
                Accessible.onPressAction: ekran.okumayaGit(index)

                Rectangle {
                    anchors.fill: parent
                    radius: Tema.yaricap
                    color: Tema.yuzey2
                    border.width: kart.secili ? Tema.kalin + 1 : 0
                    border.color: Tema.vurgu
                    antialiasing: true
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Tema.yaricap
                    color: Tema.murekkep
                    opacity: kartFare.containsMouse && !kart.secili ? 0.04 : 0
                    antialiasing: true
                }
                Column {
                    id: kolon
                    x: 14
                    y: 12
                    width: parent.width - 28
                    spacing: 6

                    Row {
                        spacing: 8
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 10
                            height: 10
                            radius: 5
                            color: Tema.vurgu
                        }
                        Yazi {
                            objectName: "kartYeri"
                            text: kart.yer
                            punto: 12
                            color: Tema.soluk
                        }
                    }
                    Yazi {
                        objectName: "kartAlintisi"
                        width: parent.width
                        text: kart.alinti
                        govde: !kart.baslikAlinti
                        punto: kart.baslikAlinti ? 15 : 16
                        agirlik: kart.baslikAlinti ? 600 : 400
                        satirAraligi: 1.5
                        wrapMode: Text.Wrap
                        maximumLineCount: kart.secili ? 10 : 4
                        elide: Text.ElideRight
                    }
                    Item {
                        width: parent.width
                        height: notYazisi.height + 6 + Tema.kalin
                        visible: kart.notlu
                        Rectangle {
                            width: parent.width
                            height: Tema.kalin
                            color: Tema.cizgi
                        }
                        Yazi {
                            id: notYazisi
                            objectName: "kartNotu"
                            y: Tema.kalin + 6
                            width: parent.width
                            text: kart.not
                            punto: 14
                            satirAraligi: 1.5
                            wrapMode: Text.Wrap
                            maximumLineCount: kart.secili ? 10 : 4
                            elide: Text.ElideRight
                        }
                    }
                }
                MouseArea {
                    id: kartFare
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onPressed: ekran.sec(kart.index)
                    onDoubleClicked: ekran.okumayaGit(kart.index)
                }
                Rectangle {   // klavye odağı (liste odaktayken seçili kart)
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: Tema.yaricap + 3
                    color: "transparent"
                    border.width: 2
                    border.color: Tema.vurgu
                    visible: kart.secili && liste.activeFocus && ekran.klavyeyle
                }
            }
        }
        KenarSolmasi { hedef: liste }

        Yazi {
            objectName: "bosMetin"
            x: panel.ic
            y: liste.y + 4
            width: parent.width - 2 * panel.ic
            visible: liste.count === 0
            text: isaretler.bosMetin
            punto: 15
            color: Tema.soluk
            wrapMode: Text.Wrap
        }

        Row {
            id: altDugmeler
            x: panel.ic
            y: parent.height - panel.ic - 44
            spacing: 8
            readonly property real dugmeGenisligi: (panel.width - 2 * panel.ic - spacing) / 2
            IkinciDugme {
                objectName: "disaAktarDugmesi"
                width: altDugmeler.dugmeGenisligi
                yukseklik: 44
                punto: 14
                text: "Dışa aktar"
                // İşaret ve yer imi yoksa dışa aktarılacak bir şey yok.
                kapali: isaretler.kitap.length === 0 || isaretler.disaAktariliyor
                        || isaretler.tumu + isaretler.yerImleri === 0
                focusPolicy: Qt.TabFocus
                onClicked: ekran.disaAktarAc()
            }
            Dugme {
                objectName: "yeniNotDugmesi"
                width: altDugmeler.dugmeGenisligi
                yukseklik: 44
                punto: 14
                agirlik: 700
                text: "Yeni not"
                kapali: isaretler.kitap.length === 0
                focusPolicy: Qt.TabFocus
                onClicked: ekran.yeniNotAc()
            }
        }
    }

    // ---- Sağ: seçili işaretin bağlamı. Kâğıt (tuvaldeki gibi) panelin üst kenarından başlar ve sayfanın altına dek uzanır;
    // altında düğme sırası (44 + 16) için yer kalır. Uzun bağlam kâğıdın içinde kayar (kenarları solar); düğmeler hep
    // görünür. Yatayda ana alanın ortasında, en çok 720.
    Item {
        id: sag
        objectName: "sagAlan"
        readonly property real kagitGenislik: Math.min(720, ekran.anaGenislik)
        x: ekran.anaX + (ekran.anaGenislik - kagitGenislik) / 2
        y: panel.y
        width: kagitGenislik
        height: panel.height
        visible: isaretler.secili >= 0

        KagitPanel {
            id: kagit
            objectName: "baglamKagidi"
            readonly property real ic: 56 + Tema.kalin
            width: parent.width
            height: Math.max(160, parent.height - kagitDugmeleri.height - 16)
            Accessible.role: Accessible.Grouping
            Accessible.name: "Bağlam"

            Flickable {
                id: baglamKaydirma
                objectName: "baglamKaydirma"
                x: Tema.kalin
                y: Tema.kalin
                width: parent.width - 2 * Tema.kalin
                height: parent.height - 2 * Tema.kalin
                contentWidth: width
                contentHeight: kagitKolonu.height
                topMargin: kagit.ic - Tema.kalin
                bottomMargin: kagit.ic - Tema.kalin
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight + topMargin + bottomMargin > height
                property string seciliAnahtar
                // Başka satır seçilince başa.
                Connections {
                    target: isaretler
                    function onSeciliDegisti() {
                        if (baglamKaydirma.seciliAnahtar !== (isaretler.seciliSatir.anahtar || "")) {
                            baglamKaydirma.seciliAnahtar = isaretler.seciliSatir.anahtar || ""
                            baglamKaydirma.contentY = -baglamKaydirma.topMargin
                        }
                    }
                }
                ScrollBar.vertical: ScrollBar {
                    id: baglamCubugu
                    policy: ScrollBar.AsNeeded
                    contentItem: Rectangle {
                        implicitWidth: 6
                        radius: 3
                        color: Tema.soluk
                        opacity: baglamCubugu.pressed ? 0.6 : baglamCubugu.active ? 0.4 : 0
                        Behavior on opacity { NumberAnimation { duration: 200 } }
                    }
                }

                Column {
                    id: kagitKolonu
                    x: kagit.ic - Tema.kalin
                    width: baglamKaydirma.width - 2 * (kagit.ic - Tema.kalin)
                    spacing: Math.round(Ayarlar.punto * 1.1)
                    opacity: isaretler.baglam.hazir ? 1 : 0.35
                    Behavior on opacity { NumberAnimation { duration: 120 } }

                    Repeater {
                        model: isaretler.baglam.paragraflar || []
                        // Külliyat metni (HTML kaçışlı; işaret <span> dolgulu): zengin metin.
                        Yazi {
                            required property var modelData
                            objectName: "baglamParagrafi"
                            width: kagitKolonu.width
                            text: modelData.metin
                            textFormat: Text.RichText
                            govde: true
                            punto: Ayarlar.punto
                            satirAraligi: modelData.arapca ? 1.5 * 1.45 : Ayarlar.satir
                            agirlik: modelData.baslik ? 600 : 400
                            color: Tema.kagitYazi
                            wrapMode: Text.Wrap
                            horizontalAlignment: modelData.hiza === 2 ? Text.AlignHCenter
                                                 : modelData.hiza === 3 ? Text.AlignRight
                                                 : modelData.hiza === 1 || !Ayarlar.ikiYana ? Text.AlignLeft
                                                 : Text.AlignJustify
                        }
                    }
                }
            }
            KenarSolmasi {
                hedef: baglamKaydirma
                pay: 40
            }
        }

        Row {
            id: kagitDugmeleri
            objectName: "kagitDugmeleri"
            anchors.horizontalCenter: parent.horizontalCenter
            y: kagit.height + 16
            spacing: 8
            Dugme {
                objectName: "okumayaGitDugmesi"
                text: "Okumaya git"
                yukseklik: 44
                yatayBosluk: 18
                punto: 14
                agirlik: 700
                focusPolicy: Qt.TabFocus
                onClicked: ekran.okumayaGit(isaretler.secili)
            }
            IkinciDugme {
                objectName: "notDugmesi"
                visible: !ekran.secili.yerImi
                // Notun Defter hâli okunurken (büyük kitapta bir an) meşgul: basış kaybolmaz, bekletir.
                readonly property bool aciliyor: ekran.acilacakNot !== null
                text: aciliyor ? "Açılıyor…" : ekran.secili.notlu ? "Notu düzenle" : "Not ekle"
                kapali: aciliyor
                yukseklik: 44
                yatayBosluk: 18
                punto: 14
                focusPolicy: Qt.TabFocus
                onClicked: ekran.notAc()
            }
            IkinciDugme {
                objectName: "silDugmesi"
                text: "Sil"
                yukseklik: 44
                yatayBosluk: 18
                punto: 14
                focusPolicy: Qt.TabFocus
                Accessible.name: ekran.secili.yerImi ? "Yer imini sil" : ekran.secili.notlu ? "Notu sil" : "Vurguyu sil"
                onClicked: ekran.silIste()
            }
        }
    }

    // Seçili satır yokken (işaret yok ya da sekme boş) sağ alan boş kalmaz: ortada kısa yönlendirme (tuvalde yok).
    Column {
        id: bosYonlendirme
        objectName: "bosYonlendirme"
        visible: isaretler.secili < 0
        x: ekran.anaX + (ekran.anaGenislik - width) / 2
        y: ust.height + Math.max(28, (ekran.height - ust.height - height) / 2 - 40)
        width: Math.min(420, ekran.anaGenislik)
        spacing: 10
        Accessible.role: Accessible.StaticText
        Accessible.name: bosBaslik.text + ". " + bosAciklama.text

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 56
            height: 56
            radius: 28
            color: Tema.boya
            Simge {
                anchors.centerIn: parent
                ad: "yerimi"
                boyut: 22
                renk: Tema.vurgu
            }
        }
        Item { width: 1; height: 6 }
        Yazi {
            id: bosBaslik
            objectName: "bosBaslik"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: "İşaretlerin burada toplanır"
            baslik: true
            punto: 20
            wrapMode: Text.Wrap
        }
        Yazi {
            id: bosAciklama
            objectName: "bosAciklama"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: "Okurken bir yeri seç; vurgula, altını çiz ya da not ekle. Yer\u00A0imleri de burada listelenir."
            punto: 15
            satirAraligi: 1.5
            color: Tema.soluk
            wrapMode: Text.Wrap
        }
    }

    // Not düzenleyici: yeni not alıntısız; var olan işaretin notu Defter'in yazım yoluyla yazılır.
    NotDuzenleyici {
        id: notDuzenleyiciOgesi
        onKaydet: (metin, anahtar) => {
            if (anahtar.length > 0) {
                notDefteri.notYaz(anahtar, metin)
                notDefteri.yazimlariBosalt()
            } else {
                isaretler.yeniNot(metin)
            }
        }
        onSilinsin: (anahtar) => notDefteri.notSil(anahtar)
        onClosed: liste.forceActiveFocus()
    }

    // Notlu işaret silme onayı ("Bu not silinsin mi?", notun ilk üç satırı, Vazgeç / Sil). Defter'in yolundan gider (AA15,
    // P14): renkli vurguda yalnız not silinir, vurgu kalır ("Vurgu kalır."); metni boyamayan "Not al" kaydı ve bölüm notu
    // bütünüyle gider. Soru açıkken not başka yerde değiştiyse silinmez.
    IletiPenceresi {
        id: silPenceresiOgesi
        objectName: "silPenceresi"
        property string anahtar
        property string metin
        property bool vurguKalir: false
        function sor(a, m, kalir) {
            anahtar = a
            metin = m
            vurguKalir = kalir
            open()
        }
        baslik: "Bu not silinsin mi?"
        onClosed: liste.forceActiveFocus()

        Yazi {
            objectName: "silMetni"
            width: parent.width
            text: silPenceresiOgesi.metin
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Yazi {
            objectName: "silVurguKalir"
            visible: silPenceresiOgesi.vurguKalir
            width: parent.width
            text: "Vurgu kalır."
            punto: 14
            satirAraligi: 1.5
            color: Tema.soluk
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "silVazgec"
                text: "Vazgeç"
                punto: 14
                onClicked: silPenceresiOgesi.close()
            },
            Dugme {
                objectName: "silOnay"
                text: "Sil"
                punto: 14
                onClicked: {
                    const sonuc = notDefteri.gorulenNotuSil(silPenceresiOgesi.anahtar, silPenceresiOgesi.metin)
                    if (sonuc === DefterModeli.Kaydetmiyor)
                        Bildirim.goster(AnytypeVekili.kaydetmiyorMetni())   // soru açıkken başka cihaz devraldı
                    else if (sonuc === DefterModeli.Bulunamadi)
                        Bildirim.goster("Not bu arada değişti; silinmedi.")
                    silPenceresiOgesi.close()
                }
            }
        ]
    }

    // Dışa aktarma: dosya kaydetme penceresi (önerilen ad "<kitap>-yer-imleri-ve-notlar.txt", Belgeler).
    FileDialog {
        id: disaAktarPenceresiOgesi
        objectName: "disaAktarPenceresi"
        title: "Dışa aktar"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        nameFilters: ["Metin dosyası (*.txt)"]
        acceptLabel: "Kaydet"
        rejectLabel: "Vazgeç"
        onAccepted: {
            ekran.disaAktar(selectedFile)
            liste.forceActiveFocus()
        }
        onRejected: liste.forceActiveFocus()
    }
}
