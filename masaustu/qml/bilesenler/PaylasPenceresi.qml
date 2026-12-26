import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Grupla paylaşma penceresi (Aşama 4, §5.5): ne paylaşıldığını söyler, kitabın Gruptan rafında nasıl görüneceğini
// gösterir (önizleme kartı, yazılan adla canlı) ve isteğe bağlı görünecek adı sorar (sunucunun saydığı gibi en çok 40
// karakter; sığdırma C++'ta, karakter bölünmeden; son paylaşılan adla dolu). Paylaş, KitapVekili.paylasimBitti gelene dek meşguldür (pencere kapanmaz, çift istek yok); kitap
// onayı sorulursa onay penceresi bunun üstüne açılır. Başarıda kapanır; hata pencerenin içinde söylenir, yazılan ad
// durur. Görünüm öbür soru pencereleri gibi (IletiPenceresi).
IletiPenceresi {
    id: pencere
    objectName: "paylasPenceresi"

    readonly property var metinler: KitapVekili.metinler
    property var kitap: ({})      // kart menüsündeki kitap: {kimlik, baslik, yazar, kapak, sira}
    property bool mesgul: false
    property string hata: ""

    function ac(yeniKitap) {
        kitap = yeniKitap
        mesgul = false
        hata = ""
        adGirdisi.oncekiMetin = ""
        adGirdisi.text = KitapVekili.sonPaylasimAdi
        open()
    }
    function paylas() {
        if (mesgul || !opened)
            return
        hata = ""
        mesgul = true   // sonuç bu çağrının içinde de gelebilir (eşitleme kapalı): önce işaretlenir
        KitapVekili.paylas(kitap.kimlik, adGirdisi.text)
    }

    kapatilabilir: !mesgul
    baslik: metinler.GRUPLA_PAYLAS
    onOpened: adGirdisi.forceActiveFocus()

    Connections {
        target: KitapVekili
        function onPaylasimBitti(kimlik, hataMetni) {
            if (!pencere.mesgul || kimlik !== pencere.kitap.kimlik)
                return
            pencere.mesgul = false
            if (hataMetni.length === 0)
                pencere.close()
            else
                pencere.hata = hataMetni
        }
    }

    // Açıklama pencereye sığmazsa (alçak pencere, büyük yazı, uzun hata) yalnız o kayar; önizleme, ad alanı ve
    // düğmeler hep görünür. Sığarsa kaydırma ve solma yok (HesapOnayPenceresi'ndeki yol).
    Flickable {
        id: metinKaydirici
        objectName: "paylasMetniKaydirici"
        readonly property real digerleri: 2 + 2 + gorunumEtiketi.height + onizleme.height + adEtiketi.height
                                          + adAlani.height + adIpucu.height
                                          + (hataMetni.visible ? hataMetni.height + 12 : 0) + 7 * 12
        readonly property real enCok: pencere.parent
            ? pencere.parent.height - 32 - pencere.cerceveYuksekligi - digerleri
            : paylasMetni.implicitHeight
        readonly property bool kayar: paylasMetni.implicitHeight > height + 0.5
        width: parent.width + 22   // çubuk sağ iç boşlukta
        height: Math.min(paylasMetni.implicitHeight, Math.max(72, enCok))
        contentWidth: width
        contentHeight: paylasMetni.implicitHeight
        clip: kayar
        interactive: kayar
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: metinKaydirici.kayar ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }
        Yazi {
            id: paylasMetni
            objectName: "paylasMetni"
            width: metinKaydirici.width - 22
            text: pencere.metinler.PAYLAS_METNI
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
    }
    KenarSolmasi {
        hedef: metinKaydirici
        pay: 40
    }

    // Önizleme: "Grupta şöyle görünecek:" ve altında Gruptan kartının küçüğü (kapak; kalın başlık; biçim rozeti ve
    // soluk "X paylaştı"), yazılan adla canlı. PAYLAS_GORUNUM'un %1'i kartın başlığıdır: etiket metnin başıdır,
    // ekran okuyucu bütününü okur.
    Item { width: 1; height: 2 }
    Yazi {
        id: gorunumEtiketi
        objectName: "paylasGorunum"
        width: parent.width
        text: pencere.metinler.PAYLAS_GORUNUM.split("%1")[0].trim()
        punto: 12
        agirlik: 600
        color: Tema.soluk
        wrapMode: Text.Wrap
    }
    Rectangle {
        id: onizleme
        objectName: "paylasOnizleme"
        width: parent.width
        height: onizlemeSatiri.height + 2 * 12
        radius: Tema.yaricap
        color: Tema.yuzey2
        border.width: Tema.kalin
        border.color: Tema.cizgi
        antialiasing: true
        Accessible.role: Accessible.StaticText
        Accessible.name: pencere.metinler.PAYLAS_GORUNUM.split("%1").join(pencere.kitap.baslik || "") + ", "
                         + onizlemeAdi.text

        Row {
            id: onizlemeSatiri
            x: 12
            y: 12
            width: parent.width - 2 * x
            spacing: 14

            Kapak {
                id: onizlemeKapagi
                width: 44
                height: 66
                yaricap: Math.min(Tema.yaricap, 6)
                kaynak: pencere.kitap.kapak || ""
                sira: pencere.kitap.sira === undefined ? 0 : pencere.kitap.sira
                baslik: ""   // 44 px'te yazı okunmaz: düz renk ya da resim
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - onizlemeKapagi.width - parent.spacing
                spacing: 6
                Yazi {
                    objectName: "paylasOnizlemeBasligi"
                    width: parent.width
                    text: pencere.kitap.baslik || ""
                    textFormat: Text.PlainText
                    punto: 14
                    agirlik: 700
                    elide: Text.ElideRight
                }
                Item {
                    width: parent.width
                    height: onizlemeAdi.height
                    Rectangle {
                        id: onizlemeRozeti
                        objectName: "paylasOnizlemeBicimi"
                        readonly property string text: pencere.kitap.bicim || ""
                        visible: text.length > 0
                        width: onizlemeRozetYazisi.implicitWidth + 10
                        height: 16
                        y: Math.round((onizlemeAdi.height - height) / 2)
                        radius: 4
                        color: "transparent"
                        border.width: 1
                        // Önizleme yuzey2 üstünde: cizgi koyu kipte zeminle birleşir (T6 N3); yazının rengi, soluk.
                        border.color: Qt.rgba(Tema.soluk.r, Tema.soluk.g, Tema.soluk.b, 0.55)
                        antialiasing: true
                        Yazi {
                            id: onizlemeRozetYazisi
                            anchors.centerIn: parent
                            text: onizlemeRozeti.text
                            punto: 10
                            agirlik: 700
                            harfAraligi: 0.04
                            color: Tema.soluk
                        }
                    }
                    Yazi {
                        id: onizlemeAdi
                        objectName: "paylasOnizlemeAdi"
                        x: onizlemeRozeti.visible ? onizlemeRozeti.width + 8 : 0
                        width: parent.width - x
                        text: KitapVekili.paylasanOnizlemesi(adGirdisi.text)
                        textFormat: Text.PlainText
                        punto: 12
                        color: Tema.soluk
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }

    Item { width: 1; height: 2 }
    Yazi {
        id: adEtiketi
        objectName: "paylasAdEtiketi"
        width: parent.width
        text: pencere.metinler.PAYLAS_AD_ALANI
        punto: 13
        agirlik: 600
        wrapMode: Text.Wrap
    }
    Rectangle {
        id: adAlani
        objectName: "paylasAdAlani"
        readonly property real kenar: adGirdisi.activeFocus ? Tema.kalin + 1 : Tema.kalin
        width: parent.width
        height: 42
        radius: Tema.yaricap
        color: Tema.yuzey
        border.width: kenar
        border.color: adGirdisi.activeFocus ? Tema.vurgu : Tema.cizgi
        opacity: pencere.mesgul ? 0.6 : 1
        antialiasing: true

        TextInput {
            id: adGirdisi
            objectName: "paylasAdGirdisi"
            anchors.verticalCenter: parent.verticalCenter
            x: 14
            width: parent.width - 2 * x
            clip: true
            readOnly: pencere.mesgul
            color: Tema.murekkep
            selectionColor: Tema.boya
            selectedTextColor: Tema.murekkep
            font.family: Tema.arayuzAilesi
            font.pixelSize: 15
            font.variableAxes: { "wght": 400 }
            selectByMouse: true
            // Ekran okuyucu odaktaki öğeyi okur: ad ve ipucu girdinin kendisinde.
            Accessible.role: Accessible.EditableText
            Accessible.name: pencere.metinler.PAYLAS_AD_ALANI
            Accessible.description: pencere.metinler.PAYLAS_AD_IPUCU
            // Sınır sunucunun saydığı gibi (maximumLength UTF-16 birimi sayardı): sığmayan düzenlemenin yalnız sığan başı
            // girer, sınırdayken yazılan reddedilir (sondaki silinmez), karakter bölünmez. NFD ad NFC'ye çevrilir.
            property string oncekiMetin: ""
            onTextChanged: {
                if (text === oncekiMetin)
                    return
                const s = KitapVekili.paylasimAdiSigdir(oncekiMetin, text)
                oncekiMetin = s.metin
                if (s.metin !== text) {
                    text = s.metin
                    if (s.imlec >= 0)
                        cursorPosition = s.imlec
                }
            }
            onTextEdited: pencere.hata = ""
            onAccepted: pencere.paylas()
        }
        Yazi {
            anchors.verticalCenter: parent.verticalCenter
            x: adGirdisi.x
            width: adGirdisi.width
            visible: adGirdisi.text.length === 0 && !adGirdisi.preeditText
            text: pencere.metinler.PAYLASAN_ADSIZ
            color: Tema.yerTutucu
            punto: 15
            elide: Text.ElideRight
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.IBeamCursor
            acceptedButtons: Qt.NoButton
        }
    }
    Yazi {
        id: adIpucu
        objectName: "paylasAdIpucu"
        width: parent.width
        text: pencere.metinler.PAYLAS_AD_IPUCU
        punto: 12
        satirAraligi: 1.4
        color: Tema.soluk
        wrapMode: Text.Wrap
    }
    Yazi {
        id: hataMetni
        objectName: "paylasHataMetni"
        width: parent.width
        visible: pencere.hata.length > 0
        text: pencere.hata
        textFormat: Text.PlainText
        punto: 13
        satirAraligi: 1.4
        color: Tema.hata
        wrapMode: Text.Wrap
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }

    dugmeler: [
        IkinciDugme {
            objectName: "paylasVazgecDugmesi"
            text: pencere.metinler.VAZGEC
            punto: 14
            kapali: pencere.mesgul
            onClicked: pencere.close()
        },
        Dugme {
            objectName: "paylasDugmesi"
            text: pencere.metinler.PAYLAS
            simge: pencere.mesgul ? "esitle" : "paylas"
            simgeBoyu: 16
            simgeDonuyor: pencere.mesgul
            punto: 14
            kapali: pencere.mesgul
            onClicked: pencere.paylas()
        }
    ]
}
