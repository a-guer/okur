import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur

// Bağlan (Task 11; tuvalde yok, Buzlu Cam dilinden türetildi): ortada `Okur` markası, dört parçalı adım göstergesi
// ve 520 px'lik cam panel. Panelin dili Ayarlar/Arama panelleriyle aynı (yuzey dolgu, kalin çizgi kenar, yaricap,
// gölge, 22 px bulanıklık); başlık baslikFont, üst satır küçük büyük harf (ÖNİZLEME gibi), düğmeler Dugme/IkinciDugme.
// Adımlar: 0 veri paylaşım onayı (uzun metin panel içinde kayar), 1–2 kod (2: bağlanıyor), 3 bağlandı (hesap, parmak
// izi), 4 eşitleme onayı. Metinler denetleyiciden (OnayMetinleri.h) gelir, burada yinelenmez. Bağlantı dosyası yokken
// (masaüstü 6) 1–2. adımda kod formunun yerine BaglantiKarti.
Item {
    id: ekran
    objectName: "baglanEkrani"

    property BaglanDenetleyici denetleyici: null
    // Bağlantı dosyası yokken (masaüstü 6) kod formunun yerine BaglantiKarti çıkar; sınamalar verebilir.
    property bool baglantiVar: VeriVekili.baglantiVar
    // Hesap değişimi sorusu (boş: yok); sınamalar verebilir.
    property string hesapDegisimiMetni: denetleyici ? denetleyici.hesapDegisimiMetni : ""
    readonly property var m: denetleyici ? denetleyici.metinler : ({})
    readonly property int adim: denetleyici ? denetleyici.adim : 0
    // Adım göstergesi: paylaşım, kod (bağlanıyor dahil), bağlandı, eşitleme.
    readonly property int gosterge: adim === 0 ? 0 : adim <= 2 ? 1 : adim - 1

    readonly property real panelGenisligi: 520
    readonly property real icBosluk: 36
    readonly property real dikeyPay: 32
    readonly property color hataRengi: Tema.hata
    // Panelin alabileceği en büyük yükseklik (marka ve gösterge üstte).
    readonly property real azamiPanel: Math.max(320, height - 2 * dikeyPay - ust.height - yerlesim.spacing)

    // Adım başlığı: simge rozeti (vurgu tonunda, yuvarlatılmış kare) + `ADIM n / 4` + başlık.
    component Baslik: RowLayout {
        id: baslik
        property string simge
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
                ad: baslik.simge
                boyut: 22
                renk: Tema.vurgu
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Yazi {
                text: "ADIM " + (ekran.gosterge + 1) + " / 4"
                punto: 12
                agirlik: 700
                harfAraligi: 0.08
                color: Tema.soluk
            }
            Yazi {
                objectName: "adimBasligi"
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

    HesapDegisimiPenceresi {
        id: hesapDegisimiPenceresi
        metin: ekran.hesapDegisimiMetni
        metinler: ekran.m
        onYanitlandi: degistir => { if (ekran.denetleyici) ekran.denetleyici.hesapDegisiminiYanitla(degistir) }
    }

    function saydam(renk, a) { return Qt.rgba(renk.r, renk.g, renk.b, a) }

    // Bilgi (ör. 401) ya da hata kutusu.
    component Uyari: Rectangle {
        id: uyari
        property string metin
        readonly property string text: metin
        property bool hata: false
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

    ColumnLayout {
        id: yerlesim
        width: ekran.panelGenisligi
        x: Math.round((ekran.width - width) / 2)
        y: Math.max(ekran.dikeyPay, Math.round((ekran.height - implicitHeight) / 2))
        spacing: 22

        ColumnLayout {
            id: ust
            Layout.alignment: Qt.AlignHCenter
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
            Row {
                objectName: "adimGostergesi"
                Layout.alignment: Qt.AlignHCenter
                spacing: 6
                Accessible.role: Accessible.ProgressBar
                Accessible.name: "Adım " + (ekran.gosterge + 1) + " / 4"
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        width: index === ekran.gosterge ? 40 : 24
                        height: 6
                        radius: 3
                        // Gelecek adımlar soluk mürekkep (açık temada `cizgi` beyazdır, zeminde kaybolur).
                        color: index <= ekran.gosterge ? Tema.vurgu : Tema.soluk
                        opacity: index < ekran.gosterge ? 0.55 : index > ekran.gosterge ? 0.22 : 1
                        Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                    }
                }
            }
        }

        CamPanel {
            id: panel
            objectName: "baglanPaneli"
            Layout.preferredWidth: ekran.panelGenisligi
            Layout.preferredHeight: Math.min(ekran.azamiPanel, icerik.implicitHeight + 2 * ekran.icBosluk)

            Loader {
                id: icerik
                x: ekran.icBosluk
                y: ekran.icBosluk
                width: parent.width - 2 * ekran.icBosluk
                height: parent.height - 2 * ekran.icBosluk
                sourceComponent: ekran.adim === 0 ? paylasimAdimi
                               : ekran.adim <= 2 ? (ekran.baglantiVar ? kodAdimi : dosyaAdimi)
                               : ekran.adim === 3 ? baglandiAdimi : esitlemeAdimi
            }
        }
    }

    // ---- 0: veri paylaşım onayı ----
    Component {
        id: paylasimAdimi
        ColumnLayout {
            spacing: 20

            Baslik {
                Layout.fillWidth: true
                simge: "kalkan"
                metin: ekran.m.paylasimBaslik || ""
            }

            // Uzun metin kendi alanında kayar; kaydırma çubuğu panelin sağ iç boşluğunda durur (metin genişliği
            // kaymaya göre değişmez).
            Item {
                id: metinKabi
                readonly property bool kayar: metinAlani.contentHeight > metinAlani.height + 1
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 120
                Layout.preferredHeight: metinler.implicitHeight

                Flickable {
                    id: metinAlani
                    objectName: "onayMetinAlani"
                    width: parent.width + 22
                    height: parent.height
                    contentWidth: width
                    contentHeight: metinler.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    // Kayan metin olduğu baştan görünsün: çubuk hep açık.
                    ScrollBar.vertical: ScrollBar {
                        objectName: "onayKaydirmaCubugu"
                        policy: metinKabi.kayar ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                    }

                    ColumnLayout {
                        id: metinler
                        width: metinKabi.width
                        spacing: 14

                        Yazi {
                            Layout.fillWidth: true
                            text: ekran.m.paylasimGovde || ""
                            punto: 15
                            satirAraligi: 1.5
                            wrapMode: Text.Wrap
                        }
                        Column {
                            objectName: "onayOgeleri"
                            Layout.fillWidth: true
                            spacing: 7
                            Repeater {
                                model: ekran.m.paylasimOgeleri || []
                                Item {
                                    required property string modelData
                                    objectName: "onayOgesi"
                                    width: parent.width
                                    height: ogeYazisi.height
                                    readonly property string text: modelData
                                    Rectangle {
                                        x: 4
                                        y: 9
                                        width: 6
                                        height: 6
                                        radius: 3
                                        color: Tema.vurgu
                                    }
                                    Yazi {
                                        id: ogeYazisi
                                        x: 20
                                        width: parent.width - 20
                                        // Android metnindeki "• " imi burada çizilen noktadır.
                                        text: modelData.replace(/^•\s*/, "")
                                        punto: 14.5
                                        satirAraligi: 1.45
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                        Yazi {
                            objectName: "onayNeZaman"
                            Layout.fillWidth: true
                            text: ekran.m.paylasimNeZaman || ""
                            punto: 13.5
                            satirAraligi: 1.55
                            wrapMode: Text.Wrap
                            color: Tema.soluk
                        }
                        Yazi {
                            objectName: "onayGerekli"
                            Layout.fillWidth: true
                            text: ekran.m.paylasimGerekli || ""
                            punto: 14.5
                            agirlik: 600
                            satirAraligi: 1.45
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            Rectangle {   // metin kayıyorsa düğmelerin üstünde ince ayraç
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.topMargin: -8
                visible: metinKabi.kayar
                color: Tema.cizgi
            }

            Uyari {
                objectName: "bilgiMetni"
                Layout.fillWidth: true
                metin: ekran.denetleyici ? (ekran.denetleyici.hata || ekran.denetleyici.bilgi) : ""
                hata: ekran.denetleyici ? ekran.denetleyici.hata.length > 0 : false
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Item { Layout.fillWidth: true }
                IkinciDugme {
                    objectName: "vazgecDugmesi"
                    text: ekran.m.vazgec || ""
                    yukseklik: 44
                    yatayBosluk: 20
                    punto: 14
                    onClicked: ekran.denetleyici.paylasimiReddet()
                }
                Dugme {
                    objectName: "kabulDugmesi"
                    text: ekran.m.kabulEdiyorum || ""
                    yukseklik: 44
                    yatayBosluk: 20
                    punto: 14
                    agirlik: 600
                    onClicked: ekran.denetleyici.paylasimiKabulEt()
                }
            }
        }
    }

    // ---- 1–2: kod ----
    Component {
        id: kodAdimi
        ColumnLayout {
            id: kod
            spacing: 18
            readonly property bool baglaniyor: ekran.adim === 2
            readonly property bool gecerli: ekran.denetleyici ? ekran.denetleyici.kodGecerli(girdi.text) : false
            function gonder() {
                if (gecerli && !baglaniyor)
                    ekran.denetleyici.baglan(girdi.text)
            }
            Component.onCompleted: girdi.forceActiveFocus()
            Connections {
                target: ekran
                function onAdimChanged() {
                    if (ekran.adim === 1)
                        girdi.forceActiveFocus()
                }
            }
            Connections {
                target: hesapDegisimiPenceresi
                // Vazgeçildi: kod harcandı, yenisi yazılacak.
                function onYanitlandi(degistir) {
                    if (!degistir)
                        girdi.text = ""
                }
            }

            Baslik {
                Layout.fillWidth: true
                simge: "anahtar"
                metin: ekran.m.baglanBaslik || ""
            }

            Uyari {
                objectName: "bilgiMetni"
                Layout.fillWidth: true
                metin: ekran.denetleyici ? ekran.denetleyici.bilgi : ""
            }

            Yazi {
                objectName: "kodAciklamasi"
                Layout.fillWidth: true
                text: ekran.m.baglanAciklama || ""
                punto: 15
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }

            Rectangle {
                id: alan
                objectName: "kodAlani"
                readonly property bool hatali: ekran.denetleyici && ekran.denetleyici.hata.length > 0
                readonly property real kenar: girdi.activeFocus || hatali ? Tema.kalin + 1 : Tema.kalin
                Layout.fillWidth: true
                Layout.preferredHeight: 68
                radius: Tema.yaricap
                color: Tema.yuzey
                border.width: kenar
                border.color: hatali ? ekran.hataRengi : girdi.activeFocus ? Tema.vurgu : Tema.cizgi
                opacity: kod.baglaniyor ? 0.6 : 1
                Accessible.role: Accessible.EditableText
                Accessible.name: ekran.m.baglanAciklama || ""

                TextInput {
                    id: girdi
                    objectName: "kodGirdisi"
                    property bool bicimleniyor: false
                    anchors.centerIn: parent
                    width: parent.width - 32
                    horizontalAlignment: TextInput.AlignHCenter
                    readOnly: kod.baglaniyor
                    color: Tema.murekkep
                    selectionColor: Tema.boya
                    selectedTextColor: Tema.murekkep
                    font.family: Tema.arayuzAilesi
                    font.pixelSize: 30
                    font.letterSpacing: 30 * 0.12
                    font.variableAxes: { "wght": 600 }
                    font.features: { "tnum": 1 }
                    selectByMouse: true
                    inputMethodHints: Qt.ImhDigitsOnly | Qt.ImhNoPredictiveText
                    // Doğrulayıcı yok: yapıştırılan NBSP, ince boşluk, en tire vb. de kabul edilir; yalnız rakamlar kalır,
                    // en çok 8, "1234 5678" biçiminde gösterilir (Android KodGorunumu gibi). Uzunluk sınırı yapıştırma için.
                    maximumLength: 32
                    onTextChanged: {
                        if (bicimleniyor)
                            return
                        const rakamlar = text.replace(/[^0-9]/g, "").slice(0, 8)
                        const bicim = rakamlar.length > 4 ? rakamlar.slice(0, 4) + " " + rakamlar.slice(4) : rakamlar
                        if (bicim === text)
                            return
                        const once = Math.min(8, text.slice(0, cursorPosition).replace(/[^0-9]/g, "").length)
                        bicimleniyor = true
                        text = bicim
                        bicimleniyor = false
                        cursorPosition = Math.min(bicim.length, once > 4 ? once + 1 : once)
                    }
                    onAccepted: kod.gonder()
                }
                Yazi {
                    objectName: "kodYerTutucu"
                    anchors.centerIn: parent
                    visible: girdi.text.length === 0 && !girdi.preeditText
                    text: ekran.m.yerTutucu || ""
                    punto: 30
                    agirlik: 600
                    harfAraligi: 0.12
                    color: Tema.yerTutucu
                    opacity: 0.55
                    font.features: { "tnum": 1 }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.IBeamCursor
                    acceptedButtons: Qt.NoButton
                }
            }

            Yazi {
                objectName: "hataMetni"
                Layout.fillWidth: true
                visible: text.length > 0
                text: ekran.denetleyici ? ekran.denetleyici.hata : ""
                punto: 14
                satirAraligi: 1.45
                wrapMode: Text.Wrap
                color: ekran.hataRengi
                Accessible.role: Accessible.AlertMessage
            }

            Dugme {
                objectName: "baglanDugmesi"
                Layout.fillWidth: true
                Layout.topMargin: 4
                text: kod.baglaniyor ? (ekran.m.baglaniyor || "") : (ekran.m.baglanDugme || "")
                yukseklik: 48
                punto: 15
                agirlik: 600
                kapali: !kod.gecerli || kod.baglaniyor
                onClicked: kod.gonder()
            }

            Yazi {
                objectName: "kodYardimi"
                Layout.alignment: Qt.AlignHCenter
                text: ekran.m.yardim || ""
                punto: 13
                color: Tema.soluk
            }
        }
    }

    // ---- 1: bağlantı dosyası yok (masaüstü 6) ----
    // Kayıt sunucusu bilinmiyor: kod formu yerine içe aktarma kartı (adım başlığının dilinde). İçe aktarınca
    // baglantiVar true olur ve aynı adımda kod formu açılır. Denetleyicinin bilgisi (ör. bağlantı kaldırıldı) üstte.
    Component {
        id: dosyaAdimi
        ColumnLayout {
            spacing: 18
            Component.onCompleted: karti.odakla()

            Uyari {
                objectName: "bilgiMetni"
                Layout.fillWidth: true
                metin: ekran.denetleyici ? ekran.denetleyici.bilgi : ""
            }

            BaglantiKarti {
                id: karti
                Layout.fillWidth: true
                genis: true
                ustSatir: "ADIM " + (ekran.gosterge + 1) + " / 4"
            }
        }
    }

    // ---- 3: bağlandı ----
    Component {
        id: baglandiAdimi
        ColumnLayout {
            spacing: 18
            Component.onCompleted: devamDugmesi.forceActiveFocus()

            Baslik {
                Layout.fillWidth: true
                simge: "tamam"
                metin: ekran.m.baglandi || ""
            }

            Uyari {   // sırlar anahtar zincirinde değilse (bir kez)
                objectName: "bilgiMetni"
                Layout.fillWidth: true
                metin: ekran.denetleyici ? ekran.denetleyici.bilgi : ""
            }

            Yazi {
                objectName: "hesapSatiri"
                Layout.fillWidth: true
                text: ekran.denetleyici ? ekran.denetleyici.hesapSatiri : ""
                punto: 18
                agirlik: 600
                wrapMode: Text.Wrap
            }

            Rectangle {
                objectName: "parmakIziKutusu"
                Layout.fillWidth: true
                implicitHeight: izSutunu.implicitHeight + 32
                radius: Tema.yaricap
                color: Tema.yuzey2
                border.width: Tema.kalin
                border.color: Tema.cizgi
                Accessible.role: Accessible.StaticText
                Accessible.name: (ekran.m.parmakIziEtiketi || "") + " " + (ekran.denetleyici ? ekran.denetleyici.parmakIzi : "")
                ColumnLayout {
                    id: izSutunu
                    x: 18
                    y: 16
                    width: parent.width - 36
                    spacing: 6
                    Yazi {
                        text: ekran.m.parmakIziEtiketi || ""
                        punto: 13
                        color: Tema.soluk
                    }
                    Yazi {
                        objectName: "parmakIzi"
                        text: ekran.denetleyici ? ekran.denetleyici.parmakIzi : ""
                        punto: 24
                        agirlik: 700
                        harfAraligi: 0.06
                        font.features: { "tnum": 1 }
                    }
                }
            }

            Yazi {
                Layout.fillWidth: true
                text: ekran.m.parmakIziIpucu || ""
                punto: 14.5
                satirAraligi: 1.45
                wrapMode: Text.Wrap
                color: Tema.soluk
            }

            Dugme {
                id: devamDugmesi
                objectName: "devamDugmesi"
                Layout.fillWidth: true
                Layout.topMargin: 4
                text: ekran.m.devam || ""
                yukseklik: 48
                punto: 15
                agirlik: 600
                onClicked: ekran.denetleyici.devam()
            }
        }
    }

    // ---- 4: eşitleme onayı ----
    Component {
        id: esitlemeAdimi
        ColumnLayout {
            spacing: 20

            Baslik {
                Layout.fillWidth: true
                simge: "esitle"
                metin: ekran.m.esitlemeBaslik || ""
            }

            Yazi {
                objectName: "esitlemeMetni"
                Layout.fillWidth: true
                text: ekran.m.esitlemeMetni || ""
                punto: 15
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 12
                Item { Layout.fillWidth: true }
                IkinciDugme {
                    objectName: "esitlemeRed"
                    text: ekran.m.esitlemeRed || ""
                    yukseklik: 44
                    yatayBosluk: 20
                    punto: 14
                    onClicked: ekran.denetleyici.esitlemeOnayi(false)
                }
                Dugme {
                    objectName: "esitlemeKabul"
                    text: ekran.m.esitlemeKabul || ""
                    yukseklik: 44
                    yatayBosluk: 20
                    punto: 14
                    agirlik: 600
                    onClicked: ekran.denetleyici.esitlemeOnayi(true)
                }
            }
        }
    }
}
