import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kitap ekle penceresi (Markdown tasarım eki §3.2 M11, §6; Bağlantıdan ekle B15): Kütüphane › "Kitap ekle" önce bunu
// açar. Üstte "Bağlantıdan ekle": adres alanı ve "Al" (birincil); Enter ya da Al adresi denetler (BaglantiVekili.
// adresDenetle): geçersizse ileti alanın altında kalır (yazınca silinir), geçerliyse baglantiIstendi → Kütüphane
// pencereyi kapatıp son düzenleme panelini açar. Boş alanda Al bir şey yapmaz. Altında ince ayraç, "Dosya seç…"
// (ikincil; dosyaSecIstendi → Kütüphane pencereyi kapatıp dosya seçiciyi açar), eklenebilen biçimler (soluk); ince
// ayraç; "Web yazısı ekle" ara başlığı, açıklama satırı ve yapay zekâ yönergesi (MD4/MD7): seçilebilir, yazılamaz
// metin kutusu (boya dolgu, 12 px köşe) ve sağ altında "Kopyala". Kopyala panoya yalnız yönergeyi yazar; düğme 2 sn
// onay simgesi + "Kopyalandı" gösterir (genişliği sabit: yerleşim sıçramaz), ekran okuyucuya "Kopyalandı" duyurulur,
// Kütüphane YONERGE_KOPYALANDI bildirimini gösterir. Pano yazılamazsa (vekil false) hiçbiri olmaz; yönerge seçilip
// elle kopyalanabilir. Görünüm öbür soru pencereleri gibi (IletiPenceresi: cam panel, Esc ve dışarı basmak kapatır);
// genişlik 520 px, dar pencerede ekranın %90'ı. Klavye: açılınca odak adres alanında; Tab sırası adres → Al → Dosya
// seç → yönerge kutusu → Kopyala → Kapat; Enter odaktaki düğmeyi basar. Sürükle-bırak bu pencereyi açmaz (dosya
// doğrudan eklenir, https adresi doğrudan panele gider).
IletiPenceresi {
    id: pencere
    objectName: "kitapEklePenceresi"

    readonly property var metinler: KitapVekili.metinler
    // Kopyala'nın geri bildirimi (kopyalandiSuresi ms sürer).
    property bool kopyalandi: false
    readonly property int kopyalandiSuresi: 2000

    signal dosyaSecIstendi()
    signal baglantiIstendi(string adres)

    // Al: boşsa bir şey yapılmaz; geçersizse ileti alanın altında, pencere açık kalır.
    function al() {
        const adres = adresAlani.text.trim()
        if (adres.length === 0)
            return
        const hata = BaglantiVekili.adresDenetle(adres)
        adresHatasi.text = hata
        if (hata.length > 0) {
            adresHatasi.Accessible.announce(hata)
            adresAlani.forceActiveFocus(Qt.TabFocusReason)
            return
        }
        baglantiIstendi(adres)
    }

    function kopyala() {
        if (!KitapVekili.panoyaKopyala(metinler.MD_YONERGESI))
            return
        kopyalandi = true
        kopyalandiZamani.restart()
        yonergeKopyalaDugmesi.Accessible.announce(metinler.KOPYALANDI)
    }

    width: Math.min(520, parent ? Math.floor(parent.width * 0.9) : 520)
    baslik: metinler.KITAP_EKLE

    onAboutToShow: {
        kopyalandiZamani.stop()
        kopyalandi = false
        adresAlani.text = ""
        adresHatasi.text = ""
    }
    onOpened: adresAlani.forceActiveFocus(Qt.TabFocusReason)

    Timer {
        id: kopyalandiZamani
        interval: pencere.kopyalandiSuresi
        onTriggered: pencere.kopyalandi = false
    }

    // 8 px ızgara: aralar ara öğelerle verilir (IletiPenceresi'nin 12'lik içerik aralığı tek çocukta işlemez).
    Column {
        id: govde
        width: parent.width

        Yazi {
            objectName: "baglantiBasligi"
            width: parent.width
            text: pencere.metinler.BAGLANTIDAN_EKLE
            punto: 16
            agirlik: 600
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Item { width: 1; height: 10 }
        Yazi {
            objectName: "adresEtiketi"
            width: parent.width
            text: pencere.metinler.ADRES_ETIKETI
            punto: 13
            agirlik: 600
            color: Tema.soluk
            wrapMode: Text.Wrap
            Accessible.ignored: true   // ad alanın kendisinde
        }
        Item { width: 1; height: 6 }
        Row {
            width: parent.width
            spacing: 10
            Rectangle {
                id: adresCercevesi
                objectName: "adresCercevesi"
                readonly property bool odakta: adresAlani.activeFocus
                width: parent.width - alDugmesi.width - parent.spacing
                height: 42
                radius: Tema.yaricap
                color: Tema.yuzey
                border.width: odakta ? Tema.kalin + 1 : Tema.kalin
                border.color: adresHatasi.text.length > 0 ? Tema.hata : odakta ? Tema.vurgu : Tema.cizgi
                antialiasing: true
                TextField {
                    id: adresAlani
                    objectName: "adresAlani"
                    anchors.fill: parent
                    leftPadding: 14
                    rightPadding: 14
                    topPadding: 0
                    bottomPadding: 0
                    verticalAlignment: TextInput.AlignVCenter
                    placeholderText: pencere.metinler.ADRES_YER_TUTUCU
                    placeholderTextColor: Tema.soluk
                    color: Tema.murekkep
                    selectionColor: Tema.boya
                    selectedTextColor: Tema.murekkep
                    font.family: Tema.arayuzAilesi
                    font.pixelSize: 15
                    font.variableAxes: { "wght": 400 }
                    selectByMouse: true
                    inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                    maximumLength: 4096
                    background: null
                    Accessible.name: pencere.metinler.ADRES_ETIKETI
                    Accessible.description: adresHatasi.text
                    onTextEdited: adresHatasi.text = ""
                    onAccepted: pencere.al()
                }
            }
            Dugme {
                id: alDugmesi
                objectName: "alDugmesi"
                text: pencere.metinler.AL
                kapali: adresAlani.text.trim().length === 0   // boş adreste kapalı ve soluk (Android gibi); sekme durağı değil
                yukseklik: 42
                punto: 14
                implicitWidth: Math.max(72, implicitContentWidth + leftPadding + rightPadding)
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                onClicked: pencere.al()
            }
        }
        Item { width: 1; height: adresHatasi.visible ? 8 : 0 }
        Yazi {
            id: adresHatasi
            objectName: "adresHatasi"
            width: parent.width
            visible: text.length > 0
            text: ""
            punto: 13
            color: Tema.hata
            wrapMode: Text.Wrap
        }
        Item { width: 1; height: 16 }
        Rectangle {
            objectName: "baglantiAyraci"
            width: parent.width
            height: 1
            color: Tema.cizgi
        }
        Item { width: 1; height: 16 }
        IkinciDugme {
            id: dosyaSecDugmesi
            objectName: "dosyaSecDugmesi"
            text: pencere.metinler.DOSYA_SEC
            simge: "dosya"
            simgeBoyu: 16
            punto: 14
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            onClicked: pencere.dosyaSecIstendi()
        }
        Item { width: 1; height: 8 }
        Yazi {
            objectName: "bicimSatiri"
            width: parent.width
            text: pencere.metinler.EKLENEBILEN_BICIMLER
            punto: 13
            color: Tema.soluk
            wrapMode: Text.Wrap
        }
        Item { width: 1; height: 16 }
        Rectangle {
            objectName: "kitapEkleAyraci"
            width: parent.width
            height: 1
            color: Tema.cizgi
        }
        Item { width: 1; height: 16 }
        Yazi {
            objectName: "webYazisiBasligi"
            width: parent.width
            text: pencere.metinler.WEB_YAZISI_BASLIK
            punto: 16
            agirlik: 600
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Item { width: 1; height: 8 }
        Yazi {
            objectName: "mdAciklama"
            width: parent.width
            text: pencere.metinler.MD_ACIKLAMA
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
        Item { width: 1; height: 16 }

        // Yönerge kutusu: metin kısaltılmaz, kaydırılmaz (kutu metnin boyunda); Kopyala sağ altında, metnin altında
        // (kutunun iç boşluğu her yanda 16).
        Rectangle {
            id: yonergeCercevesi
            objectName: "yonergeCercevesi"
            width: parent.width
            height: 16 + yonergeKutusu.height + 8 + yonergeKopyalaDugmesi.height + 16
            radius: 12
            color: Tema.boya
            antialiasing: true

            TextEdit {
                id: yonergeKutusu
                objectName: "yonergeKutusu"
                x: 16
                y: 16
                width: parent.width - 32
                height: contentHeight
                text: pencere.metinler.MD_YONERGESI
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                selectByKeyboard: true
                persistentSelection: false
                wrapMode: TextEdit.Wrap
                color: Tema.murekkep
                selectionColor: Tema.vurgu
                selectedTextColor: Tema.vurguYazi
                font.family: Tema.arayuzAilesi
                font.pixelSize: 14
                font.weight: 400
                font.variableAxes: { "wght": 400 }
                activeFocusOnTab: true
                // Yazılamayan kutuda Tab sekme yazmaz; odak sıradaki öğeye geçer.
                KeyNavigation.tab: yonergeKopyalaDugmesi
                KeyNavigation.backtab: dosyaSecDugmesi
                Keys.onEscapePressed: if (pencere.kapatilabilir) pencere.close()
                Accessible.name: pencere.metinler.WEB_YAZISI_BASLIK
                Accessible.description: pencere.metinler.MD_YONERGESI
                onActiveFocusChanged: if (!activeFocus) deselect()
                // Açıklama satırıyla aynı satır aralığı (Yazi: 14 × 1,5 = 21 px sabit satır kutusu). Metin sabittir
                // (metinler CONSTANT); onTextChanged'e bağlanmaz: blok biçimi değişince TextEdit textChanged yayar
                // (sonsuz döngü).
                Component.onCompleted: Yardimci.satirYuksekligiVer(textDocument, font.pixelSize * 1.5)
            }

            // Kopyala ve Kopyalandı'nın geniş olanı kadar: hâl değişince düğme büyüyüp küçülmez.
            Yazi { id: kopyalaOlcusu; visible: false; text: pencere.metinler.KOPYALA; punto: 14 }
            Yazi { id: kopyalandiOlcusu; visible: false; text: pencere.metinler.KOPYALANDI; punto: 14 }

            IkinciDugme {
                id: yonergeKopyalaDugmesi
                objectName: "yonergeKopyalaDugmesi"
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 16
                width: Math.ceil(2 * yatayBosluk + simgeBoyu + 8
                                 + Math.max(kopyalaOlcusu.implicitWidth, kopyalandiOlcusu.implicitWidth))
                yukseklik: 36
                text: pencere.kopyalandi ? pencere.metinler.KOPYALANDI : pencere.metinler.KOPYALA
                simge: pencere.kopyalandi ? "tamam" : "kopya"
                simgeBoyu: 16
                simgeRengi: pencere.kopyalandi ? Tema.vurgu : yaziRengi
                punto: 14
                Accessible.name: pencere.metinler.YONERGEYI_KOPYALA
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                onClicked: pencere.kopyala()
            }

            Rectangle {   // klavye odağı yönerge kutusunda (düğmelerdeki halkanın aynısı)
                anchors.fill: parent
                anchors.margins: -3
                radius: parent.radius + 3
                color: "transparent"
                border.width: 2
                border.color: Tema.vurgu
                visible: yonergeKutusu.activeFocus
                antialiasing: true
            }
        }
    }

    dugmeler: [
        IkinciDugme {
            objectName: "kitapEkleKapatDugmesi"
            text: pencere.metinler.KAPAT
            punto: 14
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            onClicked: pencere.close()
        }
    ]
}
