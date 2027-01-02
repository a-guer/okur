import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Son düzenleme panelinde bir parça (MD9, tasarım eki §9.2): okuyucunun eklenen kitap dizgisiyle aynı ölçülerde
// (Dizgici: gövde P = Ayarlar.punto, satır P × Ayarlar.satir; başlık 1.2/1.1/1.0 P 700; liste girintisi derinlik ×
// 1.6 em, işaret girintinin 0.4 em solunda; alıntı 1.2 em, 0.4 em'de 2 px çizgi; altyazı 0.85 P soluk, ortada;
// eğik ve Arapça vurgulu, bağlantı vurgu + alt çizgi; resim büyütülmez), renkler okuma temasının paletinden (altyazı
// "soluk", okuyucunun altyazısıyla aynı: Görev 7 M12, Ruling B34).
// Metin düz metindir (TextEdit PlainText, Ruling B6): biçim BicimUygulayici'yle aralık aralık verilir; bağlantı
// tıklanmaz, resim yalnız akışın indirdiği yerel dosyadan (file:) yüklenir. Çözülemeyen resim vekile bildirilir (B28).
// Klavye: ↑/↓ önceki/sonraki parça, Enter ya da F2 düzenle, Delete/Backspace çıkar (odak şeridin Geri al'ına
// geçer); düzenleyicide Ctrl+Enter Tamam, Esc yalnız bu taslağı kapatır (yazılmışsa sorar). Tab sırası paneldedir.
// `panel` verilmezse (tek başına sınama) yalnız görünüm çalışır.
Item {
    id: oge

    required property int index
    required property string kimlik
    required property string tur
    required property string md
    required property string durum
    required property string erisilebilirAd
    required property var satirlar
    // Ruling B33: Ekle'nin yeniden çizimi parçayı değiştirdi; solda vurgu çizgisi, "Güncellendi, bir bak" etiketi ve
    // kısa süre parlayıp sönen zemin. Ekran okuyucu adının başına etiket gelir.
    required property bool guncellendi
    property QtObject panel: null   // BaglantiPaneli (Popup)

    readonly property var m: KitapVekili.metinler
    readonly property var r: Tema.okuyucu
    readonly property real punto: Ayarlar.punto
    readonly property real satirYuk: Ayarlar.punto * Ayarlar.satir
    readonly property int govdeAgirlik: Tema.govdeEksenli || Tema.govdeOptikBoy ? 400 : 300   // Souven: 300
    readonly property bool cikarildi: durum === "cikarildi"
    readonly property bool duzenleniyor: panel !== null && panel.taslaklar[kimlik] !== undefined
    readonly property bool duzDurum: durum === "guncelleniyor" || durum === "guncellenemedi"
    // Ekle sürerken (panel "ekleniyor") parça düzenlenmez ve çıkarılmaz (B39; Android `etkin = !ekleniyor`).
    readonly property bool duzenlenebilir: !cikarildi && durum !== "guncelleniyor" && panel !== null
                                           && panel.durum === "hazir"
    readonly property bool icindeOdak: activeFocus || geriAlDugmesi.activeFocus || duzenleyici.icindeOdak
    readonly property bool dugmelerGorunur: duzenlenebilir && !duzenleniyor && (fareUstunde.hovered || activeFocus)
    // Çıkarma/geri koyma anında yükseklik 150 ms'de değişir (yerleşim zıplamaz); başka zaman (açılış, düzenleyici,
    // güncelleme, pencere boyu) anında: canlandırılan boy, listenin konumlamasını ve fare isabetini geride bırakır.
    property bool daralmaAcik: false
    property string oncekiDurum: ""
    Component.onCompleted: oncekiDurum = durum

    width: ListView.view ? ListView.view.width : implicitWidth
    implicitWidth: 600
    implicitHeight: cikarildi ? serit.height + 2 * 6 : icerik.implicitHeight + 2 * dikeyBosluk
    height: implicitHeight
    clip: daralmaAcik
    readonly property real dikeyBosluk: 6

    Behavior on height {
        enabled: oge.daralmaAcik
        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
    }
    Timer { id: daralmaSayaci; interval: 200; onTriggered: oge.daralmaAcik = false }

    // İlk satırı başlık olan parça ekran okuyucunun başlık gezinmesinde de görünür (ad yine "Başlık, düzey n: …").
    readonly property string ilkTur: satirlar && satirlar.length > 0 ? satirlar[0].tur : tur
    Accessible.role: !cikarildi && ilkTur === "baslik" ? Accessible.Heading : Accessible.ListItem
    Accessible.name: cikarildi ? m.CIKARILDI + ": " + erisilebilirAd
                               : guncellendiGorunur ? m.PARCA_GUNCELLENDI + ": " + erisilebilirAd : erisilebilirAd
    readonly property bool guncellendiGorunur: guncellendi && durum === "normal"
    Accessible.focusable: true

    function odakla(sondan) {
        if (cikarildi)
            geriAlDugmesi.forceActiveFocus(Qt.TabFocusReason)
        else if (duzenleniyor)
            (sondan ? duzenleyici.sonDurak : duzenleyici.kutu).forceActiveFocus(Qt.TabFocusReason)
        else
            oge.forceActiveFocus(Qt.TabFocusReason)
    }
    function duzenlemeyiAc() {
        if (!duzenlenebilir || duzenleniyor)
            return
        panel.taslakAc(kimlik, md)
        Qt.callLater(() => {
            oge.yerlesimiTazele()
            oge.gorunumIstendi = true
            gorunumSayaci.restart()
            oge.gorunumeGetir()
            duzenleyici.kutu.forceActiveFocus(Qt.TabFocusReason)
        })
    }
    // Düzenleyici parçayı uzatır: Tamam'a kadar görünüme getirilir (görünümün altındaki parçada kesilmesin). Boy bir
    // sonraki karede de değişebilir: kısa süre boy değiştikçe yeniden konumlanır.
    property bool gorunumIstendi: false
    Timer { id: gorunumSayaci; interval: 400; onTriggered: oge.gorunumIstendi = false }
    onHeightChanged: if (gorunumIstendi) Qt.callLater(gorunumeGetir)
    function gorunumeGetir() {
        const liste = oge.ListView.view
        if (!liste || !duzenleniyor)
            return
        liste.forceLayout()
        liste.positionViewAtIndex(oge.index, ListView.Contain)
    }

    onDuzenleniyorChanged: {
        daralmaAcik = false
        if (duzenleniyor)
            duzenleyici.kutu.text = panel.taslaklar[kimlik]
        Qt.callLater(yerlesimiTazele)
    }
    // Sütunlar yerleşimi bir sonraki kareye bırakır; görünürlük bağlamaları güncellendikten sonra (callLater) hemen
    // yerleştirilir ki listenin konumlaması ve fare isabeti yeni boya dayansın.
    function yerlesimiTazele() {
        duzenleyici.forceLayout()
        satirSutunu.forceLayout()
        icerik.forceLayout()
    }
    onDurumChanged: {
        if (oncekiDurum !== "" && (durum === "cikarildi") !== (oncekiDurum === "cikarildi")) {
            daralmaAcik = true
            daralmaSayaci.restart()
        }
        oncekiDurum = durum
        if (!panel)
            return
        // Bağlamalar (cikarildi) bu işleyiciden sonra güncellenebilir: durum doğrudan okunur.
        // (Geri gelen parçayı panel odaklar ve duyurur: temsilcisi görünüm dışında olabilir.)
        if (durum === "cikarildi" && panel.odakSeride === kimlik) {
            panel.odakSeride = ""
            Qt.callLater(() => geriAlDugmesi.forceActiveFocus(Qt.TabFocusReason))
        }
    }

    // Düzenleyicinin ilk/son satırında işlenmeyen ↑/↓ buraya düşer: yazarken odak komşu parçaya kaçmaz.
    Keys.onUpPressed: (e) => {
        if (panel && !duzenleyici.icindeOdak)
            panel.parcaOdakla(index - 1, false)
        e.accepted = panel !== null
    }
    Keys.onDownPressed: (e) => {
        if (panel && !duzenleyici.icindeOdak)
            panel.parcaOdakla(index + 1, false)
        e.accepted = panel !== null
    }
    Keys.onTabPressed: (e) => { if (panel) panel.ileri(oge); e.accepted = panel !== null }
    Keys.onBacktabPressed: (e) => { if (panel) panel.geri(oge); e.accepted = panel !== null }
    Keys.onPressed: (e) => {
        if (!panel || !oge.activeFocus)
            return
        if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && !(e.modifiers & Qt.ControlModifier)
                || e.key === Qt.Key_F2) {
            oge.duzenlemeyiAc()
            e.accepted = true
        } else if ((e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) && oge.duzenlenebilir) {
            panel.cikar(index)
            e.accepted = true
        }
    }

    // Üstüne gelme: düğmeler kenar boşluğundaysa o şerit de sayılır (fare düğmeye giderken düğmeler kaybolmaz).
    Item {
        anchors.fill: parent
        anchors.rightMargin: oge.kenardaDugme ? -(dugmeler.width + 8) : 0
        HoverHandler { id: fareUstunde }
    }
    TapHandler {
        enabled: oge.panel !== null && !oge.cikarildi && !oge.duzenleniyor
        onTapped: oge.forceActiveFocus(Qt.MouseFocusReason)
        onDoubleTapped: oge.duzenlemeyiAc()
    }

    // B33 vurgusu: zemin belirip söner (1.2 sn durur, 1.4 sn'de söner); soldaki çizgi etiketle birlikte kalır.
    Rectangle {
        id: guncellendiZemini
        objectName: "guncellendiZemini"
        anchors.fill: parent
        anchors.leftMargin: -10
        anchors.rightMargin: -10
        radius: 4
        color: oge.r.vurgu
        opacity: 0
        SequentialAnimation {
            id: guncellendiParlamasi
            PropertyAction { target: guncellendiZemini; property: "opacity"; value: 0.12 }
            PauseAnimation { duration: 1200 }
            NumberAnimation { target: guncellendiZemini; property: "opacity"; to: 0; duration: 1400; easing.type: Easing.OutCubic }
        }
    }
    onGuncellendiGorunurChanged: {
        guncellendiParlamasi.stop()
        guncellendiZemini.opacity = 0
        if (guncellendiGorunur)
            guncellendiParlamasi.start()
    }
    Rectangle {
        objectName: "guncellendiCizgisi"
        visible: oge.guncellendiGorunur
        x: -7
        y: oge.dikeyBosluk
        width: 3
        height: Math.max(0, parent.height - 2 * oge.dikeyBosluk)
        radius: 1.5
        color: oge.r.vurgu
    }

    // Üstüne gelme / odak zemini ve klavye odağı halkası (kâğıt üstünde ≥ 3:1).
    Rectangle {
        objectName: "ustuneGelmeZemini"
        anchors.fill: parent
        anchors.leftMargin: -10
        anchors.rightMargin: -10
        radius: 4
        color: oge.r.yumusakVurgu
        opacity: !oge.cikarildi && (fareUstunde.hovered || oge.activeFocus || oge.duzenleniyor) ? 0.55 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
    }
    Rectangle {
        objectName: "odakHalkasi"
        anchors.fill: parent
        anchors.leftMargin: -10
        anchors.rightMargin: -10
        radius: 4
        color: "transparent"
        border.width: 2
        border.color: oge.r.vurgu
        visible: oge.activeFocus
        antialiasing: true
    }

    // ---- çıkarılmış: ince şerit ----
    Rectangle {
        id: serit
        objectName: "cikarildiSeridi"
        visible: oge.cikarildi
        y: oge.dikeyBosluk
        width: parent.width
        height: 40
        radius: 4
        color: oge.r.ic
        border.width: 1
        border.color: oge.r.cizgi
        antialiasing: true
        Row {
            anchors.left: parent.left
            anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            Yazi {
                objectName: "cikarildiYazisi"
                anchors.verticalCenter: parent.verticalCenter
                text: oge.m.CIKARILDI
                punto: 14
                color: oge.r.soluk
                Accessible.ignored: true
            }
            Yazi {
                anchors.verticalCenter: parent.verticalCenter
                text: "·"
                punto: 14
                color: oge.r.soluk
                Accessible.ignored: true
            }
            Button {
                id: geriAlDugmesi
                objectName: "geriAlDugmesi"
                anchors.verticalCenter: parent.verticalCenter
                text: oge.m.GERI_AL
                focusPolicy: Qt.StrongFocus
                enabled: oge.panel !== null && BaglantiVekili.durum === "hazir"
                padding: 6
                hoverEnabled: true
                Accessible.name: text
                Accessible.description: oge.erisilebilirAd
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                onClicked: oge.panel.geriKoy(oge.index)
                contentItem: Yazi {
                    text: geriAlDugmesi.text
                    punto: 14
                    agirlik: 600
                    color: oge.r.vurgu
                    font.underline: geriAlDugmesi.hovered
                }
                background: Rectangle {
                    radius: 4
                    color: "transparent"
                    border.width: 2
                    border.color: oge.r.vurgu
                    visible: geriAlDugmesi.visualFocus
                    antialiasing: true
                }
            }
        }
    }

    // ---- içerik ----
    Column {
        id: icerik
        visible: !oge.cikarildi
        y: oge.dikeyBosluk
        width: parent.width
        spacing: 8
        opacity: oge.durum === "guncelleniyor" ? 0.6 : 1

        Row {
            visible: oge.guncellendiGorunur
            spacing: 6
            Simge {
                anchors.verticalCenter: parent.verticalCenter
                ad: "esitle"
                boyut: 14
                renk: oge.r.vurgu
            }
            Yazi {
                id: guncellendiEtiketi
                objectName: "guncellendiEtiketi"
                anchors.verticalCenter: parent.verticalCenter
                text: oge.m.PARCA_GUNCELLENDI
                punto: 13
                agirlik: 600
                color: oge.r.gucluVurgu   // vurgu sepyada 4.48:1; güçlü vurgu her temada ≥ 4.5
                Accessible.ignored: true
            }
        }

        // Önizleme (ya da güncellenirken/güncellenemeyince yazılan Markdown, düz metin).
        Column {
            id: satirSutunu
            width: parent.width
            spacing: 12
            visible: !oge.duzenleniyor
            Repeater {
                model: oge.duzDurum ? [{ tur: "paragraf", metin: oge.md, araliklar: [], duzey: 0, girinti: 0,
                                         hiza: "left", isaret: "", alinti: false }]
                                    : oge.satirlar
                delegate: Loader {
                    id: satirYukleyici
                    required property var modelData
                    required property int index
                    width: satirSutunu.width
                    sourceComponent: modelData.tur === "resim" ? resimSatiri
                                   : modelData.tur === "tablo" ? tabloSatiri : metinSatiri
                }
            }
        }

        Yazi {
            objectName: "guncelleniyorSatiri"
            visible: oge.durum === "guncelleniyor"
            text: oge.m.GUNCELLENIYOR
            punto: 13
            agirlik: 600
            color: oge.r.soluk
        }

        // Düzenleyici (yalnız açık taslakta yüklenir).
        Duzenleyici {
            id: duzenleyici
            parca: oge
            width: parent.width
            visible: oge.duzenleniyor
        }
    }

    // Düzenle / Çıkar: üstüne gelince ya da odakta (sekme durağı değil; klavyede Enter/F2 ve Delete). Kâğıdın sağ
    // kenar boşluğu yetiyorsa orada alt alta durur (iki yana yaslı ilk satırın sözcüklerini örtmez); dar kâğıtta
    // parçanın sağ üstünde.
    readonly property bool kenardaDugme: ListView.view ? ListView.view.rightMargin >= 32 + 10 : false
    Grid {
        id: dugmeler
        objectName: "parcaDugmeleri"
        columns: oge.kenardaDugme ? 1 : 2
        x: oge.kenardaDugme ? oge.width + 8 : oge.width - width + 4
        y: 2
        spacing: 4
        visible: oge.dugmelerGorunur
        SimgeDugmesi {
            objectName: "duzenleDugmesi"
            parca: oge
            simge: "kalem"
            ad: oge.m.PARCAYI_DUZENLE
            onClicked: oge.duzenlemeyiAc()
        }
        SimgeDugmesi {
            objectName: "cikarDugmesi"
            parca: oge
            simge: "kapat"
            ad: oge.m.PARCAYI_CIKAR
            onClicked: oge.panel.cikar(oge.index)
        }
    }

    // ================= bileşenler =================

    component SimgeDugmesi: Button {
        id: sd
        property Item parca   // satır içi bileşen dış kimliklere erişemez: parça verilir
        property string simge
        property string ad
        width: 32
        height: 32
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        Accessible.name: ad
        // İpucu uygulama temasıyla (Basic'in beyaz kutusu koyu temada sırıtır).
        ToolTip {
            visible: sd.hovered
            delay: 600
            text: sd.ad
            padding: 6
            leftPadding: 10
            rightPadding: 10
            contentItem: Text {
                text: sd.ad
                textFormat: Text.PlainText
                color: Tema.murekkep
                font.family: Tema.arayuzAilesi
                font.pixelSize: 13
            }
            background: Rectangle {
                color: Tema.yuzey2
                border.color: Tema.cizgi
                border.width: 1
                radius: 6
            }
        }
        contentItem: Item {
            Simge {
                anchors.centerIn: parent
                ad: sd.simge
                boyut: 16
                renk: sd.hovered ? parca.r.murekkep : parca.r.soluk
            }
        }
        background: Rectangle {
            radius: 6
            color: sd.down ? parca.r.ic : parca.r.yuzey
            border.width: 1
            border.color: parca.r.cizgi
            antialiasing: true
        }
    }

    // Düz metin + biçim aralıkları. `uyguluyor`: biçim vermek textChanged yayar (döngü olmasın).
    component BicimliMetin: TextEdit {
        id: bm
        property Item parca
        property var araliklar: []
        property real satirYuksekligi: 0
        property color egikRengi: parca.r.vurgulu
        property bool uyguluyor: false
        property real boy: parca.punto
        property int agirlik: parca.govdeAgirlik
        readonly property real arapcaPunto: Math.round(1.3 * boy)
        // İlk satırın üst kenarı (sabit satır yüksekliğinde boşluk satırın üstüne düşer); liste işareti buna hizalanır.
        property real ilkSatirY: 0
        function ilkSatiriOlc() { ilkSatirY = length > 0 ? positionToRectangle(0).y : 0 }
        onImplicitHeightChanged: ilkSatiriOlc()
        onWidthChanged: ilkSatiriOlc()
        function bicimle() {
            if (uyguluyor)
                return
            uyguluyor = true
            BicimUygulayici.uygula(textDocument, araliklar || [], {
                egik: egikRengi, baglanti: parca.r.vurgu, arapca: parca.r.vurgulu, arapcaAilesi: Tema.arapcaAilesi,
                arapcaPunto: arapcaPunto, satirYuksekligi: satirYuksekligi
            })
            uyguluyor = false
            ilkSatiriOlc()
        }
        readOnly: true
        textFormat: TextEdit.PlainText
        selectByMouse: false
        selectByKeyboard: false
        activeFocusOnPress: false
        activeFocusOnTab: false
        wrapMode: TextEdit.Wrap
        color: parca.r.govde
        font.family: Tema.govdeAilesi
        font.pixelSize: boy
        font.weight: agirlik
        font.variableAxes: Tema.govdeOptikBoy ? { "wght": agirlik, "opsz": Math.max(7, Math.min(72, boy)) }
                         : Tema.govdeEksenli ? { "wght": agirlik } : {}
        Accessible.ignored: true   // parçanın adı okunur
        onTextChanged: bicimle()
        onAraliklarChanged: bicimle()
        onSatirYuksekligiChanged: bicimle()
        onEgikRengiChanged: bicimle()
        onFontChanged: bicimle()
        Component.onCompleted: bicimle()
        Connections {
            target: Tema
            function onOkumaTemasiDegisti() { bm.bicimle() }
        }
    }

    Component {
        id: metinSatiri
        Item {
            id: ms
            readonly property var s: parent ? parent.modelData : ({})
            readonly property int sira: parent ? parent.index : 0
            readonly property bool baslik: s.tur === "baslik"
            readonly property bool altyazi: s.tur === "altyazi"
            readonly property real em: oge.punto
            readonly property real boy: baslik ? (s.duzey <= 1 ? 1.2 : s.duzey === 2 ? 1.1 : 1.0) * oge.punto
                                      : altyazi ? 0.85 * oge.punto : oge.punto
            readonly property real alintiGirintisi: s.alinti || s.tur === "alinti" ? 1.2 * em : 0
            readonly property real listeGirintisi: s.tur === "liste" ? Math.max(1, s.girinti) * 1.6 * em : 0
            readonly property real sol: alintiGirintisi + listeGirintisi
            implicitHeight: metin.implicitHeight + (baslik ? 12 : 0)

            Rectangle {   // alıntı çizgisi
                visible: ms.alintiGirintisi > 0
                x: 0.4 * ms.em
                width: 2
                height: parent.height
                color: oge.r.cizgi
            }
            // İşaret ilk satırın taban çizgisinde (okuyucu gibi): sabit satır yüksekliğinde boşluk satırın üstünde
            // kalır, bu yüzden ilk satırın yeri belgeden okunur (aynı yazı tipi → aynı taban).
            Text {
                objectName: "satirIsareti_" + ms.sira
                visible: ms.s.tur === "liste"
                textFormat: Text.PlainText
                text: ms.s.isaret || ""
                anchors.right: metin.left
                anchors.rightMargin: 0.4 * ms.em
                y: metin.y + metin.ilkSatirY
                color: oge.r.govde
                font: metin.font
                Accessible.ignored: true
            }
            BicimliMetin {
                id: metin
                parca: oge
                objectName: "satirMetni_" + ms.sira
                x: ms.sol
                y: ms.baslik ? 6 : 0
                width: parent.width - ms.sol
                text: ms.s.metin || ""
                araliklar: ms.s.araliklar || []
                boy: ms.boy
                agirlik: ms.baslik ? 700 : oge.govdeAgirlik
                // Altyazı "soluk": okuyucu altyazısıyla aynı rol (Ruling B34, Tema::sayfaRenkleri().altyazi).
                color: ms.baslik ? oge.r.murekkep : ms.altyazi ? oge.r.soluk : oge.r.govde
                satirYuksekligi: ms.baslik ? Math.max(28, 1.25 * ms.boy) : ms.boy * Ayarlar.satir
                horizontalAlignment: ms.s.hiza === "center" || ms.altyazi || (ms.baslik && ms.s.hiza === "justify")
                                     ? TextEdit.AlignHCenter
                                     : ms.s.hiza === "right" ? TextEdit.AlignRight
                                     : ms.s.hiza === "left" ? TextEdit.AlignLeft
                                     : Ayarlar.ikiYana ? TextEdit.AlignJustify : TextEdit.AlignLeft
            }
        }
    }

    Component {
        id: resimSatiri
        Item {
            id: rs
            readonly property var s: parent ? parent.modelData : ({})
            readonly property bool alinamadi: s.resimDurumu === "alinamadi"
            readonly property bool hazir: s.resimDurumu === "hazir" && gorsel.status === Image.Ready
            readonly property real enGenis: width
            readonly property real enYuksek: oge.ListView.view ? Math.max(120, oge.ListView.view.height * 0.8) : 480
            implicitHeight: alinamadi ? rozetSutunu.implicitHeight : hazir ? gorsel.height : iskelet.height

            Image {
                id: gorsel
                objectName: "resimGorseli"
                readonly property real oran: implicitHeight > 0 ? implicitWidth / implicitHeight : 1
                readonly property real olcek: Math.min(1, rs.enGenis / Math.max(1, implicitWidth),
                                                       rs.enYuksek / Math.max(1, implicitHeight))
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.round(implicitWidth * olcek)   // okuyucudaki gibi büyütülmez
                height: Math.round(implicitHeight * olcek)
                visible: rs.hazir
                asynchronous: true
                cache: false
                smooth: true
                mipmap: true
                sourceSize.width: 2048
                // Yalnız akışın indirdiği yerel dosya; başka her adres boş (dış resim yüklenmez, Ruling B6).
                source: String(rs.s.resimAdresi || "").startsWith("file:") ? rs.s.resimAdresi : ""
                Accessible.ignored: true
                onStatusChanged: {
                    if (status === Image.Error && rs.s.resim)
                        BaglantiVekili.resimAlinamadi(rs.s.resim)   // akış "hazır" saydı, çözülemedi (B28)
                }
            }
            Rectangle {   // iskelet: resim gelene dek
                id: iskelet
                objectName: "resimIskeleti"
                anchors.horizontalCenter: parent.horizontalCenter
                visible: !rs.hazir && !rs.alinamadi
                width: Math.min(rs.enGenis, 360)
                height: Math.round(width * 0.56)
                radius: 4
                color: oge.r.ic
                border.width: 1
                border.color: oge.r.cizgi
                antialiasing: true
                Simge {
                    anchors.centerIn: parent
                    ad: "kumSaati"
                    boyut: 22
                    renk: oge.r.cokSoluk
                }
            }
            Column {
                id: rozetSutunu
                visible: rs.alinamadi
                width: parent.width
                spacing: 8
                Rectangle {
                    objectName: "resimRozeti"
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: rozetYazisi.implicitWidth + 2 * 12
                    height: 28
                    radius: 14
                    color: oge.r.ic
                    border.width: 1
                    border.color: oge.r.cizgi
                    antialiasing: true
                    Yazi {
                        id: rozetYazisi
                        objectName: "resimRozetiYazisi"
                        anchors.centerIn: parent
                        text: oge.m.RESIM_ALINAMADI
                        punto: 13
                        agirlik: 600
                        color: oge.r.soluk
                    }
                }
                Text {
                    objectName: "resimAltMetni"
                    width: parent.width
                    visible: text.length > 0
                    textFormat: Text.PlainText
                    text: rs.s.alt || ""
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    color: oge.r.soluk
                    font.family: Tema.govdeAilesi
                    font.pixelSize: Math.round(0.85 * oge.punto)
                    font.italic: true
                    Accessible.ignored: true
                }
            }
        }
    }

    Component {
        id: tabloSatiri
        Item {
            id: ts
            readonly property var s: parent ? parent.modelData : ({})
            readonly property int sutun: Math.max(1, s.sutunlar || 1)
            readonly property real hucreGenisligi: width / sutun
            implicitHeight: tabloSutunu.implicitHeight
            Column {
                id: tabloSutunu
                width: parent.width
                Repeater {
                    model: ts.s.tablo || []
                    delegate: Item {
                        id: sira
                        required property var modelData
                        required property int index
                        width: tabloSutunu.width
                        height: Math.max(hucreSirasi.childrenRect.height, 1)
                        Rectangle {   // satır çizgisi
                            width: parent.width
                            height: 1
                            anchors.bottom: parent.bottom
                            color: oge.r.cizgi
                        }
                        Item {
                            id: hucreSirasi
                            width: parent.width
                            height: childrenRect.height
                            Repeater {
                                model: sira.modelData
                                delegate: BicimliMetin {
                                    parca: oge
                                    required property var modelData
                                    required property int index
                                    objectName: "hucre_" + sira.index + "_" + index
                                    x: modelData.sutun * ts.hucreGenisligi
                                    width: Math.max(1, (modelData.kapsam || 1) * ts.hucreGenisligi)
                                    leftPadding: 8
                                    rightPadding: 8
                                    topPadding: 6
                                    bottomPadding: 6
                                    text: modelData.metin || ""
                                    araliklar: modelData.araliklar || []
                                    boy: Math.round(0.9 * oge.punto)
                                    agirlik: modelData.baslik ? 700 : oge.govdeAgirlik
                                    color: modelData.baslik ? oge.r.murekkep : oge.r.govde
                                    satirYuksekligi: Math.round(0.9 * oge.punto * 1.45)
                                    horizontalAlignment: modelData.hiza === "center" ? TextEdit.AlignHCenter
                                                       : modelData.hiza === "right" ? TextEdit.AlignRight
                                                       : TextEdit.AlignLeft
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Markdown düzenleyicisi: görünen etiket "Düzenle: <tür>", düz metin; Tamam / Vazgeç.
    component Duzenleyici: Column {
        id: dz
        property Item parca
        readonly property alias kutu: kutuOgesi
        readonly property alias tamamDugmesi: dzTamam
        // Geri gezinmenin (Shift+Tab) indiği son durak: Tamam; Ekle sürerken Tamam devre dışıdır, odak alamaz ve
        // kaybolurdu: o zaman Vazgeç (tur 2, madde 1).
        readonly property Item sonDurak: dzTamam.enabled ? dzTamam : dzVazgec
        readonly property bool icindeOdak: kutuOgesi.activeFocus || dzTamam.activeFocus || dzVazgec.activeFocus
        readonly property string etiket: PanelKurallari.duzenlemeEtiketi(parca.satirlar, parca.tur)
        // Küçük düzeltme 5: Ekle sürerken vekil düzeltmeyi almaz: Tamam devre dışı (soluk), kutu salt okunur, nedeni
        // görünür ve okunur; yazılan durur. "Hazır"a dönülünce kendiliğinden açılır.
        readonly property bool kilitli: parca.panel.durum !== "hazir"
        spacing: 8

        function tamam() {
            // B39: Ekle sürerken vekil düzeltmeyi almaz; taslak açık kalır, yazılan kaybolmaz (Ctrl+Enter yolu da).
            if (dz.kilitli)
                return
            const karar = PanelKurallari.tamamKarari(kutuOgesi.text, parca.md)
            const i = parca.index
            parca.panel.taslakKapat(parca.kimlik)
            if (karar === "cikar") {
                parca.panel.cikar(i)
            } else {
                if (karar === "uygula")
                    BaglantiVekili.parcaDuzenle(i, kutuOgesi.text)
                Qt.callLater(() => parca.forceActiveFocus(Qt.TabFocusReason))
            }
        }

        Yazi {
            text: dz.etiket
            punto: 13
            agirlik: 600
            color: parca.r.soluk
            Accessible.ignored: true
        }
        Rectangle {
            width: parent.width
            height: Math.min(Math.max(kutuOgesi.implicitHeight, 96), 360)
            radius: 4
            color: parca.r.ic
            border.width: kutuOgesi.activeFocus ? 2 : 1
            border.color: kutuOgesi.activeFocus ? parca.r.vurgu : parca.r.cizgi
            antialiasing: true
            Flickable {
                id: kaydirma
                anchors.fill: parent
                anchors.margins: 2
                clip: true
                contentWidth: width
                contentHeight: kutuOgesi.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.VerticalFlick
                ScrollBar.vertical: ScrollBar { policy: kaydirma.contentHeight > kaydirma.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
                TextArea.flickable: TextArea {
                    id: kutuOgesi
                    objectName: "duzenlemeKutusu"
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    padding: 10
                    // Tur 2, madde 3: salt okunurken panelin salt okunur başlık/yazar alanları gibi soluk ("soluk" rolü;
                    // `ic` zemininde üç okuma temasında ≥ 4.5:1, tst_tema okuyucu_kontrastlari).
                    color: readOnly ? parca.r.soluk : parca.r.murekkep
                    selectionColor: parca.r.yumusakVurgu
                    selectedTextColor: parca.r.murekkep
                    placeholderTextColor: parca.r.cokSoluk
                    font.family: Tema.govdeAilesi   // §9.2: düzenleme kutusu gövde yazı tipinde
                    font.pixelSize: 15
                    font.variableAxes: Tema.govdeOptikBoy ? { "wght": 400, "opsz": 15 } : Tema.govdeEksenli ? { "wght": 400 } : {}
                    background: null
                    readOnly: dz.kilitli
                    Accessible.name: dz.etiket
                    // Tur 2, madde 2: salt okunurluğun nedeni odakla ulaşılan kutunun kendisinde (Tamam'a odak gitmez).
                    Accessible.description: dz.kilitli ? parca.m.EKLENIYOR_BILDIRIMI : ""
                    Component.onCompleted: if (parca.duzenleniyor) text = parca.panel.taslaklar[parca.kimlik]
                    onTextChanged: if (parca.duzenleniyor && activeFocus) parca.panel.taslakYaz(parca.kimlik, text)
                    Keys.onTabPressed: (e) => { dzVazgec.forceActiveFocus(Qt.TabFocusReason); e.accepted = true }
                    Keys.onBacktabPressed: (e) => { parca.panel.geri(parca); e.accepted = true }
                    Keys.onEscapePressed: (e) => { parca.panel.taslakEsc(parca.kimlik); e.accepted = true }
                    Keys.onPressed: (e) => {
                        if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) {
                            dz.tamam()
                            e.accepted = true
                        }
                    }
                }
            }
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            Yazi {
                id: dzNot
                objectName: "duzenlemeNotu"
                anchors.verticalCenter: parent.verticalCenter
                visible: dz.kilitli
                text: parca.m.EKLENIYOR_BILDIRIMI
                punto: 13
                color: parca.r.soluk
                Accessible.ignored: true   // Tamam'ın açıklamasında okunur (iki kez okunmasın)
            }
            IkinciDugme {
                id: dzVazgec
                objectName: "duzenlemeVazgecDugmesi"
                palet: parca.r   // kâğıt üstünde: okuyucu paleti (tur 3, madde 4)
                text: parca.m.VAZGEC
                yukseklik: 34
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                // Tamam devre dışıyken (Ekle sürüyor) Tab onu atlar: Vazgeç'te takılmaz.
                Keys.onTabPressed: (e) => {
                    if (dzTamam.enabled)
                        dzTamam.forceActiveFocus(Qt.TabFocusReason)
                    else
                        parca.panel.ileri(parca)
                    e.accepted = true
                }
                Keys.onBacktabPressed: (e) => { kutuOgesi.forceActiveFocus(Qt.TabFocusReason); e.accepted = true }
                Keys.onEscapePressed: (e) => { parca.panel.taslakEsc(parca.kimlik); e.accepted = true }
                Accessible.description: dz.etiket   // panelin Vazgeç'inden ayrılsın
                // Esc gibi: yazılmışsa sorar, yazılmamışsa yalnız bu taslak kapanır.
                onClicked: parca.panel.taslakEsc(parca.kimlik)
            }
            Dugme {
                id: dzTamam
                objectName: "tamamDugmesi"
                palet: parca.r
                text: parca.m.TAMAM
                yukseklik: 34
                kapali: dz.kilitli
                Accessible.description: dz.kilitli ? parca.m.EKLENIYOR_BILDIRIMI : ""
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                Keys.onTabPressed: (e) => { parca.panel.ileri(parca); e.accepted = true }
                Keys.onBacktabPressed: (e) => { dzVazgec.forceActiveFocus(Qt.TabFocusReason); e.accepted = true }
                Keys.onEscapePressed: (e) => { parca.panel.taslakEsc(parca.kimlik); e.accepted = true }
                onClicked: dz.tamam()
            }
        }
    }
}
