import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur

// Anytype kurulumu (tuvalde yok; Bağlan ekranının dilinden türetildi): ortada `Okur` markası ve 520 px'lik cam panel.
// Okur Anytype'sız okuma ekranına geçmez; kapı (Main.qml) hesap girilmemişken bu ekranı açar, `tamamlandi` gelince
// kütüphaneye geçer. Adımlar (panel içeriği 140 ms'de belirir; adım değişince panelin boyu 160 ms'de oturur):
//  - secim: başlık, açıklama, `Hesabımla gir` (birincil) ve `Yeni Anytype hesabı oluştur`. Anahtar zinciri olmayan
//    bilgisayarda hesap kuruluyken ifade kaydedilmediyse (P46, AnytypeVekili.ifadeYenidenGirilmeli) "12 kelimeni yeniden gir".
//  - giris: 12 kutulu ifade alanı (3 sütun, numaralı). Bir kutuya yapıştırılan (ya da boşlukla biten) metin
//    boşluklarla bölünüp o kutudan başlayarak kutulara dağılır. 12'si doluysa `Gir`.
//  - yeni: yeni hesabın 12 kelimesi numaralı, kaybetme uyarısı, `Bunları güvenli bir yere yazdım` onay kutusu;
//    işaretlenmeden `Devam` kapalı. Hesap kurulurken bir adım başarısız olduysa (durum Hata, hesap var) kelimeler
//    yine görünür; onaydan sonra `Yeniden dene` ve `Hesaptan çık` açılır.
//  - hata: hesaba girilmiş ama kurulum başarısız (kelimeler gösterilmiyor): `Yeniden dene` ve `Hesaptan çık`.
// Anytype hazırlanırken (Başlatılıyor ya da yeni hesap kurulurken) içerik soluklaşır, ortada sakin bir ilerleme
// gösterilir; donuk arayüz yok.
// İfade: yalnız ekran açıkken `kelimeler`de (yeni hesap) ve kutularda durur; Devam'da, çıkışta ve ekran kapanırken
// özellik boşaltılır (değer JS çöp toplayıcısı toplayana dek bellekte kalabilir: bellekten silinme garantisi
// verilmez). Kopyalama düğmesi yoktur; hiçbir yere (ayar, günlük, pano) yazılmaz.
// Onay: yeni hesabın kelimeleri onay kutusu işaretlenince ya da Devam'la kalıcı olarak "yazıldı" sayılır
// (AnytypeVekili.ifadeOnaylandi). Kelimeler gösterilip onaylanmadan uygulama kapanırsa kapı bu ekranı yeniden açar ve
// kelimeleri sırdan yeniden gösterir.
Item {
    id: ekran
    objectName: "anytypeKurulum"

    signal tamamlandi()
    signal yokOluyor()   // ekran yığından kalkıyor (kapı yeniden açılabilsin)

    property string mod: "secim"          // "secim" | "giris" | "yeni"
    property var kelimeler: []            // yeni hesabın kelimeleri (yalnız gösterim için; ekrandan çıkınca silinir)
    property bool ifadeOnayli: false
    property bool olusturuluyor: false    // hesapOlustur çağrıldı, ifade henüz gelmedi
    property bool devamBekliyor: false    // Devam'a basıldı ama Anytype henüz hazır değil
    property bool uzadi: false            // Başlatılıyor 60 sn'den uzun sürdü
    property int uzunSureMs: 60000        // sınamalar kısaltabilir
    property bool birakildi: false        // uzayan beklemede "Geri": kurulum kesiliyor, ilerleme katmanı kapatıldı
    property string hata: ""

    readonly property int durum: AnytypeVekili.durum
    readonly property bool hazir: durum === AnytypeVekili.Hazir || durum === AnytypeVekili.Esitleniyor
    readonly property bool baslatiliyor: durum === AnytypeVekili.Baslatiliyor
    readonly property bool ifadeVar: kelimeler.length > 0
    // Hesap var ama kurulum yarım kaldı.
    readonly property bool kurulumHatasi: durum === AnytypeVekili.Hata && AnytypeVekili.kurulu
    readonly property string adim: ifadeVar ? "yeni" : kurulumHatasi ? "hata" : mod === "yeni" ? "secim" : mod
    // Panelin üstüne ilerleme çıkar: giriş yapılıyor ya da yeni hesap kuruluyor (kelimeler gelmeden).
    readonly property bool mesgul: !ifadeVar && !birakildi && (baslatiliyor || olusturuluyor)

    readonly property real panelGenisligi: 520
    readonly property real icBosluk: 36
    readonly property real dikeyPay: 32
    readonly property color hataRengi: Tema.hata
    readonly property real azamiPanel: Math.max(320, height - 2 * dikeyPay - (ust.visible ? ust.height + yerlesim.spacing : 0))

    function saydam(renk, a) { return Qt.rgba(renk.r, renk.g, renk.b, a) }

    function ifadeyiSil() {
        kelimeler = []
        ifadeOnayli = false
    }
    function bitir() {
        AnytypeVekili.ifadeOnayla()
        ifadeyiSil()
        devamBekliyor = false
        tamamlandi()
    }
    // Giriş (ya da kurulum yeniden denemesi) hazır olunca ekran işini bitirir; yeni hesapta kelimeler onaylanıp
    // Devam'a basılana dek bekler.
    function bitisiDene() {
        if (olusturuluyor || !hazir)
            return
        // Kelimeler gösteriliyorsa yalnız Devam'a basıldıysa biter. Kelimeler yokken Anytype hazır ve hesap varsa
        // ekranın işi kalmaz (giriş, Yeniden dene, Geri'den sonra hazır olma); ama yeni hesabın ifadesi onaylanmamışsa
        // önce kelimeler sırdan yeniden gösterilir.
        if (ifadeVar) {
            if (devamBekliyor)
                bitir()
        } else if (AnytypeVekili.kurulu) {
            if (AnytypeVekili.ifadeOnaylandi) {
                bitir()
            } else {
                mod = "yeni"
                olusturuluyor = true
                AnytypeVekili.ifadeyiYenidenGoster()
            }
        }
    }
    function devam() {
        if (hazir) {
            bitir()
        } else {
            devamBekliyor = true
        }
    }
    function cikisYap() {
        ifadeyiSil()
        devamBekliyor = false
        olusturuluyor = false
        hata = ""
        mod = "secim"
        AnytypeVekili.cikis()
    }
    function yenidenDene() {
        hata = ""
        AnytypeVekili.yenidenDene()
    }

    onHazirChanged: bitisiDene()
    Connections {
        target: AnytypeVekili
        function onKuruluDegisti() { ekran.bitisiDene() }
    }
    onKurulumHatasiChanged: {
        if (kurulumHatasi)
            devamBekliyor = false   // Devam bekleyen artık yok: kullanıcı Yeniden dene / Hesaptan çık seçer
    }
    onBaslatiliyorChanged: {
        uzadi = false
        birakildi = false
    }
    Component.onDestruction: {
        kelimeler = []
        yokOluyor()
    }
    Component.onCompleted: {
        // Kelimeler gösterilmiş ama onaylanmamıştı (uygulama kapanmış): sırdan yeniden göster.
        if (AnytypeVekili.kurulu && !AnytypeVekili.ifadeOnaylandi) {
            mod = "yeni"
            olusturuluyor = true
            AnytypeVekili.ifadeyiYenidenGoster()
        }
    }

    Connections {
        target: AnytypeVekili
        function onIfadeHazir(ifade) {
            ekran.kelimeler = ifade.split(" ").filter(k => k.length > 0)
            ekran.olusturuluyor = false
            ekran.ifadeOnayli = false
            ekran.hata = ""
            ekran.mod = "yeni"
        }
        function onHataOlustu(metin) {
            ekran.hata = metin
            ekran.olusturuluyor = false
            ekran.devamBekliyor = false
            if (!ekran.ifadeVar && ekran.mod === "yeni")
                ekran.mod = "secim"
        }
    }

    // Anytype hazırlanması 60 sn'den uzun sürerse bekleme katmanı çıkış yolları sunar.
    Timer {
        interval: ekran.uzunSureMs
        running: ekran.baslatiliyor && !ekran.ifadeVar
        onTriggered: ekran.uzadi = true
    }

    // Yeni hesap hiç yanıt vermezse ilerleme sonsuza dek dönmesin.
    Timer {
        interval: 120000
        running: ekran.olusturuluyor && !ekran.baslatiliyor
        onTriggered: {
            ekran.olusturuluyor = false
            ekran.mod = "secim"
            ekran.hata = "Hesap oluşturulamadı. Yeniden dene."
        }
    }

    // Adım başlığı: simge rozeti + `ANYTYPE` + başlık (Bağlan'ın başlığıyla aynı ölçüler).
    component Baslik: RowLayout {
        id: baslik
        property string metin
        spacing: 16
        Rectangle {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 48
            implicitHeight: 48
            radius: Tema.yaricap
            color: Tema.boya
            border.width: Tema.kalin
            border.color: Tema.cizgi
            Simge {
                anchors.centerIn: parent
                ad: "anahtar"
                boyut: 22
                renk: Tema.vurgu
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Yazi {
                text: "ANYTYPE"
                punto: 12
                agirlik: 700
                harfAraligi: 0.08
                color: Tema.soluk
            }
            Yazi {
                objectName: "kurulumBasligi"
                Layout.fillWidth: true
                text: baslik.metin
                baslik: true
                punto: 26
                satirAraligi: 1.15
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }
        }
    }

    // Bilgi/uyarı/hata kutusu (Bağlan'ın Uyari'siyle aynı dil).
    component Uyari: Rectangle {
        id: uyari
        property string metin
        property bool hata: false
        readonly property string text: metin
        implicitHeight: uyariYazisi.implicitHeight + 24
        visible: metin.length > 0
        radius: Tema.yaricap
        color: hata ? ekran.saydam(ekran.hataRengi, Tema.koyu ? 0.14 : 0.08) : Tema.boya
        border.width: Tema.kalin
        border.color: hata ? ekran.saydam(ekran.hataRengi, 0.45) : Tema.cizgi
        Yazi {
            id: uyariYazisi
            x: 14
            y: 12
            width: uyari.width - 28
            text: uyari.metin
            punto: 14
            satirAraligi: 1.45
            wrapMode: Text.Wrap
            color: uyari.hata ? ekran.hataRengi : Tema.murekkep
        }
    }

    // Hata satırı (kutuların altında).
    component HataSatiri: Yazi {
        objectName: "hataMetni"
        Layout.fillWidth: true
        visible: text.length > 0
        text: ekran.hata
        punto: 14
        satirAraligi: 1.45
        wrapMode: Text.Wrap
        color: ekran.hataRengi
        Accessible.role: Accessible.AlertMessage
    }

    // 12 kelimelik ızgara hücresinin zemini.
    component Hucre: Rectangle {
        id: hucre
        property bool odakta: false
        radius: Math.min(Tema.yaricap, 12)
        color: Tema.yuzey2
        border.width: odakta ? Tema.kalin + 1 : Tema.kalin
        border.color: odakta ? Tema.vurgu : Tema.cizgi
        Behavior on border.color { ColorAnimation { duration: 120 } }
    }

    ColumnLayout {
        id: yerlesim
        width: ekran.panelGenisligi
        x: Math.round((ekran.width - width) / 2)
        y: Math.max(ekran.dikeyPay, Math.round((ekran.height - implicitHeight) / 2))
        spacing: 22

        ColumnLayout {
            id: ust
            Layout.alignment: Qt.AlignHCenter
            visible: ekran.height >= 800
            spacing: 14
            Yazi {
                objectName: "marka"
                Layout.alignment: Qt.AlignHCenter
                text: "Okur"
                baslik: true
                punto: 34
                color: Tema.ustYazi
                Accessible.role: Accessible.Heading
            }
        }

        CamPanel {
            id: panel
            objectName: "anytypePaneli"
            readonly property real hedefYukseklik: Math.min(ekran.azamiPanel,
                                                           (yukleyici.item ? yukleyici.item.implicitHeight : 0) + 2 * ekran.icBosluk)
            property real gosterilen: hedefYukseklik
            Behavior on gosterilen { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
            Layout.preferredWidth: ekran.panelGenisligi
            Layout.preferredHeight: gosterilen

            Flickable {
                id: kaydirici
                x: ekran.icBosluk
                y: ekran.icBosluk
                width: parent.width - 2 * ekran.icBosluk
                height: parent.height - 2 * ekran.icBosluk
                contentWidth: width
                contentHeight: yukleyici.item ? yukleyici.item.implicitHeight : 0
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                opacity: ekran.mesgul ? 0 : 1
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: 140 } }
                ScrollBar.vertical: ScrollBar { policy: kaydirici.contentHeight > kaydirici.height + 1 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

                Loader {
                    id: yukleyici
                    width: kaydirici.width
                    sourceComponent: ekran.adim === "giris" ? girisAdimi
                                   : ekran.adim === "yeni" ? yeniAdimi
                                   : ekran.adim === "hata" ? hataAdimi : secimAdimi
                    // Adım değişince içerik belirir.
                    onLoaded: belir.restart()
                    NumberAnimation { id: belir; target: yukleyici; property: "opacity"; from: 0; to: 1; duration: 140 }
                }
            }

            // Ilımlı ilerleme: Anytype hazırlanıyor.
            Item {
                id: ilerleme
                anchors.fill: parent
                opacity: ekran.mesgul ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: 140 } }
                Accessible.role: Accessible.StaticText
                Accessible.name: hazirlaniyorMetni.text

                Column {
                    anchors.centerIn: parent
                    spacing: 18
                    Item {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 36
                        height: 36
                        Simge {
                            anchors.centerIn: parent
                            ad: "esitle"
                            boyut: 32
                            renk: Tema.vurgu
                            RotationAnimator on rotation {
                                running: ilerleme.visible
                                loops: Animation.Infinite
                                from: 0
                                to: 360
                                duration: 1800
                            }
                        }
                    }
                    Yazi {
                        id: hazirlaniyorMetni
                        objectName: "hazirlaniyorMetni"
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Anytype hazırlanıyor…"
                        punto: 18
                        agirlik: 600
                    }
                    Yazi {
                        objectName: "ilkGirisMetni"
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: ekran.mod === "giris"
                        text: AnytypeVekili.ilkGirisMetni
                        punto: 14
                        color: Tema.soluk
                    }
                    Yazi {
                        objectName: "uzunSureMetni"
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: ekran.uzadi && ekran.mod !== "giris"
                        text: "Bu beklenenden uzun sürüyor."
                        punto: 14
                        color: Tema.soluk
                    }
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 10
                        visible: ekran.uzadi
                        IkinciDugme {
                            objectName: "bekleGeriDugmesi"
                            visible: !AnytypeVekili.kurulu
                            text: "Geri"
                            punto: 14
                            onClicked: {
                                ekran.birakildi = true
                                ekran.olusturuluyor = false
                                ekran.mod = "secim"
                                AnytypeVekili.kurulumuBirak()
                            }
                        }
                        IkinciDugme {
                            objectName: "bekleCikisDugmesi"
                            visible: AnytypeVekili.kurulu
                            text: "Hesaptan çık"
                            punto: 14
                            onClicked: ekran.cikisYap()
                        }
                        Dugme {
                            objectName: "bekleYenidenDeneDugmesi"
                            visible: AnytypeVekili.kurulu
                            text: "Yeniden dene"
                            punto: 14
                            onClicked: ekran.yenidenDene()
                        }
                    }
                }
            }
        }
    }

    // ---- secim ----
    Component {
        id: secimAdimi
        ColumnLayout {
            spacing: 20
            Baslik { Layout.fillWidth: true; metin: AnytypeVekili.ifadeYenidenGirilmeli ? "12 kelimeni yeniden gir" : "Anytype hesabın" }
            Yazi {
                objectName: "kurulumAciklamasi"
                Layout.fillWidth: true
                // P46: anahtar zinciri olmayan bilgisayarda ifade kaydedilmez; sonraki açılışta yeniden istenir. İki kol tek
                // satırda (AnytypeMetinleriTest dizgeleri satır satır okur).
                text: AnytypeVekili.ifadeYenidenGirilmeli ? "Anahtar zinciri bu bilgisayarda yok; 12 kelimen kaydedilmedi. Notlarının Anytype'a gitmesi için hesabına yeniden gir." : "Okur notlarını ve okuduklarını kendi Anytype hesabında tutar."
                punto: 15
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }
            HataSatiri {}
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 12
                Dugme {
                    id: girisDugmesi
                    objectName: "hesabimlaGirDugmesi"
                    Layout.fillWidth: true
                    text: "Hesabımla gir"
                    yukseklik: 48
                    punto: 15
                    agirlik: 600
                    Component.onCompleted: forceActiveFocus()
                    onClicked: {
                        ekran.hata = ""
                        ekran.mod = "giris"
                    }
                }
                IkinciDugme {
                    objectName: "yeniHesapDugmesi"
                    Layout.fillWidth: true
                    text: "Yeni Anytype hesabı oluştur"
                    yukseklik: 48
                    punto: 15
                    agirlik: 600
                    onClicked: {
                        ekran.hata = ""
                        ekran.mod = "yeni"
                        ekran.olusturuluyor = true
                        AnytypeVekili.hesapOlustur()
                    }
                }
            }
        }
    }

    // ---- giris: 12 kutu ----
    Component {
        id: girisAdimi
        ColumnLayout {
            id: giris
            spacing: 20
            property bool tam: false

            function kutu(i) { return girdiler.itemAt(i) }
            function say() {
                let tum = true
                for (let i = 0; i < 12; ++i)
                    if (kutu(i) && kutu(i).girdi.text.trim().length === 0)
                        tum = false
                tam = tum
            }
            // Yapıştırılan metin: kelimelere bölünüp `baslangic`tan başlayarak kutulara dağılır; odak sonuncunun
            // ardındaki kutuya geçer.
            function yapistir(baslangic, metin) {
                const sozler = metin.trim().toLowerCase().split(/\s+/).filter(k => k.length > 0)
                if (sozler.length > 12) {
                    kutu(baslangic).yaz("")
                    say()
                    ekran.hata = "12 kelime bekleniyordu, " + sozler.length + " kelime yapıştırıldı."
                    return
                }
                let son = baslangic
                for (let i = 0; i < sozler.length && baslangic + i < 12; ++i) {
                    kutu(baslangic + i).yaz(sozler[i])
                    son = baslangic + i
                }
                if (sozler.length === 0)
                    kutu(baslangic).yaz("")
                kutu(Math.min(11, son + (sozler.length > 0 ? 1 : 0))).girdi.forceActiveFocus()
                say()
            }
            function gonder() {
                if (!tam)
                    return
                const sozler = []
                for (let i = 0; i < 12; ++i)
                    sozler.push(kutu(i).girdi.text.trim().toLowerCase())
                ekran.hata = ""
                AnytypeVekili.girisYap(sozler.join(" "))
            }
            Component.onCompleted: {
                kutu(0).girdi.forceActiveFocus()
                say()
            }

            Baslik { Layout.fillWidth: true; metin: "12 kelimeni gir" }
            Yazi {
                Layout.fillWidth: true
                text: "Hesabını açarken sana gösterilen 12 kelimeyi sırayla yaz. Hepsini birden yapıştırabilirsin."
                punto: 15
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }

            Grid {
                Layout.fillWidth: true
                columns: 3
                spacing: 10
                Repeater {
                    id: girdiler
                    model: 12
                    Hucre {
                        id: hucre
                        required property int index
                        readonly property alias girdi: girdi
                        function yaz(m) {
                            girdi.bicimleniyor = true
                            girdi.text = m
                            girdi.bicimleniyor = false
                        }
                        width: (parent.width - 2 * 10) / 3
                        height: 46
                        odakta: girdi.activeFocus
                        Yazi {
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: hucre.index + 1
                            punto: 12
                            agirlik: 600
                            color: Tema.soluk
                            font.features: { "tnum": 1 }
                        }
                        TextInput {
                            id: girdi
                            objectName: "kelimeKutusu_" + hucre.index
                            property bool bicimleniyor: false
                            x: 36
                            width: parent.width - 36 - 10
                            anchors.verticalCenter: parent.verticalCenter
                            color: Tema.murekkep
                            selectionColor: Tema.boya
                            selectedTextColor: Tema.murekkep
                            font.family: Tema.arayuzAilesi
                            font.pixelSize: 16
                            font.variableAxes: { "wght": 600 }
                            selectByMouse: true
                            clip: true
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhLowercaseOnly
                            Accessible.name: (hucre.index + 1) + ". kelime"
                            activeFocusOnTab: true
                            onTextChanged: {
                                if (bicimleniyor)
                                    return
                                ekran.hata = ""
                                if (/\s/.test(text))
                                    giris.yapistir(hucre.index, text)
                                else
                                    giris.say()
                            }
                            onAccepted: giris.gonder()
                            Keys.onPressed: (olay) => {
                                if (olay.key === Qt.Key_Backspace && text.length === 0 && hucre.index > 0) {
                                    giris.kutu(hucre.index - 1).girdi.forceActiveFocus()
                                    olay.accepted = true
                                }
                            }
                        }
                    }
                }
            }

            HataSatiri {}

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 12
                IkinciDugme {
                    objectName: "geriDugmesi"
                    text: "Geri"
                    yukseklik: 44
                    yatayBosluk: 20
                    punto: 14
                    onClicked: {
                        ekran.hata = ""
                        ekran.mod = "secim"
                    }
                }
                Item { Layout.fillWidth: true }
                Dugme {
                    objectName: "girDugmesi"
                    text: "Gir"
                    yukseklik: 44
                    yatayBosluk: 28
                    punto: 14
                    agirlik: 600
                    kapali: !giris.tam
                    onClicked: giris.gonder()
                }
            }
        }
    }

    // ---- yeni: kelimeler ----
    Component {
        id: yeniAdimi
        ColumnLayout {
            spacing: 18

            Baslik { Layout.fillWidth: true; metin: "12 kelimen" }

            Uyari {
                objectName: "uyariMetni"
                Layout.fillWidth: true
                hata: true
                // P46: anahtar zinciri yoksa kelimelerin kaydedilmeyeceği de söylenir. İki kol tek satırda: Android'in ortak metin
                // sınaması (AnytypeMetinleriTest) dizgeleri satır satır okur.
                metin: AnytypeVekili.ifadeKaydediliyor ? "Bu 12 kelimeyi kaybedersen hesabın kurtarılamaz. Bir kâğıda yaz ve sakla." : "Bu 12 kelimeyi kaybedersen hesabın kurtarılamaz. Bir kâğıda yaz ve sakla. Anahtar zinciri bu bilgisayarda yok; kelimeler kaydedilmeyecek, Okur'u her açtığında yeniden gireceksin."
            }

            Grid {
                Layout.fillWidth: true
                columns: 3
                spacing: 10
                Repeater {
                    model: ekran.kelimeler
                    Hucre {
                        id: hucre
                        required property int index
                        required property string modelData
                        width: (parent.width - 2 * 10) / 3
                        height: 46
                        Yazi {
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: hucre.index + 1
                            punto: 12
                            agirlik: 600
                            color: Tema.soluk
                            font.features: { "tnum": 1 }
                        }
                        Yazi {
                            objectName: "ifadeKelimesi_" + hucre.index
                            x: 36
                            width: parent.width - 36 - 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: hucre.modelData
                            punto: 16
                            agirlik: 600
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            OnayKutusu {
                id: onay
                objectName: "ifadeOnayKutusu"
                Layout.topMargin: 2
                text: "Bunları güvenli bir yere yazdım"
                checked: ekran.ifadeOnayli
                punto: 15
                onToggled: {
                    ekran.ifadeOnayli = checked
                    if (checked)
                        AnytypeVekili.ifadeOnayla()
                }
            }

            // Kurulum sürerken sakin durum satırı.
            // Devam'a basıldıysa ve kurulum sürüyorsa "hazırlanıyor"; yalnız onay bekleniyorsa sakin bir ipucu.
            Yazi {
                objectName: "hazirlikSatiri"
                Layout.fillWidth: true
                visible: ekran.devamBekliyor || (ekran.baslatiliyor && !ekran.ifadeOnayli)
                text: ekran.devamBekliyor ? "Anytype hazırlanıyor…" : "Hesabın hazırlanıyor; bu sırada kelimeleri yaz."
                punto: 14
                color: Tema.soluk
                wrapMode: Text.Wrap
            }

            HataSatiri {}

            Dugme {
                objectName: "devamDugmesi"
                Layout.fillWidth: true
                Layout.topMargin: 4
                visible: !ekran.kurulumHatasi
                text: "Devam"
                yukseklik: 48
                punto: 15
                agirlik: 600
                kapali: !ekran.ifadeOnayli || ekran.devamBekliyor
                onClicked: ekran.devam()
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                visible: ekran.kurulumHatasi
                spacing: 12
                IkinciDugme {
                    objectName: "hesaptanCikDugmesi"
                    text: "Hesaptan çık"
                    yukseklik: 44
                    yatayBosluk: 20
                    punto: 14
                    kapali: !ekran.ifadeOnayli   // kelimeler yazılmadan çıkılmaz
                    onClicked: ekran.cikisYap()
                }
                Item { Layout.fillWidth: true }
                Dugme {
                    objectName: "yenidenDeneDugmesi"
                    text: "Yeniden dene"
                    yukseklik: 44
                    yatayBosluk: 24
                    punto: 14
                    agirlik: 600
                    kapali: !ekran.ifadeOnayli
                    onClicked: ekran.yenidenDene()
                }
            }
        }
    }

    // ---- hata: hesap var, kurulum yarım ----
    Component {
        id: hataAdimi
        ColumnLayout {
            spacing: 20
            Baslik { Layout.fillWidth: true; metin: "Anytype açılamadı" }
            Yazi {
                Layout.fillWidth: true
                text: "Hesabın bu bilgisayarda kayıtlı ama Anytype hazırlanamadı. Yeniden deneyebilir ya da hesaptan çıkıp baştan girebilirsin."
                punto: 15
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }
            HataSatiri {}
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 12
                IkinciDugme {
                    objectName: "hesaptanCikDugmesi"
                    text: "Hesaptan çık"
                    yukseklik: 44
                    yatayBosluk: 20
                    punto: 14
                    onClicked: ekran.cikisYap()
                }
                Item { Layout.fillWidth: true }
                Dugme {
                    objectName: "yenidenDeneDugmesi"
                    text: "Yeniden dene"
                    yukseklik: 44
                    yatayBosluk: 24
                    punto: 14
                    agirlik: 600
                    onClicked: ekran.yenidenDene()
                }
            }
        }
    }
}
