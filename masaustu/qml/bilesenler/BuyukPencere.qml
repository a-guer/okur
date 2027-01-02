import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Büyük pencere (Android BuyukPencere; tuvalde yok, tuvalin `kagit` camı ve Lügat paneli kartlarının diliyle): TDV ya
// da Kubbealtı maddesinin tamamı. Modal, pencerenin ortasında, en çok 860 px × pencerenin %85'i; kâğıt cam. Esc ya da
// dışarı basmak kapatır (küçük pencere açıksa önce o kapanır).
//   - üstte site etiketi ("TDV" / "KUBBEALTI", 12 px 700 .05em vurgu) ve açılış sayısı rozeti, başlık 30 px baslikFont,
//     Arapça (Mushaf), sağda kapat; ince ayraç;
//   - TDV: öğeler tembel ListView'da (200 KB'lık madde yalnız görünen öğeleri kurar). Her öğe salt okunur TextEdit
//     (Text'te positionAt yok): tanım ve paragraf gövde yazısıyla (18 px, satır 1.6), bölüm başlıkları, müellif,
//     "Bibliyografya", bibliyografya, künye. Tanımda ve paragrafta kelimeye basınca positionAt → madde.kelimeBak: TDV
//     metnindeki kelime iz bırakmaz, küçük pencerede yalnız Kubbealtı anlamı (Sözlük II);
//   - Kubbealtı: etiketler (Telaffuz/Köken/Gramer), giriş, numaralı anlamlar; en altta ayraçtan sonra kökü ("Kökü: ŞEFKAT ›"),
//     bütün anlamlarıyla; başlığına basınca o madde bu pencerede açılır;
//   - yükleniyor "Aranıyor…", yok "Bulunamadı", hata "Sunucuya ulaşılamadı" + "Yeniden dene";
//   - altta: tam metin yoksa (çevrimdışı kısa tanım) "Tam metin için internet bağlantısı gerekiyor." + "Yeniden dene"
//     (Android'deki gibi); TDV sayfası varsa "Sitede aç" (dış tarayıcı).
Popup {
    id: pencere
    objectName: "buyukPencere"

    readonly property alias madde: madde
    readonly property alias soru: soru
    readonly property color ayracRengi: Qt.rgba(Tema.kagitSoluk.r, Tema.kagitSoluk.g, Tema.kagitSoluk.b, 0.25)
    readonly property real yan: 40
    // Sorunun cevabı başka maddedeyse o madde ilkinin üstünde ikinci pencerede açılır. Üçüncüsü yoktur: orada sorulan sorunun başka
    // maddedeki cevabı aynı pencerede açılır, "‹ Geri" öncekine döner. Kendi kendini yüklediğinden Loader'la ve yalnız gerekince kurulur.
    property bool ikinci: false
    property var gecmis: []   // ikinci pencerede: [{maddeId, yer, kaydirma}]
    readonly property var ustteki: ikinciYukleyici.item
    readonly property bool altta: ustteki !== null && ustteki.visible
    property bool sayar: true   // pencerenin içinden açılan madde (kök) açılış sayısına girer (Okur Sunum: hayır)

    // say: Lügat panelinden true (sayı +1), Kelimeler ekranından false.
    // hedef: gösterilecek yer (SoruDenetleyici.baskaMaddeAc'ın verdiği).
    function ac(site, maddeId, say, hedef) {
        const ayni = madde.acik && madde.site === site && madde.maddeId === maddeId
        if (!ayni || !hedef) {
            if (ikinci && madde.acik && !ayni)
                gecmis = gecmis.concat([{ maddeId: madde.maddeId, yer: soru.gosterilen(), kaydirma: tdvListesi.contentY - tdvListesi.originY }])
            kaydirma.hedef = -1
            madde.ac(site, maddeId, say)
        }
        if (hedef)
            soru.hedefAyarla(hedef)
        if (madde.acik)
            open()
    }
    function geri() {
        if (gecmis.length === 0)
            return
        const onceki = gecmis[gecmis.length - 1]
        gecmis = gecmis.slice(0, -1)
        madde.ac("tdv", onceki.maddeId, false)
        soru.hedefAyarla(onceki.yer)
        kaydirma.hedef = onceki.yer.slug === undefined ? onceki.kaydirma : -1
    }
    // Okur kendisi açmadı: sayılmaz.
    function baskaMaddeAc(yer) {
        if (ikinci) {
            ac("tdv", yer.slug, false, yer)
            return
        }
        if (!ikinciYukleyici.item)
            ikinciYukleyici.setSource("BuyukPencere.qml", { objectName: "ikinciBuyukPencere", ikinci: true, sayar: false, parent: pencere.parent })
        ikinciYukleyici.item.ac("tdv", yer.slug, false, yer)
    }

    // Metindeki bağlantı (yalnız http/https) dış tarayıcıda açılır.
    function bagAc(bag) {
        if (bag.startsWith("http://") || bag.startsWith("https://"))
            Qt.openUrlExternally(bag)
    }

    // TDV öğesine basış: bağlantıysa açılır; değilse basılan kelime Kubbealtı'nda aranır (küçük pencere). Düz işlev
    // (türsüz parametre, yerel değer türü ve erken dönüş yok): Qt 6.12.1 qmlcachegen böyle bir işleyicide çöktü.
    function metneBasildi(metin, oge, x, y) {
        let bag = metin.linkAt(x, y)
        if (bag) {
            bagAc(bag)
        } else {
            let k = metin.positionAt(x, y)
            let r = metin.positionToRectangle(k)
            if (x < r.x && k > 0)
                k = k - 1
            // Satırın dışında (paragraf sonu boşluğu) basılırsa yok sayılır.
            if (Math.abs(y - (r.y + r.height / 2)) <= r.height) {
                madde.kelimeBak(oge, k)
                if (madde.kucukPencere.acik)
                    kucuk.goster(metin.mapToItem(icerik, x, y))
            }
        }
    }

    // Maddede bir yere gider: cümlenin ilk satırı görünen alanın üst üçte birine gelir (paragraf ekrandan uzun olabilir). Yakındaki yere
    // kayarak, henüz kurulmamış uzak yere doğrudan gidilir. Okur kaydırana dek pencere daralınca da aynı yer gösterilir.
    function yereGit(oge, bas, son) {
        yer.hedef = { oge: oge, bas: bas, son: son }
        yer.deneme = 0
        yer.git(true)
    }

    function kacir(s) {
        return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }

    // Kubbealtı maddesinin altındaki kök: ayraç, basılınca kökün maddesini açan başlık, anlamları.
    component KokBolumu: Column {
        id: kokBolumu
        property var kok
        objectName: "kokBolumu"
        spacing: 14
        topPadding: 10
        Rectangle {
            width: parent.width
            height: Tema.kalin
            color: pencere.ayracRengi
        }
        AbstractButton {
            id: kokBasligi
            objectName: "kokBasligi"
            width: parent.width
            implicitHeight: kokEtiketi.height + 16
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.name: kokBolumu.kok.etiket
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            onClicked: pencere.ac("kubbealti", kokBolumu.kok.maddeId, pencere.sayar)
            background: Rectangle {
                anchors.fill: parent
                anchors.leftMargin: -10
                anchors.rightMargin: -10
                radius: 10
                color: Qt.rgba(Tema.kagitYazi.r, Tema.kagitYazi.g, Tema.kagitYazi.b, kokBasligi.down ? 0.10 : kokBasligi.hovered ? 0.05 : 0)
                border.width: kokBasligi.visualFocus ? 2 : 0
                border.color: Tema.vurgu
            }
            contentItem: Item {
                Yazi {
                    id: kokEtiketi
                    objectName: "kokEtiketi"
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, parent.width - kokOku.width - 8)
                    text: kokBolumu.kok.etiket
                    wrapMode: Text.Wrap
                    punto: 18
                    agirlik: 600
                    color: kokBasligi.hovered ? Tema.vurgu : Tema.kagitYazi
                }
                Yazi {
                    id: kokOku
                    x: kokEtiketi.width + 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: "›"
                    punto: 18
                    color: kokEtiketi.color
                }
            }
        }
        Yazi {
            objectName: "kokGirisi"
            width: parent.width
            visible: text.length > 0
            text: kokBolumu.kok.giris
            wrapMode: Text.Wrap
            govde: true
            punto: 18
            satirAraligi: 1.6
            color: Tema.kagitYazi
        }
        Repeater {
            model: kokBolumu.kok.anlamlar
            KubbealtiAnlami { width: kokBolumu.width }
        }
    }

    // Numaralı anlam.
    component KubbealtiAnlami: Row {
        id: anlam
        required property var modelData
        required property int index
        spacing: 12
        Yazi {
            id: anlamNo
            objectName: "kubbealtiNo" + anlam.index
            width: 28
            text: anlam.modelData.no
            govde: true
            punto: 18
            satirAraligi: 1.6
            agirlik: 600
            color: Tema.vurgu
        }
        Yazi {
            objectName: "kubbealtiAnlamMetni" + anlam.index
            width: anlam.width - anlamNo.width - anlam.spacing
            text: anlam.modelData.metin
            wrapMode: Text.Wrap
            govde: true
            punto: 18
            satirAraligi: 1.6
            color: Tema.kagitYazi
        }
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    readonly property int kucukluk: ikinci ? 24 : 0   // alttaki pencerenin kenarı görünür
    width: Math.min(860, (parent ? parent.width : 860) - 48) - kucukluk
    // Yükseklik içeriğe göre, en çok pencerenin %85'i (kısa Kubbealtı maddesi boş bir pencerede durmaz).
    readonly property real enCokYukseklik: Math.round((parent ? parent.height : 900) * 0.85) - kucukluk
    readonly property real govdeYuksekligi: madde.durum !== "hazir" ? 220
                                            : madde.site === "tdv" ? tdvListesi.contentHeight + tdvListesi.topMargin
                                                                     + tdvListesi.bottomMargin
                                                                   : kubbealtiIcerigi.contentHeight
    height: Math.min(enCokYukseklik, Math.ceil(ustAyrac.y + ustAyrac.height + govdeYuksekligi + alt.height))
    modal: true
    focus: true
    padding: 0
    // Dolu kutuda Esc önce onu temizler (aşağıdaki kısayol).
    closePolicy: cubuk.doluKutu ? Popup.CloseOnPressOutside : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 180; easing.type: Easing.OutCubic }
        NumberAnimation { property: "scale"; from: 0.98; to: 1; duration: 180; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 140 }
    }
    Overlay.modal: Rectangle {
        color: Tema.koyu ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(0.08, 0.13, 0.17, 0.22)
    }
    background: KagitPanel {}
    onClosed: {
        if (ustteki)
            ustteki.close()
        gecmis = []
        madde.kapat()
    }

    MaddeDenetleyici {
        id: madde
    }
    SoruDenetleyici {
        id: soru
        madde: pencere.madde
        onYereGidilecek: (oge, bas, son) => pencere.yereGit(oge, bas, son)
        onDegisti: if (soru.vurgu.oge === undefined) yer.hedef = null
        onBaskaMaddeAc: (yer) => pencere.baskaMaddeAc(yer)
    }
    // "‹ Geri": gösterilen yeri olmayan maddede bırakılan yere döner.
    QtObject {
        id: kaydirma
        property real hedef: -1
        function don() {
            if (hedef >= 0 && madde.durum === "hazir") {
                tdvListesi.forceLayout()
                tdvListesi.contentY = tdvListesi.originY + hedef
                hedef = -1
            }
        }
    }
    Connections {
        target: madde
        function onDegisti() { if (kaydirma.hedef >= 0 && madde.durum === "hazir") Qt.callLater(kaydirma.don) }
    }
    QtObject {
        id: yer
        property var hedef: null
        property int deneme: 0
        function git(kayarak) {
            if (!hedef || hedef.oge >= tdvListesi.count)
                return
            kayma.stop()
            tdvListesi.forceLayout()
            let o = tdvListesi.itemAtIndex(hedef.oge)
            const yakin = o !== null
            if (!yakin) {
                tdvListesi.positionViewAtIndex(hedef.oge, ListView.Beginning)
                tdvListesi.forceLayout()
                o = tdvListesi.itemAtIndex(hedef.oge)
            }
            if (!o) {   // temsilci bu karede kurulmadı
                if (++deneme <= 3)
                    Qt.callLater(git, false)
                return
            }
            const ust = tdvListesi.originY - tdvListesi.topMargin
            const alt = Math.max(ust, tdvListesi.originY + tdvListesi.contentHeight + tdvListesi.bottomMargin - tdvListesi.height)
            const y = Math.max(ust, Math.min(alt, o.y + o.satirY(hedef.bas) - tdvListesi.height / 3))
            if (kayarak && yakin && !Yardimci.hareketAzalt) {
                kayma.to = y
                kayma.start()
            } else {
                tdvListesi.contentY = y
            }
        }
    }
    NumberAnimation {
        id: kayma
        target: tdvListesi
        property: "contentY"
        duration: 220
        easing.type: Easing.OutCubic
    }

    contentItem: Item {
        id: icerik

        Loader {
            id: ikinciYukleyici
            objectName: "ikinciPencere"
        }

        // Kutunun tuşları (odak nerede olursa olsun). Esc önce dolu kutuyu temizler, sonra pencereyi kapatır; küçük pencere açıkken onundur.
        Shortcut {
            sequences: [StandardKey.Find]
            enabled: cubuk.tuslar
            onActivated: cubuk.odaklan()
        }
        Shortcut {
            sequence: "F3"
            enabled: cubuk.tuslar
            onActivated: soru.sonraki()
        }
        Shortcut {
            sequence: "Shift+F3"
            enabled: cubuk.tuslar
            onActivated: soru.onceki()
        }
        Shortcut {
            sequence: "Escape"
            enabled: cubuk.tuslar && cubuk.doluKutu
            onActivated: soru.temizle()
        }

        // ---- Başlık ----
        Item {
            id: ust
            x: pencere.yan
            y: 32
            width: parent.width - 2 * pencere.yan
            height: ustSutun.height
            Column {
                id: ustSutun
                width: parent.width - kapatDugmesi.width - 12
                spacing: 6
                AbstractButton {
                    id: geriDugmesi
                    objectName: "maddeGeri"
                    visible: pencere.gecmis.length > 0
                    implicitWidth: geriYazisi.implicitWidth + 24
                    implicitHeight: 32
                    leftInset: -12
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: "Önceki maddeye dön"
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                    onClicked: pencere.geri()
                    background: Rectangle {
                        radius: 10
                        color: Qt.rgba(Tema.kagitYazi.r, Tema.kagitYazi.g, Tema.kagitYazi.b, geriDugmesi.down ? 0.12 : geriDugmesi.hovered ? 0.06 : 0)
                        border.width: geriDugmesi.visualFocus ? 2 : 0
                        border.color: Tema.vurgu
                    }
                    contentItem: Item {
                        Yazi {
                            id: geriYazisi
                            anchors.verticalCenter: parent.verticalCenter
                            text: "‹ Geri"
                            punto: 14
                            agirlik: 600
                            color: Tema.vurgu
                        }
                    }
                }
                Row {
                    spacing: 8
                    height: Math.max(siteEtiketi.height, rozet.visible ? rozet.height : 0)
                    Yazi {
                        id: siteEtiketi
                        anchors.verticalCenter: parent.verticalCenter
                        text: madde.site === "kubbealti" ? "KUBBEALTI" : "TDV"
                        punto: 12
                        agirlik: 700
                        harfAraligi: 0.05
                        color: Tema.vurgu
                    }
                    Rectangle {
                        id: rozet
                        objectName: "maddeRozeti"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: madde.sayi > 0
                        // Tuval rozeti (SozlukSatiri'ndaki gibi): min-width 26 + padding 0 7 (content-box), 700.
                        width: Math.max(26, rozetYazisi.implicitWidth) + 14
                        height: 22
                        radius: 11
                        color: Tema.vurgu
                        Yazi {
                            id: rozetYazisi
                            objectName: "rozetYazisi"
                            anchors.centerIn: parent
                            text: madde.sayi
                            punto: 12
                            agirlik: 700
                            color: Tema.vurguYazi
                        }
                    }
                }
                Yazi {
                    objectName: "maddeBasligi"
                    width: parent.width
                    visible: text.length > 0
                    text: madde.baslik
                    wrapMode: Text.Wrap
                    baslik: true
                    punto: 30
                    color: Tema.kagitYazi
                }
                Text {
                    objectName: "maddeArapca"
                    textFormat: Text.PlainText   // sunucudan gelen metin (Yazi gibi)
                    width: parent.width
                    visible: text.length > 0
                    text: madde.arapca
                    // Arapça kendiliğinden sağa yaslanır; başlığın altında, onunla aynı hizada dursun.
                    horizontalAlignment: Text.AlignLeft
                    color: Tema.kagitSoluk
                    font.family: Tema.arapcaAilesi
                    font.pixelSize: 26
                }
            }
            AbstractButton {
                id: kapatDugmesi
                objectName: "buyukPencereKapat"
                anchors.right: parent.right
                anchors.top: parent.top
                width: 36
                height: 36
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                Accessible.name: "Kapat"
                onClicked: pencere.close()
                background: Rectangle {
                    radius: 18
                    color: Tema.kagitYazi
                    opacity: kapatDugmesi.down ? 0.12 : kapatDugmesi.hovered ? 0.06 : 0
                }
                contentItem: Item {
                    Simge {
                        anchors.centerIn: parent
                        ad: "kapat"
                        boyut: 18
                        renk: kapatDugmesi.hovered ? Tema.kagitYazi : Tema.kagitSoluk
                    }
                }
            }
        }
        TdvAramaCubugu {
            id: cubuk
            objectName: "tdvAramaCubugu"
            readonly property bool tuslar: pencere.opened && visible && !kucuk.visible && !pencere.altta
            readonly property bool doluKutu: visible && soru.metin.length > 0
            x: pencere.yan
            y: ust.y + ust.height + 16
            width: parent.width - 2 * pencere.yan
            visible: madde.site === "tdv" && madde.durum === "hazir" && madde.tam
            soru: pencere.soru
        }
        Rectangle {
            id: ustAyrac
            x: pencere.yan
            y: cubuk.visible ? cubuk.y + cubuk.height + 14 : ust.y + ust.height + 18
            width: parent.width - 2 * pencere.yan
            height: Tema.kalin
            color: pencere.ayracRengi
        }

        // ---- Gövde ----
        Item {
            id: govde
            x: 0
            y: ustAyrac.y + ustAyrac.height
            width: parent.width
            height: alt.y - y

            ListView {
                id: tdvListesi
                objectName: "tdvListesi"
                x: pencere.yan
                width: parent.width - 2 * pencere.yan
                height: parent.height
                clip: true
                visible: madde.site === "tdv" && madde.durum === "hazir"
                model: madde.site === "tdv" ? madde.ogeler : []
                topMargin: 8
                bottomMargin: 28
                boundsBehavior: Flickable.StopAtBounds
                reuseItems: false
                onMovementStarted: {
                    kayma.stop()
                    yer.hedef = null
                }
                onWidthChanged: if (yer.hedef) Qt.callLater(yer.git, false)
                onHeightChanged: if (yer.hedef) Qt.callLater(yer.git, true)   // kutunun altına satır gelince de üst üçte birde
                ScrollIndicator.vertical: ScrollIndicator {
                    parent: govde
                    x: tdvListesi.x + tdvListesi.width + 16
                    y: tdvListesi.y + 8
                    height: tdvListesi.height - 16
                    contentItem: Rectangle {
                        implicitWidth: 4
                        radius: 2
                        color: Tema.kagitSoluk
                        opacity: 0.35
                    }
                }
                // TDV öğesi: salt okunur TextEdit (Text'te positionAt yok). RichText; düz öğeler kaçırılır: belge düz metni
                // öğenin `duz`uyla aynı kalır (madde.kelimeBak konumu onda arar).
                delegate: Item {
                    id: oge
                    required property var modelData
                    required property int index
                    readonly property string tur: modelData.tur
                    readonly property bool tiklanir: tur === "tanim" || tur === "paragraf"
                    readonly property bool govdeYazisi: tur === "tanim" || tur === "paragraf"
                    readonly property bool baslikMi: tur === "bolumBasligi" || tur === "bibliyografyaBasligi"
                    readonly property bool soluk: tur === "muellif" || tur === "bibliyografya" || tur === "kunye"
                    readonly property bool govdeMetni: govdeYazisi || tur === "bibliyografya"
                    readonly property bool optikBoy: govdeMetni && Tema.govdeOptikBoy
                    readonly property bool eksenli: govdeMetni && Tema.govdeEksenli
                    readonly property real punto: govdeYazisi ? 18 : tur === "bolumBasligi" ? 21 : tur === "bibliyografyaBasligi" ? 16
                                                  : tur === "bibliyografya" ? 15 : tur === "muellif" ? 13 : 13
                    readonly property real satir: govdeYazisi ? 1.6 : tur === "bibliyografya" ? 1.5 : 1.35
                    readonly property real ustBosluk: index === 0 ? 12 : tur === "bolumBasligi" || tur === "bibliyografyaBasligi" ? 28
                                                      : tur === "muellif" ? 6 : tur === "kunye" ? 20 : 14
                    width: ListView.view ? ListView.view.width : 0
                    height: ustBosluk + metin.height
                    // Kutunun ya da sorunun gösterdiği yer bu öğedeyse o dilim; temsilci yeniden kurulunca da işaretlenir.
                    readonly property var vurgu: soru.vurgu.oge === index ? soru.vurgu : null
                    onVurguChanged: metin.vurgula()
                    function satirY(konum) { return metin.y + metin.positionToRectangle(konum).y }

                    TextEdit {
                        id: metin
                        objectName: "tdvMetni_" + oge.tur
                        y: oge.ustBosluk
                        width: parent.width
                        readOnly: true
                        selectByMouse: false
                        activeFocusOnPress: false
                        // Vurgu TextEdit'in seçimidir (odaksız da çizilir); yazının rengi ve satırları değişmez. Koyu kâğıtta soluk yazının
                        // (kaynakça) altında dolgu hafifler: yazı okunur kalır (≥ 4,5).
                        persistentSelection: true
                        selectionColor: oge.soluk && Tema.koyu ? Qt.alpha(Tema.isaret, 0.7 * Tema.isaret.a) : Tema.isaret
                        selectedTextColor: color
                        function vurgula() {
                            if (oge.vurgu)
                                select(oge.vurgu.bas, oge.vurgu.son)
                            else
                                deselect()
                        }
                        Component.onCompleted: vurgula()
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.RichText
                        text: "<div style=\"line-height:" + Math.round(oge.punto * oge.satir) + "px\">"
                              + (oge.tur === "paragraf" || oge.tur === "bibliyografya" ? oge.modelData.metin
                                                                                      : pencere.kacir(oge.modelData.metin))
                              + "</div>"
                        color: oge.soluk ? Tema.kagitSoluk : Tema.kagitYazi
                        font.family: oge.govdeYazisi || oge.tur === "bibliyografya" ? Tema.govdeAilesi : Tema.arayuzAilesi
                        font.pixelSize: oge.punto
                        font.italic: oge.tur === "tanim"
                        font.weight: oge.baslikMi ? Tema.baslikAgirlik : 400
                        font.letterSpacing: oge.tur === "muellif" ? 0.06 * oge.punto : 0
                        font.variableAxes: oge.optikBoy ? { "wght": 400, "opsz": oge.punto }
                                                                     : oge.eksenli ? { "wght": 400 }
                                                                     : { "wght": oge.baslikMi ? Tema.baslikAgirlik
                                                                                              : oge.tur === "muellif" ? 600 : 400 }
                        onLinkActivated: (bag) => pencere.bagAc(bag)

                        MouseArea {
                            anchors.fill: parent
                            enabled: oge.tiklanir
                            // Kelimeye basınca Kubbealtı anlamı açılır: el imleci (I imleci seçim vaat ederdi).
                            cursorShape: Qt.PointingHandCursor
                            onClicked: (m) => pencere.metneBasildi(metin, oge.index, m.x, m.y)
                        }
                    }
                }
            }

            KenarSolmasi { hedef: tdvListesi }

            Flickable {
                id: kubbealtiIcerigi
                objectName: "kubbealtiIcerigi"
                x: pencere.yan
                width: parent.width - 2 * pencere.yan
                height: parent.height
                clip: true
                visible: madde.site === "kubbealti" && madde.durum === "hazir"
                contentWidth: width
                contentHeight: kubbealtiSutunu.height + 20 + 28
                boundsBehavior: Flickable.StopAtBounds
                ScrollIndicator.vertical: ScrollIndicator {
                    parent: govde
                    x: kubbealtiIcerigi.x + kubbealtiIcerigi.width + 16
                    y: kubbealtiIcerigi.y + 8
                    height: kubbealtiIcerigi.height - 16
                    contentItem: Rectangle {
                        implicitWidth: 4
                        radius: 2
                        color: Tema.kagitSoluk
                        opacity: 0.35
                    }
                }
                Column {
                    id: kubbealtiSutunu
                    y: 20
                    width: parent.width
                    spacing: 14
                    Repeater {
                        model: madde.etiketler
                        Row {
                            required property var modelData
                            required property int index
                            spacing: 0
                            Yazi {
                                objectName: "kubbealtiEtiketi" + parent.index
                                text: parent.modelData.etiket + ": "
                                punto: 15
                                color: Tema.kagitSoluk
                            }
                            Yazi {
                                width: kubbealtiSutunu.width - x
                                text: parent.modelData.deger
                                wrapMode: Text.Wrap
                                punto: 15
                                color: Tema.kagitYazi
                            }
                        }
                    }
                    Yazi {
                        width: parent.width
                        visible: text.length > 0
                        text: madde.giris
                        wrapMode: Text.Wrap
                        govde: true
                        punto: 18
                        satirAraligi: 1.6
                        color: Tema.kagitYazi
                    }
                    Repeater {
                        model: madde.anlamlar
                        KubbealtiAnlami { width: kubbealtiSutunu.width }
                    }
                    Repeater {
                        model: madde.kokler
                        KokBolumu {
                            required property var modelData
                            width: kubbealtiSutunu.width
                            kok: modelData
                        }
                    }
                }
            }

            KenarSolmasi { hedef: kubbealtiIcerigi }

            // Yükleniyor / yok / hata
            Column {
                anchors.centerIn: parent
                spacing: 16
                visible: madde.durum !== "hazir"
                Yazi {
                    objectName: "maddeIleti"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: madde.durum === "yok" ? "Bulunamadı"
                                                : madde.durum === "hata" ? "Sunucuya ulaşılamadı" : "Aranıyor…"
                    punto: 16
                    color: madde.durum === "hata" ? Tema.kagitYazi : Tema.kagitSoluk
                }
                Dugme {
                    objectName: "yenidenDeneDugmesi"
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: madde.durum === "hata"
                    focusPolicy: Qt.TabFocus
                    text: "Yeniden dene"
                    onClicked: madde.yenidenDene()
                }
            }
        }

        // ---- Alt satır ----
        Item {
            id: alt
            readonly property bool kisa: madde.durum === "hazir" && !madde.tam
            readonly property bool site: madde.durum === "hazir" && madde.url.length > 0
            x: pencere.yan
            width: parent.width - 2 * pencere.yan
            height: kisa || site ? 72 : 24
            y: parent.height - height
            Rectangle {
                width: parent.width
                height: Tema.kalin
                visible: alt.kisa || alt.site
                color: pencere.ayracRengi
            }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 12
                visible: alt.kisa
                Yazi {
                    objectName: "kisaTanimNotu"
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Tam metin için internet bağlantısı gerekiyor."
                    punto: 14
                    color: Tema.kagitSoluk
                }
                IkinciDugme {
                    objectName: "kisaYenidenDene"
                    anchors.verticalCenter: parent.verticalCenter
                    focusPolicy: Qt.TabFocus
                    text: "Yeniden dene"
                    onClicked: madde.yenidenDene()
                }
            }
            IkinciDugme {
                objectName: "sitedeAcDugmesi"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: alt.site
                focusPolicy: Qt.TabFocus
                text: "Sitede aç"
                onClicked: Qt.openUrlExternally(madde.url)
            }
        }

        // ---- TDV metnindeki kelimenin küçük penceresi (yalnız Kubbealtı) ----
        Popup {
            id: kucuk
            objectName: "kucukPencere"
            property point nokta: Qt.point(0, 0)
            property bool sabit: false   // mana geldi ve yerleşti: kök altına eklenirken üstteki satırlar yerinden oynamaz
            function goster(n) {
                nokta = n
                sabit = false
                kucukKaydirma.contentY = 0
                konumla()
                if (!opened)
                    open()
            }
            function yerlestir() {
                if (sabit || madde.kucukPencere.durum !== "sonuc")
                    return
                kucukSutun.forceLayout()
                konumla()
                sabit = true
            }
            function konumla() {
                const g = width
                x = Math.max(16, Math.min(nokta.x - g / 2, icerik.width - g - 16))
                const altY = nokta.y + 20
                y = altY + height + 16 < icerik.height ? altY : Math.max(16, nokta.y - 20 - height)
            }
            width: Math.min(400, icerik.width - 32)
            height: Math.min(implicitHeight, icerik.height - (sabit ? y + 16 : 32))   // uzarsa içinde kayar
            padding: 20 + Tema.kalin
            focus: true
            modal: false
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
            exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
            background: CamPanel {}
            onHeightChanged: if (visible && !sabit) konumla()   // açılırken de: cevap açılış geçişi sürerken gelebilir
            onClosed: madde.kucukPencereyiKapat()
            contentItem: Flickable {
                id: kucukKaydirma
                implicitHeight: kucukSutun.implicitHeight
                contentWidth: width
                contentHeight: kucukSutun.implicitHeight
                interactive: contentHeight > height
                clip: interactive
                boundsBehavior: Flickable.StopAtBounds
                ScrollIndicator.vertical: ScrollIndicator {
                    parent: kucukKaydirma.parent
                    x: kucukKaydirma.x + kucukKaydirma.width + 6
                    y: kucukKaydirma.y
                    height: kucukKaydirma.height
                    visible: size < 1
                    contentItem: Rectangle {
                        implicitWidth: 4
                        radius: 2
                        color: Tema.soluk
                        opacity: 0.35
                    }
                }
                Column {
                    id: kucukSutun
                    width: parent.width
                    spacing: 12
                    Yazi {
                        objectName: "kucukKelime"
                        width: parent.width
                        elide: Text.ElideRight
                        text: madde.kucukPencere.kelime || ""
                        baslik: true
                        punto: 22
                    }
                    Repeater {
                        model: madde.kucukPencere.satirlar || []
                        SozlukSatiri {
                            required property var modelData
                            width: kucuk.availableWidth
                            veri: modelData
                        }
                    }
                }
            }
            Connections {
                target: madde
                function onKucukPencereDegisti() {
                    if (!madde.kucukPencere.acik && kucuk.opened)
                        kucuk.close()
                    else if (madde.kucukPencere.durum === "sonuc" && !kucuk.sabit)
                        Qt.callLater(kucuk.yerlestir)
                }
            }
        }
    }
}
