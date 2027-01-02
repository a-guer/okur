import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Mana paneli (Okur'un Lügat panelinin görünüşü: aynı cam, başlık, satırlar ve hareket). Kelime notu, "Geçtiği yerler",
// kelime rengi ve Anytype yok: bakış iz bırakmaz. Üstte bu kelimeye bakan seçili kişiler ve
// aynı yerdeki notlar, altında anlam. Anlam gelmediyse nedeni yazar; sözlük sunucusu kayıtsız bakışı bilmiyorsa
// (SozlukVekili.kayitsizDestek 2) istek hiç gönderilmemiştir ve bunu ayrıca söyler.
YanPanel {
    id: panel
    objectName: "sunumLugatPaneli"
    kapatAdi: "lugatKapat"

    required property SunumLugati lugat
    property var izler: []       // bu yerde kişilerin izleri (KisiKatmani haritaları): bakanlar ve notlar
    signal maddeAc(string site, string maddeId)
    signal izAc(var iz)
    signal kapandi()

    readonly property bool kayitsizYok: gorunen.durum === "ulasilamadi" && SozlukVekili.kayitsizDestek === 2
    readonly property int anlamPuntosu: Math.max(17, Ayarlar.punto - 2)   // anlam ve kelime notları: uzaktan okunur
    readonly property var bakanlar: izler.filter(i => i.tur === "kelime")
    readonly property var notlar: izler.filter(i => i.tur !== "kelime")

    function kapat() {
        lugat.kapat()
        kapandi()
    }

    acik: lugat.acik
    onKapatIstendi: kapat()
    Accessible.name: "Lügat"

    // Yalnız panel açıkken yenilenir: kapanırken 180 ms'lik solma boyunca son içerik kalır.
    QtObject {
        id: gorunen
        property string kelime
        property string baslik
        property string kok
        property string durum
        property var satirlar: []
        property bool acik: false
    }
    function gorunenleriAl() {
        if (!lugat.acik) {
            gorunen.acik = false
            return
        }
        const yeni = lugat.kelime !== gorunen.kelime || !gorunen.acik
        gorunen.kelime = lugat.kelime
        gorunen.baslik = lugat.baslik
        gorunen.kok = lugat.kok
        gorunen.durum = lugat.durum
        gorunen.satirlar = lugat.satirlar
        gorunen.acik = true
        if (yeni)
            kaydirma.contentY = 0
    }
    Component.onCompleted: gorunenleriAl()
    Connections {
        target: panel.lugat
        function onDegisti() { panel.gorunenleriAl() }
        function onMaddeAcIstendi(site, maddeId) { panel.maddeAc(site, maddeId) }
    }
    // Sunucu kayıtsız bakışı kabul etmeye başladı (güncellendi): bekleyen kelimeye yeniden bakılır.
    Connections {
        target: SozlukVekili
        function onKayitsizDestekDegisti() {
            if (SozlukVekili.kayitsizDestek === 1 && panel.lugat.acik && panel.lugat.durum === "ulasilamadi")
                panel.lugat.yenidenBak()
        }
    }

    basligi: [
        Yazi {
            id: baslik
            objectName: "lugatKelime"
            readonly property bool cokKelime: gorunen.baslik.trim().indexOf(" ") > 0
            width: Math.min(implicitWidth, panel.baslikGenisligi - (kok.visible ? kok.implicitWidth + 10 : 0))
            elide: Text.ElideRight
            wrapMode: cokKelime ? Text.Wrap : Text.NoWrap
            maximumLineCount: cokKelime ? 3 : 1
            text: gorunen.baslik
            baslik: true
            punto: cokKelime ? 22 : 28
        },
        Yazi {
            id: kok
            objectName: "lugatKok"
            x: baslik.width + 10
            anchors.baseline: baslik.baseline
            width: Math.min(implicitWidth, panel.baslikGenisligi - x)
            elide: Text.ElideRight
            visible: gorunen.kok.length > 0
            text: "→ " + gorunen.kok
            punto: 13
            color: Tema.soluk
        }
    ]

    // Bu kelimeye bakanlar ve kelimeye yazdıkları; sözlüğe ulaşılamıyorsa baktıklarında gördükleri kısa anlam.
    Repeater {
        model: panel.bakanlar
        Column {
            id: bakan
            required property var modelData
            readonly property var kelime: SunumVerisi.kelime(modelData.kimlik, modelData.sozcuk)
            width: panel.width - 2 * panel.ic
            spacing: 6
            Row {
                spacing: 10
                KisiBenegi {
                    anchors.verticalCenter: parent.verticalCenter
                    yuva: bakan.modelData.yuva
                }
                Row {
                    spacing: 5
                    Accessible.role: Accessible.StaticText
                    Accessible.name: bakanAdi.text + " " + bakti.text
                    Yazi {   // sığmayan uzun ad kısalır, "baktı" kısalmaz
                        id: bakanAdi
                        objectName: "bakanKisi"
                        width: Math.min(implicitWidth, bakan.width - 22 - bakti.implicitWidth - parent.spacing)
                        elide: Text.ElideRight
                        text: bakan.modelData.etiket
                        punto: 16
                        agirlik: 600
                        HoverHandler { id: bakanUstunde }
                        SunumIpucu {
                            objectName: "bakanIpucu"
                            visible: bakanAdi.truncated && bakanUstunde.hovered
                            delay: 400
                            text: bakanAdi.text
                        }
                    }
                    Yazi {
                        id: bakti
                        objectName: "baktiYazisi"
                        text: "baktı"
                        punto: 16
                        agirlik: 600
                    }
                }
            }
            Repeater {
                model: bakan.kelime.notlar || []
                Yazi {
                    required property string modelData
                    objectName: "kelimeNotu"
                    x: 22
                    width: bakan.width - 22
                    wrapMode: Text.Wrap
                    text: Yardimci.notMetni(modelData)
                    punto: panel.anlamPuntosu
                    satirAraligi: 1.45
                }
            }
            Yazi {
                objectName: "kayitliTanim"
                visible: gorunen.durum === "ulasilamadi" && text.length > 0
                x: 22
                width: bakan.width - 22
                wrapMode: Text.Wrap
                text: bakan.kelime.tanim || ""
                punto: panel.anlamPuntosu
                satirAraligi: 1.45
            }
        }
    }
    // Aynı yerdeki notlar: uzun anlamın altında kalıp gözden kaçmasın diye ondan önce.
    Column {
        width: parent.width
        spacing: 4
        visible: panel.notlar.length > 0
        Repeater {
            model: panel.notlar
            IzSatiri {
                required property var modelData
                x: -10   // renk noktası panelin öbür yazılarıyla hizalı; üstüne gelme zemini kenardan taşar
                width: panel.width - 2 * panel.ic + 20
                iz: modelData
                onClicked: panel.izAc(modelData)
            }
        }
    }
    Repeater {
        model: gorunen.satirlar
        SozlukSatiri {
            required property var modelData
            visible: !(panel.kayitsizYok && modelData.tur === "ileti")
            width: panel.width - 2 * panel.ic
            veri: modelData
            tiklanir: true
            metinPuntosu: panel.anlamPuntosu
            onTiklandi: modelData.tur === "parca" ? panel.lugat.parcaAc(modelData.sira)
                        : modelData.tur === "kok" ? panel.lugat.kokMaddesiAc(modelData.maddeId)
                        : modelData.maddeId ? panel.lugat.digerMaddeAc(modelData.site, modelData.maddeId)
                                            : panel.lugat.maddeAc(modelData.tur)
        }
    }
    // Sözlük kartlarının biçiminde (SozlukSatiri `kart`): neden anlam gösterilmediği.
    Rectangle {
        objectName: "kayitsizYokKarti"
        visible: panel.kayitsizYok
        width: panel.width - 2 * panel.ic
        height: nedenSutunu.height + 2 * (14 + Tema.kalin)
        radius: Tema.yaricap
        color: Tema.yuzey2
        border.width: Tema.kalin
        border.color: Tema.cizgi
        antialiasing: true
        Column {
            id: nedenSutunu
            x: 16 + Tema.kalin
            y: 14 + Tema.kalin
            width: parent.width - 2 * x
            spacing: 6
            Yazi {
                width: parent.width
                text: Yardimci.buyukHarf("Anlam sorulmadı")
                punto: 12
                agirlik: 700
                harfAraligi: 0.05
                color: Tema.vurgu
                Accessible.role: Accessible.Heading
            }
            Yazi {
                objectName: "kayitsizYokNedeni"
                width: parent.width
                text: "Sözlük sunucusu kayıt tutmadan bakmayı henüz bilmiyor. Kelime kimsenin kaydına girmesin diye "
                      + "sorulmadı. Sunucu güncellenince anlamlar burada görünür."
                punto: 15
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }
        }
    }
    IkinciDugme {
        objectName: "yenidenBakDugmesi"
        visible: gorunen.durum === "ulasilamadi"
        text: "Yeniden dene"
        focusPolicy: Qt.TabFocus
        onClicked: panel.lugat.yenidenBak()
    }
}
