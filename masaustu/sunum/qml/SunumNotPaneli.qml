import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kişinin bir notu, tamamı: @isim, tarih, bağlı olduğu söz, notun kendisi (kitap yazısı boyunda ve üstünde: uzaktan
// okunur) ve aynı yere değen öbür izler. Yalnız kaydın kimliğini tutar: not değişirse yenilenir, silinirse ya da kişi
// görünmez olursa kapanır ve metni bırakır.
YanPanel {
    id: panel
    objectName: "sunumNotPaneli"
    kapatAdi: "notKapat"

    property string kitap
    property var veri: ({})       // SunumVerisi.iz; boş: kapalı
    property var digerleri: []    // aynı yerdeki öbür izler (KisiKatmani haritaları)
    readonly property string kimlik: acik ? veri.kimlik : ""
    readonly property string anahtar: acik ? veri.anahtar : ""
    readonly property int punto: Math.max(19, Math.round(Ayarlar.punto * 1.05))
    signal izAc(var iz)
    signal kisiAc(string kimlik)

    acik: veri.anahtar !== undefined
    Accessible.name: acik ? "Not, " + veri.etiket : "Not"

    function ac(kimlik, kitapKimligi, anahtarI) {
        kitap = kitapKimligi
        const yeni = SunumVerisi.iz(kimlik, kitapKimligi, anahtarI)
        const baska = yeni.anahtar !== veri.anahtar || yeni.kimlik !== veri.kimlik
        veri = yeni
        if (baska)
            kaydirma.contentY = 0
        return acik
    }
    function kapat() {
        veri = ({})
        digerleri = []
    }
    function yenile() {
        if (acik && !ac(veri.kimlik, kitap, veri.anahtar))
            kapat()
    }
    Connections {
        target: SunumVerisi
        function onGorunenlerDegisti() { panel.yenile() }
    }

    basligi: [
        Row {
            spacing: 12
            KisiBenegi {
                anchors.verticalCenter: parent.verticalCenter
                visible: panel.acik
                boyut: 16
                yuva: panel.veri.yuva || 0
            }
            Yazi {
                objectName: "notKisisi"
                readonly property real enCok: panel.baslikGenisligi - 28
                // Sığmayan uzun ad küçülür ve satırlara bölünür; sunucunun sınırındaki 40 karakter üç satıra sığar.
                readonly property bool uzun: adOlcusu.advanceWidth > enCok
                TextMetrics {
                    id: adOlcusu
                    font.family: notKisisi.font.family
                    font.weight: notKisisi.font.weight
                    font.pixelSize: 26
                    text: notKisisi.text
                }
                id: notKisisi
                width: uzun ? enCok : Math.min(implicitWidth, enCok)
                text: panel.veri.etiket || ""
                wrapMode: uzun ? Text.Wrap : Text.NoWrap
                maximumLineCount: uzun ? 3 : 1
                elide: Text.ElideRight
                baslik: true
                punto: uzun ? 20 : 26
                Accessible.role: Accessible.Heading
            }
        }
    ]

    Yazi {
        objectName: "notBilgisi"
        width: parent.width
        wrapMode: Text.Wrap
        text: [({ vurgu: "Vurguladı", cizgi: "Altını çizdi", not: "Not aldı", bolum: "Bölüme not aldı" })[panel.veri.tur] || "",
               panel.veri.gun || ""].filter(s => s.length > 0).join(" · ")
        punto: 15
        color: Tema.soluk
    }
    NotAlintisi {
        objectName: "notAlintisi"
        visible: text.length > 0
        width: parent.width
        palet: ({ soluk: Tema.soluk, vurguCizgisi: Tema.vurgu })
        cizgiRengi: KisiRengi.al(panel.veri.yuva)
        satirSayisi: 1000
        text: panel.veri.alinti || ""
        punto: panel.punto - 2
    }
    TextEdit {
        objectName: "notMetni"
        visible: panel.acik && panel.veri.metin.trim().length > 0
        width: parent.width
        readOnly: true
        selectByMouse: false   // Linux'ta seçilen birincil panoya düşer, izin kalkınca da orada kalırdı
        activeFocusOnPress: false
        textFormat: TextEdit.RichText
        wrapMode: TextEdit.Wrap
        text: visible ? Yardimci.notHtml(panel.veri.metin, Tema.soluk) : ""
        // Biçim vermek de textChanged yayar: kendi değişikliğine yeniden girilmez.
        property bool bicimleniyor: false
        function bicimle() {
            if (bicimleniyor)
                return
            bicimleniyor = true
            Yardimci.satirYuksekligiVer(textDocument, Math.round(panel.punto * 1.5))
            bicimleniyor = false
        }
        onTextChanged: bicimle()
        onFontChanged: bicimle()
        color: Tema.murekkep
        font.family: Tema.arayuzAilesi
        font.pixelSize: panel.punto
        Accessible.role: Accessible.StaticText
        Accessible.name: panel.acik ? Yardimci.notMetni(panel.veri.metin) : ""
    }

    Column {
        width: parent.width
        spacing: 4
        visible: panel.digerleri.length > 0
        topPadding: 6
        Yazi {
            text: "AYNI YERDE"
            punto: 12
            agirlik: 700
            harfAraligi: 0.08
            color: Tema.soluk
            bottomPadding: 4
        }
        Repeater {
            model: panel.digerleri
            IzSatiri {
                required property var modelData
                x: -10   // renk noktası panelin öbür yazılarıyla hizalı; üstüne gelme zemini kenardan taşar
                width: panel.width - 2 * panel.ic + 20
                iz: modelData
                onClicked: panel.izAc(modelData)
            }
        }
    }
    IkinciDugme {
        objectName: "notKisiSayfasi"
        focusPolicy: Qt.TabFocus
        text: "Bütün notları"
        punto: 14
        onClicked: panel.kisiAc(panel.veri.kimlik)
    }
}
