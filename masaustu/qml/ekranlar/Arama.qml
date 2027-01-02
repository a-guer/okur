import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur

// Arama (tuvaldeki EkranArama): üst çubuk (iç boşluk 24 32 18, aralık 14): vurgu kenarlı arama kutusu (content-box
// 52 + 2 × 2 = 56 px, flex 1 1 480 en çok 760 + 36 = 796) + özet ("6 kitapta 87 sonuç", 14 px soluk); süzgeçler
// (34 px, iç boşluk 0 12 + kenar, 13 px, aralık 8): okuyucudan gelince başta `Bu kitap`, `Tüm kitaplar`,
// `Yalnız Risale-i Nur`, soluk `Notlarımda`, `Şapkasız da bul` (aç/kapa). Altta (iç boşluk 24 32, aralık 24): solda
// `Kitaplara göre` cam paneli (flex 1 1 240 en çok 280, iç boşluk 16; satır 8 10, 14 px, aralık 2; seçili satır boya
// dolgulu, 700; arama sırası, Karar 9a), sağda sonuç kartları (kâğıt panel, iç boşluk 18 22, aralık 12; kitap adı 13 px 700 vurgu + yer 13 px
// kagitSoluk; parçacık gövde yazısı 18 px, satır 1.6, üstte 6; eşleşme `isaret` dolgulu).
// Tuvalden sapmalar (raporda): arama kutusunun solunda geri düğmesi (56 px; tuvalde ekrandan dönüş yok); panel ve
// sonuç listesi kendi içinde kayar (tuvalde sayfa akışı).
//
// Davranış: yazarken 200 ms sonra, Enter'da hemen aranır (AramaModeli, iş parçacığında). Panelde bir kitaba basınca
// o kitaba süzülür, yeniden basınca taban kapsama (Tüm kitaplar / Yalnız Risale-i Nur) döner. Sonuca basınca
// okuyucudan gelindiyse o okuyucuya dönülüp konuma gidilir, değilse okuyucu verilen konumda açılır (eşleşme işaretli).
// Esc geri döner.
FocusScope {
    id: ekran
    objectName: "aramaEkrani"

    property string sorgu
    property string kitap              // okuyucudan gelindiyse açık kitap: `Bu kitap` süzgeci
    property Item okuyucuEkrani: null  // okuyucudan gelindiyse o ekran (sonuçta ona dönülür)
    property var okumaEkrani: "Okuma"
    property bool notSuzgeci: true     // soluk `Notlarımda` (Okur Sunum'da not yok: gizli)
    property string taban: "tumu"      // son seçilen tumu/risale
    readonly property alias model: arama

    focus: true

    function geri() { Gezgin.geri() }
    // Parçacık zengin metni: HTML kaçışlı, Arapça koşular Herkul Mushaf 1.45 × (dipnot penceresiyle aynı yardımcı),
    // eşleşme `isaret` dolgulu.
    function parcacikHtml(once, eslesme, sonra) {
        return Yardimci.mushafliHtml(once, 18) + "<span style=\"background-color:" + cssRengi(Tema.isaret) + "\">"
               + Yardimci.mushafliHtml(eslesme, 18) + "</span>" + Yardimci.mushafliHtml(sonra, 18)
    }
    function cssRengi(c) {
        return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + "," + Math.round(c.b * 255) + ","
               + c.a.toFixed(3) + ")"
    }
    function sonucuAc(kimlik, bolum, ham, uzunluk) {
        if (okuyucuEkrani) {
            const o = okuyucuEkrani
            Gezgin.geri()
            o.git(kimlik, bolum, ham, uzunluk)
        } else {
            Gezgin.ac(okumaEkrani, { kitap: kimlik, hedef: { bolum: bolum, ham: ham, uzunluk: uzunluk } })
        }
    }
    function kapsamSec(k) {
        if (k !== "kitap")
            taban = k
        arama.kapsam = k
    }
    function kitabaSuz(kimlik) {
        if (arama.kapsam === "kitap" && arama.kitap === kimlik && kimlik !== ekran.kitap) {
            arama.kapsam = taban   // seçili satıra yeniden basınca süzgeç kalkar
            return
        }
        arama.kitap = kimlik
        arama.kapsam = "kitap"
    }

    Keys.onEscapePressed: geri()
    StackView.onActivated: alan.forceActiveFocus()
    // Başlangıç durumu bağlamayla değil bir kez verilir (kapsam/kitap sonra kullanıcıyla değişir).
    Component.onCompleted: {
        arama.kitap = ekran.kitap
        arama.kapsam = ekran.kitap.length > 0 ? "kitap" : "tumu"
        arama.sorgu = ekran.sorgu
        arama.simdiAra()
        alan.forceActiveFocus()
    }

    AramaModeli {
        id: arama
        objectName: "aramaModeli"
        onKonumaGit: (kimlik, bolum, ham, uzunluk) => ekran.sonucuAc(kimlik, bolum, ham, uzunluk)
    }

    // ---- Üst çubuk ----
    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 24
        altBosluk: 18
        yanBosluk: 32

        Column {
            width: parent.width
            spacing: 14

            Item {
                width: parent.width
                height: alan.height

                IkinciDugme {
                    id: geriDugmesi
                    objectName: "geriDugmesi"
                    simge: "geri"
                    yukseklik: alan.height
                    width: alan.height
                    focusPolicy: Qt.TabFocus
                    Accessible.name: "Geri"
                    onClicked: ekran.geri()
                }

                AramaAlani {
                    id: alan
                    objectName: "aramaKutusu"
                    x: geriDugmesi.width + 14
                    // flex: 1 1 480px; max-width: 760px (content-box: + 2 × 16 iç boşluk + 2 × 2 kenar)
                    width: Math.max(Math.min(796, parent.width - x - 14 - ozet.implicitWidth), Math.min(516, parent.width - x))
                    vurgulu: true
                    yerTutucu: "Kelime ya da cümle ara"
                    ad: "Arama"
                    metin: ekran.sorgu
                    focus: true
                    onMetinChanged: arama.sorgu = metin
                    onKabul: arama.simdiAra()
                    Keys.onDownPressed: if (sonuclar.count > 0) { sonuclar.currentIndex = 0; sonuclar.forceActiveFocus() }
                }

                Yazi {
                    id: ozet
                    objectName: "ozet"
                    x: alan.x + alan.width + 14
                    width: Math.max(0, parent.width - x)
                    anchors.verticalCenter: alan.verticalCenter
                    text: arama.mesgul && arama.ozet.length === 0 ? "Aranıyor…" : arama.ozet
                    punto: 14
                    color: Tema.soluk
                    elide: Text.ElideRight
                    Accessible.role: Accessible.StaticText
                }
            }

            Flow {
                id: suzgecler
                width: parent.width
                spacing: 8

                DugmeTemeli {
                    objectName: "suzgec_bukitap"
                    visible: ekran.kitap.length > 0
                    birincil: arama.kapsam === "kitap" && arama.kitap === ekran.kitap
                    text: "Bu kitap"
                    yukseklik: 34
                    yatayBosluk: 13
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: birincil
                    onClicked: { arama.kitap = ekran.kitap; arama.kapsam = "kitap" }
                }
                DugmeTemeli {
                    objectName: "suzgec_tumu"
                    birincil: arama.kapsam === "tumu"
                    text: "Tüm kitaplar"
                    yukseklik: 34
                    yatayBosluk: 13
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: birincil
                    onClicked: ekran.kapsamSec("tumu")
                }
                DugmeTemeli {
                    objectName: "suzgec_risale"
                    birincil: arama.kapsam === "risale"
                    text: "Yalnız Risale-i Nur"
                    yukseklik: 34
                    yatayBosluk: 13
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: birincil
                    onClicked: ekran.kapsamSec("risale")
                }
                SolukOge {
                    objectName: "solukNotlarimda"
                    visible: ekran.notSuzgeci
                    IkinciDugme { text: "Notlarımda"; yukseklik: 34; yatayBosluk: 13 }
                }
                DugmeTemeli {
                    objectName: "sapkasiz"
                    birincil: arama.sapkasiz
                    text: "Şapkasız da bul"
                    yukseklik: 34
                    yatayBosluk: 13
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.CheckBox
                    Accessible.checkable: true
                    Accessible.checked: arama.sapkasiz
                    onClicked: arama.sapkasiz = !arama.sapkasiz
                }
            }
        }
    }

    // ---- Sol: kitaplara göre (flex 1 1 240px, en çok 280; ana sütun flex 999 1 560px) ----
    readonly property real icGenislik: width - 64
    readonly property real panelGenisligi: Math.min(280, 240 + Math.max(0, icGenislik - 240 - 24 - 560) / 1000)
    readonly property real anaX: 32 + panelGenisligi + 24

    CamPanel {
        id: panel
        objectName: "kitaplarPaneli"
        x: 32
        y: ust.height + 24
        width: ekran.panelGenisligi
        // İçerik kadar (align-self: flex-start), en çok pencerenin altına 24 kalana dek; liste kendi içinde kayar.
        readonly property real ic: 16 + Tema.kalin
        height: Math.min(2 * ic + panelBasligi.height + 8 + kitapListesi.contentHeight, ekran.height - y - 24)
        visible: arama.kitaplar.length > 0
        Accessible.role: Accessible.Grouping
        Accessible.name: "Kitaplara göre"

        Column {
            id: panelIcerik
            x: 16 + Tema.kalin
            y: 16 + Tema.kalin
            width: parent.width - 2 * x
            height: parent.height - 2 * y
            spacing: 2

            Yazi {
                id: panelBasligi
                text: "KİTAPLARA GÖRE"
                punto: 12
                agirlik: 700
                harfAraligi: 0.06
                color: Tema.soluk
            }
            Item { width: 1; height: 6 }   // margin-bottom 8 (aralık 2 ile)

            ListView {
                id: kitapListesi
                objectName: "kitapListesi"
                width: parent.width
                height: Math.max(0, panel.height - 2 * panel.ic - panelBasligi.height - 8)
                interactive: contentHeight > height
                clip: true
                spacing: 2
                model: arama.kitaplar
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    id: panelKaydirma
                    policy: ScrollBar.AsNeeded
                    contentItem: Rectangle {
                        implicitWidth: 4
                        radius: 2
                        color: Tema.soluk
                        opacity: panelKaydirma.pressed ? 0.6 : panelKaydirma.active ? 0.4 : 0
                    }
                }

                delegate: Item {
                    id: satir
                    required property var modelData
                    required property int index
                    readonly property bool secili: arama.kapsam === "kitap" && arama.kitap === modelData.kimlik
                    width: kitapListesi.width
                    height: 34
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.ad + ", " + modelData.sayi + " sonuç"
                    Accessible.onPressAction: ekran.kitabaSuz(modelData.kimlik)
                    Keys.onReturnPressed: ekran.kitabaSuz(modelData.kimlik)
                    Keys.onEnterPressed: ekran.kitabaSuz(modelData.kimlik)
                    Keys.onSpacePressed: ekran.kitabaSuz(modelData.kimlik)

                    Rectangle {
                        anchors.fill: parent
                        radius: Tema.yaricap
                        antialiasing: true
                        color: satir.secili ? Tema.boya : Tema.murekkep
                        opacity: satir.secili ? 1 : satirFare.containsMouse ? 0.06 : 0
                    }
                    Yazi {
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: sayi.x - 8 - x
                        text: satir.modelData.ad
                        punto: 14
                        agirlik: satir.secili ? 700 : 400
                        elide: Text.ElideRight
                    }
                    Yazi {
                        id: sayi
                        x: parent.width - 10 - width
                        anchors.verticalCenter: parent.verticalCenter
                        text: satir.modelData.sayi
                        punto: 14
                        agirlik: satir.secili ? 700 : 400
                    }
                    MouseArea {
                        id: satirFare
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.kitabaSuz(satir.modelData.kimlik)
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        radius: Tema.yaricap
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: satir.activeFocus
                    }
                }
            }
        }
    }

    // ---- Sağ: sonuçlar. Liste panelden sağ kenara uzanır (kart gölgeleri kırpılmasın); kartlar ana sütunda. ----
    ListView {
        id: sonuclar
        objectName: "sonucListesi"
        x: panel.x + panel.width
        y: ust.height
        width: ekran.width - x
        height: ekran.height - y
        clip: true
        model: arama
        spacing: 12
        topMargin: 24
        bottomMargin: 24
        currentIndex: -1
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        Keys.onUpPressed: {
            if (currentIndex <= 0) { alan.forceActiveFocus(); currentIndex = -1 }
            else decrementCurrentIndex()
        }
        Keys.onReturnPressed: arama.ac(currentIndex)
        Keys.onEnterPressed: arama.ac(currentIndex)
        Keys.onSpacePressed: arama.ac(currentIndex)
        // Yeni sonuçlar gelince başa dönülür.
        Connections {
            target: arama
            function onModelReset() { sonuclar.positionViewAtBeginning() }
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
            id: oge
            required property int index
            required property string kitapBasligi
            required property string yer
            required property string once
            required property string eslesme
            required property string sonra
            readonly property bool secili: ListView.isCurrentItem && sonuclar.activeFocus

            width: sonuclar.width
            height: kart.height
            Accessible.role: Accessible.Link
            Accessible.name: kitapBasligi + ", " + yer + ": " + parcacik.text
            Accessible.onPressAction: arama.ac(index)

            KagitPanel {
                id: kart
                objectName: "sonucKarti"
                x: ekran.anaX - sonuclar.x
                width: ekran.width - 32 - ekran.anaX
                height: icerik.height + 2 * (18 + Tema.kalin)

                Column {
                    id: icerik
                    x: 22 + Tema.kalin
                    y: 18 + Tema.kalin
                    width: parent.width - 2 * x
                    spacing: 6

                    // Kitap adı + yer ("<bölüm> · s. 312"). Uzun bölüm başlığı (Pırlanta'da soru cümleleri) kartı taşırmasın:
                    // başlık kısaltılır, sayfa numarası hep görünür.
                    Item {
                        id: ustSatir
                        width: parent.width
                        height: kartKitap.height
                        readonly property int ayrac: oge.yer.lastIndexOf(" · s. ")
                        Yazi {
                            id: kartKitap
                            objectName: "kartKitap"
                            width: Math.min(implicitWidth, parent.width / 2)
                            text: oge.kitapBasligi
                            punto: 13
                            agirlik: 700
                            color: Tema.vurgu
                            elide: Text.ElideRight
                        }
                        Yazi {
                            id: kartYer
                            objectName: "kartYer"
                            x: kartKitap.width + 8
                            width: Math.max(0, Math.min(implicitWidth, parent.width - x - kartSayfa.implicitWidth))
                            text: ustSatir.ayrac >= 0 ? oge.yer.slice(0, ustSatir.ayrac) : oge.yer
                            punto: 13
                            color: Tema.kagitSoluk
                            elide: Text.ElideRight
                        }
                        Yazi {
                            id: kartSayfa
                            objectName: "kartSayfa"
                            x: kartYer.x + kartYer.width
                            text: ustSatir.ayrac >= 0 ? oge.yer.slice(ustSatir.ayrac) : ""
                            punto: 13
                            color: Tema.kagitSoluk
                        }
                    }

                    // <mark>: eşleşme `isaret` dolgulu. Zengin metin yayılımının arka planı yazının içerik alanını
                    // (yükselim + iniş) boyar, tuvaldeki <mark> gibi; satır yüksekliği (lineHeight) zengin metinde de
                    // geçerli (denendi). Metin HTML kaçışlıdır; Arapça koşular Mushaf.
                    Yazi {
                        id: parcacik
                        objectName: "parcacik"
                        width: parent.width
                        text: ekran.parcacikHtml(oge.once, oge.eslesme, oge.sonra)
                        textFormat: Text.RichText
                        govde: true
                        punto: 18
                        satirAraligi: 1.6
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        color: Tema.kagitYazi
                    }
                }

                Rectangle {   // üstüne gelme / klavye seçimi
                    anchors.fill: parent
                    radius: Tema.yaricap
                    antialiasing: true
                    color: Tema.kagitYazi
                    opacity: kartFare.containsMouse ? 0.04 : 0
                }
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: Tema.yaricap + 3
                    color: "transparent"
                    border.width: 2
                    border.color: Tema.vurgu
                    visible: oge.secili
                }
                MouseArea {
                    id: kartFare
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: arama.ac(oge.index)
                }
            }
        }
    }
}
